/**
  ******************************************************************************
  * @file    at_http_cmd.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <strings.h>
#include "http/parser.h"
#include "lwip/tcpip.h"
#include "at_main.h"
#include "at_core.h"
#include "at_http_cmd.h"
#include "at_httpc_main.h"
#include "at_pal.h"
#include "at_base/at_fs.h"
#include "at_net/at_net_main.h"
#include <FreeRTOS.h>
#include <semphr.h>
#include <stream_buffer.h>

#define AT_HTTPC_HANDLE_MAX (3)
#define AT_HTTPC_DEFAULT_TIMEOUT (5000)
#define AT_HTTPC_RECVBUF_SIZE_DEFAULT (15*1024)
#define AT_HTTP_BUFFER_DEFAULT        2048
#define AT_HTTP_BUFFER_MAX            10240
#define AT_HTTP_URL_MAX               8192

//#define AT_HTTPC_RECVBUF_CNT_MAX (2 * MAC_RXQ_DEPTH)
#define AT_HTTPC_RECVBUF_CNT_MAX (DEFAULT_TCP_RECVMBOX_SIZE)

#define AT_MSG_PEEK 0x01
#define AT_HTTPC_RECV_MODE_ACTIVE  0
#define AT_HTTPC_RECV_MODE_PASSIVE 1

#define AT_HTTPS_CERT_NAMESPACE       "https_cert"
#define AT_HTTPS_KEY_NAMESPACE        "https_key"
#define AT_HTTPS_CA_NAMESPACE         "https_ca"

#define AT_HTTP_EVT_HEAD(s)      (g_https_cfg.recv_mode == AT_HTTPC_RECV_MODE_PASSIVE)?s"\r\n":s","
#define AT_HTTP_LOCK(lock)       xSemaphoreTake(lock, portMAX_DELAY)
#define AT_HTTP_UNLOCK(lock)     xSemaphoreGive(lock)

struct at_http_ctx {
    httpc_connection_t settings;
    uint8_t *data;
    struct altcp_pcb *altcp_conn;
    QueueHandle_t recv_mbox;
    SemaphoreHandle_t mutex;
    struct pbuf *lastbuf;
    uint8_t used;
#define AT_HTTPS_NOT_AUTH        0
#define AT_HTTPS_SERVER_AUTH     1
#define AT_HTTPS_CLIENT_AUTH     2
#define AT_HTTPS_BOTH_AUTH       3
    uint8_t https_auth_type;
    uint8_t recv_mode;
    uint8_t linkid;
    bool use_indexed_auth;
    char ca_file[32];
    char cert_file[32];
    char key_file[32];

    int http_tcp_wnd;
    char *url;
    uint32_t url_size;
    uint32_t recv_avail;
};

struct at_https_global_config {
    uint8_t recv_mode;
    uint8_t https_auth_type;
    uint32_t recvbuf_size;
    int pki_number;
    int ca_number;
};

static struct at_http_ctx g_httpc_handle[AT_HTTPC_HANDLE_MAX];

static struct at_https_global_config g_https_cfg = {0};
static char *g_http_url;
static httpc_header_t *g_http_headers;
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
static char *g_http_sni;
#endif

static const char *at_resp_string[] = {
    "",
    "+HTTPCHEAD",
    "+HTTPCGET",
    "+HTTPCPOST",
    "+HTTPCPUT",
};

static inline void free_ctx(struct at_http_ctx *ctx)
{
    ctx->used = 0;
}

static int httpc_get_recvcnt(struct at_http_ctx *ctx)
{
    if (!ctx) {
        printf("httpc_get_recvcnt: ctx is NULL\r\n");
        return 0;
    }
    if (g_https_cfg.recv_mode == AT_HTTPC_RECV_MODE_ACTIVE) {
        return 0;
    }

    return uxQueueMessagesWaiting(ctx->recv_mbox);
}

static int httpc_get_recvsize(int linkid)
{
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        printf("httpc_get_recvsize: invalid linkid %d\r\n", linkid);
        return 0;
    }
    int size = 0;
    struct at_http_ctx *ctx = &g_httpc_handle[linkid];
    if (!ctx) {
        printf("httpc_get_recvsize: ctx is NULL for linkid %d\r\n", linkid);
        return 0;
    }
    AT_HTTP_LOCK(ctx->mutex);
    size = ctx->recv_avail;
    if (ctx->lastbuf) {
    	size += ctx->lastbuf->tot_len;
    }
    AT_HTTP_UNLOCK(ctx->mutex);
    return size;
}

static inline uint8_t httpc_recvbuf_overflow(struct at_http_ctx *ctx)
{
    if (!ctx) {
        printf("httpc_recvbuf_overflow: ctx is NULL\r\n");
        return 1;
    }
    if (httpc_get_recvcnt(ctx) >= AT_HTTPC_RECVBUF_CNT_MAX || httpc_get_recvsize(ctx->linkid) >= g_https_cfg.recvbuf_size) {
        return 1;
    }
    return 0;
}

static int httpc_buffer_write(struct at_http_ctx *ctx, struct pbuf *p)
{
    if (!ctx || !p) {
        printf("httpc_buffer_write: ctx or p is NULL\r\n");
        return -1;
    }
    int ret = 0;

    AT_HTTP_LOCK(ctx->mutex);
    ret = xQueueSend(ctx->recv_mbox, &p, 0);
    if (ret == pdTRUE) {
    	ctx->recv_avail += p->tot_len;
    }
    AT_HTTP_UNLOCK(ctx->mutex);

    if (ret != pdTRUE) {
        at_write("+HTTPCLOST:%d,%d\r\n", ctx->linkid, p->tot_len);
        printf("httpc_buffer_write: failed to send to queue for linkid %d\r\n", ctx->linkid);
        /* prevent pbuf leak when queue is full */
        if (ctx->altcp_conn) {
            altcp_recved(ctx->altcp_conn, p->tot_len);
        }
        pbuf_free(p);
        ret = -1;
    }

    return ret;
}

static ssize_t httpc_buffer_read(struct at_http_ctx *ctx, void *mem, int len, int flags)
{
    if (!ctx || !mem || len <= 0) {
        printf("httpc_buffer_read: invalid arguments\r\n");
        return -1;
    }
    ssize_t recvd = 0;
    ssize_t recv_left = (len <= SSIZE_MAX) ? (ssize_t)len : SSIZE_MAX;

    AT_HTTP_LOCK(ctx->mutex);
    do {
      struct pbuf *p;
      int err = 0;
      u16_t copylen;

      /* Check if there is data left from the last recv operation. */
      if (ctx->lastbuf) {
        p = ctx->lastbuf;
      } else {
        /* No data was left from the previous operation, so we try to get
           some from the network. */

    	err = xQueueReceive(ctx->recv_mbox, &p, 0);
        if (err == pdTRUE && p != NULL) {
    	    ctx->recv_avail -= p->tot_len;
        }

        if (err != pdTRUE) {
          if (recvd > 0) {
            /* already received data, return that (this trusts in getting the same error from
               netconn layer again next time netconn_recv is called) */
            goto _recv_http_done;
          }
          AT_HTTP_UNLOCK(ctx->mutex);
          return 0;
        }

        ctx->lastbuf = p;
      }

      if (recv_left > p->tot_len) {
        copylen = p->tot_len;
      } else {
        copylen = (u16_t)recv_left;
      }
      if (recvd > SSIZE_MAX - copylen) {
        /* overflow */
        copylen = (u16_t)(SSIZE_MAX - recvd);
      }

      /* copy the contents of the received buffer into
      the supplied memory pointer mem */
      if (mem) {
        pbuf_copy_partial(p, (u8_t *)mem + recvd, copylen, 0);
      }

      recvd += copylen;

      /* TCP combines multiple pbufs for one recv */
      recv_left -= copylen;

      /* Unless we peek the incoming message... */
      if ((flags & AT_MSG_PEEK) == 0) {
        /* ... check if there is data left in the pbuf */
        if (p->tot_len - copylen > 0) {
          /* If so, it should be saved in the sock structure for the next recv call.
             We store the pbuf but hide/free the consumed data: */
          ctx->lastbuf = pbuf_free_header(p, copylen);
        } else {
          ctx->lastbuf = NULL;
          pbuf_free(p);
        }
      }
    } while ((recv_left > 0) && !(flags & AT_MSG_PEEK));

_recv_http_done:
	AT_HTTP_UNLOCK(ctx->mutex);
    if (recvd > 0 && ctx->altcp_conn) {
        ctx->http_tcp_wnd += recvd;
        if (ctx->http_tcp_wnd >= MAC_RXQ_DEPTH * TCP_MSS) {
            altcp_recved(ctx->altcp_conn, recvd);
            ctx->http_tcp_wnd -= recvd;
        }
    }
    return recvd;
}

static void httpc_buffer_clear(int linkid)
{
    int len;

    len = httpc_get_recvsize(linkid);
    if (len > 0) {
        httpc_buffer_read(&g_httpc_handle[linkid], NULL, len, 0);
    }
}

static err_t cb_altcp_recv_fn(void *arg, struct altcp_pcb *conn, struct pbuf *p, err_t err)
{
    struct at_http_ctx *ctx = (struct at_http_ctx *)arg;

    /* p == NULL indicates remote close or error; nothing to free */
    if (p == NULL) {
        ctx->altcp_conn = conn;
        return ERR_OK;
    }

    if (g_https_cfg.recv_mode == AT_HTTPC_RECV_MODE_ACTIVE) {
        if (p->tot_len) {
            AT_CMD_DATA_SEND(p->payload, p->tot_len);
        }
        altcp_recved(conn, p->tot_len);
        pbuf_free(p);
    } else {
        ctx->altcp_conn = conn;
        httpc_buffer_write(ctx, p);
    }
    
    return 0;
}

static void cb_httpc_result(void *arg, httpc_result_t httpc_result, u32_t rx_content_len, u32_t srv_res, err_t err)
{
    struct at_http_ctx *ctx = (struct at_http_ctx *)arg;

    printf("[DATA] Transfer finished err %d. rx_content_len is %lu httpc_result: %d\r\n", err, rx_content_len, httpc_result);
    
    if (srv_res >= 400 && srv_res < 600) {
        at_cmd_syslog(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_HTTP_ERROR_BASE + srv_res));
    } else if (httpc_result == HTTPC_RESULT_ERR_CONNECT || httpc_result == HTTPC_RESULT_ERR_HOSTNAME) {
        at_cmd_syslog(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_HTTP_ERROR_BASE));
    }

    if ((err == 0 && httpc_result == HTTPC_RESULT_OK) || 
        (ctx->settings.req_type == REQ_TYPE_HEAD && httpc_result == HTTPC_RESULT_ERR_CONTENT_LEN)) {
        at_report_string("\r\n+HTTPSTATUS:%d,0\r\n", ctx->linkid);
    } else {
        at_report_string("\r\n+HTTPSTATUS:%d,%d\r\n", ctx->linkid, httpc_result);
    }
    at_free(ctx->data);
    ctx->data = NULL;
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS 
    if (ctx->settings.tls_config) {
        altcp_tls_free_config(ctx->settings.tls_config);
    }
#endif
    ctx->altcp_conn = NULL;
    free_ctx(ctx);
}

static err_t cb_httpc_headers_done_fn(httpc_state_t *connection, void *arg, struct pbuf *hdr, u16_t hdr_len, u32_t content_len)
{
    struct at_http_ctx *ctx = (struct at_http_ctx *)arg;

    printf("[HEAD] hdr->tot_len is %u, hdr_len is %u, content_len is %lu\r\n", hdr->tot_len, hdr_len, content_len);

    //printf((char *)hdr->payload);

    if (ctx->settings.req_type == REQ_TYPE_HEAD) {
        if (hdr && hdr->tot_len) {
            at_write("%s:%d,%d,", at_resp_string[ctx->settings.req_type], ctx->linkid, hdr_len);
            AT_CMD_DATA_SEND(hdr->payload, hdr->tot_len);
        }
    } else {
        at_write(AT_HTTP_EVT_HEAD("%s:%d,%d"), 
                 (g_https_cfg.recv_mode == AT_HTTPC_RECV_MODE_PASSIVE)?"+HTTPC":at_resp_string[ctx->settings.req_type], 
                 ctx->linkid, content_len);
    }
    return ERR_OK;
}

#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
static int at_httpc_configure_tls(httpc_connection_t *settings, const struct at_http_ctx *ctx)
{
    bool indexed = !ctx || ctx->use_indexed_auth;
    uint8_t scheme = indexed ? g_https_cfg.https_auth_type : ctx->https_auth_type;
    bool client_auth = (scheme & AT_HTTPS_CLIENT_AUTH) != 0;
    char *ca = NULL, *cert = NULL, *key = NULL;
    int ca_len = 0, cert_len = 0, key_len = 0;
    int ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);

    if (client_auth) {
        int load_ret = indexed ?
                           at_net_ssl_load_mfg(AT_HTTPS_CERT_NAMESPACE, g_https_cfg.pki_number, &cert, &cert_len) :
                           at_load_file(ctx->cert_file, &cert, &cert_len);
        if (load_ret != 0 || cert_len == 0) {
            goto out;
        }
    }
    if (scheme & AT_HTTPS_SERVER_AUTH) {
        int load_ret = indexed ? at_net_ssl_load_mfg(AT_HTTPS_CA_NAMESPACE, g_https_cfg.ca_number, &ca, &ca_len) :
                                 at_load_file(ctx->ca_file, &ca, &ca_len);
        if (load_ret != 0 || ca_len == 0) {
            goto out;
        }
    }
    if (client_auth) {
        int load_ret = indexed ? at_net_ssl_load_mfg(AT_HTTPS_KEY_NAMESPACE, g_https_cfg.pki_number, &key, &key_len) :
                                 at_net_ssl_load_file_decrypt(ctx->key_file, &key, &key_len);
        if (load_ret != 0 || key_len == 0) {
            goto out;
        }
        settings->tls_config = altcp_tls_create_config_client_2wayauth(
            (const uint8_t *)ca, ca_len, (const uint8_t *)key, key_len, NULL, 0, (const uint8_t *)cert, cert_len);
    } else {
        settings->tls_config = altcp_tls_create_config_client((const uint8_t *)ca, ca_len);
    }
    settings->sni = g_http_sni;
    ret = settings->tls_config ? AT_RESULT_CODE_OK : AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_RESOURCE);

out:
    at_free(cert);
    at_free(ca);
    at_free(key);
    return ret;
}
#endif

static int at_httpc_request(struct at_http_ctx *ctx, 
                            const char *url_buf,
                            httpc_result_fn result_fn, 
                            httpc_headers_done_fn headers_done_fn,
                            altcp_recv_fn recv_fn,
                            void *parg)
{
	int ret;
    const char *param;
    char *host_name;
    const char *url;
    httpc_state_t *req = NULL;
    ip_addr_t ip_addr;
    char *p_port;
    int port;

    if (httpc_recvbuf_overflow(ctx) && (ctx->settings.req_type != REQ_TYPE_HEAD)) {
        printf("HTTPC not enough RX buffer\r\n");
        free_ctx(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_RESOURCE);
    }

#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
    ctx->settings.tls_config = NULL;
#endif
    ctx->settings.result_fn = result_fn;
    ctx->settings.headers_done_fn = headers_done_fn;
    ctx->settings.global_headers = g_http_headers;

    ctx->http_tcp_wnd = 0;
    if (0 == strncmp(url_buf, "http://", 7)) {
        port = 80;
        url = url_buf + 7;
    } else if (0 == strncmp(url_buf, "https://", 8)) {
        port = 443;
        url = url_buf + 8;
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
        ret = at_httpc_configure_tls(&ctx->settings, ctx);
        if (ret != AT_RESULT_CODE_OK) {
            free_ctx(ctx);
            return ret;
        }
#endif
    } else {
        free_ctx(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }

    if ((param = strstr(url, "/")) == NULL) {
        param = url + strlen(url);
    }

    host_name = strdup(url);
    if (host_name == NULL) {
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS 
        if (ctx->settings.tls_config) {
            altcp_tls_free_config(ctx->settings.tls_config);
            ctx->settings.tls_config = NULL;
        }
#endif
        free_ctx(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    host_name[param - url] = '\0';
    
    if ((p_port = strstr(host_name, ":")) != NULL) {
        *p_port = '\0';
        p_port++;
        port = atoi(p_port);
    }

    if (ipaddr_aton(host_name, &ip_addr)) {
        printf("host_name:%s port:%d uri:%s\r\n", ipaddr_ntoa(&ip_addr), port, param);
        ret = at_httpc_get_file((const ip_addr_t* )&ip_addr,
                        port,
                        param,
                        &ctx->settings,
                        recv_fn,
                        (void *)ctx,
                        &req);
    } else {
        printf("host_name:%s port:%d uri:%s\r\n", host_name, port, param);
        ret = at_httpc_get_file_dns(
                host_name,
                port,
                param,
                &ctx->settings,
                recv_fn,
                (void *)ctx,
                &req);
    }

    at_free(host_name);
    if (ret != ERR_OK) {
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS 
        if (ctx->settings.tls_config) {
            altcp_tls_free_config(ctx->settings.tls_config);
            ctx->settings.tls_config = NULL;
        }
#endif
    	free_ctx(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static bool at_http_arg_number(const char *arg, int *number)
{
    char *end;
    int base = arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X') ? 16 : 10;

    if ((*arg < '0' || *arg > '9') && *arg != '-') {
        return false;
    }
    errno = 0;
    long value = strtol(arg, &end, base);
    if (errno != 0 || end == arg || *end != '\0' || value < 0 || value > INT_MAX) {
        return false;
    }
    *number = (int)value;
    return true;
}

static bool at_http_read_payload(void *data, int length)
{
    uint8_t *bytes = data;

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    for (int received = 0; received < length;) {
        int count = AT_CMD_DATA_RECV(bytes + received, length - received);
        if (count <= 0) {
            return false;
        }
        received += count;
    }
    return true;
}

static void at_http_clear_headers(httpc_header_t **headers)
{
    while (*headers) {
        httpc_header_t *entry = *headers;
        *headers = entry->next;
        at_free(entry);
    }
}

static int at_http_add_header(httpc_header_t **headers, httpc_header_t *entry, bool case_sensitive)
{
    char *separator = strchr(entry->name, ':');
    if (!separator || separator == entry->name || strpbrk(entry->name, "\r\n")) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    for (char *p = entry->name; p < separator; p++) {
        if (!isalnum((unsigned char)*p) && !strchr("!#$%&'*+-.^_`|~", *p)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    *separator = '\0';
    entry->value = separator + 1;

    httpc_header_t **match = headers;
    while (*match) {
        int cmp = case_sensitive ? strcmp((*match)->name, entry->name) : strcasecmp((*match)->name, entry->name);
        if (cmp == 0) {
            break;
        }
        match = &(*match)->next;
    }
    if (*match) {
        httpc_header_t *old = *match;
        entry->next = old->next;
        *match = entry;
        at_free(old);
    } else {
        entry->next = *headers;
        *headers = entry;
    }
    return AT_RESULT_CODE_OK;
}

static int at_http_parse_headers(int count, const char **argv, httpc_header_t **headers)
{
    for (int i = 0; i < count; i++) {
        size_t length = strlen(argv[i]) + 1;
        httpc_header_t *entry = at_malloc(sizeof(*entry) + length);
        if (!entry) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }
        int ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        if (at_arg_get_string(argv[i], entry->name, length)) {
            ret = at_http_add_header(headers, entry, false);
        }
        if (ret != AT_RESULT_CODE_OK) {
            at_free(entry);
            return ret;
        }
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httpchead(int argc, const char **argv)
{
    int length;
    if (!at_http_arg_number(argv[0], &length) || length >= UINT16_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (length == 0) {
        at_http_clear_headers(&g_http_headers);
        return AT_RESULT_CODE_OK;
    }

    httpc_header_t *entry = at_malloc(sizeof(*entry) + (size_t)length + 1);
    if (!entry) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    int ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_http_read_payload(entry->name, length) && !memchr(entry->name, '\0', length)) {
        entry->name[length] = '\0';
        ret = at_http_add_header(&g_http_headers, entry, true);
    }
    if (ret != AT_RESULT_CODE_OK) {
        at_free(entry);
    }
    return ret;
}

static int at_query_cmd_httpchead(int argc, const char **argv)
{
    int index = 0;
    for (const httpc_header_t *header = g_http_headers; header; header = header->next) {
        at_response_string("+HTTPCHEAD:%d,\"%s:%s\"\r\n", index++, header->name, header->value);
    }
    return AT_RESULT_CODE_OK;
}

static int at_http_set_global_url(const char *arg)
{
    int length;
    if (!at_http_arg_number(arg, &length) || (length && (length < 8 || length > AT_HTTP_URL_MAX))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    char *url = NULL;
    if (length) {
        url = at_malloc(length + 1);
        if (!url) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }
        if (!at_http_read_payload(url, length) || memchr(url, '\0', length) || memchr(url, '\r', length) ||
            memchr(url, '\n', length)) {
            at_free(url);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        url[length] = '\0';
    }
    at_free(g_http_url);
    g_http_url = url;
    if (length) {
        at_response_string("\r\nSET OK\r\n");
        return AT_RESULT_CODE_IGNORE;
    }
    return AT_RESULT_CODE_OK;
}

#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
static int at_setup_cmd_httpcsni(int argc, const char **argv)
{
    char sni[AT_CMD_MAX_LEN];
    AT_CMD_PARSE_STRING(0, sni, sizeof(sni));
    char *next = NULL;
    if (sni[0]) {
        size_t length = strlen(sni) + 1;
        next = at_malloc(length);
        if (!next) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }
        memcpy(next, sni, length);
    }
    at_free(g_http_sni);
    g_http_sni = next;
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_httpcsni(int argc, const char **argv)
{
    if (g_http_sni) {
        at_response_string("+HTTPCSNI:\"%s\"\r\n", g_http_sni);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httpcfg(int argc, const char **argv)
{
    static const uint8_t schemes[] = { AT_HTTPS_NOT_AUTH, AT_HTTPS_CLIENT_AUTH, AT_HTTPS_SERVER_AUTH,
                                       AT_HTTPS_BOTH_AUTH };
    int args[3] = { 0 };

    for (int i = 0; i < argc; i++) {
        if (!at_http_arg_number(argv[i], &args[i])) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }

    int auth_mode = args[0];
    int pki_number = args[1];
    int ca_number = args[2];
    if (auth_mode > AT_HTTPS_BOTH_AUTH) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc != (auth_mode == 0 ? 1 : 3)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    uint8_t scheme = schemes[auth_mode];
    if (scheme & AT_HTTPS_CLIENT_AUTH) {
        if (at_net_ssl_load_mfg(AT_HTTPS_CERT_NAMESPACE, pki_number, NULL, NULL) != 0) {
            at_response_string("NO CERT FOUND\r\n");
            return AT_RESULT_CODE_ERROR;
        }
        if (at_net_ssl_load_mfg(AT_HTTPS_KEY_NAMESPACE, pki_number, NULL, NULL) != 0) {
            at_response_string("NO PRVT_KEY FOUND\r\n");
            return AT_RESULT_CODE_ERROR;
        }
    }
    if ((scheme & AT_HTTPS_SERVER_AUTH) && at_net_ssl_load_mfg(AT_HTTPS_CA_NAMESPACE, ca_number, NULL, NULL) != 0) {
        at_response_string("NO CA FOUND\r\n");
        return AT_RESULT_CODE_ERROR;
    }

    g_https_cfg.https_auth_type = scheme;
    g_https_cfg.pki_number = pki_number;
    g_https_cfg.ca_number = ca_number;
    for (int i = 0; i < AT_HTTPC_HANDLE_MAX; i++) {
        g_httpc_handle[i].use_indexed_auth = true;
    }
    return AT_RESULT_CODE_OK;
}
#endif

static int at_setup_cmd_httpsslcfg(int argc, const char **argv)
{
    int linkid, scheme;
    char cert_file[32] = {0};
    char key_file[32] = {0};
    char ca_file[32] = {0};
    struct at_http_ctx *ctx = NULL;
    int cert_file_valid = 0, key_file_valid = 0, ca_file_valid = 0;

    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &scheme);
    AT_CMD_PARSE_OPT_STRING(2, cert_file, sizeof(cert_file), cert_file_valid);
    AT_CMD_PARSE_OPT_STRING(3, key_file, sizeof(key_file), key_file_valid);
    AT_CMD_PARSE_OPT_STRING(4, ca_file, sizeof(ca_file), ca_file_valid);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    
    ctx = &g_httpc_handle[linkid];
    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }

    if (scheme == AT_HTTPS_NOT_AUTH) {
        cert_file[0] = '\0';
        key_file[0] = '\0';
        ca_file[0] = '\0';
    } else if (scheme == AT_HTTPS_SERVER_AUTH) {
        if ((!ca_file_valid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
        cert_file[0] = '\0';
        key_file[0] = '\0';
    } else if (scheme == AT_HTTPS_CLIENT_AUTH) {
        if ((!key_file_valid) || (!cert_file_valid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
        ca_file[0] = '\0';
    } else if (scheme == AT_HTTPS_BOTH_AUTH) {
        if ((!key_file_valid) || (!cert_file_valid) || (!ca_file_valid)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
        }
    } else {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ctx->https_auth_type = scheme;
    ctx->use_indexed_auth = false;

    strlcpy(ctx->cert_file, cert_file, sizeof(ctx->cert_file));
    strlcpy(ctx->key_file, key_file, sizeof(ctx->key_file));
    strlcpy(ctx->ca_file, ca_file, sizeof(ctx->ca_file));

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_httpsslcfg(int argc, const char **argv)
{
    int linkid;
    struct at_http_ctx *ctx = NULL;

    AT_CMD_PARSE_NUMBER(0, &linkid);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    
    ctx = &g_httpc_handle[linkid];

    at_report_string("+HTTPSSLCFG:%d,%d,\"%s\",\"%s\",\"%s\"\r\n",linkid,
            ctx->https_auth_type, ctx->cert_file, ctx->key_file, ctx->ca_file);
    return AT_RESULT_CODE_OK;
}

struct at_http_request {
    httpc_connection_t settings;
    struct http_parser parser;
    SemaphoreHandle_t done;
    const char *prefix;
    const char *host;
    const char *path;
    uint16_t port;
    uint16_t rx_size;
    httpc_result_t result;
    bool size_only;
    bool complete;
    bool header_value;
    char *header;
    size_t header_len;
    size_t header_capacity;
};

static int at_http_write_fragment(const char *prefix, const char *data, size_t length)
{
    char *output = at_malloc(length + 40);
    if (!output) {
        return -1;
    }
    int offset = snprintf(output, 40, "%s:%zu,", prefix, length);
    memcpy(output + offset, data, length);
    memcpy(output + offset + length, "\r\n", 2);
    int size = offset + length + 2;
    int written = at_write_data_without_filter((uint8_t *)output, size);
    at_free(output);
    return written == size ? 0 : -1;
}

static int at_http_response_header_append(struct at_http_request *req, const char *data, size_t length)
{
    if (length == 0) {
        return 0;
    }
    size_t size = req->header_len + length;
    if (size > req->header_capacity) {
        size_t capacity = size + req->header_capacity;
        char *header = realloc(req->header, capacity);
        if (!header) {
            return -1;
        }
        req->header = header;
        req->header_capacity = capacity;
    }
    memcpy(req->header + req->header_len, data, length);
    req->header_len = size;
    return 0;
}

static int at_http_response_header_field(struct http_parser *parser, const char *data, size_t length)
{
    struct at_http_request *req = parser->data;
    if (parser->status_code < 200) {
        return 0;
    }
    if (req->header_value) {
        if (at_http_write_fragment(req->prefix, req->header, req->header_len) != 0) {
            return -1;
        }
        req->header_value = false;
        req->header_len = 0;
    }
    return at_http_response_header_append(req, data, length);
}

static int at_http_response_header_value(struct http_parser *parser, const char *data, size_t length)
{
    struct at_http_request *req = parser->data;
    if (parser->status_code < 200) {
        return 0;
    }
    if (!req->header_value) {
        if (at_http_response_header_append(req, ": ", 2) != 0) {
            return -1;
        }
        req->header_value = true;
    }
    return at_http_response_header_append(req, data, length);
}

static int at_http_response_headers_complete(struct http_parser *parser)
{
    struct at_http_request *req = parser->data;
    if (parser->status_code < 200) {
        return parser->status_code == 101 ? -1 : 1;
    }
    if (req->size_only) {
        uint64_t size =
            ((parser->flags & F_CHUNKED) || parser->content_length == UINT64_MAX) ? 0 : parser->content_length;
        at_response_string("+HTTPGETSIZE:%llu\r\n", (unsigned long long)size);
        return 1;
    }
    if (req->settings.req_type == REQ_TYPE_HEAD) {
        if (req->header_len && at_http_write_fragment(req->prefix, req->header, req->header_len) != 0) {
            return -1;
        }
        return 1;
    }
    return 0;
}

static int at_http_response_body(struct http_parser *parser, const char *data, size_t length)
{
    struct at_http_request *req = parser->data;
    return at_http_write_fragment(req->prefix, data, length);
}

static int at_http_response_complete(struct http_parser *parser)
{
    struct at_http_request *req = parser->data;
    if (parser->status_code >= 200) {
        req->complete = true;
        http_parser_pause(parser, 1);
    }
    return 0;
}

static int at_http_receive_response(void *arg, const char *data, size_t length)
{
    static const struct http_parser_settings response = {
        .on_headers_complete = at_http_response_headers_complete,
        .on_body = at_http_response_body,
        .on_message_complete = at_http_response_complete,
    };
    static const struct http_parser_settings head = {
        .on_header_field = at_http_response_header_field,
        .on_header_value = at_http_response_header_value,
        .on_headers_complete = at_http_response_headers_complete,
        .on_message_complete = at_http_response_complete,
    };
    struct at_http_request *req = arg;
    const struct http_parser_settings *settings = req->settings.req_type == REQ_TYPE_HEAD ? &head : &response;

    do {
        size_t count = LWIP_MIN(length, req->rx_size);
        size_t parsed = http_parser_execute(&req->parser, settings, data, count);
        if (req->complete) {
            return 1;
        }
        if (parsed != count || HTTP_PARSER_ERRNO(&req->parser) != HPE_OK) {
            return -1;
        }
        if (count == 0) {
            break;
        }
        data += count;
        length -= count;
    } while (length);
    return 0;
}

static void at_http_request_done(void *arg, httpc_result_t result, u32_t received, u32_t status, err_t err)
{
    struct at_http_request *req = arg;
    req->result = result;
    xSemaphoreGive(req->done);
}

static void at_http_start_request(void *arg)
{
    struct at_http_request *req = arg;
    err_t err = at_httpc_get_file_dns(req->host, req->port, req->path, &req->settings, NULL, req, NULL);
    if (err != ERR_OK) {
        req->result = HTTPC_RESULT_ERR_CONNECT;
        xSemaphoreGive(req->done);
    }
}

static int at_http_run_request(struct at_http_request *req, const char *url, const char *explicit_path,
                               int upload_length)
{
    struct http_parser_url parsed;
    size_t length = url ? strlen(url) : 0;
    bool https = length >= 8 && strncasecmp(url, "https://", 8) == 0;
    if (!length || length > AT_HTTP_URL_MAX || (!https && strncasecmp(url, "http://", 7) != 0) ||
        http_parser_parse_url(url, length, 0, &parsed) != 0 || !(parsed.field_set & (1 << UF_HOST)) ||
        (parsed.field_set & (1 << UF_USERINFO))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    req->port = parsed.field_set & (1 << UF_PORT) ? parsed.port : (https ? 443 : 80);
    size_t host_len = parsed.field_data[UF_HOST].len;
    size_t end = strcspn(url, "#");
    bool has_path = parsed.field_set & (1 << UF_PATH);
    size_t begin = has_path ? parsed.field_data[UF_PATH].off :
                              (parsed.field_set & (1 << UF_QUERY) ? parsed.field_data[UF_QUERY].off - 1 : end);
    size_t path_len = end - begin;
    if (req->port == 0 || host_len >= DNS_MAX_NAME_LENGTH) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
    }
    char *address = at_malloc(host_len + 1 + (explicit_path ? 0 : path_len + 2));
    if (!address) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    memcpy(address, url + parsed.field_data[UF_HOST].off, host_len);
    address[host_len] = '\0';
    req->host = address;
    req->path = explicit_path;
    if (!explicit_path) {
        char *path = address + host_len + 1;
        req->path = path;
        if (!has_path) {
            *path++ = '/';
        }
        memcpy(path, url + begin, path_len);
        path[path_len] = '\0';
    }

    int ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    uint8_t *upload = NULL;
    bool prompted = false;
    if (https) {
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
        ret = at_httpc_configure_tls(&req->settings, NULL);
        if (ret != AT_RESULT_CODE_OK)
#endif
        {
            goto out;
        }
    }

    req->done = xSemaphoreCreateBinary();
    if (!req->done) {
        ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        goto out;
    }
    if (upload_length >= 0) {
        upload = at_malloc(upload_length ? (size_t)upload_length : 1);
        if (!upload) {
            ret = AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            goto out;
        }
        prompted = true;
        if (!at_http_read_payload(upload, upload_length)) {
            ret = AT_RESULT_CODE_ERROR;
            goto out;
        }
        req->settings.data = upload;
        req->settings.data_len = upload_length;
    }
    req->settings.result_fn = at_http_request_done;
    req->settings.raw_recv_fn = at_http_receive_response;
    req->settings.global_headers = g_http_headers;
    http_parser_init(&req->parser, HTTP_RESPONSE);
    req->parser.data = req;

    if (tcpip_callback(at_http_start_request, req) == ERR_OK) {
        xSemaphoreTake(req->done, portMAX_DELAY);
        if (req->result != HTTPC_RESULT_OK) {
            at_cmd_syslog(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_HTTP_ERROR_BASE));
            ret = prompted ? AT_RESULT_CODE_SEND_FAIL : AT_RESULT_CODE_ERROR;
        } else if (!req->size_only && req->parser.status_code >= 400) {
            at_cmd_syslog(AT_CMD_ERROR_CMD_EXEC_FAIL(AT_HTTP_ERROR_BASE + req->parser.status_code));
            ret = AT_RESULT_CODE_ERROR;
        } else {
            ret = prompted ? AT_RESULT_CODE_SEND_OK : AT_RESULT_CODE_OK;
        }
    } else {
        ret = prompted ? AT_RESULT_CODE_SEND_FAIL : AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_RESOURCE);
    }

out:
    if (req->done) {
        vSemaphoreDelete(req->done);
    }
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
    if (req->settings.tls_config) {
        altcp_tls_free_config(req->settings.tls_config);
    }
#endif
    free(req->header);
    at_free(address);
    at_free(upload);
    return ret;
}

static int at_http_setup_get(int argc, const char **argv, bool size_only)
{
    char url[AT_CMD_MAX_LEN] = { 0 };
    int options[3] = { AT_HTTP_BUFFER_DEFAULT, AT_HTTP_BUFFER_DEFAULT, AT_HTTPC_DEFAULT_TIMEOUT };
    if (argv[0][0] && !at_arg_get_string(argv[0], url, sizeof(url))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    for (int i = 1; i < argc; i++) {
        int limit = i == 3 ? 180000 : AT_HTTP_BUFFER_MAX;
        if (argv[i][0] && (!at_http_arg_number(argv[i], &options[i - 1]) || options[i - 1] > limit)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    struct at_http_request req = {
        .settings = {
            .req_type = REQ_TYPE_GET,
            .content_type = UINT8_MAX,
            .timeout = options[2] ? options[2] : AT_HTTPC_DEFAULT_TIMEOUT,
            .tx_size = options[0] ? options[0] : AT_HTTP_BUFFER_DEFAULT,
        },
        .rx_size = options[1] ? options[1] : AT_HTTP_BUFFER_DEFAULT,
        .size_only = size_only,
        .prefix = "+HTTPCGET",
    };
    return at_http_run_request(&req, url[0] ? url : g_http_url, NULL, -1);
}

static int at_http_setup_upload(int argc, const char **argv, int method)
{
    char url[AT_CMD_MAX_LEN] = { 0 };
    int length, count = 0;
    if ((argv[0][0] && !at_arg_get_string(argv[0], url, sizeof(url))) || !at_http_arg_number(argv[1], &length) ||
        (argc > 2 && argv[2][0] && !at_http_arg_number(argv[2], &count)) || count != (argc > 2 ? argc - 3 : 0)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    struct at_http_request req = {
        .settings = {
            .req_type = method,
            .content_type = CONTENT_TYPE_WWW,
            .timeout = AT_HTTPC_DEFAULT_TIMEOUT,
            .tx_size = AT_HTTP_BUFFER_DEFAULT,
        },
        .rx_size = AT_HTTP_BUFFER_DEFAULT,
        .prefix = method == REQ_TYPE_POST ? "+HTTPCPOST" : "+HTTPCPUT",
    };
    httpc_header_t *headers = NULL;
    int ret = at_http_parse_headers(count, count ? argv + 3 : argv, &headers);
    if (ret == AT_RESULT_CODE_OK) {
        req.settings.headers = headers;
        ret = at_http_run_request(&req, url[0] ? url : g_http_url, NULL, length);
    }
    at_http_clear_headers(&headers);
    return ret;
}

static int at_http_setup_client(int argc, const char **argv)
{
    int method, content_type = UINT8_MAX, transport;
    char url[AT_CMD_MAX_LEN] = { 0 }, host[AT_CMD_MAX_LEN] = { 0 }, path[AT_CMD_MAX_LEN] = { 0 };
    char data[AT_CMD_MAX_LEN];

    if (!at_http_arg_number(argv[0], &method) || method < REQ_TYPE_HEAD || method > REQ_TYPE_DELETE ||
        (argv[1][0] && (!at_http_arg_number(argv[1], &content_type) || content_type > CONTENT_TYPE_TEXT)) ||
        !at_http_arg_number(argv[5], &transport) || transport < 1 || transport > 2 ||
        (argv[2][0] && !at_arg_get_string(argv[2], url, sizeof(url))) ||
        (argv[3][0] && !at_arg_get_string(argv[3], host, sizeof(host))) ||
        (argv[4][0] && !at_arg_get_string(argv[4], path, sizeof(path)))) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    const char *target = url[0] ? url : g_http_url;
    const char *explicit_path = NULL;
    if (!url[0] && (host[0] || path[0])) {
        if (!host[0] || !path[0] || strpbrk(host, "/?#") || strpbrk(path, " \t\r\n\f\v")) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        int size = snprintf(url, sizeof(url), "%s://%s", transport == 2 ? "https" : "http", host);
        if (size < 0 || size >= sizeof(url)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        target = url;
        explicit_path = path;
    }
    int first_header = 6;
    if (method == REQ_TYPE_POST) {
        if (argc == 6 || !at_arg_get_string(argv[6], data, sizeof(data))) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        first_header++;
        if (content_type == UINT8_MAX) {
            content_type = CONTENT_TYPE_WWW;
        }
    }
    struct at_http_request req = {
        .settings = {
            .req_type = method,
            .content_type = content_type,
            .timeout = AT_HTTPC_DEFAULT_TIMEOUT,
            .tx_size = AT_HTTP_BUFFER_DEFAULT,
            .data = method == REQ_TYPE_POST ? (uint8_t *)data : NULL,
            .data_len = method == REQ_TYPE_POST ? strlen(data) : 0,
        },
        .rx_size = AT_HTTP_BUFFER_DEFAULT,
        .prefix = "+HTTPCLIENT",
    };
    httpc_header_t *headers = NULL;
    int ret = at_http_parse_headers(argc - first_header, argv + first_header, &headers);
    if (ret == AT_RESULT_CODE_OK) {
        req.settings.headers = headers;
        ret = at_http_run_request(&req, target, explicit_path, -1);
    }
    at_http_clear_headers(&headers);
    return ret;
}

static int at_setup_cmd_httpclient(int argc, const char **argv)
{
    if (argc >= 6) {
        return at_http_setup_client(argc, argv);
    }
    int opt, content_type, linkid;
    struct at_http_ctx *ctx = NULL;
    uint8_t data_valid __attribute__((unused)) = 0;
    char url_buf[256];
    char *data = at_malloc(256);
   
    if (!data) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &opt);
    AT_CMD_PARSE_NUMBER(2, &content_type);
    AT_CMD_PARSE_STRING(3, url_buf, sizeof(url_buf));
    AT_CMD_PARSE_OPT_STRING(4, data, 256, data_valid);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (opt < 0 || opt > REQ_TYPE_PUT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (content_type < CONTENT_TYPE_WWW || content_type > CONTENT_TYPE_TEXT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ctx = &g_httpc_handle[linkid];
    //memset(ctx, 0, sizeof(struct at_http_ctx));

    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }
    ctx->used = 1;

    ctx->data = (uint8_t *)data;
    
    if (strlen(url_buf) == 0) {
        if ((ctx->url == NULL) && (ctx->url_size == 0)) {
            at_free(ctx->data);
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        strlcpy(url_buf, ctx->url, sizeof(url_buf));
    }   
    ctx->settings.timeout = AT_HTTPC_DEFAULT_TIMEOUT;
    ctx->settings.use_proxy = 0;
    ctx->settings.req_type  = opt;
    ctx->settings.content_type = content_type;
    ctx->settings.data = ctx->data;
    ctx->linkid = linkid;

    int ret = at_httpc_request(ctx, url_buf, cb_httpc_result, cb_httpc_headers_done_fn, cb_altcp_recv_fn, ctx);
    if (ret != 0) {
        at_free(data);
        ctx->data = NULL;
        return ret;
    }

    return AT_RESULT_CODE_OK;
}

static err_t cb_httpgetsize_headers_done_fn(httpc_state_t *connection, void *arg, struct pbuf *hdr, u16_t hdr_len, u32_t content_len)
{
    struct at_http_ctx *ctx = (struct at_http_ctx *)arg;

    at_report_string("+HTTPGETSIZE:%d,%d\r\n", ctx->linkid, content_len);

    return ERR_OK;
}

static err_t cb_httpgetsize_recv_fn(void *arg, struct altcp_pcb *conn, struct pbuf *p, err_t err)
{
    if (p == NULL) {
        return ERR_OK;
    }
    altcp_recved(conn, p->tot_len);
    pbuf_free(p);
    return 0;
}

static int at_setup_cmd_httpgetsize(int argc, const char **argv)
{
    if (!argv[0][0] || argv[0][0] == '"') {
        return at_http_setup_get(argc, argv, true);
    }
    if (argc < 2 || argc > 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    int linkid, timeout, timeout_valild = 0;
    struct at_http_ctx *ctx = NULL;
    char url_buf[256];
 
    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, url_buf, sizeof(url_buf));
    AT_CMD_PARSE_OPT_NUMBER(2, &timeout, timeout_valild);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
 
    ctx = &g_httpc_handle[linkid];
    //memset(ctx, 0, sizeof(struct at_http_ctx));

    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }
    ctx->used = 1;

    if (timeout_valild) {
        if (timeout < 0 || timeout > 180000) {
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    } else {
        timeout = AT_HTTPC_DEFAULT_TIMEOUT;
    }

    if (strlen(url_buf) == 0) {
        if ((ctx->url == NULL) && (ctx->url_size == 0)) {
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        strlcpy(url_buf, ctx->url, sizeof(url_buf));
    }

    ctx->data = NULL;
    ctx->settings.timeout = timeout;
    ctx->settings.use_proxy = 0;
    ctx->settings.req_type  = REQ_TYPE_HEAD;
    ctx->settings.content_type = 0;
    ctx->settings.data = NULL;

    int ret = at_httpc_request(ctx, url_buf, cb_httpc_result, cb_httpgetsize_headers_done_fn, cb_httpgetsize_recv_fn, ctx);
    if (ret != 0) {
        return ret;
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httpcget(int argc, const char **argv)
{
    if (!argv[0][0] || argv[0][0] == '"') {
        return at_http_setup_get(argc, argv, false);
    }
    if (argc < 2 || argc > 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    int linkid, timeout, timeout_valild = 0;
    struct at_http_ctx *ctx = NULL;
    char url_buf[256];
    
    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, url_buf, sizeof(url_buf));
    AT_CMD_PARSE_OPT_NUMBER(2, &timeout, timeout_valild);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
 
    ctx = &g_httpc_handle[linkid];
    //memset(ctx, 0, sizeof(struct at_http_ctx));

    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }
    ctx->used = 1;

    if (timeout_valild) {
        if (timeout < 0 || timeout > 180000) {
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    } else {
        timeout = AT_HTTPC_DEFAULT_TIMEOUT;
    }

    if (strlen(url_buf) == 0) {
        if ((ctx->url == NULL) && (ctx->url_size == 0)) {
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        strlcpy(url_buf, ctx->url, sizeof(url_buf));
    }
    
    ctx->data = NULL;
    ctx->settings.timeout = timeout;
    ctx->settings.use_proxy = 0;
    ctx->settings.req_type  = REQ_TYPE_GET;
    ctx->settings.content_type = 0;
    ctx->settings.data = NULL;

    int ret = at_httpc_request(ctx, url_buf, cb_httpc_result, cb_httpc_headers_done_fn, cb_altcp_recv_fn, ctx);
    if (ret != 0) {
        return ret;
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httpcpost(int argc, const char **argv)
{
    if (!argv[0][0] || argv[0][0] == '"') {
        return at_http_setup_upload(argc, argv, REQ_TYPE_POST);
    }
    if (argc != 3) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    int ret, err, linkid;
    int len, recv_num = 0;
    struct at_http_ctx *ctx = NULL;
    char url_buf[256];
 
    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, url_buf, sizeof(url_buf));
    AT_CMD_PARSE_NUMBER(2, &len);
    
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
 
    ctx = &g_httpc_handle[linkid];
    //memset(ctx, 0, sizeof(struct at_http_ctx));

    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }
    ctx->used = 1;

    if (strlen(url_buf) == 0) {
        if ((ctx->url == NULL) && (ctx->url_size == 0)) {
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        strlcpy(url_buf, ctx->url, sizeof(url_buf));
    }   

    ctx->data = at_malloc(len + 1);
    if (!ctx->data) {
        free_ctx(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    memset(ctx->data, 0, len + 1);

    ctx->settings.timeout = AT_HTTPC_DEFAULT_TIMEOUT;
    ctx->settings.use_proxy = 0;
    ctx->settings.req_type  = REQ_TYPE_POST;
    ctx->settings.content_type = 0;
    ctx->settings.data = ctx->data;

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while(recv_num < len) {
        recv_num += AT_CMD_DATA_RECV(ctx->data + recv_num, len - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);

    if (len == recv_num) {
        err = AT_RESULT_CODE_SEND_OK;
    } else {
        err = AT_RESULT_CODE_SEND_FAIL;
    }
    
    ret = at_httpc_request(ctx, url_buf, cb_httpc_result, cb_httpc_headers_done_fn, cb_altcp_recv_fn, ctx);
    if (ret != 0) {
        at_free(ctx->data);
        ctx->data = NULL;
        return ret;
    }

    return err;
}

static int at_setup_cmd_httpcput(int argc, const char **argv)
{
    if (!argv[0][0] || argv[0][0] == '"') {
        return at_http_setup_upload(argc, argv, REQ_TYPE_PUT);
    }
    if (argc != 4) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }
    int ret, err, linkid;
    int len, content_type, recv_num = 0;
    struct at_http_ctx *ctx = NULL;
    char url_buf[256];
   
    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_STRING(1, url_buf, sizeof(url_buf));
    AT_CMD_PARSE_NUMBER(2, &content_type);
    AT_CMD_PARSE_NUMBER(3, &len);
  
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    if (content_type < CONTENT_TYPE_WWW || content_type > CONTENT_TYPE_TEXT) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ctx = &g_httpc_handle[linkid];
    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }

    ctx->used = 1;
    //memset(ctx, 0, sizeof(struct at_http_ctx));

    if (strlen(url_buf) == 0) {
        if ((ctx->url == NULL) && (ctx->url_size == 0)) {
            free_ctx(ctx);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_OP_ADDR_ERROR);
        }
        strlcpy(url_buf, ctx->url, sizeof(url_buf));
    }   

    ctx->data = at_malloc(len + 1);
    if (!ctx->data) {
        free_ctx(ctx);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    memset(ctx->data, 0, len + 1);

    ctx->settings.timeout = AT_HTTPC_DEFAULT_TIMEOUT;
    ctx->settings.use_proxy = 0;
    ctx->settings.req_type  = REQ_TYPE_PUT;
    ctx->settings.content_type = content_type;
    ctx->settings.data = ctx->data;

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while(recv_num < len) {
        recv_num += AT_CMD_DATA_RECV(ctx->data + recv_num, len - recv_num);
    }

    at_report_string("Recv %d bytes\r\n", recv_num);

    if (len == recv_num) {
        err = AT_RESULT_CODE_SEND_OK;
    } else {
        err = AT_RESULT_CODE_SEND_FAIL;
    }
    
    ret = at_httpc_request(ctx, url_buf, cb_httpc_result, cb_httpc_headers_done_fn, cb_altcp_recv_fn, ctx);
    if (ret != 0) {
        at_free(ctx->data);
        ctx->data = NULL;
        return ret;
    }

    return err;
}

static int at_setup_cmd_httpcurlcfg(int argc, const char **argv)
{
    if (argc == 1) {
        return at_http_set_global_url(argv[0]);
    }
    int linkid;
    int len, recv_num = 0;
    struct at_http_ctx *ctx = NULL;

    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &len);
    if (len < 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    
    ctx = &g_httpc_handle[linkid];
    if (ctx->used) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
    }

    if (len == 0) {
        at_free(ctx->url);
        ctx->url_size = 0;
        ctx->url = NULL;
        return AT_RESULT_CODE_OK;
    }

    if (ctx->url != NULL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    ctx->url = at_malloc(len + 1);
    if (!ctx->url) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    memset(ctx->url, 0, len + 1);

    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while(recv_num < len) {
        recv_num += AT_CMD_DATA_RECV(ctx->url + recv_num, len - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);
    ctx->url_size = len;

    ctx->url[len] = '\0';
    if (len == recv_num) {
        return AT_RESULT_CODE_SEND_OK;
    }
    return AT_RESULT_CODE_SEND_FAIL;
}

static int at_query_cmd_httpcurlcfg(int argc, const char **argv)
{
    if (argc == 0) {
        if (g_http_url) {
            at_response_string("+HTTPURLCFG:%zu,%s\r\n", strlen(g_http_url), g_http_url);
        }
        return AT_RESULT_CODE_OK;
    }
    int linkid;
    struct at_http_ctx *ctx = NULL;
    AT_CMD_PARSE_NUMBER(0, &linkid);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }
    
    ctx = &g_httpc_handle[linkid];

    at_report_string("+HTTPURLCFG:%d,%d,%s\r\n", linkid, ctx->url_size, ctx->url ? ctx->url : "");
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_httprecvmode(int argc, const char **argv)
{
    at_report_string("+HTTPRECVMODE:%d\r\n", g_https_cfg.recv_mode);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httprecvmode(int argc, const char **argv)
{
    int mode, id;

    AT_CMD_PARSE_NUMBER(0, &mode);
    if(mode != AT_HTTPC_RECV_MODE_ACTIVE && mode != AT_HTTPC_RECV_MODE_PASSIVE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
   
    if (at_get_work_mode() != AT_WORK_MODE_CMD) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_OP_ERROR);
    }
 
    if (g_https_cfg.recv_mode == mode) {
        return AT_RESULT_CODE_OK;
    }

    for (id = 0; id < AT_HTTPC_HANDLE_MAX; id++) {
        if (g_httpc_handle[id].used) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_PROCESSING);
        }
    }

    for (id = 0; id < AT_HTTPC_HANDLE_MAX; id++) {

        httpc_buffer_clear(id);
        AT_HTTP_LOCK(g_httpc_handle[id].mutex);

        if (g_httpc_handle[id].recv_mbox) {
            vQueueDelete(g_httpc_handle[id].recv_mbox);
            g_httpc_handle[id].recv_mbox = NULL;
        }
        g_httpc_handle[id].recv_avail = 0;
        if (mode == AT_HTTPC_RECV_MODE_PASSIVE) {
            g_httpc_handle[id].recv_mbox = xQueueCreate(AT_HTTPC_RECVBUF_CNT_MAX, sizeof(void *));
        }
    
        AT_HTTP_UNLOCK(g_httpc_handle[id].mutex);
    }

    g_https_cfg.recv_mode = mode;

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httprecvdata(int argc, const char **argv)
{
    int linkid;
    int read_len, size, ret = 0, n, offset = 0;
    uint8_t *buffer;
    struct at_http_ctx *ctx = NULL;

    AT_CMD_PARSE_NUMBER(0, &linkid);
    AT_CMD_PARSE_NUMBER(1, &size);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }

    ctx = &g_httpc_handle[linkid];

    if (size <= 0 || size > g_https_cfg.recvbuf_size) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    /* allocate enough for header and CRLF */
    buffer = (uint8_t *)at_malloc(size + 64);
    if (buffer == NULL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }

    read_len = httpc_get_recvsize(linkid);
    read_len = read_len > size ? size : read_len;

    n = snprintf((char *)buffer + offset, 48, "+HTTPRECVDATA:%d,", read_len);
    if (n > 0) {
        offset += n;
    }

    if (read_len) {
        ret = httpc_buffer_read(ctx, buffer + offset, read_len, 0);
        if (ret != read_len) {
            printf("at_net_recvbuf_read error %d\r\n", ret);
        }
    }
    
    offset += ret;
   
    memcpy(buffer + offset, "\r\n", 2);
    offset += 2;
    AT_CMD_DATA_SEND((uint8_t *)buffer, offset);
    
    at_free(buffer);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_httprecvbuf(int argc, const char **argv)
{
    int size;
        
    AT_CMD_PARSE_NUMBER(0, &size);
 
    if (size <= 0 || size > at_lwip_heap_free_size()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    g_https_cfg.recvbuf_size = size;

    return AT_RESULT_CODE_OK;
}


static int at_query_cmd_httprecvbuf(int argc, const char **argv)
{
    at_report_string("+HTTPRECVBUF:%d\r\n", g_https_cfg.recvbuf_size);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_httprecvlen(int argc, const char **argv)
{
    int linkid = 0;
    AT_CMD_PARSE_NUMBER(0, &linkid);
 
    if (linkid < 0 || linkid >= AT_HTTPC_HANDLE_MAX) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_HANDLE_INVALID);
    }

    at_report_string("+HTTPRECVLEN:%d,%d\r\n",linkid, httpc_get_recvsize(linkid));
    return AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_http_cmd[] = {
    { "+HTTPRECVDATA", NULL, at_setup_cmd_httprecvdata, NULL, 2, 2 },
    { "+HTTPRECVMODE", at_query_cmd_httprecvmode, at_setup_cmd_httprecvmode, NULL, 1, 1 },
    { "+HTTPRECVBUF", at_query_cmd_httprecvbuf, at_setup_cmd_httprecvbuf, NULL, 1, 1 },
    { "+HTTPRECVLEN", at_query_cmd_httprecvlen, NULL, NULL, 1, 1 },
    { "+HTTPCLIENT", NULL, at_setup_cmd_httpclient, NULL, 4, AT_CMD_MAX_PARA - 1 },
    { "+HTTPGETSIZE", NULL, at_setup_cmd_httpgetsize, NULL, 1, 4 },
    { "+HTTPCGET", NULL, at_setup_cmd_httpcget, NULL, 1, 4 },
    { "+HTTPCPOST", NULL, at_setup_cmd_httpcpost, NULL, 2, AT_CMD_MAX_PARA - 1 },
    { "+HTTPCPUT", NULL, at_setup_cmd_httpcput, NULL, 2, AT_CMD_MAX_PARA - 1 },
    { "+HTTPCHEAD", at_query_cmd_httpchead, at_setup_cmd_httpchead, NULL, 1, 1 },
    { "+HTTPURLCFG", at_query_cmd_httpcurlcfg, at_setup_cmd_httpcurlcfg, NULL, 1, 2 },
#if LWIP_ALTCP_TLS && LWIP_ALTCP_TLS_MBEDTLS
    { "+HTTPCFG", NULL, at_setup_cmd_httpcfg, NULL, 1, 3 },
    { "+HTTPCSNI", at_query_cmd_httpcsni, at_setup_cmd_httpcsni, NULL, 1, 1 },
#endif
    { "+HTTPSSLCFG", at_query_cmd_httpsslcfg, at_setup_cmd_httpsslcfg, NULL, 2, 5 },
    { NULL, NULL, NULL, NULL, 0, 0 },
};

bool at_http_cmd_regist(void)
{
    memset(&g_httpc_handle, 0, sizeof(g_httpc_handle));

    g_https_cfg.recvbuf_size = AT_HTTPC_RECVBUF_SIZE_DEFAULT;
    for (int i = 0; i < AT_HTTPC_HANDLE_MAX; i++) {
        g_httpc_handle[i].mutex = xSemaphoreCreateMutex();
    }

    if (at_cmd_register(at_http_cmd, sizeof(at_http_cmd) / sizeof(at_http_cmd[0])) == 0)
        return true;
    else
        return false;
}
