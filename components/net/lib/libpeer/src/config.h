#ifndef CONFIG_H_
#define CONFIG_H_

#include <limits.h>

// uncomment this if you want to handshake with a aiortc
//#define CONFIG_DTLS_USE_ECDSA 1

#define SCTP_MTU (1200)
#define CONFIG_MTU (1300)

#define LIBPEER_BIG_ENDIAN 4321
#define LIBPEER_LITTLE_ENDIAN 1234

#ifndef LIBPEER_BYTE_ORDER
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define LIBPEER_BYTE_ORDER LIBPEER_BIG_ENDIAN
#elif defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define LIBPEER_BYTE_ORDER LIBPEER_LITTLE_ENDIAN
#elif defined(_WIN32)
#define LIBPEER_BYTE_ORDER LIBPEER_LITTLE_ENDIAN
#else
#error "Unable to determine byte order; define LIBPEER_BYTE_ORDER explicitly"
#endif
#endif

#ifndef CONFIG_USE_LWIP
#define CONFIG_USE_LWIP 0
#endif

#ifndef CONFIG_MBEDTLS_DEBUG
#define CONFIG_MBEDTLS_DEBUG 0
#endif

#ifndef CONFIG_LIBPEER_MEDIA_DIAGNOSTICS
#define CONFIG_LIBPEER_MEDIA_DIAGNOSTICS 0
#endif
#ifndef CONFIG_LIBPEER_RTP_PACKET_INFO
#define CONFIG_LIBPEER_RTP_PACKET_INFO 0
#endif
#ifndef CONFIG_MBEDTLS_2_X
#define CONFIG_MBEDTLS_2_X 1
#endif

#if CONFIG_MBEDTLS_2_X
#define RSA_KEY_LENGTH 1024
#else
#define RSA_KEY_LENGTH 1024
#endif

#ifndef CONFIG_DTLS_USE_ECDSA
#define CONFIG_DTLS_USE_ECDSA 0

#endif

#ifndef CONFIG_DTLS_USE_COOKIES
#define CONFIG_DTLS_USE_COOKIES 1

#endif

#ifndef CONFIG_DTLS_CLIENT_HELLO_REASSEMBLY_SIZE
#define CONFIG_DTLS_CLIENT_HELLO_REASSEMBLY_SIZE 0

#endif

#ifndef CONFIG_USE_USRSCTP
#define CONFIG_USE_USRSCTP 1
#endif

#ifndef CONFIG_VIDEO_BUFFER_SIZE
#define CONFIG_VIDEO_BUFFER_SIZE (CONFIG_MTU * 256)
#endif

#ifndef CONFIG_H264_REASSEMBLY_SIZE
#define CONFIG_H264_REASSEMBLY_SIZE (CONFIG_MTU * 16)
#endif

#ifndef CONFIG_AUDIO_BUFFER_SIZE
#define CONFIG_AUDIO_BUFFER_SIZE (CONFIG_MTU * 256)
#endif

#ifndef CONFIG_DATA_BUFFER_SIZE
#define CONFIG_DATA_BUFFER_SIZE (SCTP_MTU * 128)
#endif

#ifndef CONFIG_DATA_TX_BATCH_SIZE
#define CONFIG_DATA_TX_BATCH_SIZE 1
#endif

#if CONFIG_DATA_TX_BATCH_SIZE < 1
#error "CONFIG_DATA_TX_BATCH_SIZE must be positive"
#endif

#ifndef CONFIG_PEER_NONBLOCKING_RX
#define CONFIG_PEER_NONBLOCKING_RX 0
#endif

/* Bound one owner turn so producers can enqueue outgoing media promptly. */
#ifndef CONFIG_PEER_RX_BATCH_SIZE
#define CONFIG_PEER_RX_BATCH_SIZE 32
#endif

#if CONFIG_PEER_RX_BATCH_SIZE < 1 || CONFIG_PEER_RX_BATCH_SIZE > UINT_MAX
#error "CONFIG_PEER_RX_BATCH_SIZE must fit a positive unsigned int"
#endif

#ifndef CONFIG_SDP_BUFFER_SIZE
#define CONFIG_SDP_BUFFER_SIZE 8096
#endif

/* Remote SDP is parsed from caller memory, not copied into the local SDP
 * serialization buffer. Include space for the caller's trailing NUL. */
#ifndef CONFIG_REMOTE_SDP_MAX_SIZE
#define CONFIG_REMOTE_SDP_MAX_SIZE 49152
#endif
#if CONFIG_REMOTE_SDP_MAX_SIZE < 1 || CONFIG_REMOTE_SDP_MAX_SIZE > 60000
#error "Remote SDP limit must be in 1..60000 bytes"
#endif

#ifndef CONFIG_SCTP_MESSAGE_SIZE
#define CONFIG_SCTP_MESSAGE_SIZE 16384
#endif

#ifndef CONFIG_SCTP_TX_WINDOW
#define CONFIG_SCTP_TX_WINDOW 16
#endif
#ifndef CONFIG_SCTP_RX_WINDOW
#define CONFIG_SCTP_RX_WINDOW 16
#endif
/* Count received SCTP packets, not DATA chunks within one packet. */
#ifndef CONFIG_SCTP_SACK_EVERY_PACKETS
#define CONFIG_SCTP_SACK_EVERY_PACKETS 1
#endif
/* Deadline serviced by sctp_poll; actual latency depends on owner scheduling. */
#ifndef CONFIG_SCTP_SACK_DELAY_MS
#define CONFIG_SCTP_SACK_DELAY_MS 5
#endif
#if CONFIG_SCTP_SACK_EVERY_PACKETS < 1 || CONFIG_SCTP_SACK_EVERY_PACKETS > 2
#error "CONFIG_SCTP_SACK_EVERY_PACKETS must be 1 or 2"
#endif
#if CONFIG_SCTP_SACK_DELAY_MS < 1 || CONFIG_SCTP_SACK_DELAY_MS > 500
#error "CONFIG_SCTP_SACK_DELAY_MS must be in 1..500 ms"
#endif

/* Limit unacknowledged abandonable DATA packets; zero preserves legacy sends. */
#ifndef CONFIG_SCTP_UNRELIABLE_FLIGHT_WINDOW
#define CONFIG_SCTP_UNRELIABLE_FLIGHT_WINDOW 0
#endif
#if CONFIG_SCTP_UNRELIABLE_FLIGHT_WINDOW != 0 && \
    (CONFIG_SCTP_UNRELIABLE_FLIGHT_WINDOW < 16 || CONFIG_SCTP_UNRELIABLE_FLIGHT_WINDOW > 64)
#error "CONFIG_SCTP_UNRELIABLE_FLIGHT_WINDOW must be zero or in 16..64"
#endif

#ifndef CONFIG_SCTP_DATA_RETRY_MS
#define CONFIG_SCTP_DATA_RETRY_MS 750
#endif
#ifndef CONFIG_SCTP_DATA_RETRY_LIMIT
#define CONFIG_SCTP_DATA_RETRY_LIMIT 8
#endif
#ifndef CONFIG_DTLS_HANDSHAKE_TIMEOUT_MS
#define CONFIG_DTLS_HANDSHAKE_TIMEOUT_MS 15000
#endif

#if CONFIG_SCTP_RX_WINDOW < 2 || CONFIG_SCTP_RX_WINDOW > 32 || CONFIG_SCTP_TX_WINDOW < 1
#error "SCTP requires a positive TX window and an RX window in 2..32 for fragment reassembly"
#endif
#if CONFIG_SCTP_MESSAGE_SIZE < 1 || CONFIG_SCTP_DATA_RETRY_MS < 1 || CONFIG_SCTP_DATA_RETRY_LIMIT < 1 || CONFIG_DTLS_HANDSHAKE_TIMEOUT_MS < 1
#error "SCTP message/retry limits and DTLS timeout must be positive"
#endif

#ifndef CONFIG_MQTT_BUFFER_SIZE
#define CONFIG_MQTT_BUFFER_SIZE 4096
#endif

#ifndef CONFIG_HTTP_BUFFER_SIZE
#define CONFIG_HTTP_BUFFER_SIZE 4096
#endif

#ifndef CONFIG_TLS_READ_TIMEOUT
#define CONFIG_TLS_READ_TIMEOUT 3000
#endif

#define AUDIO_LATENCY 20  // ms
#define CONFIG_IPV6 0
// empty will use first active interface
#define CONFIG_IFACE_PREFIX ""

// #define LOG_LEVEL LEVEL_DEBUG
#define LOG_REDIRECT 0

// Disable MQTT and HTTP signaling
// #define DISABLE_PEER_SIGNALING 1

#endif  // CONFIG_H_
