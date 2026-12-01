/**
  ******************************************************************************
  * @file    at_net_ssl.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_NET_SSL_H
#define AT_NET_SSL_H

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CONFIG_MBEDTLS_V2
#include "mbedtls/config.h"
#endif
#include "mbedtls/debug.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/net_sockets.h"

typedef struct {
    int ssl_inited;
    uint8_t recv_wants_write;
    mbedtls_net_context net;
    mbedtls_x509_crt ca_cert;
    mbedtls_x509_crt owncert;
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    mbedtls_pk_context pkey;
    int *ciphersuites;
    char common_name[255];
} ssl_param_t;

typedef struct {
    int tls_error;
    uint32_t cert_flags;
} ssl_conn_error_t;

typedef struct {
    char *ca_cert;
    int ca_cert_len;
    char *own_cert;
    int own_cert_len;
    char *private_cert;
    int private_cert_len;

    char **alpn;
    int alpn_num;

    char *psk;
    int psk_len;
    char *pskhint;
    int pskhint_len;

    char *sni;
    int *ciphersuites;
    char common_name[255];
    uint64_t handshake_deadline_ms;
    int (*verify_cert)(void *, mbedtls_x509_crt *, int, uint32_t *);
    ssl_conn_error_t *error; /* Optional error output. */
} ssl_conn_param_t;

void *mbedtls_ssl_accept(int fd, const char *ca_cert, int ca_cert_len,
                         const char *srv_cert, int srv_cert_len, const char *private_cert, int private_cert_len,
                         const char *ssl_psk, int ssl_psk_len, const char *ssl_pskhint, int ssl_pskhint_len);
void *mbedtls_ssl_connect(int fd, const ssl_conn_param_t *param);
int mbedtls_ssl_send(void *ssl, const char *buffer, int length);

int mbedtls_ssl_recv(void *ssl, char *buffer, int length);

int at_net_ssl_pending(void *ssl);
int at_net_ssl_recv_wants_write(void *ssl);

int mbedtls_ssl_close(void *ssl);

int mbedtls_ssl_verify_credential(const char *data, int len);
int mbedtls_ssl_verify_private_key(const char *data, int len);

int mbedtls_ssl_verify_cert_key_match(const char *cert_data, int cert_len, const char *key_data, int key_len);

#ifdef __cplusplus
}
#endif

#endif/* AT_NET_SSL_H */
