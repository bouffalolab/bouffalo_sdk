#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "utils_getopt.h"
#include "utils_hex.h"
#ifdef IOT_SDK_ADAPTER
#include "utils_string.h"
#include "cli.h"
#include "utils_hexdump.h"
#include "bl_os_system.h"
#endif
#include "fhost.h"
#include "fhost_ipc.h"
#include "net_iperf_al_priv.h"
#include "net_ping_al_priv.h"
#include "net_tg_al_priv.h"
#include "arpa/inet.h"
#ifdef CFG_IPV6
#include "lwip/tcpip.h"
#include "lwip/ip_addr.h"
#include "lwip/ip6_addr.h"
#endif
#include "macsw.h"

#include "wifi_mgmr_cli.h"
#include "wifi_mgmr_ext.h"
#include "wifi_mgmr.h"

/* Forward declarations for custom country CLI commands */
void wifi_country_add_custom_cmd(int argc, char **argv);
void wifi_country_remove_custom_cmd(int argc, char **argv);
void wifi_country_list_custom_cmd(int argc, char **argv);
void wifi_country_clear_custom_cmd(int argc, char **argv);
#if defined(CFG_CSIDMA_CLI) && CFG_CSIDMA_CLI
#include "csidma_cmd.h"
#endif
#ifdef CONFIG_ANTDIV_STATIC
#include "antenna_al.h"
#endif

void utils_al_parse_number_adv(const char *str, char sep, uint8_t *buf, int buflen, int base, int *count)
{
    utils_parse_number_adv(str, sep, buf, buflen, base, count);
}

void utils_al_parse_number(const char *str, char sep, uint8_t *buf, int buflen, int base)
{
    utils_parse_number(str, sep, buf, buflen, base);
}

bool utils_al_parse_long(const char *text, long min, long max, long *value)
{
    char *end;
    long parsed;

    if (!text || !text[0] || !value || min > max)
        return false;

    /* strict digit format: reject leading '+', '-', or whitespace
     * (strtol would silently accept them); all callers use min >= 0 */
    if (text[0] < '0' || text[0] > '9')
        return false;

    errno = 0;
    parsed = strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' ||
        parsed < min || parsed > max)
        return false;

    *value = parsed;
    return true;
}

bool utils_al_parse_mac(const char *text, uint8_t mac[6])
{
    if (!text || !mac || strlen(text) != 17)
        return false;

    for (int i = 0; i < 6; i++) {
        if ((i < 5 && text[3 * i + 2] != ':') || utils_hex2bin(text + 3 * i, 2, &mac[i], 1) != 1)
            return false;
    }
    return true;
}

int utils_al_getopt_init(getopt_env_t *env, int opterr)
{
    return utils_getopt_init(env, opterr);
}

int utils_al_getopt(getopt_env_t *env, int argc, char * const argv[], const char *optstring)
{
    return utils_getopt(env, argc, argv, optstring);
}

char *utils_al_bin2hex(char *dst, const void *src, size_t count)
{
    return utils_bin2hex(dst, src, count);
}

void cmd_iperf(int argc, char **argv)
{
    char conv, *token, *substr;
    struct fhost_iperf_settings iperf_settings;
    bool client_server_set = 0;
    int opt;
    getopt_env_t getopt_env;
    rtos_task_handle iperf_handle;

    if(argc >= 2 && !strcmp("stop", argv[1])) {
        if((iperf_handle = fhost_iperf_msg_handle_get()) != NULL) {
            fhost_iperf_sigkill_handler(iperf_handle);
            return;
        }
        printf("havn't start iperf \r\n");
        return;
    }

    fhost_iperf_settings_init(&iperf_settings);
    utils_al_getopt_init(&getopt_env, 0);
    while ((opt = utils_al_getopt(&getopt_env, argc, argv, "b:w:c:f:i:l:n:p:sut:S:T:XI:h")) != -1) {
        switch (opt) {
        case 'b': // UDP bandwidth
        case 'w': // TCP window size
        {
            char *decimal_str;
            int decimal = 0;
            uint64_t value;

            token = getopt_env.optarg;
            decimal_str = strchr(token, '.');
            if (decimal_str) {
                int fact = 100;
                decimal_str++;
                while (*decimal_str >= '0' && *decimal_str <= '9') {
                    decimal += (*decimal_str - '0') * fact;
                    if (fact == 1)
                        break;
                    fact = fact / 10;
                    decimal_str++;
                }
            }

            value = atoi(token);
            conv = token[strlen(token) - 1];

            // convert according to [Gg Mm Kk]
            switch (conv) {
            case 'G':
            case 'g':
                value *= 1000000000;
                value += decimal * 1000000;
                break;
            case 'M':
            case 'm':
                value *= 1000000;
                value += decimal * 1000;
                break;
            case 'K':
            case 'k':
                value *= 1000;
                value += decimal;
                break;
            default:
                break;
            }

            if (opt == 'b') {
                iperf_settings.udprate = value;
                iperf_settings.flags.is_udp = true;
                iperf_settings.flags.is_bw_set = true;
                // if -l has already been processed, is_buf_len_set is true so don't overwrite that value.
                if (!iperf_settings.flags.is_buf_len_set)
                    iperf_settings.buf_len = FHOST_IPERF_DEFAULT_UDPBUFLEN;
            }
            else {
                // TCP window is ignored for now
            }
            break;
        }
        case 'c': // Client mode with server host to connect to
        {
            if (client_server_set)
                goto help;

            iperf_settings.flags.is_server = 0;
            client_server_set = true;

            if (fhost_ipc_parse_ip4(getopt_env.optarg, &iperf_settings.host_ip, NULL)) {
                printf("invalid IP address %s\n", getopt_env.optarg);
                return;  //FHOST_IPC_ERROR;
            }
            break;
        }
        case 'f': // format to print in
        {
            iperf_settings.format = getopt_env.optarg[0];
            break;
        }
        case 'i': // Interval between periodic reports
        {
            uint32_t interval = 0;
            substr = strchr(getopt_env.optarg, '.');

            if (substr) {
                *substr++ = '\0';
                interval += atoi(substr);
            }

            interval += atoi(getopt_env.optarg) * 10;
            if (interval < 5) {
                printf("interval must be greater than or "
                            "equal to 0.5. Interval set to 0.5\n");
                interval = 5;
            }

            iperf_settings.interval.sec = interval / 10;
            iperf_settings.interval.usec = 100000 * (interval - (iperf_settings.interval.sec * 10));
            iperf_settings.flags.show_int_stats = true;
            break;
        }
        case 'l': //Length of each buffer
        {
            uint32_t udp_min_size = sizeof(struct iperf_UDP_datagram);

            iperf_settings.buf_len = atoi( getopt_env.optarg );
            iperf_settings.flags.is_buf_len_set = true;
            if (iperf_settings.flags.is_udp && iperf_settings.buf_len < udp_min_size) {
                iperf_settings.buf_len = udp_min_size;
                printf("buffer length must be greater than or "
                            "equal to %d in UDP\n", udp_min_size);
            }
            break;
        }
        case 'n': // amount mode (instead of time mode)
        {
            iperf_settings.flags.is_time_mode = false;
            iperf_settings.amount = atoi( getopt_env.optarg );
            break;
        }
        case 'p': //server port
        {
            iperf_settings.port = atoi( getopt_env.optarg );
            break;
        }
        case 's': // server mode
        {
            if (client_server_set)
                goto help;
            iperf_settings.flags.is_server = 1;
            client_server_set = true;
            break;
        }
        case 't': // time mode (instead of amount mode)
        {
            iperf_settings.flags.is_time_mode = true;
            iperf_settings.amount = 0;
            substr = strchr(getopt_env.optarg, '.');
            if (substr) {
                *substr++ = '\0';
                iperf_settings.amount += atoi(substr);
            }

            iperf_settings.amount += atoi(getopt_env.optarg) * 10;
            break;
        }
        case 'u': // UDP instead of TCP
        {
            // if -b has already been processed, UDP rate will be non-zero, so don't overwrite that value
            if (!iperf_settings.flags.is_udp) {
                iperf_settings.flags.is_udp = true;
                iperf_settings.udprate = FHOST_IPERF_DEFAULT_UDPRATE;
            }

            // if -l has already been processed, is_buf_len_set is true, so don't overwrite that value.
            if (!iperf_settings.flags.is_buf_len_set) {
                iperf_settings.buf_len = FHOST_IPERF_DEFAULT_UDPBUFLEN;
            }
            break;
        }
        case 'S': // IP type-of-service
        {
            // the zero base allows the user to specify
            // hexadecimals: "0x#"
            // octals: "0#"
            // decimal numbers: "#"
            iperf_settings.tos = strtol( getopt_env.optarg, NULL, 0 );
            break;
        }
        case 'T': // TTL
        {
            iperf_settings.ttl = atoi(getopt_env.optarg);
            break;
        }
        case 'X': // Peer version detect
        {
            iperf_settings.flags.is_peer_ver = true;
            break;
        }
        case 'I': // vif num
        {
            uint16_t vif_num;
            vif_num = atoi(getopt_env.optarg);
            if (vif_num == MGMR_VIF_STA) {
                iperf_settings.vif_num = MGMR_VIF_STA;
            } else if (vif_num == MGMR_VIF_AP) {
                iperf_settings.vif_num = MGMR_VIF_AP;
            } else {
                printf(iperf_long_help);
                return; //FHOST_IPC_ERROR;
            }
            break;
        }
        case 'h': // Long Help
        {
        help:
            printf(iperf_long_help);
            return;
        }
        default:
        {
            goto help;
        }
        }
    }

    if (!client_server_set)
        goto help;

    fhost_iperf_start(&iperf_settings);
}

#define TG_USAGE0    \
 "TG command can be used for the traffic generation and reception\r\n"  \
 " First a stream must be configured with the following parameter:\r\n"   \
 " - id (< @ref FHOST_TG_MAX_TRAFFIC_STREAMS)\r\n"    \
 " - profile (@ref profile_id)\r\n"   \
 " - direction (@ref FHOST_TG_DIRECT_SEND, @ref FHOST_TG_DIRECT_RECV)\r\n"    \
 " - remote ip and port\r\n"  \
 " - local ip and port\r\n"   \
 " - rate (in pkt/s, 0 for RX)\r\n"   \
 " - packet size (in bytes, 0 for RX)\r\n"    \
 " - duration (in seconds, 0 for RX)\r\n"
#define TG_USAGE1    \
 " - tos (Type Of Service) (basically 'tid << 5', 0 for RX).\r\n" \
 " Once a stream has been configured, it can be started/stopped\r\n" \
 "   tg config <id> <profile> <direction> <remote_ip> <remote_port> <local_ip> <local_port>\r\n" \
 "             <rate> <pksize> <duration> <tos>\r\n" \
 "             [<maxcnt>] (AP Transaction sender only; 0 uses duration)\r\n" \
 "   tg start  <id1> [<id2> ... <id8>]\r\n" \
 "   tg stop   <id1> [<id2> ... <id8>]\r\n" \
 "   tg reset (interrupt all streams and clear configuration/statistics)\r\n" \
 " AP Transaction stop waits for maxcnt; reset interrupts it.\r\n"

void cmd_tg(int argc, char **argv) {
    char *str = NULL;
    uint32_t i, len = 0;

    // Calculate the total length of the string
    for (i = 1; i < argc; i++) {
        len += strlen(argv[i]) + 1; // Include spaces
    }

    // Allocate memory
    str = rtos_malloc(1 + len * sizeof(char));
    if (!str) {
        fhost_printf("cmd_tg alloc failed\r\n");
        return;
    }

    // Concatenate strings
    str[0] = '\0';
    for (i = 1; i < argc; i++) {
        strcat(str, argv[i]);
        if (i < argc - 1) {
            strcat(str, " ");
        }
    }
    //fhost_printf("tg cmd: %s\n", str);

    char *token, *next = str;

    token = fhost_ipc_next_token(&next);
    if (!token)
        goto exit;
    if (!strcmp("config", token))
    {
        char *id, *prof, *direction, *remote_ip, *remote_port, *local_ip,
        *local_port, *rate, *pksize, *duration, *tos, *maxcnt;
        uint32_t max_frames = 0;
        uint32_t stream_id;
        uint32_t rip, lip;
        char fmt[] = "Configure stream %d for %s\n";

        id = fhost_ipc_next_token(&next);
        prof = fhost_ipc_next_token(&next);
        direction = fhost_ipc_next_token(&next);
        remote_ip = fhost_ipc_next_token(&next);
        remote_port = fhost_ipc_next_token(&next);
        local_ip = fhost_ipc_next_token(&next);
        local_port = fhost_ipc_next_token(&next);
        rate = fhost_ipc_next_token(&next);
        pksize = fhost_ipc_next_token(&next);
        duration = fhost_ipc_next_token(&next);
        tos = fhost_ipc_next_token(&next);
        maxcnt = fhost_ipc_next_token(&next);

        if (!id || !prof || !direction ||
            !remote_ip || fhost_ipc_parse_ip4(remote_ip, &rip, NULL) || !remote_port ||
            !local_ip || fhost_ipc_parse_ip4(local_ip, &lip, NULL) || !local_port ||
            !rate || !pksize || !duration || !tos ||
            fhost_tg_parse_maxcnt(maxcnt, &max_frames)) {
            //show usage
            fhost_printf("invaild args, usage:\r\n %s", TG_USAGE0);
            fhost_printf("%s", TG_USAGE1);
            goto exit;// FHOST_IPC_SHOW_USAGE;
        }

        stream_id = atoi(id);

        if (fhost_tg_config(stream_id, atoi(prof), atoi(direction), rip, atoi(remote_port),
                            lip, atoi(local_port), atoi(rate), atoi(pksize), atoi(duration),
                            atoi(tos), max_frames))
        {
            fhost_printf("Configuration error\n");
            goto exit; // FHOST_IPC_ERROR;
        }

        if (atoi(direction) == FHOST_TG_DIRECT_SEND)
        {
            fhost_printf(fmt, stream_id, "sending\n");
        }
        else
        {
            fhost_printf(fmt, stream_id, "receiving\n");
        }
    }
    else if (!strcmp("start", token))
    {
        char *id[FHOST_TG_MAX_TRAFFIC_STREAMS + 1];
        uint32_t stream_id;
        char fmt[40] = "Start stream id : ";
        int i = 0;
        int j = 0;

        id[i] = fhost_ipc_next_token(&next);
        // If there's the first ID, try to collect all the rest
        while (id[i] != NULL && i < FHOST_TG_MAX_TRAFFIC_STREAMS)
        {
            id[++i] = fhost_ipc_next_token(&next);
        }

        if (!id[0])
        {
            fhost_printf("tg start failed %d\r\n", __LINE__);
            goto exit;
        }

        // In this loop, we count all the IDs of streams to start
        for (j = 0; j <= i - 1; j++)
        {
            stream_id = atoi(id[j]);
            if (fhost_tg_start(stream_id))
            {
                fhost_printf("Can't start stream : %d\n", stream_id);
                goto exit;
            }
            strcat(strcat(fmt, id[j]), " ");
            // If not, ASSERT (!hal_machw_time_past(value)) at mm_timer.c:116
            rtos_task_suspend(500);
        }
        strcat(fmt, "\n");
        fhost_printf(fmt);
    }
    else if (!strcmp("stop", token))
    {
        uint32_t stream_id;
        struct fhost_tg_stats *stats = NULL;

        token = fhost_ipc_next_token(&next);
        if (!token)
        {
            fhost_printf("tg stop failed %d \r\n", __LINE__);
            goto exit;
        }

        do
        {
            stream_id = atoi(token);
            stats = fhost_tg_stop(stream_id);

            if (stats == NULL)
            {
                fhost_printf("Can't stop stream : %d\n", stream_id);
                goto exit;
            }

            rtos_task_suspend(1);
            fhost_printf("STOP stream ID : %d\n"
                         "TX frames : %d\n"
                         "RX frames : %d\n"
                         "TX bytes : %d\n"
                         "RX bytes : %d\n",
                         stream_id,
                         stats->tx_frames,
                         stats->rx_frames,
                         stats->tx_bytes,
                         stats->rx_bytes);
            rtos_task_suspend(10);
            fhost_printf("Throughput : %d bps\n"
                         "Expected : %d\n"
                         "Lost : %d\n"
                         "Unordered : %d\n"
                         "RTT : %d us\n",
                         stats->throughput,
                         stats->expected,
                         stats->lost,
                         stats->unordered,
                         stats->rt_time);
        } while((token = fhost_ipc_next_token(&next)));
    }
    else if (!strcmp("reset", token))
    {
        fhost_printf("TG reset complete, stopped %u stream(s)\r\n", fhost_tg_reset());
    }
    else
    {
        //show usage
        fhost_printf("invaild args, usage:\r\n %s", TG_USAGE0);
        fhost_printf("%s", TG_USAGE1);
        goto exit;
    }

exit:
    rtos_free(str);
    return;// FHOST_IPC_SUCCESS;
}

#define FHOST_PING_USAGE \
    "ping <dst_ip> [-s pksize (bytes)] [-r rate (pkt/sec)] [-d duration (sec)] [-Q tos]\r\n"    \
    "ping stop <id1> [<id2> ... <id8>]\r\n"

/**
 ****************************************************************************************
 * @brief Process function for 'ping' command
 *
 * Ping command can be used to test the reachability of a host on an IP network.
 *
   @verbatim
   ping <dst_ip> [-s pksize (bytes)] [-r rate (pkt/sec)] [-d duration (sec)] [-Q tos]
   ping stop <id1> [<id2> ... <id8>]
   @endverbatim
 *
 * Note that -s, -r, -d, -t are options for ping command. We could choose any of them to
 * configure. If not configured, it will set the default values at layer net_tg_al.
 *
 * @param[in] params ping command above
 *
 * @return 0 on success and !=0 if error occurred
 ****************************************************************************************
 */
#define IPC_MSG_ID_NULL 0
void cmd_fhost_ping(int argc, char **argv)
{
    char *str = NULL;
    uint32_t i, len = 0;

    for (i = 1; i < argc; i++) {
        len += strlen(argv[i]) + 1;
    }

    str = rtos_malloc(1 + len * sizeof(char));
    if (!str) {
        fhost_printf("cmd_fhost_ping alloc failed\r\n");
        return;
    }

    str[0] = '\0';
    for (i = 1; i < argc; i++) {
        strcat(str, argv[i]);
        if (i < argc - 1) {
            strcat(str, " ");
        }
    }
    fhost_printf("ping cmd: %s\n", str);

    char *token, *next = str;
    uint32_t rip = 0, ret;
    token = fhost_ipc_next_token(&next);
    uint32_t rate = 0, pksize = 0, duration = 0, tos = 0;
    //struct fhost_task_msg_id *task_hdl_msg_ptr;
    bool background = false;
    struct fhost_ping_task_args args;

    if (!strcmp("stop", token))
    {
        uint32_t stream_id;
        struct fhost_ping_stream* ping_stream;

        token = fhost_ipc_next_token(&next);
        if (!token)
            goto usage;

        stream_id = atoi(token);
        ping_stream = fhost_ping_find_stream_profile(stream_id);

        if (ping_stream)
        {
#if 0
            if (ping_stream->background)
            {
                task_hdl_msg_ptr = fhost_search_task_hdl_msg(ping_stream->ping_handle);
                task_hdl_msg_ptr->msg_id = IPC_MSG_ID_NULL;
                ret = FHOST_IPC_NO_RESP;
            }
#endif
            fhost_ping_stop(ping_stream);
        }
        else
        {
            fhost_printf("Invalid stream_id %d", stream_id);
        }
        goto exit;
    }

    do
    {
        // Handle all options of ping command
        if (token[0] == '-')
        {
            switch(token[1])
            {
                case ('s'):
                    token = fhost_ipc_next_token(&next);
                    if (!token)
                        goto usage;
                    pksize = atoi(token);
                    break;
                case ('r'):
                    token = fhost_ipc_next_token(&next);
                    if (!token)
                        goto usage;
                    rate = atoi(token);
                    break;
                case ('d'):
                    token = fhost_ipc_next_token(&next);
                    if (!token)
                        goto usage;
                    duration = atoi(token);
                    break;
                case ('Q'):
                    token = fhost_ipc_next_token(&next);
                    if (!token)
                        goto usage;
                    tos = atoi(token);
                    break;
                case ('G'):
                    //background = true;
                    fhost_printf("Not supported\r\n");
                    break;
                default:
                    goto usage;
            }
        }
        // If it's neither options, nor IP address, then the input is wrong
        else if (fhost_ipc_parse_ip4(token, &rip, NULL))
        {
            fhost_printf("Invalid IP address: %s\n", token);
            goto exit;
        }
    } while ((token = fhost_ipc_next_token(&next)));

    // IP destination should be set by the command
    if (rip == 0)
        goto usage;

    args.rip = rip;
    args.rate = rate;
    args.pksize = pksize;
    args.duration = duration;
    args.tos = tos;
    args.background = background;
    ret = fhost_ipc_start_task(IPC_MSG_ID_NULL, fhost_ping_start, &args, fhost_ping_sigkill_handler);

    if (ret == FHOST_IPC_ERROR)
    {
        fhost_printf("Send ping error\n");
    }
    goto exit;

usage:
    fhost_printf("%s", FHOST_PING_USAGE);

exit:
    rtos_free(str);
    return;
}

#define SET_IPV4_USAGE                    \
    "set_ipv4 [ip] [dns] [gw] [mask]\r\n"   \
    "\t ip: set static ip\r\n" \
    "\t dns: set local host dns\r\n" \
    "\t gw: set local host gate way. default is 255.255.255.0\r\n" \
    "\t mask: set local host mask. default is 255.255.255.0\r\n"

void wifi_sta_static_ipv4(int argc, char **argv)
{
    char *addr, *mask, *gw, *dns;
    if (argc < 3) {
        printf("%s", SET_IPV4_USAGE);
        return;
    }

    /* ip addr */
    if (argc > 1) {
        addr = argv[1];
    } else {
        addr = "127.0.0.1";
    }

    /* ip dns */
    if (argc > 2) {
        dns = argv[2];
    } else {
        dns = "0.0.0.0";
    }

    /* ip gw */
    if (argc > 3) {
        gw = argv[3];
    } else {
        gw = "255.255.255.0";
    }
    /* ip mask */
    if (argc > 4) {
        mask = argv[4];
    } else {
        mask = "255.255.255.0";
    }
    printf("addr:%s,mask:%s,gw:%s,dns:%s\r\n", addr, mask, gw, dns);

    wifi_mgmr_sta_ip_set(inet_addr(addr), inet_addr(mask), inet_addr(gw), inet_addr(dns));

    return;

}

#ifdef CFG_IPV6
void cmd_wifi_sta_ipv6_enable(int argc, char **argv)
{
    int ret;

    (void)argc;
    (void)argv;

    ret = wifi_sta_ipv6_enable(1);
    printf("wifi_sta_ipv6_enable ret %d\r\n", ret);
}

void cmd_wifi_sta_ipv6_disable(int argc, char **argv)
{
    int ret;

    (void)argc;
    (void)argv;

    ret = wifi_sta_ipv6_enable(0);
    printf("wifi_sta_ipv6_disable ret %d\r\n", ret);
}
#endif

void wifi_sta_info_cmd(int argc, char **argv)
{
    ip4_addr_t addr, mask, gw, dns;
    int rssi = 0;
    char country_code[3] = {0};
    uint8_t channel = 0;

    memset(&addr, 0, sizeof(ip4_addr_t));
    memset(&mask, 0, sizeof(ip4_addr_t));
    memset(&gw, 0, sizeof(ip4_addr_t));
    memset(&dns, 0, sizeof(ip4_addr_t));

    wifi_mgmr_get_country_code(country_code);
    wifi_sta_ip4_addr_get(&addr.addr, &mask.addr, &gw.addr, &dns.addr);
    wifi_mgmr_sta_rssi_get(&rssi);
    fhost_printf("================================================================\r\n");
    #ifdef CONFIG_ANTDIV_STATIC
    fhost_printf("ANT :    %d\r\n", antenna_hal_get_current_antenna());
    #endif
    fhost_printf("RSSI:    %ddbm\r\n", rssi);
    fhost_printf("IP  :    %s \r\n", ip4addr_ntoa(&addr));
    fhost_printf("MASK:    %s \r\n", ip4addr_ntoa(&mask));
    fhost_printf("GW  :    %s \r\n", ip4addr_ntoa(&gw));
    fhost_printf("DNS :    %s \r\n", ip4addr_ntoa(&dns));
    fhost_printf("Country: %s \r\n", country_code);
    if (wifi_mgmr_sta_channel_get(&channel))
        fhost_printf("Channel: not connected\r\n");
    else
        fhost_printf("Channel: %d \r\n", channel);
    if (wifi_mgmr_sta_state_get()) {
        int link_mode = wifi_mgmr_sta_get_link_mode();
        fhost_printf("Link mode: %s (0x%x)\r\n",
                     wifi_mgmr_link_mode_to_str(link_mode), link_mode);
    }
    #ifdef CFG_IPV6
    struct netif *nif;

    NETIF_FOREACH(nif) {
        for (uint32_t i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++)
        {
            const ip6_addr_t * ip6addr = netif_ip6_addr(nif, i);
            if (!ip6_addr_isany(ip6addr))
            {
                fhost_printf("IPv6:    %s, state %x\r\n", ip6addr_ntoa(ip6addr), netif_ip6_addr_state(nif, i));
            }
        }
    }
    #endif
    fhost_printf("  last rx rate: format:%s,mcs:%u \r\n", export_stats_get_rx_format(), export_stats_get_rx_mcs());
    fhost_printf("  last tx rate: format:%s,mcs:%u \r\n", export_stats_get_tx_format(), export_stats_get_tx_mcs());
    fhost_printf("================================================================\r\n");
}

void wifi_mgmr_ap_ip_set_cmd(int argc, char **argv)
{
    char *addr, *mask, *gw, *dns;

    if (argc < 2) {
        printf("[USAGE]: %s <ip> [mask] [gw] [dns]\r\n", argv[0]);
        return;
    }

    addr = argv[1];
    mask = (argc > 2) ? argv[2] : "255.255.255.0";
    gw = (argc > 3) ? argv[3] : "0.0.0.0";
    dns = (argc > 4) ? argv[4] : "0.0.0.0";

    wifi_mgmr_ap_ip_set(inet_addr(addr), inet_addr(mask), inet_addr(gw), inet_addr(dns));
}

#if MACSW_BEACONING
static void wifi_mgmr_ap_start_usage(const char *command)
{
    printf("[USAGE]: %s -s <ssid> [-k <key>] [-a <akm>] "
           "[-c <channel>] [-b <bandwidth>] [-A <0|1>]\r\n", command);
    printf("               [-t <inactivity_s>] [-h <0|1>] [-i <0|1>] "
           "[-g <0|1>] [-d <0|1>]\r\n");
    printf("               [-I <ipv4_addr>] [-S <pool_start>] "
           "[-L <pool_limit>] [-n <beacon_TU>] [-w <0|1>]\r\n");
    printf("               [-m <0|1|2>] [-p <0|1|2>] [-T <bitmap>]\r\n");
    printf("  -s: SSID (required)\r\n");
    printf("  -k: key; omitted for an open AP\r\n");
    printf("  -a: AKM: OPEN, WEP, WPA, WPA2/RSN, WPA3/SAE, WPA,WPA2, or WPA2,WPA3\r\n");
    printf("      OPEN cannot use -k; WPA-only cannot enable PMF\r\n");
    printf("  -c: primary channel; BL618DG default is the first legal 5GHz channel;\r\n");
    printf("      with ACS enabled, channel selects the band (0 uses the chip default).\r\n");
    printf("  -A: startup ACS, 0=disabled (default), 1=enabled; 20MHz surveys, -b selects AP bandwidth\r\n");
    printf("  -b: bandwidth, 0=20MHz (default), 1=40MHz, 2=80MHz\r\n");
    printf("  -t: maximum station inactivity in seconds\r\n");
    printf("  -h: hidden SSID, 0=disabled (default), 1=enabled\r\n");
    printf("  -i: AP isolation, 0=disabled (default), 1=enabled\r\n");
    printf("  -g: configure AP IPv4, 0=disabled, 1=enabled (default); -g 0 rejects -I/-d 1\r\n");
    printf("  -d: DHCP server, 0=disabled, 1=enabled (default); needs -g 1\r\n");
    printf("  -I: AP IPv4 address; optional, default 192.168.4.1/24; host part 1~254; mask fixed /24\r\n");
    printf("  -S: DHCP pool start; bare host number 2~253, or full X.X.X.X (host part 2~253,\r\n");
    printf("      same /24 subnet as -I); omitted or conflicting with AP addr -> auto pool;\r\n");
    printf("      requires DHCP on (-g 1 -d 1)\r\n");
    printf("  -L: DHCP pool lease count, 2~100 (default 100); requires DHCP on (-g 1 -d 1)\r\n");
    printf("  -n: beacon interval in TU; 0 selects the default 100 TU\r\n");
    printf("  -w: disable WMM, 0=keep enabled (default), 1=disable\r\n");
    printf("      disabling WMM also disables HT/VHT/HE and forces 20MHz\r\n");
    printf("  -m: PMF, 0=disabled, 1=optional, 2=required; SAE-only requires 2\r\n");
    printf("  -p: SAE PWE, 0=hunting-and-pecking, 1=H2E, 2=both (default)\r\n");
    printf("  -T: Transition Disable bitmap, 0=disabled (default)\r\n");
}

/* Validate strict four-octet X.X.X.X format; fill quad[0..3] and return 0
 * on success, -1 on invalid input */
static int wifi_mgmr_ap_ipv4_parse(const char *s, int quad[4])
{
    int a, b, c, d;
    char junk;

    if (strlen(s) > 15 ||
        s[strspn(s, "0123456789.")] != '\0' ||
        sscanf(s, "%d.%d.%d.%d%c", &a, &b, &c, &d, &junk) != 4 ||
        a < 0 || a > 255 || b < 0 || b > 255 ||
        c < 0 || c > 255 || d < 0 || d > 255)
        return -1;
    quad[0] = a; quad[1] = b; quad[2] = c; quad[3] = d;
    return 0;
}

/* When -S is omitted (or discarded): check which side of the AP address can
 * hold L entries, prefer the left side, place the pool right next to it */
static int wifi_mgmr_ap_auto_pool(wifi_mgmr_ap_params_t *config)
{
    uint32_t ap = ntohl(config->ap_ipaddr);
    int H = ap & 0xFF;                         /* AP host number, 1~254 */
    int L = config->limit;                     /* already validated as 2~100 */
    int left  = H - 2;                         /* capacity of left side [2, H-1] */
    int right = 254 - H;                       /* capacity of right side [H+1, 254] */

    if (left < 0)
        left = 0;
    if (left >= L)
        config->start = H - L;                 /* [H-L, H-1] */
    else if (right >= L)
        config->start = H + 1;                 /* [H+1, H+L] */
    else {
        printf("no room for pool of %d around AP addr .%d\r\n", L, H);
        return -1;
    }
    /* print the auto-pool placement so the user can verify it */
    printf("DHCP auto pool: %u.%u.%u.%d ~ %u.%u.%u.%d\r\n",
           (ap >> 24) & 0xFF, (ap >> 16) & 0xFF, (ap >> 8) & 0xFF, config->start,
           (ap >> 24) & 0xFF, (ap >> 16) & 0xFF, (ap >> 8) & 0xFF,
           config->start + L - 1);
    return 0;
}
/* Validate -S "<host>" (bare number, 2~253) or -S "X.X.X.X" (host part
 * 2~253, /24 subnet of -I) against the AP IPv4 (-I).
 * Caller must have set config->limit (2~100) and config->ap_ipaddr
 * before calling (guaranteed by wifi_mgmr_ap_start_cmd).
 * Check order: -S validity (host part 2~253) first, THEN pool-end
 * overflow (S + limit - 1 > 254) -- both BEFORE the AP-address coverage
 * test -- so e.g. -S 192.168.4.0 under default AP .1, or a pool that
 * both covers the AP addr and overflows 254, are outright errors, not
 * auto-pool triggers.
 * Returns  0 on success (config->start filled),
 *          1 when the pool would contain the AP address: caller discards
 *            the user -S and falls back to auto pool (message printed;
 *            -L is unaffected),
 *         -1 on failure (message already printed). */
static int wifi_mgmr_ap_dhcp_pool_parse(const char *pool_start_arg,wifi_mgmr_ap_params_t *config)
{
    int quad[4];
    uint32_t quad_host, ap;
    int ap_host, s_host;

    ap = ntohl(config->ap_ipaddr);
    ap_host = (int)(ap & 0xFF);

    if (strchr(pool_start_arg, '.') == NULL) {
        /* Form 1: bare host number, strict decimal 2~253 */
        long v;
        if (!utils_al_parse_long(pool_start_arg, 2, 253, &v)) {
            printf("Invalid -S \"%s\": expected host number 2~253 or "
                   "X.X.X.X (host part 2~253)\r\n", pool_start_arg);
            return -1;
        }
        s_host = (int)v;
    } else {
        /* Form 2: X.X.X.X, strict decimal (leading-zero octet stays
         * decimal: "...010" is 10, not octal 8) */
        if (wifi_mgmr_ap_ipv4_parse(pool_start_arg, quad) != 0) {
            printf("Invalid -S \"%s\": expected host number 2~253 or "
                   "X.X.X.X (host part 2~253)\r\n", pool_start_arg);
            return -1;
        }

        /* /24: first three octets must match -I (both network byte order) */
        quad_host = ((uint32_t)quad[0] << 24) | ((uint32_t)quad[1] << 16) |
                    ((uint32_t)quad[2] << 8)  | (uint32_t)quad[3];
        if ((quad_host ^ ap) & 0xFFFFFF00UL) {
            /* Print the actual AP subnet so the mismatch is obvious even
             * when the user only passed -S (no -I) */
            printf("Pool %s is not in AP subnet %u.%u.%u.0/24 "
                   "(AP addr %u.%u.%u.%u)\r\n",
                   pool_start_arg,
                   (ap >> 24) & 0xFF, (ap >> 16) & 0xFF, (ap >> 8) & 0xFF,
                   (ap >> 24) & 0xFF, (ap >> 16) & 0xFF, (ap >> 8) & 0xFF,
                   ap & 0xFF);
            return -1;
        }

        /* ① -S validity first: host part 0 (network address, e.g.
         * 192.168.4.0) or 255 (broadcast) is an outright error */
        if (quad[3] < 2 || quad[3] > 253) {
            printf("Invalid -S \"%s\": host part must be 2~253\r\n",
                   pool_start_arg);
            return -1;
        }
        s_host = quad[3];
    }

    /* ② Pool end overflow (S + limit - 1 > 254) is an outright error and
     * has priority over the AP-address coverage auto-pool fallback below:
     * an overflowing pool is rejected, never silently replaced by the
     * auto pool */
    if (s_host + config->limit - 1 > 254) {
        printf("DHCP pool range error: %d..%d (host numbers 2..254)\r\n",
               s_host, s_host + config->limit - 1);
        return -1;
    }

    /* ③ Pool [S, S+limit-1] covering the AP address -> return 1; caller
     * discards -S and falls back to auto pool (-L is unaffected) */
    if (s_host <= ap_host && s_host + config->limit - 1 >= ap_host) {
        printf("Pool %s covers AP addr .%d, discard -S and enable auto pool\r\n",
               pool_start_arg, ap_host);
        return 1;
    }

    config->start = s_host;
    return 0;
}

void wifi_mgmr_ap_start_cmd(int argc, char **argv)
{
    getopt_env_t getopt_env;
    int opt;
    int ret;
    long value;
    char *pool_start_arg = NULL;
    int limit_given = 0;
    int ipaddr_given = 0;
    int dhcpd_given = 0;
    wifi_mgmr_ap_params_t config;

    if (argc < 2) {
        goto _ERROUT;
    }

    memset(&config, 0, sizeof(config));

    // default use_ipcfg use_dhcpd
    config.use_ipcfg = true;
    config.use_dhcpd = true;

    utils_al_getopt_init(&getopt_env, 0);
    while ((opt = utils_al_getopt(&getopt_env, argc, argv, "b:s:k:c:a:t:h:i:g:d:I:S:L:n:w:A:m:p:T:")) != -1) {
        switch (opt) {
        case 'A':
            if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg, 0, 1, &value))
                goto _ERROUT;
            config.acs = value != 0;
            break;
	case 'b':
	    if (!getopt_env.optarg || getopt_env.optarg[0] < '0' ||
                getopt_env.optarg[0] > '9' ||
                !utils_al_parse_long(getopt_env.optarg, 0, 2, &value)) {
                printf("Invalid bandwidth: expected 0, 1, or 2\r\n");
                goto _ERROUT;
            }
            config.type = (uint8_t)value;
	    break;

	case 's':
	    config.ssid = getopt_env.optarg;
	    break;

	case 'k':
	    config.key = getopt_env.optarg;
	    break;

	case 'c':
	    if (!getopt_env.optarg || getopt_env.optarg[0] < '0' ||
                getopt_env.optarg[0] > '9' ||
                !utils_al_parse_long(getopt_env.optarg, 0, UINT8_MAX, &value)) {
                printf("Invalid channel: expected a decimal value from 0 to 255\r\n");
                goto _ERROUT;
            }
            config.channel = (uint8_t)value;
	    break;

	case 'a':
	    config.akm = getopt_env.optarg;
	    break;

    case 't':
	    config.ap_max_inactivity = (uint32_t)atoi(getopt_env.optarg);
	    break;

    case 'h':
	    config.hidden_ssid = (uint32_t)atoi(getopt_env.optarg);
	    break;

    case 'i':
	    config.isolation = (uint32_t)atoi(getopt_env.optarg);
	    break;
	case 'g':
	    if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg, 0, 1, &value)) {
	        printf("Invalid -g: expected 0 or 1\r\n");
	        goto _ERROUT;
	    }
	    config.use_ipcfg = value != 0;
	    break;
	case 'd':
	    if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg, 0, 1, &value)) {
	        printf("Invalid -d: expected 0 or 1\r\n");
	        goto _ERROUT;
	    }
	    config.use_dhcpd = value != 0;
	    dhcpd_given = 1;
	    break;
	case 'I': {
        int quad[4];
        if (!getopt_env.optarg ||
            wifi_mgmr_ap_ipv4_parse(getopt_env.optarg, quad) != 0 ||
            quad[3] < 1 || quad[3] > 254) {
            printf("Invalid -I \"%s\": expected X.X.X.X, host part 1~254\r\n",
                getopt_env.optarg ? getopt_env.optarg : "");
            goto _ERROUT;
        }
        config.ap_ipaddr = htonl(((uint32_t)quad[0] << 24) |
                                 ((uint32_t)quad[1] << 16) |
                                 ((uint32_t)quad[2] << 8)  |
                                 (uint32_t)quad[3]);
        config.ap_mask   = inet_addr("255.255.255.0");
        ipaddr_given = 1;
        break;
    }
    case 'S':
        if (!getopt_env.optarg)
            goto _ERROUT;
        pool_start_arg = getopt_env.optarg;   /* keep raw text; validate after -I is parsed too */
        break;

	case 'L':
	    if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg, 2, 100, &value)) {
	        printf("Invalid -L \"%s\": pool length must be 2~100\r\n",
	            getopt_env.optarg ? getopt_env.optarg : "");
	        goto _ERROUT;
	    }
	    config.limit = (int)value;
        limit_given = 1;
	    break;

    case 'n':
        config.bcn_interval = atoi(getopt_env.optarg);
        break;

    case 'w':
        config.disable_wmm = (uint32_t)atoi(getopt_env.optarg);
        break;

        case 'm':
            if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg,
                                                            0, 2,
                                                            &value))
                goto _ERROUT;
            config.mfp = (uint8_t)value;
            config.flag_set |= WIFI_MGMR_AP_FLAG_MFP;
            break;

        case 'p':
            if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg,
                                                            FHOST_SAE_PWE_HNP,
                                                            FHOST_SAE_PWE_BOTH,
                                                            &value))
                goto _ERROUT;
            config.sae_pwe = (uint8_t)value;
            config.flag_set |= WIFI_MGMR_AP_FLAG_SAE_PWE;
            break;

        case 'T':
            if (!getopt_env.optarg || !utils_al_parse_long(getopt_env.optarg, 0, 255, &value))
                goto _ERROUT;
            config.transition_disable = (int)value;
            break;

	case '?':
	    printf("unknow option: %c \r\n", getopt_env.optopt);
	    goto _ERROUT;

        }
    }



    if (config.ssid == NULL || config.ssid[0] == '\0') {
        printf("Invalid SSID: -s <ssid> must not be empty\r\n");
        goto _ERROUT;
    }


    /* -g 0: start the AP without any IPv4 and force DHCP off. An explicit
     * -I (configures IPv4, opposite of -g 0's intent) or -d 1 is treated
     * as a conflict and rejected */
    if (!config.use_ipcfg) {
        if (ipaddr_given) {
            printf("-g 0 conflicts with -I: AP starts without IPv4\r\n");
            goto _ERROUT;
        }
        if (dhcpd_given && config.use_dhcpd) {
            printf("-g 0 conflicts with -d 1: no IPv4, no DHCP\r\n");
            goto _ERROUT;
        }
        config.use_dhcpd = false;   /* -d not given explicitly: force off along with -g 0 */
    }

    /* -I is optional: when omitted but an IP or DHCP is needed, default to
     * 192.168.4.1/24; not set when both -g and -d are 0 */
    if ((config.use_ipcfg || config.use_dhcpd) && !ipaddr_given) {
        config.ap_ipaddr = inet_addr("192.168.4.1");
        config.ap_mask   = inet_addr("255.255.255.0");
        printf("-I omitted: AP addr defaults to 192.168.4.1/24\r\n");
    }

    if (config.akm != NULL && config.key != NULL &&
        strcmp(config.akm, "OPEN") == 0) {
        printf("OPEN AKM cannot be used with a key\r\n");
        goto _ERROUT;
    }

    /* DHCP off -> -S/-L are rejected: DHCP actually starts only when both
     * -g (use_ipcfg) and -d (use_dhcpd) are 1 */
    if (!(config.use_ipcfg && config.use_dhcpd) &&
        (pool_start_arg != NULL || limit_given)) {
        printf("-S/-L require DHCP enabled (-g 1 -d 1)\r\n");
        goto _ERROUT;
    }

    if (config.use_ipcfg && config.use_dhcpd) {
        /* ① -L: already parsed as strict decimal 2~100; default 100 when
         * omitted. limit must be decided first, since later -S validation
         * and auto pool both depend on it */
        if (!limit_given)
            config.limit = 100;

        /* ② -S: validate only if given; validity/subnet errors still fail,
         * while pool covering the AP address (parse returns 1) just
         * discards -S; -L is unaffected either way */
        if (pool_start_arg != NULL) {
            ret = wifi_mgmr_ap_dhcp_pool_parse(pool_start_arg, &config);
            if (ret < 0)
                goto _ERROUT;
            if (ret == 1)
                pool_start_arg = NULL;
        }

        /* ③ -S omitted or discarded -> auto pool (whichever side of -I
         * fits, left side preferred when both fit) */
        if (pool_start_arg == NULL &&
            wifi_mgmr_ap_auto_pool(&config) != 0)
            goto _ERROUT;

    }

    /* Deferred-cal debug: AP start uses FULL IQ at channel switch, not MM_RF_CAL. */
  
    ret = wifi_mgmr_ap_start(&config);
    if (ret) {
        printf("\r\nwifi_ap_start failed, ret=%d\r\n", ret);
    } 

    return;

 _ERROUT:
    wifi_mgmr_ap_start_usage(argv[0]);
    return;
}

void wifi_mgmr_ap_stop_cmd(int argc, char **argv)
{
    wifi_mgmr_ap_stop();
}

void wifi_mgmr_ap_chan_switch_cmd(int argc, char **argv)
{
    int channel;
    uint8_t cs_count = 10;

    if (argc < 2) {
        printf("Usage: %s <channel> [cs_count]\r\n", argv[0]);
        return;
    }
    channel = atoi(argv[1]);
    if (argc > 2)
        cs_count = (uint8_t)atoi(argv[2]);

    wifi_mgmr_ap_chan_switch(channel, cs_count);
}
#endif

#if WIFI_STATISTIC_ENABLE
void cmd_fw_dbg(int argc, char **argv)
{
    struct cfgmacsw_me_param cmd;
    struct cfgmacsw_me_param_resp resp;
    struct fhost_cntrl_link *fw_dbg;

    uint32_t param_tx_ampdu_retry_cnt_limit;
    uint32_t param_tx_ampdu_protect_enable;
    uint32_t param_tx_ampdu_drop_to_singleton_retrycnt_threshold;

    uint16_t id;
    uint32_t value;

    if ((1 != argc) && (2 != argc) && (4 != argc)) {
        fhost_printf("fw_dbg get|set [id:[%d:%d]] [value]\r\n",
                CFGMACSW_ME_PARAM_ID_TX_AMPDU_RETRY_CNT_LIMIT,
                CFGMACSW_ME_PARAM_ID_TX_AMPDU_DROP_TO_SINGLETON_RETRYCNT_THRESHOLD);
        goto cmd_fw_dbg_err;
    }

#if 0
    fw_dbg = fhost_cntrl_cfgmacsw_link_open();
    if (NULL == fw_dbg) {
        fhost_printf("fw_dbg NULL\r\n");
        return;
    }
#else
    fw_dbg = cntrl_link;
#endif

    memset(&cmd, 0, sizeof(cmd));
    memset(&resp, 0, sizeof(resp));

    cmd.hdr.len = sizeof(cmd);
    cmd.hdr.id = CFGMACSW_ME_PARAM_CMD;
    cmd.hdr.resp_queue = fw_dbg->queue;

    resp.hdr.len = sizeof(resp);
    resp.hdr.id = CFGMACSW_ME_PARAM_RESP;

    if ((4 == argc) && (strncmp(argv[1], "set", 3) == 0)) {
        id = atoi(argv[2]);
        if (id > CFGMACSW_ME_PARAM_ID_TX_AMPDU_DROP_TO_SINGLETON_RETRYCNT_THRESHOLD) {
            goto cmd_fw_dbg_err;
        }
        value = atoi(argv[3]);
        cmd.id  = id;
        cmd.cmd = CFGMACSW_ME_PARAM_CMD_SET;
        memcpy(cmd.data, &value, sizeof(uint32_t));

        fhost_printf("set id:%d, cmd:%d, value:%d\r\n", id, cmd, value);
        if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr)) {
            fhost_printf("fhost_cntrl_cfgmacsw_cmd_send error\r\n");
            goto cmd_fw_dbg_err;
        }
    } else if ((2 == argc) && (strncmp(argv[1], "get", 3) == 0)) {
        // get
        cmd.id  = CFGMACSW_ME_PARAM_ID_TX_AMPDU_RETRY_CNT_LIMIT;
        cmd.cmd = CFGMACSW_ME_PARAM_CMD_GET;
        if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr)) {
            fhost_printf("fhost_cntrl_cfgmacsw_cmd_send error\r\n");
            goto cmd_fw_dbg_err;
        }
        memcpy(&param_tx_ampdu_retry_cnt_limit, resp.data, sizeof(uint32_t));
        fhost_printf("param_tx_ampdu_retry_cnt_limit                      = %d\r\n", param_tx_ampdu_retry_cnt_limit);

        // get
        cmd.id  = CFGMACSW_ME_PARAM_ID_TX_AMPDU_PROTECT_ENABLE;
        cmd.cmd = CFGMACSW_ME_PARAM_CMD_GET;
        if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr)) {
            fhost_printf("fhost_cntrl_cfgmacsw_cmd_send error\r\n");
            goto cmd_fw_dbg_err;
        }
        memcpy(&param_tx_ampdu_protect_enable, resp.data, sizeof(uint32_t));
        fhost_printf("param_tx_ampdu_protect_enable                       = %d\r\n", param_tx_ampdu_protect_enable);

        // get
        cmd.id  = CFGMACSW_ME_PARAM_ID_TX_AMPDU_DROP_TO_SINGLETON_RETRYCNT_THRESHOLD;
        cmd.cmd = CFGMACSW_ME_PARAM_CMD_GET;
        if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr)) {
            fhost_printf("fhost_cntrl_cfgmacsw_cmd_send error\r\n");
            goto cmd_fw_dbg_err;
        }
        memcpy(&param_tx_ampdu_drop_to_singleton_retrycnt_threshold , resp.data, sizeof(uint32_t));
        fhost_printf("param_tx_ampdu_drop_to_singleton_retrycnt_threshold = %d\r\n", param_tx_ampdu_drop_to_singleton_retrycnt_threshold);

        // fhost_statistic
        fhost_printf("tx_ampdu_retry_limit_count = %d\r\n", fhost_statistic.tx_ampdu_retry_limit_count);
        fhost_printf("tx_ampdu_lft_expired_count = %d\r\n", fhost_statistic.tx_ampdu_lft_expired_count);
        fhost_printf("tx_ampdu_sw_retry          = %d\r\n", fhost_statistic.tx_ampdu_sw_retry);
        fhost_printf("tx_ampdu_unvalid_ba        = %d\r\n", fhost_statistic.tx_ampdu_unvalid_ba);
    } else {
        goto cmd_fw_dbg_err;
    }

#if 0
    fhost_cntrl_cfgmacsw_link_close(fw_dbg);
#endif

    return;
cmd_fw_dbg_err:
    fhost_printf("fw_dbg get|set [id:[%d:%d]] [value]\r\n",
            CFGMACSW_ME_PARAM_ID_TX_AMPDU_RETRY_CNT_LIMIT,
            CFGMACSW_ME_PARAM_ID_TX_AMPDU_DROP_TO_SINGLETON_RETRYCNT_THRESHOLD);
}
#endif

#if defined(CFG_REC) && WIFI_STATISTIC_ENABLE
int cmd_fw_dbg_rec(int argc, char **argv)
{
    extern char _ld_bl_static_fw_dbg_entry_start, _ld_bl_static_fw_dbg_entry_end;
    extern char _ld_bl_static_fw_dbg_count_start, _ld_bl_static_fw_dbg_count_end;

    fw_dbg_t *slot;
    uint32_t *p_count;
    int sum1, sum2, i;

    sum1 = ((fw_dbg_t *)&_ld_bl_static_fw_dbg_entry_end -
            (fw_dbg_t *)&_ld_bl_static_fw_dbg_entry_start);
    sum2 = ((uint32_t *)&_ld_bl_static_fw_dbg_count_end -
            (uint32_t *)&_ld_bl_static_fw_dbg_count_start);
    slot = (fw_dbg_t *)&_ld_bl_static_fw_dbg_entry_start;
    p_count = (uint32_t *)&_ld_bl_static_fw_dbg_count_start;

    if (sum1 != sum2) {
        fhost_printf("never here, assert %d,%d\r\n", sum1, sum2);
        return -1;
    }

    for (i = 0; i < sum1; i++) {
        fhost_printf("[idex:%4d] [count:%6d] %s:%d\r\n", i, *p_count, slot->name, slot->line);
        slot += 1;
        p_count += 1;
    }

    return 0;
}
#endif

#ifdef CONFIG_MAT
static int cmd_mat(int argc, char *argv[])
{
    void mat_print_mib(void);
    mat_print_mib();
    return 0;
}
#endif

#ifdef IOT_SDK_ADAPTER
#define SHELL_CMD_EXPORT_ALIAS(func, name, desc)                                                                \
    static void func##_adapter (char *buf, int len, int argc, char **argv)                                    \
    {                                                                                                           \
        func(argc, argv);                                                                                       \
                                                                                                                \
    }                                                                                                           \
    const static struct cli_command name##cli[] STATIC_CLI_CMD_ATTRIBUTE = {                                    \
                                                                            {#name, #desc , func##_adapter}   \
    }
#else
#include "shell.h"
#endif

SHELL_CMD_EXPORT_ALIAS(cmd_hello, hello, test cli hello);
#ifdef CMD_TXL_CNTRL_PUSH_AC_ENABLE
SHELL_CMD_EXPORT_ALIAS(cmd_ac_set, ac_set, access_category config);
#endif
SHELL_CMD_EXPORT_ALIAS(wifi_ap_bcn_mode_set_cmd, bcn_mode_set, wifi ap bcn mode set);
SHELL_CMD_EXPORT_ALIAS(wifi_mgmr_ap_acl_set_cmd, ap_acl_set, wifi ap acl set);
SHELL_CMD_EXPORT_ALIAS(wifi_mgmr_ap_acl_enable_cmd, ap_acl_perm_set, wifi ap acl perm set);
SHELL_CMD_EXPORT_ALIAS(wifi_scan_cmd, wifi_scan, wifi scan);
SHELL_CMD_EXPORT_ALIAS(wifi_connect_cmd, wifi_sta_connect, wifi station connect);
SHELL_CMD_EXPORT_ALIAS(wifi_disconnect_cmd, wifi_sta_disconnect, wifi station disconnect);
SHELL_CMD_EXPORT_ALIAS(lwip_cmd, lwip, show stats);
#ifdef CFG_FHOST_MONITOR
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sniffer_on, wifi_sniffer_on, wifi sniffer on);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sniffer_off, wifi_sniffer_off, wifi sniffer off);
#endif
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_state_get, wifi_state, get wifi state);
SHELL_CMD_EXPORT_ALIAS(wifi_verbosity_cmd, wifi_verbosity, query or set MAC automatic diagnostics);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_dhcp_client_start, wifi_sta_dhcp, wifi station dhcp client start);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_rssi_get, wifi_sta_rssi, get wifi sya rssi);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_channel_noise_get, wifi_channel_noise, get current channel noise floor in dBm);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_channel_get, wifi_sta_channel, get wifi channel);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_ssid_passphr_get, wifi_sta_ssid_passphr_get, get wifi ssid password);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_mac_get, wifi_sta_mac_get, get wifi sta mac);
SHELL_CMD_EXPORT_ALIAS(wifi_enable_autoreconnect_cmd, wifi_sta_autoconnect_enable, wifi station enable auto reconnect);
SHELL_CMD_EXPORT_ALIAS(wifi_disable_autoreconnect_cmd, wifi_sta_autoconnect_disable, wifi station disable auto reconnect);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_ps_on_cmd, wifi_sta_ps_on, wifi sta powersave mode on);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_ps_off_cmd, wifi_sta_ps_off, wifi sta powersave mode off);
SHELL_CMD_EXPORT_ALIAS(wifi_sta_ps_set_cmd, wifi_sta_ps_set, wifi sta powersave mode set parameters);
#ifdef CFG_IPV6
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_ipv6_enable, wifi_sta_ipv6_enable, enable STA IPv6);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_sta_ipv6_disable, wifi_sta_ipv6_disable, disable STA IPv6);
#endif
/* The board wiring is fixed in Kconfig and the RF path is prepared by the
 * SYSINIT WIRELESS record before main()/shell exists, so the old startup
 * commands (wifi_coex_board_config / wifi_coex_init) are retired. The debug
 * alias below still shows the compiled-in wiring. */
SHELL_CMD_EXPORT_ALIAS(wifi_coex_start_cmd, wifi_coex_start, wifi coex start);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_stop_cmd, wifi_coex_stop, wifi coex stop);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_duty_set_cmd, wifi_coex_duty_set, wifi coex duty set);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_status_cmd, wifi_coex_status, wifi coex status);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_protection_cmd, wifi_coex_protection, wifi coex protection);
#if defined(CONFIG_WIFI_COEX_DEBUG_CLI)
SHELL_CMD_EXPORT_ALIAS(wifi_coex_board_config_cmd, wifi_coex_debug_board_config, show compiled-in coex board wiring);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_status_cmd, wifi_coex_debug_status, wifi coex debug status);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_spdt_bt_cmd, spdt_bt, debug force SPDT to BT);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_spdt_2g_cmd, spdt_2g, debug force SPDT to 2G);
#ifdef CONFIG_COEX_SPDT_EXPERIMENT
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_spdt_pta_cmd, spdt_pta, EXPERIMENT ONLY hand GPIO to prepared PTA);
#endif
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_bt_spdt_cmd, wifi_coex_debug_bt_spdt, wifi coex debug bt spdt ctrl);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_bt_overlay_cmd, wifi_coex_debug_bt_overlay, wifi coex debug bt channel overlay);
SHELL_CMD_EXPORT_ALIAS(wifi_coex_debug_bt_adj_pwr_cmd, wifi_coex_debug_bt_adj_pwr, wifi coex debug bt adjusted tx power);
#endif
SHELL_CMD_EXPORT_ALIAS(wifi_sta_info_cmd, wifi_sta_info, wifi sta info);
#if MACSW_BEACONING
SHELL_CMD_EXPORT_ALIAS(wifi_ap_sta_list_get_cmd, wifi_sta_list, get sta list in AP mode);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_sta_aid_get_cmd, wifi_ap_sta_aid_get, get associated STA AID by MAC);
SHELL_CMD_EXPORT_ALIAS(wifi_ap_sta_delete_cmd, wifi_sta_del, disconnect STA by index or -a <aid> (-a 0 for all));
SHELL_CMD_EXPORT_ALIAS(wifi_mgmr_ap_start_cmd, wifi_ap_start, start AP mode);
SHELL_CMD_EXPORT_ALIAS(wifi_mgmr_ap_ip_set_cmd, wifi_ap_set_ip, set AP static IP);
SHELL_CMD_EXPORT_ALIAS(wifi_mgmr_ap_stop_cmd, wifi_ap_stop, stop AP mode);
SHELL_CMD_EXPORT_ALIAS(wifi_mgmr_ap_chan_switch_cmd, wifi_ap_chan_switch, AP channel switch: <channel> [cs_count]);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_ap_mac_get, wifi_ap_mac_get, get wifi ap mac);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_ap_conf_max_sta, wifi_ap_conf_max_sta, config AP mac sta);
#endif
SHELL_CMD_EXPORT_ALIAS(wifi_country_code_get_cmd, wifi_country_code_get, Get current country code);
SHELL_CMD_EXPORT_ALIAS(wifi_country_code_set_cmd, wifi_country_code_set, Set country code (e.g. CN, US, JP));
SHELL_CMD_EXPORT_ALIAS(wifi_country_add_custom_cmd, wifi_country_add_custom, Add custom country with channel configuration);
SHELL_CMD_EXPORT_ALIAS(wifi_country_remove_custom_cmd, wifi_country_remove_custom, Remove custom country configuration);
SHELL_CMD_EXPORT_ALIAS(wifi_country_list_custom_cmd, wifi_country_list_custom, List all custom countries);
SHELL_CMD_EXPORT_ALIAS(wifi_country_clear_custom_cmd, wifi_country_clear_custom, Clear all custom countries);
#ifdef CFG_TG
SHELL_CMD_EXPORT_ALIAS(cmd_tg, tg, wifi tg);
#endif
#ifdef CFG_TG
SHELL_CMD_EXPORT_ALIAS(cmd_fhost_ping, fhost_ping, fhost ping);
#endif
#ifdef CONFIG_CLI_WIFI_DUBUG
SHELL_CMD_EXPORT_ALIAS(cmd_wifi, wifi, wifi);
#endif
SHELL_CMD_EXPORT_ALIAS(wifi_sta_static_ipv4, set_ipv4, ipc task set);
#ifdef CFG_IPERF
SHELL_CMD_EXPORT_ALIAS(cmd_iperf, iperf, iperf test throughput);
#endif
#ifdef CFG_RAW_SEND_ENABLE
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_raw_send, wifi_raw_send, wifi raw send test);
#endif
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_wps_pbc, wps_pbc, Start wps pbc for sta);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_stats, wifi_stats, Get/Clear stats for wifi);
SHELL_CMD_EXPORT_ALIAS(cmd_rc, rc, Print or configure the Rate Control Table);
SHELL_CMD_EXPORT_ALIAS(cmd_rate, rate, set g_fw_rate);
SHELL_CMD_EXPORT_ALIAS(cmd_non_pref_chan, non_pref_chan, set non_pref_chan);
SHELL_CMD_EXPORT_ALIAS(cmd_non_pref_chan_notify, non_pref_chan_notify, notify non_pref_chan change);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_mgmr_sta_twt_setup, wifi_mgmr_sta_twt_setup, Setup WiFi Manager STA TWT functionality);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_mgmr_sta_twt_teardown, wifi_mgmr_sta_twt_teardown, Teardown WiFi Manager STA TWT functionality);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_mgmr_sta_twt_statusget, wifi_mgmr_sta_twt_statusget, Get WiFi Manager STA TWT status);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_mode_set, wifi_mode_set, set ap/sta mode);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_get_tx_remaining, get_tx_remaining, get tx remaining);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_power_get, wifi_power_get, get 20MHz tx power for mode/mcs);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_power_dump, wifi_power_dump, dump current country power tables [channel]);
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_channel_get, wifi_channel_get, get current country code channel information);
#if WIFI6_HAS_CCA_CLI
SHELL_CMD_EXPORT_ALIAS(cmd_wifi_cca, wifi_cca, get/set CCA threshold or set AC1 REC);
#endif
#if WIFI_STATISTIC_ENABLE
SHELL_CMD_EXPORT_ALIAS(cmd_fw_dbg, fw_dbg, fw debug param);
#endif
#if defined(CFG_REC) && WIFI_STATISTIC_ENABLE
SHELL_CMD_EXPORT_ALIAS(cmd_fw_dbg_rec, fw_dbg_rec, fw debug param);
#endif
#if defined(CFG_CSIDMA_CLI) && CFG_CSIDMA_CLI
SHELL_CMD_EXPORT_ALIAS(cmd_csidma_start, csidma_start, start csidma);
SHELL_CMD_EXPORT_ALIAS(cmd_csidma_stop, csidma_stop, stop csidma);
SHELL_CMD_EXPORT_ALIAS(cmd_csidma_ready, csidma_ready, ready csidma);
SHELL_CMD_EXPORT_ALIAS(cmd_csidma_debug, csidma_debug, debug csidma);
#ifdef CSIDMA_FTM_ENABLE
SHELL_CMD_EXPORT_ALIAS(cmd_csidma_force_ftm_mac_set, csidma_force_ftm_mac_set, csidma force ftm mac set);
SHELL_CMD_EXPORT_ALIAS(cmd_csidma_force_ftm, csidma_force_ftm, csidma force ftm);
#endif
#endif
#ifdef CONFIG_MAT
SHELL_CMD_EXPORT_ALIAS(cmd_mat, mat, show MAT information);
#endif
#ifdef CONFIG_ANTDIV_STATIC
SHELL_CMD_EXPORT_ALIAS(wifi_antenna_scan_cmd, wifi_antenna_scan, wifi antenna scan);
SHELL_CMD_EXPORT_ALIAS(wifi_antenna_scan_connect_cmd, wifi_antenna_connect, wifi antenna scan connect);
#endif

int bl_wifi6_cli_init(void)
{
    // static command(s) do NOT need to call aos_cli_register_command(s) to register.
    // However, calling aos_cli_register_command(s) here is OK but is of no effect as cmds_user are included in cmds list.
    // XXX NOTE: Calling this *empty* function is necessary to make cmds_user in this file to be kept in the final link.
    //return aos_cli_register_commands(cmds_user, sizeof(cmds_user)/sizeof(cmds_user[0]));
    return 0;
}
