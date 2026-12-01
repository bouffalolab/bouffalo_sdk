#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <FreeRTOS.h>
#include <task.h>
#include "at_main.h"
#include "at_core.h"
#include "at_pal.h"
#include "at_net_main.h"
#include "at_net_ota.h"
#include "at_kv.h"
#include "ota/ota.h"
#include "http/parser.h"
#include "at_net_ssl.h"
#include "at_net_sntp.h"
#include "lwip/sockets.h"
#include <errno.h>
#include "bl_sys.h"

#ifndef CONFIG_AT_OTA_REPOSITORY
#define CONFIG_AT_OTA_REPOSITORY ""
#endif
#define OTA_VERSION_BODY_SIZE 8192

struct ota_ca {
    char *data;
    int len;
};

struct ota_transfer {
    ota_handle_t image;
    char *content;
    size_t capacity;
    bool text;
    size_t received;
    uint64_t deadline;
    bool complete;
    bool report_progress;
    bool report_version;
    bool resolved;
    char *location;
    size_t location_len;
    size_t field_len;
    bool field_matches;
    bool in_value;
    bool redirect;
};

static struct {
    int state;
    bool busy;
    int mode;
    char version[65];
    char target[AT_OTA_TARGET_NAME_SIZE];
} update;

__attribute__((weak)) const at_ota_product_target_t *at_ota_product_targets(size_t *count)
{
    *count = 0;
    return NULL;
}

static bool ota_credential_target(const char *name)
{
    static const char *const names[] = {
        "mqtt_ca", "mqtt_cert", "mqtt_key",
        "client_ca", "client_cert", "client_key",
        "server_ca", "server_cert", "server_key",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (!strcmp(name, names[i])) return true;
    }
    return false;
}

static bool ota_target_name_valid(const char *name)
{
    if (!name || !*name || strlen(name) >= AT_OTA_TARGET_NAME_SIZE ||
        !strcmp(name, ".") || !strcmp(name, "..")) return false;
    for (const char *p = name; *p; p++) {
        if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_' && *p != '.') return false;
    }
    return true;
}

const at_ota_product_target_t *at_ota_find_product_target(const char *name)
{
    if (!ota_target_name_valid(name) || !strcmp(name, "ota") || ota_credential_target(name)) return NULL;
    size_t count = 0;
    const at_ota_product_target_t *targets = at_ota_product_targets(&count);
    for (size_t i = 0; targets && i < count; i++) {
        const at_ota_product_target_t *target = &targets[i];
        if (target->name && !strcmp(name, target->name) &&
            target->buffer && target->capacity && target->install) return target;
    }
    return NULL;
}

bool at_net_ota_busy(void)
{
    taskENTER_CRITICAL();
    bool busy = update.busy;
    taskEXIT_CRITICAL();
    return busy;
}

bool at_ota_claim(void)
{
    taskENTER_CRITICAL();
    bool available = !update.busy && !at_base_ota_busy();
    if (available) {
        update.busy = true;
    }
    taskEXIT_CRITICAL();
    return available;
}

void at_ota_release(void)
{
    taskENTER_CRITICAL();
    update.busy = false;
    taskEXIT_CRITICAL();
}

static void ota_set_state(int state)
{
    taskENTER_CRITICAL();
    update.state = state;
    taskEXIT_CRITICAL();
}

static void ota_report_state(int state)
{
    ota_set_state(state);
    at_report_string("+CIPUPDATE:%d", state);
}

static int ota_body(struct http_parser *parser, const char *data, size_t n)
{
    struct ota_transfer *t = parser->data;
    if (parser->status_code != 200 || (t->deadline && at_current_ms_get() >= t->deadline)) return -1;
    if (t->content) {
        if (n > t->capacity - t->received || (t->text && memchr(data, 0, n))) return -1;
        memcpy(t->content + t->received, data, n);
    } else if ((uint64_t)t->received + n > sizeof(ota_header_t) + (uint64_t)t->image->part_size ||
               ota_update(t->image, (uint8_t *)data, n) != 0) {
        return -1;
    }
    t->received += n;
    return 0;
}

static int ota_complete(struct http_parser *parser)
{
    struct ota_transfer *t = parser->data;
    t->complete = parser->status_code == 200 && t->received != 0;
    return t->complete ? 0 : -1;
}

static uint64_t ota_deadline(uint64_t total, int timeout)
{
    uint64_t next = at_current_ms_get() + timeout;
    return total && total < next ? total : next;
}

#define OTA_URL_MAX 8192

static bool ota_redirect_status(unsigned status)
{
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

static int ota_header_field(struct http_parser *parser, const char *data, size_t len)
{
    struct ota_transfer *t = parser->data;
    if (!ota_redirect_status(parser->status_code)) return 0;
    if (t->in_value || !t->field_len) {
        t->field_len = 0;
        t->field_matches = true;
        t->in_value = false;
    }
    if (t->field_matches && (t->field_len + len > 8 ||
        strncasecmp(data, "location" + t->field_len, len))) t->field_matches = false;
    t->field_len += len;
    return 0;
}

static int ota_header_value(struct http_parser *parser, const char *data, size_t len)
{
    struct ota_transfer *t = parser->data;
    if (!ota_redirect_status(parser->status_code)) return 0;
    if (t->field_matches && t->field_len == 8) {
        if ((!t->in_value && t->location_len) || len > OTA_URL_MAX - t->location_len) return -1;
        memcpy(t->location + t->location_len, data, len);
        t->location_len += len;
        t->location[t->location_len] = 0;
    }
    t->in_value = true;
    return 0;
}

static int ota_headers_done(struct http_parser *parser)
{
    struct ota_transfer *t = parser->data;
    if (ota_redirect_status(parser->status_code) && t->location_len) {
        t->redirect = true;
        http_parser_pause(parser, 1);
    } else if (parser->status_code == 200 && t->report_version) {
        ota_report_state(3);
    }
    return 0;
}

static uint64_t ota_cert_time(const mbedtls_x509_time *date)
{
    uint32_t ymd = date->year * 10000 + date->mon * 100 + date->day;
    uint32_t hms = date->hour * 10000 + date->min * 100 + date->sec;
    return (uint64_t)ymd * 1000000 + hms;
}

static int ota_verify_dates(void *arg, mbedtls_x509_crt *cert, int depth, uint32_t *flags)
{
    uint32_t seconds, usec;
    struct tm utc;
    (void)arg;
    (void)depth;
    if (sntp_get_time(&seconds, &usec) != 0) return 0;
    time_t epoch = seconds;
    if (!gmtime_r(&epoch, &utc)) return MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
    mbedtls_x509_time now = { utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                              utc.tm_hour, utc.tm_min, utc.tm_sec };
    uint64_t date = ota_cert_time(&now);
    if (date < ota_cert_time(&cert->valid_from)) *flags |= MBEDTLS_X509_BADCERT_FUTURE;
    if (date > ota_cert_time(&cert->valid_to)) *flags |= MBEDTLS_X509_BADCERT_EXPIRED;
    return 0;
}

static bool ota_fetch_once(const char *url, const struct ota_ca *ca, int timeout, struct ota_transfer *t,
                           char previous_host[256])
{
    const bool tls = !strncmp(url, "https://", 8);
    struct http_parser_url parts;
    http_parser_url_init(&parts);
    if ((!tls && (ca->data || strncmp(url, "http://", 7))) ||
        http_parser_parse_url(url, strlen(url), 0, &parts) || !(parts.field_set & (1 << UF_HOST)) ||
        (parts.field_set & ((1 << UF_USERINFO) | (1 << UF_FRAGMENT)))) return false;
    size_t len = parts.field_data[UF_HOST].len;
    char host[256];
    if (!len || len >= sizeof(host)) return false;
    memcpy(host, url + parts.field_data[UF_HOST].off, len);
    host[len] = 0;
    int port = (parts.field_set & (1 << UF_PORT)) ? parts.port : tls ? 443 : 80;
    if (!port) return false;
    uint64_t deadline = ota_deadline(t->deadline, timeout);
    uint64_t now = at_current_ms_get();
    if (now >= deadline) return false;
    int remaining = deadline - now;
    /* Redirect DNS for a different host uses the resolver limit or the remaining total time. */
    if (*previous_host && strcasecmp(host, previous_host)) {
        remaining = t->deadline ? (int)(t->deadline - now) : 0;
    }
    strcpy(previous_host, host);
    ip_addr_t address;
    if (at_net_resolve_host(host, &address, &remaining) != 0) return false;
    if (t->report_progress && !t->resolved) {
        t->resolved = true;
        ota_report_state(1);
    }
    now = at_current_ms_get();
    deadline = ota_deadline(t->deadline, timeout);
    if (now >= deadline) return false;
    int fd = at_net_tcp_socket_connect(&address, port, deadline - now, NULL, NULL);
    if (fd < 0) return false;

    bool ok = false;
    char *request = NULL;
    ssl_param_t *ssl = NULL;
    uint8_t *buffer = at_malloc(2048);
    if (!buffer) goto done;
    if (tls) {
        ssl_conn_param_t param = { .sni = host, .handshake_deadline_ms = ota_deadline(t->deadline, timeout) };
        if (ca->data) {
            param.ca_cert_len = ca->len;
            param.ca_cert = ca->data;
            param.verify_cert = ota_verify_dates;
        }
        ssl = mbedtls_ssl_connect(fd, &param);
        if (!ssl) goto done;
    }
    if (t->report_progress) {
        t->report_progress = false;
        ota_report_state(2);
    }
    int nonblocking = 1;
    if (ioctlsocket(fd, FIONBIO, &nonblocking)) goto done;
    const char *authority = url + (tls ? 8 : 7);
    size_t authority_len = strcspn(authority, "/?");
    const char *target = authority + authority_len;
    size_t capacity = strlen(url) + 64;
    request = at_malloc(capacity);
    if (!request) goto done;
    int size = snprintf(request, capacity, "GET %s%s HTTP/1.1\r\nHost: %.*s\r\nConnection: close\r\n\r\n",
                        *target == '/' ? "" : "/", target, (int)authority_len, authority);
    if (size <= 0 || (size_t)size >= capacity) goto done;
    deadline = ota_deadline(t->deadline, timeout);
    for (int pos = 0; pos < size;) {
        if (at_current_ms_get() >= deadline) goto done;
        int count = ssl ? mbedtls_ssl_write(&ssl->ssl, (unsigned char *)request + pos, size-pos) :
                          send(fd, request+pos, size-pos, 0);
        if (count > 0) {
            pos += count;
            deadline = ota_deadline(t->deadline, timeout);
        } else if ((ssl && (count == MBEDTLS_ERR_SSL_WANT_READ || count == MBEDTLS_ERR_SSL_WANT_WRITE)) ||
                   (!ssl && count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))) {
            vTaskDelay(1);
        } else goto done;
    }

    struct http_parser parser = {0};
    const struct http_parser_settings settings = { .on_header_field = ota_header_field,
        .on_header_value = ota_header_value, .on_headers_complete = ota_headers_done, .on_body = ota_body, .on_message_complete = ota_complete };
    http_parser_init(&parser, HTTP_RESPONSE);
    parser.data = t;
    deadline = ota_deadline(t->deadline, timeout);
    while (!t->complete && at_current_ms_get() < deadline) {
        int n = ssl ? mbedtls_ssl_recv(ssl, (char *)buffer, 2048) : recv(fd, buffer, 2048, 0);
        if (n < 0) {
            if ((ssl && n == -EAGAIN) || (!ssl && (errno == EAGAIN || errno == EWOULDBLOCK))) {
                vTaskDelay(1);
                continue;
            }
            break;
        }
        if (http_parser_execute(&parser, &settings, (char *)buffer, n) != (size_t)n ||
            HTTP_PARSER_ERRNO(&parser) != HPE_OK) goto done;
        if (!n) break;
        deadline = ota_deadline(t->deadline, timeout);
    }
    ok = t->complete;
done:
    if (ssl) mbedtls_ssl_close(ssl);
    close(fd);
    at_free(request);
    at_free(buffer);
    return ok;
}

static bool ota_fetch(const char *url, const struct ota_ca *ca, int timeout, struct ota_transfer *t)
{
    char *active = at_malloc(OTA_URL_MAX + 1);
    t->location = at_malloc(OTA_URL_MAX + 1);
    bool ok = false;
    if (!active || !t->location || strlen(url) > OTA_URL_MAX) goto done;
    char previous_host[256] = {0};
    strcpy(active, url);
    for (int hop = 0; hop <= 5; hop++) {
        t->field_len = t->location_len = 0;
        t->redirect = t->in_value = false;
        ok = ota_fetch_once(active, ca, timeout, t, previous_host);
        if (ok || !t->redirect) break;
        char *location = t->location;
        if (strlen(location) != t->location_len || strpbrk(location, " \t\r\n#")) break;
        char *authority = strstr(active, "://") + 3;
        size_t prefix = 0;
        if (location[0] == '/' && location[1] == '/') {
            prefix = authority - active - 2;
        } else if (location[0] == '/') {
            prefix = authority - active + strcspn(authority, "/?");
        } else if (strncmp(location, "https://", 8) && strncmp(location, "http://", 7)) {
            if (strchr(location, ':')) break;
            char *end = active + strcspn(active, "?");
            if (location[0] != '?') {
                while (end > authority && end[-1] != '/') end--;
                if (end == authority) {
                    end = authority + strcspn(authority, "/?");
                    if ((size_t)(end - active) == OTA_URL_MAX) break;
                    *end++ = '/';
                }
            }
            prefix = end - active;
        }
        if (prefix + t->location_len > OTA_URL_MAX) break;
        memcpy(active + prefix, location, t->location_len + 1);
    }
done:
    at_free(t->location);
    at_free(active);
    return ok;
}

static bool ota_install(const char *url, const struct ota_ca *ca, int timeout, uint64_t deadline,
                        bool report_version)
{
    struct ota_transfer t = { .deadline = deadline, .report_progress = report_version, .report_version = report_version };
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) {
        return false;
    }
    t.image = ota_start();
    if (!t.image) {
        return false;
    }
    if (ota_fetch(url, ca, timeout, &t) && t.image->head_checked && t.image->file_size &&
        t.received == sizeof(ota_header_t) + (uint64_t)t.image->file_size && ota_finish(t.image, 1, 0) == 0) {
        return true;
    }
    ota_abort(t.image);
    return false;
}

static bool ota_load_ca(int id, struct ota_ca *ca)
{
    return at_net_ssl_load_mfg("ota_ca", id, &ca->data, &ca->len) == 0 && ca->data && ca->len > 0;
}

static int ota_reset(void)
{
    at_response_result(AT_RESULT_CODE_OK);
    vTaskDelay(pdMS_TO_TICKS(100));
    bl_sys_reset_por();
    return AT_RESULT_CODE_IGNORE;
}

int at_setup_userota(int argc, const char **argv)
{
    int len, auth = 0, ca = 0, timeout = 10000, total = 0, valid = 0, total_valid = 0;
    AT_CMD_PARSE_CHECKED_NUMBER(0, &len);
    AT_CMD_PARSE_OPT_CHECKED_NUMBER(1, &auth, valid);
    AT_CMD_PARSE_OPT_CHECKED_NUMBER(2, &ca, valid);
    AT_CMD_PARSE_OPT_CHECKED_NUMBER(3, &timeout, valid);
    AT_CMD_PARSE_OPT_CHECKED_NUMBER(4, &total, total_valid);
    (void)valid;
    if (len < 1 || len > OTA_URL_MAX || auth < 0 || auth > 1 || (auth && ca < 0) ||
        timeout < 1000 || timeout > 30000 || (total_valid && (total < 10 || total > 300)) || !at_ota_claim()) {
        return AT_RESULT_CODE_ERROR;
    }
    struct ota_ca trust = {0};
    uint32_t seconds, usec;
    if (auth && (sntp_get_time(&seconds, &usec) || !ota_load_ca(ca, &trust))) {
        at_free(trust.data);
        at_ota_release();
        return AT_RESULT_CODE_ERROR;
    }
    char *url = at_malloc(len + 1);
    bool ok = false;
    if (url) {
        at_response_result(AT_RESULT_CODE_OK);
        AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
        int got = 0;
        while (got < len) {
            int n = AT_CMD_DATA_RECV(url + got, len - got);
            if (n < 0) break;
            got += n;
        }
        if (got == len) {
            url[len] = 0;
            at_response_string("Recv %d bytes", len);
            uint64_t deadline = total ? at_current_ms_get() + (uint64_t)total * 1000 : 0;
            if (!memchr(url, 0, len) && !strpbrk(url, " \r\n\t")) {
                ok = ota_install(url, &trust, timeout, deadline, false);
            }
        }
        at_free(url);
    }
    at_free(trust.data);
    if (ok) return ota_reset();
    at_ota_release();
    return AT_RESULT_CODE_ERROR;
}

static bool ota_version_valid(const char *s)
{
    if (!*s || strlen(s) >= sizeof(update.version) || *s == '.') return false;
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s) && *s != '-' && *s != '_' && *s != '.') return false;
    }
    return true;
}

static bool ota_install_credential(const char *url, const char *name, const struct ota_ca *ca, uint64_t deadline,
                                   bool report_version, bool key_target)
{
    struct ota_transfer t = { .capacity = 8192, .deadline = deadline,
        .report_progress = report_version, .report_version = report_version };
    t.content = at_calloc(t.capacity + 1, 1);
    if (!t.content) return false;
    bool ok = ota_fetch(url, ca, 10000, &t);
    if (ok) {
        bool pem = !strncmp(t.content, "-----BEGIN ", 11);
        ok = !pem || !memchr(t.content, 0, t.received);
        if (ok && key_target) {
            ok = mbedtls_ssl_verify_private_key(t.content, t.received + pem) == 0;
        } else if (ok) {
            mbedtls_x509_crt chain;
            mbedtls_x509_crt_init(&chain);
            ok = mbedtls_x509_crt_parse(&chain, (unsigned char *)t.content, t.received + pem) == 0;
            mbedtls_x509_crt_free(&chain);
        }
    }
    if (ok) {
        char indexed[AT_KV_NAME_MAX + 1];
        int len = snprintf(indexed, sizeof(indexed), "%s.0", name);
        /* MQTT's default loader prefers the unnumbered credential. */
        const char *key = !strncmp(name, "mqtt_", 5) ? name : indexed;
        ok = len > 0 && len < sizeof(indexed) &&
             at_kv_replace_binary(name, key, t.content, t.received) == 0;
    }
    at_free(t.content);
    return ok;
}

/* versions.txt lists one version per line, newest first. */
static bool ota_repository_versions(const char *scheme, const char *root, bool list, const struct ota_ca *ca,
                                    uint64_t deadline, char selected[sizeof(update.version)])
{
    char url[384];
    int n = snprintf(url, sizeof(url), "%s://%s/versions.txt", scheme, root);
    if (n < 0 || n >= sizeof(url)) return false;
    char *versions = at_calloc(OTA_VERSION_BODY_SIZE, 1);
    if (!versions) return false;
    struct ota_transfer t = { .content = versions, .capacity = OTA_VERSION_BODY_SIZE - 1, .text = true,
        .report_progress = !list, .deadline = deadline };
    bool ok = ota_fetch(url, ca, 10000, &t);
    char *next = versions;
    while (ok && next && *next) {
        char *line = next;
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = 0;
        if (!ota_version_valid(line)) {
            ok = false;
            break;
        }
        if (!*selected) {
            strlcpy(selected, line, sizeof(update.version));
        }
    }
    if (ok && list) {
        for (char *line = versions; line < versions + t.received; line += strlen(line) + 1) {
            if (*line) at_report_string("+CIPFWVER:\"%s\"", line);
        }
    }
    at_free(versions);
    return ok && *selected;
}

static bool ota_repository_fetch(int mode, bool list, const struct ota_ca *ca)
{
    const char *root = CONFIG_AT_OTA_REPOSITORY;
    const char *scheme = mode ? "https" : "http";
    uint64_t deadline = at_current_ms_get() + 180000;
    char url[384 + AT_OTA_TARGET_NAME_SIZE], selected[sizeof(update.version)] = {0};
    if (!*root || strpbrk(root, " \t\r\n") || strstr(root, "://")) return false;
    bool given = !list && *update.version;
    if (!given) {
        if (!ota_repository_versions(scheme, root, list, ca, deadline, selected)) return false;
        if (list) return true;
        ota_report_state(3);
    }
    const char *version = given ? update.version : selected;
    int n;
    if (ota_credential_target(update.target)) {
        bool key_target = !strcmp(update.target + strlen(update.target) - 4, "_key");
        n = snprintf(url, sizeof(url), "%s://%s/%s/%s.%s", scheme, root, version, update.target,
                     key_target ? "key" : "crt");
        return n > 0 && n < sizeof(url) &&
               ota_install_credential(url, update.target, ca, deadline, given, key_target);
    }
    if (strcmp(update.target, "ota")) {
        const at_ota_product_target_t *target = at_ota_find_product_target(update.target);
        if (!target) return false;
        n = snprintf(url, sizeof(url), "%s://%s/%s/%s.bin", scheme, root, version, update.target);
        struct ota_transfer object = {
            .content = target->buffer,
            .capacity = target->capacity,
            .deadline = deadline,
            .report_progress = given,
            .report_version = given,
        };
        return n > 0 && n < sizeof(url) && ota_fetch(url, ca, 10000, &object) &&
               target->install(object.content, object.received) == 0;
    }
    n = snprintf(url, sizeof(url), "%s://%s/%s/ota.bin.ota", scheme, root, version);
    return n > 0 && n < sizeof(url) && ota_install(url, ca, 10000, deadline, given);
}

static bool ota_repository(int mode, bool list)
{
    struct ota_ca ca = {0};
    uint32_t seconds, usec;
    bool ok = (mode != 2 || (!sntp_get_time(&seconds, &usec) && ota_load_ca(0, &ca))) &&
              ota_repository_fetch(mode, list, &ca);
    at_free(ca.data);
    return ok;
}

int at_query_cipfwver(int argc, const char **argv)
{
    if (!at_ota_claim()) return AT_RESULT_CODE_ERROR;
    bool ok = ota_repository(0, true);
    at_ota_release();
    return ok ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}

int at_query_ciupdate(int argc, const char **argv)
{
    taskENTER_CRITICAL();
    int state = update.state;
    taskEXIT_CRITICAL();
    at_report_string("+CIPUPDATE:%d", state);
    return AT_RESULT_CODE_OK;
}

static void ota_async(void *arg)
{
    ota_report_state(ota_repository(update.mode, false) ? 4 : -1);
    at_ota_release();
    vTaskDelete(NULL);
}

int at_setup_ciupdate(int argc, const char **argv)
{
    int mode = 0, background = 0, valid = 0;
    char version[sizeof(update.version)] = {0}, name[sizeof(update.target)] = "ota";
    if (argc) AT_CMD_PARSE_CHECKED_NUMBER(0, &mode);
    AT_CMD_PARSE_OPT_STRING(1, version, sizeof(version), valid);
    AT_CMD_PARSE_OPT_STRING(2, name, sizeof(name), valid);
    if (argc == 4) AT_CMD_PARSE_CHECKED_NUMBER(3, &background);
    (void)valid;
    if (!*name) strcpy(name, "ota");
    if (mode < 0 || mode > 2 || (background != 0 && background != 1) ||
        !ota_target_name_valid(name) ||
        (*version && !ota_version_valid(version)) || !at_ota_claim()) {
        return AT_RESULT_CODE_ERROR;
    }
    update.mode = mode;
    strlcpy(update.target, name, sizeof(update.target));
    strlcpy(update.version, version, sizeof(update.version));
    if (background) {
        if (xTaskCreate(ota_async, "at_ota", 2048, NULL, tskIDLE_PRIORITY + 1, NULL) == pdPASS) {
            return AT_RESULT_CODE_OK;
        }
    } else if (ota_repository(mode, false)) {
        ota_report_state(4);
        if (!strcmp(update.target, "ota")) return ota_reset();
        at_ota_release();
        return AT_RESULT_CODE_OK;
    } else {
        ota_set_state(-1);
    }
    at_ota_release();
    return AT_RESULT_CODE_ERROR;
}

int at_exec_ciupdate(int argc, const char **argv)
{
    return at_setup_ciupdate(0, NULL);
}
