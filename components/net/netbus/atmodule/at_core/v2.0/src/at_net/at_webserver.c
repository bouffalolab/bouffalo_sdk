#include <stdbool.h>
#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#ifdef CONFIG_ATMODULE_WEB_USE_FS
#include <fcntl.h>
#endif
#include "FreeRTOS.h"
#include "task.h"
#include "lwip/sockets.h"
#include "at_main.h"
#include "at_core.h"
#include "at_net_cmd.h"
#include "at_wifi_config.h"
#include "at_wifi_main.h"
#include "at_wifi_mgmr.h"
#include "at_wifi_cmd.h"
#include "at_utils_crypto.h"
#ifdef CONFIG_ATMODULE_WEB_USE_FS
#include "at_fs.h"
#endif
#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
#include "dhcp_server.h"
#endif
#ifdef AT_NET_OTA
#include "at_net_ota.h"
#include "ota/ota.h"
#endif

extern int at_wifi_sta_ip4_addr_get(uint32_t *ip, uint32_t *mask, uint32_t *gw, uint32_t *dns);

static struct {
    volatile int listener;
    volatile int timeout;
    volatile bool stop;
    char requested_ssid[33];
    char requested_password[65];
    uint64_t join_deadline;
    int connection_state;
    char request[2048];
#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
    int dns;
    struct netif *ap_netif;
    uint32_t ap_ip;
#endif
} web = { .listener = -1 };

#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
/* Reply to single-question queries. Return an empty answer for other types. */
static size_t web_dns_reply(uint8_t *packet, size_t length, size_t capacity, uint32_t ip)
{
    if (length < 17 || packet[2] & 0xf8 || packet[4] != 0 || packet[5] != 1) return 0;
    size_t end = 12;
    while (end < length && packet[end]) {
        size_t label = packet[end];
        if (label > 63 || label >= length - end) return 0;
        end += 1 + label;
    }
    if (end >= length || length - end < 5 || end > 267) return 0;
    bool answer = !packet[end + 1] && packet[end + 2] == 1 &&
                  !packet[end + 3] && packet[end + 4] == 1;
    end += 5;
    packet[2] = 0x84 | (packet[2] & 1);
    memset(packet + 3, 0, 9);
    packet[5] = 1;
    if (!answer) return end;
    static const uint8_t a_record[] = { 0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4 };
    if (capacity - end < sizeof(a_record) + sizeof(ip)) return 0;
    packet[7] = 1;
    memcpy(packet + end, a_record, sizeof(a_record));
    memcpy(packet + end + sizeof(a_record), &ip, sizeof(ip));
    return end + sizeof(a_record) + sizeof(ip);
}

static void web_dns_close(void)
{
    if (web.dns < 0) return;
    dhcpd_advertise_netif_dns(web.ap_netif, 0);
    close(web.dns);
    web.dns = -1;
    web.ap_ip = 0;
}

static void web_dns_poll(void)
{
    wifi_ip ap;
    struct netif *netif = at_wifi_netif_get(AT_WIFI_VIF_AP);
    if (!at_wifi_config ||
        (at_wifi_config->wifi_mode != WIFI_SOFTAP_MODE && at_wifi_config->wifi_mode != WIFI_AP_STA_MODE) ||
        !netif || at_wifi_ap_ip_get(&ap) || !ap.ip) {
        web_dns_close();
        return;
    }
    if (web.dns >= 0 && (web.ap_ip != ap.ip || web.ap_netif != netif)) web_dns_close();
    if (web.dns < 0) {
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0) return;
        struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = ap.ip };
        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) ||
            dhcpd_advertise_netif_dns(netif, 1) != ERR_OK) {
            close(fd);
            return;
        }
        web.dns = fd;
        web.ap_netif = netif;
        web.ap_ip = ap.ip;
    }
    uint8_t packet[512];
    struct sockaddr_in peer;
    socklen_t peer_len = sizeof(peer);
    int length = recvfrom(web.dns, packet, sizeof(packet), MSG_DONTWAIT,
                          (struct sockaddr *)&peer, &peer_len);
    if (length > 0) {
        size_t reply = web_dns_reply(packet, length, sizeof(packet), web.ap_ip);
        if (reply) sendto(web.dns, packet, reply, 0, (struct sockaddr *)&peer, peer_len);
    }
}
#endif

static bool web_ready(int fd, bool write, uint64_t deadline)
{
    while (!web.stop && at_current_ms_get() < deadline) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        struct timeval wait = { .tv_usec = 100000 };
        int ret = select(fd + 1, write ? NULL : &fds, write ? &fds : NULL, NULL, &wait);
        if (ret != 0) return ret > 0;
    }
    return false;
}

static bool web_store_profile(wifi_sta_info *info)
{
    info->store = AT_WIFI_STA_STORE_PENDING;
    at_wifi_config->sta_info = *info;
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    if (at->store) {
        at_wifi_config->sta_info.store = AT_WIFI_STA_PROFILE_SAVED;
        return at_wifi_config_save(AT_CONFIG_KEY_WIFI_STA_INFO) == 1;
    }
#endif
    return true;
}

static bool web_connect(wifi_sta_info *info, const char *password, int timeout_ms, bool notify_start)
{
    web.connection_state = 0;
    info->listen_interval = at_wifi_config->sta_info.listen_interval;
    if (AT_WIFI_STA_LISTEN_INTERVAL_MAX && at_wifi_mgmr_sta_listen_interval_set(info->listen_interval)) {
        return false;
    }
    if (*password && (at_utils_crypto_get_random_iv(info->iv) ||
        at_utils_crypto_aes_cbc_encrypt(info->iv, 64, (const uint8_t *)password, info->pwd_encrypted))) return false;
    if (notify_start) at_wifi_sta_disconnect();
    memcpy(web.requested_ssid, info->ssid, sizeof(web.requested_ssid));
    strlcpy(web.requested_password, password, sizeof(web.requested_password));
    web.join_deadline = at_current_ms_get() + timeout_ms;
    if (at_wifi_mgmr_sta_connect(info, password, at_wifi_config->dhcp_state.bit.sta_dhcp,
                                timeout_ms)) {
        web.join_deadline = 0;
        return false;
    }
    if (notify_start) at_report_string("+WEBSERVERRSP:1");
    return !notify_start || web_store_profile(info);
}

static const char *web_json_space(const char *p)
{
    while (*p && strchr(" \t\r\n", *p)) p++;
    return p;
}

static bool web_json_codepoint(const char **input, unsigned *cp)
{
    unsigned value = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned c = (unsigned char)**input;
        if (!isxdigit(c)) return false;
        ++*input;
        value = value * 16 + (isdigit(c) ? c - '0' : (c | 32) - 'a' + 10);
    }
    *cp = value;
    return true;
}

static bool web_json_string(const char **input, char *out, size_t size)
{
    const char *p = web_json_space(*input);
    if (*p++ != '"') return false;
    while (*p != '"') {
        unsigned c = (unsigned char)*p++;
        unsigned bytes = 1;
        if (c < 32) return false;
        if (c == '\\') {
            static const char escapes[] = "\"\\/bfnrt";
            if (*p == 'u') {
                p++;
                if (!web_json_codepoint(&p, &c) || c == 0) return false;
                if (c >= 0xd800 && c <= 0xdfff) {
                    unsigned low;
                    if (c >= 0xdc00 || *p++ != '\\' || *p++ != 'u' ||
                        !web_json_codepoint(&p, &low) || low < 0xdc00 || low > 0xdfff) return false;
                    c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
                }
                bytes = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
            } else {
                const char *escape = *p ? strchr(escapes, *p++) : NULL;
                if (!escape) return false;
                c = (unsigned char)"\"\\/\b\f\n\r\t"[escape - escapes];
            }
        }
        if (size <= bytes) return false;
        size -= bytes;
        if (bytes == 1) {
            *out++ = (char)c;
        } else {
            static const uint8_t lead[] = { 0, 0, 0xc0, 0xe0, 0xf0 };
            *out++ = (char)(lead[bytes] | (c >> (6 * (bytes - 1))));
            for (unsigned i = bytes - 1; i > 0; i--)
                *out++ = (char)(0x80 | ((c >> (6 * (i - 1))) & 0x3f));
        }
    }
    *out = 0;
    *input = p + 1;
    return true;
}

/* Use the already consumed input as the nesting stack for ignored JSON fields. */
static bool web_json_skip(const char **input)
{
    const char *p = web_json_space(*input);
    char *stack = (char *)p;
    size_t depth = 0;
    for (;;) {
        if (*p == '{' || *p == '[') {
            char end = *p++ == '{' ? '}' : ']';
            p = web_json_space(p);
            if (*p != end) {
                stack[depth++] = end;
                goto next_item;
            }
            p++;
        } else if (*p == '"') {
            if (!web_json_string(&p, (char *)p, SIZE_MAX)) return false;
        } else if (!strncmp(p, "true", 4) || !strncmp(p, "null", 4)) {
            p += 4;
        } else if (!strncmp(p, "false", 5)) {
            p += 5;
        } else {
            if (*p == '-') p++;
            if (!isdigit((unsigned char)*p)) return false;
            if (*p++ != '0') while (isdigit((unsigned char)*p)) p++;
            if (*p == '.') {
                if (!isdigit((unsigned char)*++p)) return false;
                while (isdigit((unsigned char)*p)) p++;
            }
            if (*p == 'e' || *p == 'E') {
                p++;
                if (*p == '-' || *p == '+') p++;
                if (!isdigit((unsigned char)*p)) return false;
                while (isdigit((unsigned char)*p)) p++;
            }
        }
        p = web_json_space(p);
        while (depth && *p == stack[depth - 1]) {
            depth--;
            p = web_json_space(p + 1);
        }
        if (!depth) {
            *input = p;
            return true;
        }
        if (*p++ != ',') return false;
next_item:
        p = web_json_space(p);
        if (stack[depth - 1] == '}') {
            if (!web_json_string(&p, (char *)p, SIZE_MAX)) return false;
            p = web_json_space(p);
            if (*p++ != ':') return false;
            p = web_json_space(p);
        }
    }
}

static bool web_json_credentials(char *data, wifi_sta_info *info, char password[65], int *udp_port)
{
    bool ssid_seen = false, password_seen = false;
    const char *p = web_json_space(data);
    if (*p++ != '{') return false;
    for (;;) {
        char *key = (char *)web_json_space(p);
        if (!web_json_string(&p, key, SIZE_MAX)) return false;
        p = web_json_space(p);
        if (*p++ != ':') return false;
        if (!strcasecmp(key, "ssid") && !ssid_seen) {
            if (!web_json_string(&p, info->ssid, sizeof(info->ssid))) return false;
            ssid_seen = true;
        } else if (!strcasecmp(key, "password") && !password_seen) {
            if (!web_json_string(&p, password, 65)) return false;
            password_seen = true;
        } else if (!web_json_skip(&p)) {
            return false;
        }
        p = web_json_space(p);
        if (*p == '}') {
            const char *arg = web_json_space(p + 1);
            while ((arg = strchr(arg, '&'))) {
                if (strncmp(++arg, "udp_port=", 9)) continue;
                arg += 9;
                if (!*arg || *arg == '&') return false;
                *udp_port = atoi(arg);
                break;
            }
            return info->ssid[0] || password[0];
        }
        if (*p++ != ',') return false;
    }
}

static void web_clear_credentials(void)
{
    web.join_deadline = 0;
    web.connection_state = 0;
    memset(web.requested_ssid, 0, sizeof(web.requested_ssid));
    memset(web.requested_password, 0, sizeof(web.requested_password));
}

static int web_connection_state(void)
{
    if (web.connection_state) return web.connection_state;
    uint32_t ip = 0;
    at_wifi_mgmr_connect_ind_stat_info_t link = {0};
    if (!web.join_deadline) return 0;
    if (at_wifi_mgmr_sta_state_get() && !at_wifi_mgmr_sta_connect_ind_stat_get(&link) &&
        !strncmp(link.ssid, web.requested_ssid, sizeof(web.requested_ssid)) &&
        !at_wifi_sta_ip4_addr_get(&ip, NULL, NULL, NULL) && ip) return 1;
    return at_current_ms_get() < web.join_deadline ? 0 : 2;
}

enum {
    WEB_HOTSPOT_SCAN_LIMIT = 40,
    WEB_HOTSPOT_TRY_MS = 8000,
    WEB_HOTSPOT_LAST_SCAN_S = 10,
    WEB_MAX_TIMEOUT_S = 60,
};

/* Only the web task uses this storage. Avoid allocating from the scan callback. */
static struct {
    at_wifi_mgmr_scan_item_t ap[WEB_HOTSPOT_SCAN_LIMIT];
    uint8_t failed[WEB_MAX_TIMEOUT_S][6];
    unsigned count;
    unsigned failures;
} web_hotspot_scan;

static void web_phone_ap(void *arg, const at_wifi_mgmr_scan_item_t *ap)
{
    (void)arg;
    unsigned pos = web_hotspot_scan.count;
    while (pos && ap->rssi > web_hotspot_scan.ap[pos - 1].rssi) {
        if (pos < WEB_HOTSPOT_SCAN_LIMIT) web_hotspot_scan.ap[pos] = web_hotspot_scan.ap[pos - 1];
        pos--;
    }
    if (pos < WEB_HOTSPOT_SCAN_LIMIT) {
        web_hotspot_scan.ap[pos] = *ap;
        if (web_hotspot_scan.count < WEB_HOTSPOT_SCAN_LIMIT) web_hotspot_scan.count++;
    }
}

static const at_wifi_mgmr_scan_item_t *web_hotspot_candidate(const uint8_t *phone_mac, bool virtual_mac)
{
    for (unsigned i = 0; i < web_hotspot_scan.count; i++) {
        const at_wifi_mgmr_scan_item_t *ap = &web_hotspot_scan.ap[i];
        if (!ap->ssid[0] || ap->ecn < 2 || ap->ecn > 5 || ap->rssi < -50) continue;
        if (phone_mac) {
            unsigned match = 0;
            for (size_t j = 0; j < sizeof(ap->bssid); j++) match += phone_mac[j] == ap->bssid[j];
            if (match < 5) continue;
        }
        if (virtual_mac && !(ap->bssid[1] & 2)) continue;
        unsigned j = 0;
        while (j < web_hotspot_scan.failures &&
               memcmp(ap->bssid, web_hotspot_scan.failed[j], sizeof(ap->bssid))) j++;
        if (j == web_hotspot_scan.failures) return ap;
    }
    return NULL;
}

static void web_hotspot_result(int port, uint32_t ip, uint32_t gw)
{
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(3339), .sin_addr.s_addr = ip };
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    int enable = 1;
    if (!bind(fd, (struct sockaddr *)&addr, sizeof(addr)) &&
        !setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &enable, sizeof(enable))) {
        char message[40], ack[32];
        uint32_t host = ntohl(ip);
        int size = snprintf(message, sizeof(message), "ip=%u.%u.%u.%u&port=3339",
                            (unsigned)(host >> 24), (unsigned)(host >> 16 & 255),
                            (unsigned)(host >> 8 & 255), (unsigned)(host & 255));
        addr.sin_port = htons(port);
        for (unsigned i = 0; i < 20 && !web.stop; i++) {
            addr.sin_addr.s_addr = INADDR_BROADCAST;
            sendto(fd, message, size, 0, (struct sockaddr *)&addr, sizeof(addr));
            addr.sin_addr.s_addr = gw;
            sendto(fd, message, size, 0, (struct sockaddr *)&addr, sizeof(addr));
            if (web_ready(fd, false, at_current_ms_get() + 500) &&
                recv(fd, ack, sizeof(ack), 0) == 8 && !memcmp(ack, "received", 8)) {
                at_report_string("+WEBSERVERRSP:2");
                break;
            }
        }
    }
    close(fd);
}

static void web_phone_join(wifi_sta_info *info, const char *password, int port)
{
    uint8_t phone_mac[6];
    const uint8_t *mac = NULL;
    for (int i = 0; i < AT_WIFI_MAX_STA_NUM; i++) {
        at_wifi_mgmr_sta_basic_info_t sta = {0};
        if (!at_wifi_mgmr_ap_sta_info_get(&sta, i) && sta.is_used) {
            memcpy(phone_mac, sta.sta_mac, sizeof(phone_mac));
            mac = phone_mac;
        }
    }
    web_clear_credentials();
    at_wifi_sta_disconnect();
    at_report_string("+WEBSERVERRSP:1");
    int available = web.timeout - 10; /* Reserve 20 UDP sends, 500 ms apart. */
    web_hotspot_scan.failures = 0;
    while (!web.stop && available * 1000 >= WEB_HOTSPOT_TRY_MS) {
        uint64_t start = at_current_ms_get();
        web_hotspot_scan.count = 0;
        if (at_wifi_scan_records(NULL, web_phone_ap) || !web_hotspot_scan.count) break;
        int attempts = available * 1000 / WEB_HOTSPOT_TRY_MS;
        unsigned stages = available <= WEB_HOTSPOT_LAST_SCAN_S ? 3 : 1;
        for (unsigned stage = 0; stage < stages && attempts && !web.stop; stage++) {
            if (stage == 0 && !mac) continue;
            const at_wifi_mgmr_scan_item_t *ap = web_hotspot_candidate(stage == 0 ? mac : NULL, stage == 1);
            if (!ap) continue;
            attempts--;
            strlcpy(info->ssid, ap->ssid, sizeof(info->ssid));
            memcpy(info->bssid, ap->bssid, sizeof(info->bssid));
            if (web_connect(info, password, WEB_HOTSPOT_TRY_MS, false)) {
                while (!web.stop && !web_connection_state()) vTaskDelay(pdMS_TO_TICKS(100));
                uint32_t ip = 0, gw = 0;
                if (!web.stop && web_connection_state() == 1 &&
                    !at_wifi_sta_ip4_addr_get(&ip, NULL, &gw, NULL) && ip) {
                    (void)web_store_profile(info);
                    at_wifi_sta_set_reconnect();
                    web_clear_credentials();
                    web.connection_state = 1;
                    web_hotspot_result(port, ip, gw);
                    return;
                }
            }
            memcpy(web_hotspot_scan.failed[web_hotspot_scan.failures++], ap->bssid, sizeof(ap->bssid));
            at_wifi_sta_disconnect();
        }
        int elapsed = (at_current_ms_get() - start + 999) / 1000;
        available -= elapsed ? elapsed : 1;
    }
    web_clear_credentials();
    web.connection_state = 2;
    if (!web.stop) at_report_string("+WEBSERVERRSP:2");
}

static size_t web_json_escape(char *out, const char *text)
{
    static const char hex[] = "0123456789abcdef";
    char *start = out;
    for (const uint8_t *p = (const uint8_t *)text; *p; p++) {
        if (*p < 32) {
            memcpy(out, "\\u00", 4);
            out[4] = hex[*p >> 4];
            out[5] = hex[*p & 15];
            out += 6;
        } else {
            if (*p == '"' || *p == '\\' || *p == '/') *out++ = '\\';
            *out++ = (char)*p;
        }
    }
    *out = 0;
    return out - start;
}

struct web_scan {
    unsigned count;
    struct {
        char ssid[33];
        int8_t rssi;
        uint8_t auth;
    } ap[10];
};

static void web_ap_record(void *arg, const at_wifi_mgmr_scan_item_t *record)
{
    struct web_scan *scan = arg;
    unsigned pos = scan->count;
    while (pos && record->rssi > scan->ap[pos - 1].rssi) {
        if (pos < 10) scan->ap[pos] = scan->ap[pos - 1];
        pos--;
    }
    if (pos < 10) {
        scan->ap[pos].rssi = record->rssi;
        scan->ap[pos].auth = record->ecn;
        strlcpy(scan->ap[pos].ssid, record->ssid, sizeof(scan->ap[pos].ssid));
        if (scan->count < 10) scan->count++;
    }
}

static bool web_ap_list(void)
{
    struct web_scan scan = {0};
    if (at_wifi_scan_records(&scan, web_ap_record) || !scan.count) return false;
    static const char prefix[] = "{\"state\":0,\"message\":\"scan done\",\"aplist\":[";
    size_t used = sizeof(prefix) - 1;
    memcpy(web.request, prefix, used);
    for (unsigned i = 0; i < scan.count; i++) {
        if (!scan.ap[i].ssid[0]) continue;
        char ssid[32 * 6 + 1];
        web_json_escape(ssid, scan.ap[i].ssid);
        int n = snprintf(web.request + used, 600 - used, "%s{\"ssid\":\"%s\",\"auth_mode\":%u}",
                         used == sizeof(prefix) - 1 ? "" : ",", ssid, (unsigned)scan.ap[i].auth);
        if (n < 0 || (size_t)n + 3 > 600 - used) return false;
        used += n;
    }
    memcpy(web.request + used, "]}", 3);
    return true;
}

/* Content-Length bounds both provisioning forms and binary uploads. */
static long web_content_length(char *line, char *end, char *object, size_t object_size)
{
    long length = -1;
    while (line < end) {
        char *eol = strstr(line, "\r\n");
        if (!strncasecmp(line, "Content-Length:", 15)) {
            char *value = line + 15, *tail;
            while (*value == ' ' || *value == '\t') value++;
            if (length >= 0 || *value < '0' || *value > '9') return -1;
            errno = 0;
            length = strtol(value, &tail, 10);
            if (errno || tail != eol) return -1;
        } else if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
            return -1;
        } else if (object && !strncasecmp(line, "Object:", 7)) {
            char *value = line + 7;
            while (*value == ' ' || *value == '\t') value++;
            size_t size = eol - value;
            if (*object || !size || size >= object_size || memchr(value, 0, size)) return -1;
            memcpy(object, value, size);
            object[size] = 0;
        }
        line = eol + 2;
    }
    return length;
}

#ifdef AT_NET_OTA
static bool web_upload(int fd, char *data, size_t count, size_t length)
{
    ota_handle_t image = NULL;
    bool ok = false;
    /* ota_start erases the inactive slot, so read and check the header first. */
    if (length <= sizeof(ota_header_t) || count > length) goto done;
    memmove(web.request, data, count);
    data = web.request;
    while (count < sizeof(ota_header_t)) {
        if (!web_ready(fd, false, at_current_ms_get() + web.timeout * 1000)) goto done;
        int n = recv(fd, data + count, sizeof(ota_header_t) - count, 0);
        if (n <= 0) goto done;
        count += n;
    }
    uint32_t payload_size;
    memcpy(&payload_size, data + offsetof(ota_header_t, u.s.len), sizeof(payload_size));
    if (memcmp(data, "BL60X_OTA", 9) || payload_size != length - sizeof(ota_header_t) || web.stop) goto done;
    image = ota_start();
    if (image && payload_size <= image->part_size) {
        size_t remaining = length;
        while (!web.stop) {
            if (count > remaining || (count && ota_update(image, (uint8_t *)data, count))) break;
            remaining -= count;
            if (!remaining) {
                ok = !web.stop && image->head_checked && image->file_size == length - sizeof(ota_header_t) &&
                     ota_finish(image, 1, 0) == 0;
                break;
            }
            if (!web_ready(fd, false, at_current_ms_get() + web.timeout * 1000)) break;
            data = web.request;
            size_t capacity = remaining < sizeof(web.request) ? remaining : sizeof(web.request);
            int n = recv(fd, data, capacity, 0);
            if (n <= 0) break;
            count = n;
        }
    }
done:
    if (!ok && image) ota_abort(image);
    return ok;
}

static bool web_upload_product(int fd, const char *data, size_t count, size_t length,
                               const at_ota_product_target_t *target)
{
    if (count > length || length > target->capacity) return false;
    uint8_t *buffer = target->buffer;
    memcpy(buffer, data, count);
    while (count < length) {
        if (!web_ready(fd, false, at_current_ms_get() + web.timeout * 1000)) return false;
        int n = recv(fd, buffer + count, length - count, 0);
        if (n <= 0) return false;
        count += n;
    }
    return !web.stop && target->install(buffer, count) == 0;
}
#endif

static bool web_send(int fd, const char *data, size_t length, uint64_t deadline)
{
    while (length && web_ready(fd, true, deadline)) {
        int n = send(fd, data, length, 0);
        if (n <= 0) break;
        data += n;
        length -= n;
    }
    return !length;
}

#ifdef CONFIG_ATMODULE_WEB_USE_FS
static bool web_send_page(int fd, uint64_t deadline)
{
    int file = at_fs_open("index.html", O_RDONLY);
    if (file < 0) return false;

    static const char header[] = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n"
                                 "Connection: close\r\nTransfer-Encoding: chunked\r\n\r\n";
    bool sent = web_send(fd, header, sizeof(header) - 1, deadline);
    while (sent) {
        size_t length = at_fs_read(file, web.request, sizeof(web.request));
        if (!length) {
            web_send(fd, "0\r\n\r\n", 5, deadline);
            break;
        }
        if (length > sizeof(web.request)) break;
        char chunk[16];
        int count = snprintf(chunk, sizeof(chunk), "%x\r\n", (unsigned)length);
        sent = web_send(fd, chunk, count, deadline) && web_send(fd, web.request, length, deadline) &&
               web_send(fd, "\r\n", 2, deadline);
    }
    at_fs_close(file);
    return true;
}
#endif

static void web_client(int fd)
{
    char *req = web.request;
    size_t used = 0;
    uint64_t deadline = at_current_ms_get() + web.timeout * 1000;
    const char *status = "400 Bad Request", *body = "Invalid request";
    const char *type = "text/html; charset=utf-8";
    char response[256];
    char location[64] = {0};
    bool result_sent = false;
#ifdef AT_NET_OTA
    const char *ota_event = NULL;
#endif
    bool join = false;
    int udp_port = -1;
    wifi_sta_info info = { .pmf = 1, .jap_timeout = web.timeout };
    char password[65] = {0};
    int nonblock = 1;
    if (ioctlsocket(fd, FIONBIO, &nonblock)) return;
    while (used < sizeof(web.request) - 1 && web_ready(fd, false, deadline)) {
        int n = recv(fd, req + used, sizeof(web.request) - 1 - used, 0);
        if (n <= 0) break;
        used += n;
        req[used] = 0;
        char *end = strstr(req, "\r\n\r\n");
        if (!end) {
            if (memchr(req, 0, used)) break;
            continue;
        }
        const char *line_end = strstr(req, "\r\n");
        char *path = memchr(req, ' ', line_end - req);
        if (path) {
            path++;
            char *space = memchr(path, ' ', line_end - path);
            char *query = space ? memchr(path, '?', space - path) : NULL;
            if (query) {
                size_t removed = space - query;
                memmove(query, space, used - (space - req) + 1);
                used -= removed;
                end -= removed;
            }
        }
        if (!strncmp(req, "GET / HTTP/", 11)) {
#ifdef CONFIG_ATMODULE_WEB_USE_FS
            if (web_send_page(fd, deadline)) return;
            body = "Failed to read existing file";
            status = "500 Internal Server Error";
#else
            body = "<!doctype html><meta name=viewport content='width=device-width'>"
                   "<title>AT Web Server</title><h1>Wi-Fi setup</h1>"
                   "<form id=wifi><label>Network <input id=ssid required maxlength=32></label>"
                   "<label>Password <input id=password type=password maxlength=64></label>"
                   "<button>Connect</button></form><p id=connection role=status></p>"
                   "<script>"
                   "wifi.onsubmit=async e=>{e.preventDefault();try{"
                   "let r=await fetch('/setstainfo',{method:'POST',body:JSON.stringify({ssid:ssid.value,password:password.value})});"
                   "if(!r.ok)throw Error();connection.textContent='Connecting';"
                   "for(;;){await new Promise(r=>setTimeout(r,1000));"
                   "let s=await (await fetch('/getstainfo')).json();"
                   "if(s.state){connection.textContent=s.message;"
                   "await fetch('/getresult',{method:'POST',body:'received=1'});break}}"
                   "}catch(e){connection.textContent='Wi-Fi connection failed'}};"
                   "</script>"
#ifdef AT_NET_OTA
                   "<h2>Firmware update</h2><form id=ota><select id=target aria-label='Upgrade target'></select>"
                   "<input id=image type=file required aria-label='Image'><button>Update</button></form>"
                   "<p id=upgrade role=status></p><script>"
                   "fetch('/getotainfo').then(r=>r.json()).then(s=>s.partitions.forEach(p=>target.add(new Option(p,p))));"
                   "ota.onsubmit=async e=>{e.preventDefault();if(!target.value)return;"
                   "upgrade.textContent='Uploading';try{let r=await fetch('/setotadata',{method:'POST',"
                   "headers:{Object:target.value},body:image.files[0]});"
                   "upgrade.textContent=r.ok?'Update succeeded':'Update failed'}"
                   "catch(e){upgrade.textContent='Upload interrupted'}};"
                   "</script>"
#endif
                   ;
            status = "200 OK";
#endif
        } else if (!strncmp(req, "GET /getversion HTTP/", 21)) {
            status = "200 OK";
            type = "application/json";
            body = "{\"version\":\"1.0\"}";
        } else if (!strncmp(req, "GET /getstainfo HTTP/", 21)) {
            int state = web_connection_state();
            char ssid[32 * 6 + 1];
            char escaped_password[64 * 6 + 1];
            web_json_escape(ssid, web.requested_ssid);
            web_json_escape(escaped_password, web.requested_password);
            snprintf(req, sizeof(web.request),
                     "{\"state\":%d,\"sta_ssid\":\"%s\",\"sta_password\":\"%s\",\"message\":\"%s\"}",
                     state, ssid, escaped_password, state == 1 ? "connect OK" : state == 2 ? "connect fail" :
                     web.join_deadline ? "connecting" : "waiting config");
            status = "200 OK";
            type = "application/json";
            body = req;
        } else if (!strncmp(req, "GET /getaprecord HTTP/", 22)) {
            type = "application/json";
            if (web_ap_list()) {
                status = "200 OK";
                body = req;
            } else {
                status = "500 Internal Server Error";
                body = "{\"state\": 1}";
            }
        } else if (!strncmp(req, "POST /setstainfo HTTP/", 22) || !strncmp(req, "POST /getresult HTTP/", 21)) {
            bool provisioning = req[6] == 's';
            int state = web_connection_state();
            type = "application/json";
            body = "{\"state\": 1}";
            if (provisioning || state) {
                long length = web_content_length(strstr(req, "\r\n") + 2, end, NULL, 0);
                if (length >= 320) {
                    status = "500 Internal Server Error";
                    break;
                }
                if (length < 1 || (size_t)length >= sizeof(web.request) - (size_t)(end + 4 - req)) break;
                char *data = end + 4;
                if (used - (data - req) < (size_t)length) continue;
                if (memchr(data, 0, length)) break;
                data[length] = 0;
                if (provisioning) {
                    if (!at_wifi_config || at_wifi_config->wifi_mode != WIFI_AP_STA_MODE ||
                        (web.join_deadline && !state) ||
                        !web_json_credentials(data, &info, password, &udp_port)) break;
                    join = true;
                } else {
                    while (strncmp(data, "received=", 9) && (data = strchr(data, '&'))) data++;
                    if (!data) break;
                    web_clear_credentials();
                    result_sent = true;
                }
            } else if (web.join_deadline) {
                result_sent = true;
            }
            status = "200 OK";
            body = "{\"state\": 0}";
#ifdef AT_NET_OTA
        } else if (!strncmp(req, "GET /getotainfo HTTP/", 21)) {
            uint32_t v = at_cmd_get_version();
            int length = snprintf(req, sizeof(web.request), "{\"state\":0,\"fw_version\":\"" AT_CMD_BIN_VERSION
                     "\",\"at_core_version\":\"%u.%u.%u.%u\",\"partitions\":[\"ota\"",
                     (unsigned)(v >> 24), (unsigned)(v >> 16 & 255), (unsigned)(v >> 8 & 255), (unsigned)(v & 255));
            size_t count = 0;
            const at_ota_product_target_t *targets = at_ota_product_targets(&count);
            type = "application/json";
            body = "{\"state\":1}";
            status = "500 Internal Server Error";
            for (size_t i = 0; targets && i < count; i++) {
                const char *name = targets[i].name;
                if (at_ota_find_product_target(name) != &targets[i]) continue;
                if (length < 0 || (size_t)length >= sizeof(web.request)) break;
                length += snprintf(req + length, sizeof(web.request) - length, ",\"%s\"", name);
            }
            if (length < 0 || (size_t)length + 3 > sizeof(web.request)) break;
            memcpy(req + length, "]}", 3);
            status = "200 OK";
            body = req;
        } else if (!strncmp(req, "POST /setotadata HTTP/", 22)) {
            char object[AT_OTA_TARGET_NAME_SIZE] = {0};
            long length = web_content_length(strstr(req, "\r\n") + 2, end, object, sizeof(object));
            if (!*object) {
                memset(req, 0, sizeof(web.request));
                return;
            }
            at_report_string("+WEBSERVERRSP:3");
            bool firmware = !strncmp(object, "ota", 3);
            const at_ota_product_target_t *target = firmware ? NULL : at_ota_find_product_target(object);
            bool ok = false;
            if (length > 0 && (firmware || target) && at_ota_claim()) {
                size_t buffered = used - (end + 4 - req);
                ok = target ? web_upload_product(fd, end + 4, buffered, length, target) :
                              web_upload(fd, end + 4, buffered, length);
                at_ota_release();
            }
            ota_event = ok ? "+WEBSERVERRSP:4" : "+WEBSERVERRSP:5";
            status = ok ? "200 OK" : "500 Internal Server Error";
            type = "application/json";
            body = ok ? "{\"state\": 0}" : "{\"state\": 1}";
            deadline = at_current_ms_get() + web.timeout * 1000;
#endif
        } else {
#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
            if (web.ap_ip) {
                uint32_t ip = ntohl(web.ap_ip);
                snprintf(location, sizeof(location), "Location: http://%u.%u.%u.%u/\r\n",
                         (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255),
                         (unsigned)(ip & 255));
                body = "Redirect to captive portal";
                status = "302 Temporary Redirect";
                break;
            }
#endif
            body = "Page not found";
            status = "404 Not Found";
        }
        break;
    }
    size_t length = strlen(body);
    int size = snprintf(response, sizeof(response), "HTTP/1.1 %s\r\nContent-Type: %s\r\n"
                        "%sConnection: close\r\nContent-Length: %u\r\n\r\n",
                        status, type, location, (unsigned)length);
    bool sent = size > 0 && (size_t)size < sizeof(response) &&
                web_send(fd, response, size, deadline) && web_send(fd, body, length, deadline);
    memset(req, 0, sizeof(web.request));
#ifdef AT_NET_OTA
    if (ota_event) at_report_string("%s", ota_event);
#endif
    if (sent && result_sent) {
        at_report_string("+WEBSERVERRSP:2");
    }
    if (sent && join) {
        vTaskDelay(pdMS_TO_TICKS(300));
        if (!web.stop && at_wifi_config->wifi_mode == WIFI_AP_STA_MODE) {
            web_clear_credentials();
            if (!info.ssid[0] && udp_port != -1) web_phone_join(&info, password, udp_port);
            else web_connect(&info, password, web.timeout * 1000, true);
        }
    }
    memset(password, 0, sizeof(password));
}

static void web_task(void *arg)
{
    while (!web.stop) {
        if (web.join_deadline && !web.connection_state) {
            web.connection_state = web_connection_state();
            if (web.connection_state == 1) at_wifi_sta_set_reconnect();
            if (web.connection_state == 2) at_wifi_sta_disconnect();
        }
#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
        web_dns_poll();
#endif
        if (web_ready(web.listener, false, at_current_ms_get() + 500)) {
            int fd = accept(web.listener, NULL, NULL);
            if (fd >= 0) {
                web_client(fd);
                close(fd);
            }
        }
    }
    close(web.listener);
#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
    web_dns_close();
#endif
    web_clear_credentials();
    memset(web.request, 0, sizeof(web.request));
    web.listener = -1;
    vTaskDelete(NULL);
}

int at_webserver_stop(void)
{
    if (web.listener < 0) return 0;
    web.stop = true;
    while (web.listener >= 0) vTaskDelay(1);
#ifdef CONFIG_ATMODULE_WEB_USE_FS
    return at_fs_set_mount(false);
#else
    return 0;
#endif
}

int at_setup_webserver(int argc, const char **argv)
{
    int enable, port, timeout;
    AT_CMD_PARSE_CHECKED_NUMBER(0, &enable);
    if (!enable && argc == 1) {
        return at_webserver_stop() ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
    }
    if (enable < 0 || enable > 1 || argc != 3) return AT_RESULT_CODE_ERROR;
    AT_CMD_PARSE_CHECKED_NUMBER(1, &port);
    AT_CMD_PARSE_CHECKED_NUMBER(2, &timeout);
    if (port < 0 || timeout < 21 || timeout > WEB_MAX_TIMEOUT_S) return AT_RESULT_CODE_ERROR;
    if (web.listener >= 0) {
        web.timeout = timeout;
        return AT_RESULT_CODE_OK;
    }
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = INADDR_ANY };
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return AT_RESULT_CODE_ERROR;
    int reuse = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) ||
        bind(fd, (struct sockaddr *)&addr, sizeof(addr)) || listen(fd, 1)) {
        close(fd);
        return AT_RESULT_CODE_ERROR;
    }
#ifdef CONFIG_ATMODULE_WEB_USE_FS
    if (at_fs_set_mount(true)) {
        close(fd);
        return AT_RESULT_CODE_ERROR;
    }
#endif
#ifdef CONFIG_ATMODULE_WEB_CAPTIVE_PORTAL
    web.dns = -1;
#endif
    web.listener = fd;
    web.timeout = timeout;
    web.stop = false;
    if (xTaskCreate(web_task, "at_web", 1536, NULL, tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        close(fd);
        web.listener = -1;
#ifdef CONFIG_ATMODULE_WEB_USE_FS
        at_fs_set_mount(false);
#endif
        return AT_RESULT_CODE_ERROR;
    }
    return AT_RESULT_CODE_OK;
}
