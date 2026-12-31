/** @file
 * @brief Advance Audio Distribution Profile header.
 */

/*
 * Copyright (c) 2015-2016 Intel Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef ZEPHYR_INCLUDE_BLUETOOTH_A2DP_H_
#define ZEPHYR_INCLUDE_BLUETOOTH_A2DP_H_


#ifdef __cplusplus
extern "C" {
#endif

#define BT_A2DP_PROFILE_VERSION     0x0103
#include "avdtp.h"

struct bt_conn;

/** @brief Stream Structure */
struct bt_a2dp_stream {
	/* TODO */
};

/** @brief Codec ID */
enum bt_a2dp_codec_id {
	/** Codec SBC */
	BT_A2DP_SBC = 0x00,
	/** Codec MPEG-1 */
	BT_A2DP_MPEG1 = 0x01,
	/** Codec MPEG-2 */
	BT_A2DP_MPEG2 = 0x02,
	/** Codec ATRAC */
	BT_A2DP_ATRAC = 0x04,
	/** Codec Non-A2DP */
	BT_A2DP_VENDOR = 0xff
};

/** @brief Media Codec Type */
enum MEDIA_CODEC_TYPE {
	/** SBC codec type */
	BT_A2DP_CODEC_TYPE_SBC = 0x00,
	/** AAC codec type */
	BT_A2DP_CODEC_TYPE_AAC = 0x02,
	/** AAC codec type */
	BT_A2DP_CODEC_TYPE_VENDOR = 0xff,
};

/** @brief Preset for the endpoint */
struct bt_a2dp_preset {
	/** Length of preset */
	uint8_t len;
	/** Preset */
	uint8_t preset[0];
};

/** @brief Stream End Point */
struct bt_a2dp_endpoint {
	/** Code ID */
	uint8_t codec_id;
	/** Stream End Point Information */
	struct bt_avdtp_seid_lsep info;
	/**Extend of struct bt_avdtp_seid_lsep */
	struct bt_avdtp_local_sep sep;
	/** Pointer to preset codec chosen */
	struct bt_a2dp_preset *preset;
	/** Capabilities */
	struct bt_a2dp_preset *caps;
};

struct bt_a2dp_source_endpoint {
	struct bt_a2dp_endpoint end_point;
	/**Extend of struct bt_avdtp_seid_lsep */
	struct bt_avdtp_local_sep sep;
};

/** @brief Stream Configuration */
struct bt_a2dp_config {
	/** Code Type */
	uint8_t codec_type;
	/** Channel Mode */
	uint8_t channel_mode;
	/** Samping frequency */
	uint8_t samp_freq;
	/** Allocation Method */
	uint8_t alloc_meth;
	/** Subbands */
	uint8_t sub_band;
	/** Block Length */
	uint8_t block_len;
	/** Minimum bitpool negotiated by peer */
	uint8_t min_bitpool;
	/** Maximum bitpool negotiated by peer */
	uint8_t max_bitpool;
};

/** Negotiated AAC-LC parameters passed to the SDK playback backend. */
struct bt_a2dp_aac_config {
	uint32_t sample_rate;
	uint32_t bitrate;
	uint8_t channels;
	uint8_t object_type;
	uint8_t vbr;      /**< 1 for variable bitrate, 0 for constant bitrate. */
};

/* SDK overrides these weak hooks. Initialization must succeed before the AAC
 * SEP is advertised. write() receives one complete LATM AudioMuxElement.
 * The buffer is valid only for the duration of the call. */
int aac2pcm_decode_init(void);
/* Older playback backends default to 44.1 kHz. Override after adding 48 kHz. */
bool aac2pcm_supports_sample_rate(uint32_t sample_rate_hz);
void *aac2pcm_player_open(const struct bt_a2dp_aac_config *config);
int aac2pcm_player_start(void *handle);
int aac2pcm_player_write(void *handle, const void *buf, unsigned int size);
int aac2pcm_player_stop(void *handle);
void aac2pcm_player_close(void *handle);

/** @brief Stream End Point Media Type */
enum MEDIA_TYPE {
	/** Audio Media Type */
	BT_A2DP_AUDIO = 0x00,
	/** Video Media Type */
	BT_A2DP_VIDEO = 0x01,
	/** Multimedia Media Type */
	BT_A2DP_MULTIMEDIA = 0x02
};

/** @brief Stream End Point Role */
enum ROLE_TYPE {
	/** Source Role */
	BT_A2DP_SOURCE = 0,
	/** Sink Role */
	BT_A2DP_SINK = 1
};

/** @brief A2DP Callback State */
enum A2DP_CB_STATE {
	BT_A2DP_INVALID_STATE = 0,
	/** Chain State */
	BT_A2DP_CHAIN_CONNECTED = 1,
	/** Chain State */
	BT_A2DP_CHAIN_DISCONNECTED = 2,
    	/** Stream State */
	BT_A2DP_STREAM_START = 3,
    	/** Stream State */
	BT_A2DP_STREAM_SUSPEND = 4,
};

struct a2dp_callback {
	void (*chain)(struct bt_conn *conn, uint8_t state);
	void (*stream)(uint8_t state);
    void (*start_cfm)(void);
	void (*suspend_cfm)(void);
};

/** Accepted configuration of one local A2DP Sink endpoint. */
struct bt_a2dp_sink_config {
    uint8_t local_seid;        /**< Local Sink SEID (unshifted). */
    uint8_t remote_seid;       /**< Peer Source SEID (unshifted). */
    uint8_t codec_id;          /**< BT_A2DP_CODEC_TYPE_SBC or BT_A2DP_CODEC_TYPE_AAC. */
    uint32_t sample_rate_hz;
    uint8_t channels;
    union {
        struct {
            uint8_t channel_mode;      /**< A2DP_SBC_CH_MODE_* */
            uint8_t block_length;       /**< Samples per subband (4, 8, 12 or 16). */
            uint8_t subbands;
            uint8_t allocation_method; /**< A2DP_SBC_ALLOC_MTHD_* */
            uint8_t min_bitpool;
            uint8_t max_bitpool;
        } sbc;
        struct {
            uint8_t object_type;       /**< A2DP_AAC_OBJECT_* */
            uint8_t vbr;               /**< 1 for variable bitrate, 0 for constant bitrate. */
            uint32_t bitrate_bps;      /**< Negotiated AAC Bit Rate field. */
        } aac;
    } codec;
};

typedef void (*bt_a2dp_sink_config_cb_t)(struct bt_conn *conn,
                                       const struct bt_a2dp_sink_config *config);

/** Register one callback for accepted Sink SetConfiguration and Reconfigure.
 *
 *  The callback runs in the Bluetooth stack context after configuration
 *  is stored. The snapshot and connection are borrowed for the call.
 *  Register before negotiation to receive the first configuration.
 *  A new registration replaces the previous callback. NULL clears it.
 */
void bt_a2dp_sink_register_config_cb(bt_a2dp_sink_config_cb_t callback);

#if defined(BFLB_BREDR_PATCH_A2DP_DISCOVERY_CALLBACK)
typedef void (*bt_a2dp_discovery_cb_t)(struct bt_conn *conn,
				       uint16_t sep_count);
void bt_a2dp_discovery_cb_register(bt_a2dp_discovery_cb_t callback);
#endif

typedef struct{
    int (*write)(uint8_t *data,uint32_t size);
    int (*read)(uint8_t *data,uint32_t size);
    int (*start)(void);
    int (*stop)(void);
    int (*open)(int sample,int chl);
    int (*ioctl)(int cmd , void *arg);
    int (*close)(void);
}A2DP_PCM_PRCOESS;

void register_pcm(A2DP_PCM_PRCOESS *cb);

/** @brief A2DP structure */
struct bt_a2dp;

/**
 * Register one role after Bluetooth is ready, before establishing BR/EDR links.
 * Serialize registration with Bluetooth enable and disable on the application
 * control task. A failed registration can be retried. To change roles, stop
 * the stream and disconnect, then disable and re-enable Bluetooth.
 */
int bt_a2dp_register(enum ROLE_TYPE role);

#if defined(BFLB_BREDR_PATCH_DEINIT_CLEANUP)
void bt_a2dp_deinit(void);
#endif

void a2dp_cb_register(struct a2dp_callback *cb);

/** @brief A2DP Connect.
 *
 *  This function is to be called after the conn parameter is obtained by
 *  performing a GAP procedure. The API is to be used to establish A2DP
 *  connection between devices. The A2DP Source supports one session.
 *
 *  @param conn Pointer to bt_conn structure.
 *
 *  @return pointer to struct bt_a2dp in case of success or NULL in case
 *  of error.
 */
struct bt_a2dp *bt_a2dp_connect(struct bt_conn *conn);

/* Disconnect AVDTP signaling and media while keeping the BR/EDR ACL. */
int bt_a2dp_disconnect(struct bt_conn *conn);

#if BR_EDR_PTS_TEST
int bt_a2dp_sink_open_stream(struct bt_conn *conn);
int bt_a2dp_start_discovery(struct bt_conn *conn);
int bt_a2dp_get_cap(struct bt_conn *conn);
int bt_a2dp_set_conf(struct bt_conn *conn,uint8_t acp_seid);
int bt_a2dp_start_stream(struct bt_conn *conn);
int bt_a2dp_close_stream(struct bt_conn *conn);
int bt_a2dp_open_stream(struct bt_conn *conn);
int bt_a2dp_suspend_stream(struct bt_conn *conn);
int bt_a2dp_delay_report(struct bt_conn *conn);
#endif

/** @brief Endpoint Registration.
 *
 *  This function is used for registering the stream end points. The user has
 *  to take care of allocating the memory, the preset pointer and then pass the
 *  required arguments. Multiple codec SEPs may be registered for one role.
 *  A Sink accepts one configured media stream at a time.
 *
 *  @param endpoint Pointer to bt_a2dp_endpoint structure.
 *  @param media_type Media type that the Endpoint is.
 *  @param role Role of Endpoint.
 *
 *  @return 0 in case of success and error code in case of error.
 */
int bt_a2dp_register_endpoint(struct bt_a2dp_endpoint *endpoint,
			      uint8_t media_type, uint8_t role);

/** @brief SBC decode init.
 *
 *  @return 0 in case of success and error code in case of error.
 */
int a2dp_sbc_decode_init();

/** Statistics for one sink stream or one reporting interval.
 *  Sequence numbers are valid when packets is nonzero. Sequence gaps count
 *  skipped numbers at reception time, even if late packets arrive later.
 */
struct bt_a2dp_sink_stats {
    uint64_t payload_bytes;
    uint32_t duration_ms;
    uint32_t bitrate_kbps;
    uint32_t packets;
    uint32_t sequence_gaps;
    uint32_t duplicates;
    uint32_t out_of_order;
    uint32_t invalid_packets;
    uint32_t frames;
    uint32_t reassembled_frames;
    uint32_t dropped_frames;
    uint32_t write_errors;
    uint16_t first_sequence;
    uint16_t last_sequence;
    uint8_t codec;
    uint8_t streaming;      /**< 1 while streaming, 0 once stopped. */
};

/** Read the current stream or the last completed stream. Returns -ENODATA
 *  before the first successful Start. A completed stream stays frozen.
 */
int bt_a2dp_sink_get_stats(struct bt_a2dp_sink_stats *stats);

/** Called on the Bluetooth work queue. The snapshot is valid during the call. */
typedef void (*bt_a2dp_sink_stats_cb_t)(const struct bt_a2dp_sink_stats *stats);

/** Report interval statistics while streaming. The interval survives Suspend.
 *  Pass zero seconds to disable reporting. A nonzero interval requires a callback.
 */
int bt_a2dp_sink_set_stats_interval(uint32_t seconds, bt_a2dp_sink_stats_cb_t callback);

/** @brief SBC decode process.
 *
 *  @return 0 in case of success and error code in case of error.
 */
int a2dp_sbc_decode_process(uint8_t* media_data, uint16_t data_len);

void audio_run(void);
int bt_start_discovery(struct bt_conn *conn);
int bt_stream_resume(struct bt_conn *conn);
int bt_stream_suspend(struct bt_conn *conn);
/* Return the negotiated L2CAP TX MTU of the A2DP Source media channel.
 * Valid when A2DP is registered as Source and its media stream is established.
 */
int bt_a2dp_get_media_tx_mtu(struct bt_conn *conn, uint16_t *mtu);

/** @brief Submit 44.1 kHz, 16-bit stereo PCM to the built-in SBC encoder.
 *
 *  Supply PCM in 512-byte blocks. The encoder task consumes the buffer
 *  asynchronously, so it must remain valid until consumed.
 *
 *  @return Zero on successful submission, -ENOTCONN without a Source stream,
 *          or -ENOTSUP when the stream uses another codec.
 */
int bt_a2dp_send_media(const void *buf, uint32_t size);

/** @brief Supply the local AAC Source encoder's constant bitrate.
 *
 *  This optional weak hook is called by bt_a2dp_register(BT_A2DP_SOURCE).
 *  Return the 44.1 kHz stereo AAC-LC bitrate in bits/s, or zero for SBC only.
 */
uint32_t bt_a2dp_source_aac_bitrate(void);

/** @brief Register SBC and AAC Source endpoints.
 *  @param aac_bitrate_bps Nonzero 44.1 kHz stereo AAC-LC CBR in bits/s.
 *  @return Zero on success or a negative errno.
 */
int bt_a2dp_source_register_with_aac(uint32_t aac_bitrate_bps);

/** @brief Select AAC preference for the next locally initiated configuration. */
void bt_a2dp_source_prefer_aac(bool prefer);

/** @brief Get the AVDTP state of the Source media stream.
 *  @param conn Bluetooth connection with an AVDTP session.
 *  @param codec_id Optional output, written when a codec is configured.
 *  @return An AVDTP stream state, -EINPROGRESS while a procedure is pending,
 *          or a negative errno. A failed configuration or Open is reported
 *          after recovery and can be retried with bt_a2dp_source_open_media().
 */
int bt_a2dp_source_get_media_state(struct bt_conn *conn, uint8_t *codec_id);

/** @brief Check if a discovered peer endpoint supports local Source settings.
 *  @return 1 if compatible, 0 if incompatible, or -ENODATA before discovery.
 */
int bt_a2dp_source_peer_has_codec(struct bt_conn *conn, uint8_t codec);

/** @brief Close a paused media stream while retaining the AVDTP session. */
int bt_a2dp_source_close_media(struct bt_conn *conn);

/** @brief Configure and open media with a discovered peer endpoint.
 *  Call bt_stream_resume() after the stream reaches AVDTP_OPEN.
 */
int bt_a2dp_source_open_media(struct bt_conn *conn, uint8_t codec);

/** @brief Get the codec ID of the active stream used by Source media APIs. */
int bt_a2dp_source_get_codec(void);

/** @brief Send one encoded AAC-LC LATM AudioMuxElement.
 *
 *  Supply a complete 44.1 kHz stereo frame without a LOAS header. Call from
 *  one producer task. The buffer is borrowed for the duration of the call.
 *
 *  The call is paced at 1024 samples per frame. It returns -ENOTCONN if the
 *  Source media stream is unavailable, -ENOTSUP for a different codec,
 *  -ETIMEDOUT for a missed deadline, or -ENOMEM for TX buffer pressure.
 */
int bt_a2dp_source_send_aac(const void *buf, uint16_t size);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_BLUETOOTH_A2DP_H_ */
