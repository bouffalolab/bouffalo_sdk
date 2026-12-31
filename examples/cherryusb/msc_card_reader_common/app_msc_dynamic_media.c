/*
 * Copyright (c) 2022, sakumisu
 * Copyright (c) 2024, zhihong chen
 *
 * Copyright (c) 2026, Bouffalo Lab
 *
 * Application MSC class derived from CherryUSB. The CherryUSB repository
 * remains unchanged; BOT, media tracking and ping-pong buffers live here.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbd_core.h"
#include "app_media.h"
#include "app_msc_dynamic_media.h"
#include "usb_scsi.h"

#undef USB_DBG_TAG
#define USB_DBG_TAG "app_msc"
#include "usb_log.h"

#define MSD_OUT_EP_IDX 0
#define MSD_IN_EP_IDX  1

#define MSC_BUFFER_COUNT 2U

/* Application-owned BOT worker and DMA buffers; no CherryUSB MSC object
 * or storage thread is linked into these applications. */
#define CONFIG_APP_MSC_MAX_BUFSIZE (32U * 1024U)
#define CONFIG_APP_MSC_PRIO 15
#define CONFIG_APP_MSC_STACKSIZE 2048
#define CONFIG_APP_MSC_MANUFACTURER_STRING "Bouffalo"
#define CONFIG_APP_MSC_PRODUCT_STRING "SD Card Reader"
#define CONFIG_APP_MSC_VERSION_STRING "0.01"

enum msc_thread_event {
    MSC_THREAD_EVENT_READ_START = 1,
    MSC_THREAD_EVENT_WRITE_BUFFER_0,
    MSC_THREAD_EVENT_WRITE_BUFFER_1,
};

#define MSC_THREAD_EVENT_BITS 2U
#define MSC_THREAD_EVENT_MASK 3U
#define MSC_COMMAND_EPOCH_MASK 0x3fffffffU

/* Describe EndPoints configuration */
static struct usbd_endpoint mass_ep_data[CONFIG_USBDEV_MAX_BUS][2];

/* MSC Bulk-only Stage */
enum Stage {
    MSC_READ_CBW = 0, /* Command Block Wrapper */
    MSC_DATA_OUT = 1, /* Data Out Phase */
    MSC_DATA_IN = 2,  /* Data In Phase */
    MSC_SEND_CSW = 3, /* Command Status Wrapper */
    MSC_WAIT_CSW = 4, /* Command Status Wrapper */
    MSC_FAILED_DATA_IN = 5,
    MSC_DRAIN_DATA_OUT = 6,
};

enum msc_command_result {
    MSC_COMMAND_STARTED,
    MSC_COMMAND_FAILED,
    MSC_PROTOCOL_ERROR,
};

enum app_msc_media_result {
    APP_MSC_MEDIA_READY,
    APP_MSC_MEDIA_NOT_PRESENT,
    APP_MSC_MEDIA_NOT_READY,
    APP_MSC_MEDIA_CHANGED,
};

enum app_msc_bot_failure_action {
    APP_MSC_BOT_SEND_CSW,
    APP_MSC_BOT_SEND_ZLP,
    APP_MSC_BOT_DRAIN_OUT,
};

enum app_msc_bot_data_direction {
    APP_MSC_BOT_DATA_NONE,
    APP_MSC_BOT_DATA_IN,
    APP_MSC_BOT_DATA_OUT,
};

struct app_msc_media_tracker {
    struct app_msc_media_info info;
    bool initialized;
};

struct app_msc_write_pipeline {
    uint32_t total_length;
    /* Bytes already assigned to completed or currently active USB OUT. */
    uint32_t scheduled_length;
    /* Expected completion length for the currently active USB OUT. */
    uint32_t usb_length;
    uint8_t usb_buffer;
    bool usb_active;
};

/* Device data structure */
USB_NOCACHE_RAM_SECTION struct app_msc_priv {
    /* state of the bulk-only state machine */
    enum Stage stage;
    USB_MEM_ALIGNX struct CBW cbw;
    USB_MEM_ALIGNX struct CSW csw;

    uint8_t sKey; /* Sense key */
    uint8_t ASC;  /* Additional Sense Code */
    uint8_t ASQ;  /* Additional Sense Qualifier */
    uint32_t start_sector;
    uint32_t nsectors;
    uint32_t transfer_generation;
    uint32_t out_data_received;
    uint32_t drain_remaining;
    struct app_msc_media_tracker media;

    USB_MEM_ALIGNX uint8_t block_buffer[MSC_BUFFER_COUNT][CONFIG_APP_MSC_MAX_BUFSIZE];

    usb_osal_mq_t app_msc_mq;
    usb_osal_thread_t app_msc_thread;
    usb_osal_sem_t read_complete;
    volatile uint32_t command_epoch;
    bool worker_busy;
    bool cbw_pending;
    struct app_msc_write_pipeline write_pipeline;
    volatile uint32_t write_nbytes[MSC_BUFFER_COUNT];
} g_app_msc[CONFIG_USBDEV_MAX_BUS];

static void usbdev_msc_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV);

/* USB OUT ping-pong buffer accounting. */
static inline void app_msc_write_pipeline_start(
    struct app_msc_write_pipeline *pipeline, uint32_t total_length)
{
    pipeline->total_length = total_length;
    pipeline->scheduled_length = 0;
    pipeline->usb_length = 0;
    pipeline->usb_buffer = 0;
    pipeline->usb_active = false;
}

static inline uint32_t app_msc_write_pipeline_arm(
    struct app_msc_write_pipeline *pipeline, uint8_t buffer_index,
    uint32_t buffer_size)
{
    uint32_t remaining;

    if (pipeline->usb_active ||
        pipeline->scheduled_length >= pipeline->total_length) {
        return 0;
    }

    remaining = pipeline->total_length - pipeline->scheduled_length;
    pipeline->usb_buffer = buffer_index;
    pipeline->usb_active = true;
    remaining = remaining < buffer_size ? remaining : buffer_size;
    pipeline->usb_length = remaining;
    pipeline->scheduled_length += remaining;
    return remaining;
}

static inline bool app_msc_write_pipeline_complete(
    struct app_msc_write_pipeline *pipeline, uint32_t received_length,
    uint8_t *buffer_index)
{
    if (!pipeline->usb_active || received_length == 0 ||
        received_length != pipeline->usb_length) {
        return false;
    }

    pipeline->usb_active = false;
    *buffer_index = pipeline->usb_buffer;
    return true;
}

static inline bool app_msc_write_pipeline_has_more(
    const struct app_msc_write_pipeline *pipeline)
{
    return pipeline->scheduled_length < pipeline->total_length;
}

static inline void app_msc_write_pipeline_cancel_active(
    struct app_msc_write_pipeline *pipeline)
{
    if (!pipeline->usb_active) {
        return;
    }

    pipeline->scheduled_length -= pipeline->usb_length;
    pipeline->usb_length = 0;
    pipeline->usb_active = false;
}

static uint8_t *app_msc_get_buffer(uint8_t busid, uint8_t index)
{
    return g_app_msc[busid].block_buffer[index];
}

static void app_msc_reset_thread_events(uint8_t busid);

static int app_msc_post_event(uint8_t busid, enum msc_thread_event event)
{
    return usb_osal_mq_send(g_app_msc[busid].app_msc_mq,
                            (g_app_msc[busid].command_epoch <<
                             MSC_THREAD_EVENT_BITS) | event);
}

static void app_msc_start_cbw(uint8_t busid)
{
    /* A reset must not reuse a buffer still owned by the backend DMA. */
    g_app_msc[busid].cbw_pending = true;
    if (g_app_msc[busid].worker_busy) {
        return;
    }
    g_app_msc[busid].cbw_pending = false;
    usbd_ep_start_read(busid, mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr,
                       (uint8_t *)&g_app_msc[busid].cbw,
                       USB_SIZEOF_MSC_CBW);
}

static void app_msc_reset(uint8_t busid)
{
    g_app_msc[busid].stage = MSC_READ_CBW;
    g_app_msc[busid].command_epoch =
        (g_app_msc[busid].command_epoch + 1U) & MSC_COMMAND_EPOCH_MASK;
    g_app_msc[busid].cbw_pending = false;
    app_msc_reset_thread_events(busid);
    g_app_msc[busid].write_pipeline.usb_active = false;
    if (g_app_msc[busid].read_complete != NULL) {
        usb_osal_sem_give(g_app_msc[busid].read_complete);
    }
}

static void app_msc_reset_thread_events(uint8_t busid)
{
    uintptr_t event;

    if (g_app_msc[busid].app_msc_mq != NULL) {
        while (usb_osal_mq_recv(g_app_msc[busid].app_msc_mq, &event, 0) ==
               0) {
        }
    }
    /* Do not reset read_complete here: this function runs in the USB ISR.
     * xQueueReset is task-only, and would also discard a reset wakeup. */
}

static int msc_storage_class_interface_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    USB_LOG_DBG("MSC Class request: "
                "bRequest 0x%02x\r\n",
                setup->bRequest);

    switch (setup->bRequest) {
        case MSC_REQUEST_RESET:
            app_msc_reset(busid);
            app_msc_start_cbw(busid);
            break;

        case MSC_REQUEST_GET_MAX_LUN:
            (*data)[0] = 0U;
            *len = 1;
            break;

        default:
            return -1;
    }

    return 0;
}

void app_msc_notify_handler(uint8_t busid, uint8_t event, void *arg)
{
    (void)arg;

    switch (event) {
        case USBD_EVENT_INIT:
            g_app_msc[busid].app_msc_mq = usb_osal_mq_create(1);
            if (g_app_msc[busid].app_msc_mq == NULL) {
                USB_LOG_ERR("No memory to alloc for g_app_msc[busid].app_msc_mq\r\n");
            }
            g_app_msc[busid].read_complete = usb_osal_sem_create(0);
            if (g_app_msc[busid].read_complete == NULL) {
                USB_LOG_ERR("No memory to alloc for MSC read semaphore\r\n");
            }
            g_app_msc[busid].app_msc_thread = usb_osal_thread_create(
                "app_msc", CONFIG_APP_MSC_STACKSIZE, CONFIG_APP_MSC_PRIO,
                usbdev_msc_thread, (void *)(uintptr_t)busid);
            if (g_app_msc[busid].app_msc_thread == NULL) {
                USB_LOG_ERR("No memory to alloc for g_app_msc[busid].app_msc_thread\r\n");
            }
            break;
        case USBD_EVENT_DEINIT:
            if (g_app_msc[busid].app_msc_thread) {
                usb_osal_thread_delete(g_app_msc[busid].app_msc_thread);
                g_app_msc[busid].app_msc_thread = NULL;
            }
            if (g_app_msc[busid].read_complete) {
                usb_osal_sem_delete(g_app_msc[busid].read_complete);
                g_app_msc[busid].read_complete = NULL;
            }
            if (g_app_msc[busid].app_msc_mq) {
                usb_osal_mq_delete(g_app_msc[busid].app_msc_mq);
                g_app_msc[busid].app_msc_mq = NULL;
            }
            break;
        case USBD_EVENT_RESET:
            app_msc_reset(busid);
            break;
        case USBD_EVENT_CONFIGURED:
            app_msc_reset(busid);
            USB_LOG_DBG("Start reading cbw\r\n");
            app_msc_start_cbw(busid);
            break;

        default:
            break;
    }
}

static void app_msc_bot_abort(uint8_t busid)
{
    if ((g_app_msc[busid].cbw.bmFlags == 0) && (g_app_msc[busid].cbw.dDataLength != 0)) {
        usbd_ep_set_stall(busid, mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr);
    }
    usbd_ep_set_stall(busid, mass_ep_data[busid][MSD_IN_EP_IDX].ep_addr);
    usbd_ep_start_read(busid, mass_ep_data[busid][0].ep_addr, (uint8_t *)&g_app_msc[busid].cbw, USB_SIZEOF_MSC_CBW);
}

static void app_msc_send_csw(uint8_t busid, uint8_t CSW_Status)
{
    g_app_msc[busid].csw.dSignature = MSC_CSW_Signature;
    g_app_msc[busid].csw.bStatus = CSW_Status;

    /* updating the State Machine , so that we wait CSW when this
	 * transfer is complete, ie when we get a bulk in callback
	 */
    g_app_msc[busid].stage = MSC_WAIT_CSW;

    USB_LOG_DBG("Send csw\r\n");
    usbd_ep_start_write(busid, mass_ep_data[busid][MSD_IN_EP_IDX].ep_addr, (uint8_t *)&g_app_msc[busid].csw, sizeof(struct CSW));
}

static void app_msc_send_info(uint8_t busid, uint8_t *buffer, uint8_t size)
{
    size = MIN(size, g_app_msc[busid].cbw.dDataLength);

    /* updating the State Machine , so that we send CSW when this
	 * transfer is complete, ie when we get a bulk in callback
	 */
    g_app_msc[busid].stage = MSC_SEND_CSW;

    usbd_ep_start_write(busid, mass_ep_data[busid][MSD_IN_EP_IDX].ep_addr, buffer, size);

    g_app_msc[busid].csw.dDataResidue -= size;
    g_app_msc[busid].csw.bStatus = CSW_STATUS_CMD_PASSED;
}

/* Media status and BOT data phase checks. */
static struct app_msc_media_info app_msc_media_normalize(
    const struct app_msc_media_info *info, uint32_t max_buffer_size)
{
    struct app_msc_media_info normalized = *info;

    if (!normalized.present) {
        normalized.ready = false;
        normalized.write_protected = false;
        normalized.block_count = 0;
        normalized.block_size = 0;
        return normalized;
    }

    if (!normalized.ready || normalized.block_count == 0 ||
        normalized.block_size == 0 || max_buffer_size == 0 ||
        (max_buffer_size % normalized.block_size) != 0) {
        normalized.ready = false;
        normalized.block_count = 0;
        normalized.block_size = 0;
    }

    return normalized;
}

static enum app_msc_media_result app_msc_media_status(
    const struct app_msc_media_info *info)
{
    if (!info->present) {
        return APP_MSC_MEDIA_NOT_PRESENT;
    }
    if (!info->ready) {
        return APP_MSC_MEDIA_NOT_READY;
    }
    return APP_MSC_MEDIA_READY;
}

static void app_msc_media_tracker_init(struct app_msc_media_tracker *tracker,
                                 const struct app_msc_media_info *info,
                                 uint32_t max_buffer_size)
{
    tracker->info = app_msc_media_normalize(info, max_buffer_size);
    tracker->initialized = true;
}

static enum app_msc_media_result app_msc_media_tracker_update(
    struct app_msc_media_tracker *tracker,
    const struct app_msc_media_info *info,
    uint32_t max_buffer_size)
{
    struct app_msc_media_info normalized;
    bool generation_changed;

    normalized = app_msc_media_normalize(info, max_buffer_size);
    if (!tracker->initialized) {
        tracker->info = normalized;
        tracker->initialized = true;
        return app_msc_media_status(&tracker->info);
    }

    generation_changed = normalized.generation != tracker->info.generation;
    tracker->info = normalized;
    if (generation_changed) {
        return APP_MSC_MEDIA_CHANGED;
    }

    return app_msc_media_status(&tracker->info);
}

static enum app_msc_bot_failure_action app_msc_bot_failure_action(
    bool data_in, uint32_t data_length, uint32_t residue)
{
    if (data_length == 0 || residue == 0) {
        return APP_MSC_BOT_SEND_CSW;
    }
    if (data_in) {
        return APP_MSC_BOT_SEND_ZLP;
    }
    return APP_MSC_BOT_DRAIN_OUT;
}

static bool app_msc_bot_phase_valid(enum app_msc_bot_data_direction expected,
                              bool cbw_data_in, uint32_t data_length)
{
    switch (expected) {
        case APP_MSC_BOT_DATA_NONE:
            return data_length == 0;
        case APP_MSC_BOT_DATA_IN:
            return cbw_data_in && data_length != 0;
        case APP_MSC_BOT_DATA_OUT:
            return !cbw_data_in && data_length != 0;
        default:
            return false;
    }
}

static void app_msc_command_failed(uint8_t busid)
{
    enum app_msc_bot_failure_action action;
    uint32_t drain_len;

    action = app_msc_bot_failure_action(
        (g_app_msc[busid].cbw.bmFlags & 0x80U) != 0,
        g_app_msc[busid].cbw.dDataLength,
        g_app_msc[busid].csw.dDataResidue);

    if (action == APP_MSC_BOT_SEND_ZLP) {
        g_app_msc[busid].stage = MSC_FAILED_DATA_IN;
        usbd_ep_start_write(busid, mass_ep_data[busid][MSD_IN_EP_IDX].ep_addr, NULL, 0);
        return;
    }

    if (action == APP_MSC_BOT_DRAIN_OUT &&
        g_app_msc[busid].out_data_received < g_app_msc[busid].cbw.dDataLength) {
        if (g_app_msc[busid].write_pipeline.usb_active) {
            g_app_msc[busid].stage = MSC_DRAIN_DATA_OUT;
            return;
        }
        g_app_msc[busid].drain_remaining =
            g_app_msc[busid].cbw.dDataLength - g_app_msc[busid].out_data_received;
        drain_len = MIN(g_app_msc[busid].drain_remaining, CONFIG_APP_MSC_MAX_BUFSIZE);
        g_app_msc[busid].stage = MSC_DRAIN_DATA_OUT;
        usbd_ep_start_read(busid, mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr,
                           app_msc_get_buffer(busid, 0), drain_len);
        return;
    }

    app_msc_send_csw(busid, CSW_STATUS_CMD_FAILED);
}

static bool SCSI_processWriteDouble(uint8_t busid, uint8_t buffer_index,
                                    uint32_t nbytes, uint32_t epoch);
static bool SCSI_processReadDouble(uint8_t busid, uint32_t epoch);

/**
* @brief  SCSI_SetSenseData
*         Load the last error code in the error list
* @param  sKey: Sense Key
* @param  ASC: Additional Sense Code
* @retval none

*/
static void SCSI_SetSenseData(uint8_t busid, uint32_t KCQ)
{
    g_app_msc[busid].sKey = (uint8_t)(KCQ >> 16);
    g_app_msc[busid].ASC = (uint8_t)(KCQ >> 8);
    g_app_msc[busid].ASQ = (uint8_t)(KCQ);
}

static enum app_msc_media_result SCSI_refreshMedia(uint8_t busid)
{
    struct app_msc_media_tracker *media = &g_app_msc[busid].media;
    struct app_msc_media_info info;

    if (!app_media_get_info(&info)) {
        info = media->info;
        info.present = true;
        info.ready = false;
    }

    return app_msc_media_tracker_update(media, &info, CONFIG_APP_MSC_MAX_BUFSIZE);
}

static bool SCSI_checkMedia(uint8_t busid)
{
    enum app_msc_media_result result;

    result = SCSI_refreshMedia(busid);
    switch (result) {
        case APP_MSC_MEDIA_READY:
            return true;
        case APP_MSC_MEDIA_CHANGED:
            SCSI_SetSenseData(busid, SCSI_KCQUA_NOTREADYTOTRANSITION);
            break;
        case APP_MSC_MEDIA_NOT_PRESENT:
            SCSI_SetSenseData(busid, SCSI_KCQNR_MEDIANOTPRESENT);
            break;
        case APP_MSC_MEDIA_NOT_READY:
        default:
            SCSI_SetSenseData(busid, SCSI_KCQNR_CAUSENOTREPORTABLE);
            break;
    }
    return false;
}

static bool SCSI_checkTransferMedia(uint8_t busid)
{
    if (!SCSI_checkMedia(busid)) {
        return false;
    }
    if (g_app_msc[busid].media.info.generation !=
        g_app_msc[busid].transfer_generation) {
        SCSI_SetSenseData(busid, SCSI_KCQUA_NOTREADYTOTRANSITION);
        return false;
    }
    return true;
}

static bool SCSI_isReadonly(uint8_t busid)
{
    return g_app_msc[busid].media.info.write_protected;
}

static bool SCSI_expectedDataDirection(
    uint8_t command, enum app_msc_bot_data_direction *direction)
{
    switch (command) {
        case SCSI_CMD_TESTUNITREADY:
        case SCSI_CMD_STARTSTOPUNIT:
        case SCSI_CMD_PREVENTMEDIAREMOVAL:
        case SCSI_CMD_SYNCHCACHE10:
            *direction = APP_MSC_BOT_DATA_NONE;
            return true;
        case SCSI_CMD_REQUESTSENSE:
        case SCSI_CMD_INQUIRY:
        case SCSI_CMD_MODESENSE6:
        case SCSI_CMD_MODESENSE10:
        case SCSI_CMD_READFORMATCAPACITIES:
        case SCSI_CMD_READCAPACITY10:
        case SCSI_CMD_READ10:
        case SCSI_CMD_READ12:
            *direction = APP_MSC_BOT_DATA_IN;
            return true;
        case SCSI_CMD_WRITE10:
        case SCSI_CMD_WRITE12:
            *direction = APP_MSC_BOT_DATA_OUT;
            return true;
        default:
            return false;
    }
}

/**
 * @brief SCSI Command list
 *
 */

static bool SCSI_testUnitReady(uint8_t busid, uint8_t **data, uint32_t *len)
{
    if (g_app_msc[busid].cbw.dDataLength != 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }
    if (!SCSI_checkMedia(busid)) {
        return false;
    }
    *data = NULL;
    *len = 0;
    return true;
}

static bool SCSI_requestSense(uint8_t busid, uint8_t **data, uint32_t *len)
{
    uint8_t data_len = SCSIRESP_FIXEDSENSEDATA_SIZEOF;
    if (g_app_msc[busid].cbw.dDataLength == 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }

    if (g_app_msc[busid].cbw.CB[4] < SCSIRESP_FIXEDSENSEDATA_SIZEOF) {
        data_len = g_app_msc[busid].cbw.CB[4];
    }

    uint8_t request_sense[SCSIRESP_FIXEDSENSEDATA_SIZEOF] = {
        0x70,
        0x00,
        0x00, /* Sense Key */
        0x00,
        0x00,
        0x00,
        0x00,
        SCSIRESP_FIXEDSENSEDATA_SIZEOF - 8,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00, /* Additional Sense Code */
        0x00, /* Additional Sense Request */
        0x00,
        0x00,
        0x00,
        0x00,
    };

    request_sense[2] = g_app_msc[busid].sKey;
    request_sense[12] = g_app_msc[busid].ASC;
    request_sense[13] = g_app_msc[busid].ASQ;

    memcpy(*data, (uint8_t *)request_sense, data_len);
    *len = data_len;
    SCSI_SetSenseData(busid, SCSI_KCQ_NOSENSE);
    return true;
}

static bool SCSI_inquiry(uint8_t busid, uint8_t **data, uint32_t *len)
{
    uint8_t data_len = SCSIRESP_INQUIRY_SIZEOF;

    uint8_t inquiry00[6] = {
        0x00,
        0x00,
        0x00,
        (0x06 - 4U),
        0x00,
        0x80
    };

    /* USB Mass storage VPD Page 0x80 Inquiry Data for Unit Serial Number */
    uint8_t inquiry80[8] = {
        0x00,
        0x80,
        0x00,
        (0x08 - 4U),
        0x20, /* Put Product Serial number */
        0x20,
        0x20,
        0x20
    };

    uint8_t inquiry[SCSIRESP_INQUIRY_SIZEOF] = {
        /* 36 */

        /* LUN 0 */
        0x00,
        0x80,
        0x02,
        0x02,
        (SCSIRESP_INQUIRY_SIZEOF - 5),
        0x00,
        0x00,
        0x00,
        ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', /* Manufacturer : 8 bytes */
        ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', /* Product      : 16 Bytes */
        ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
        ' ', ' ', ' ', ' ' /* Version      : 4 Bytes */
    };

    memcpy(&inquiry[8], CONFIG_APP_MSC_MANUFACTURER_STRING, strlen(CONFIG_APP_MSC_MANUFACTURER_STRING));
    memcpy(&inquiry[16], CONFIG_APP_MSC_PRODUCT_STRING, strlen(CONFIG_APP_MSC_PRODUCT_STRING));
    memcpy(&inquiry[32], CONFIG_APP_MSC_VERSION_STRING, strlen(CONFIG_APP_MSC_VERSION_STRING));

    if (g_app_msc[busid].cbw.dDataLength == 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }

    if ((g_app_msc[busid].cbw.CB[1] & 0x01U) != 0U) { /* Evpd is set */
        if (g_app_msc[busid].cbw.CB[2] == 0U) {       /* Request for Supported Vital Product Data Pages*/
            data_len = 0x06;
            memcpy(*data, (uint8_t *)inquiry00, data_len);
        } else if (g_app_msc[busid].cbw.CB[2] == 0x80U) { /* Request for VPD page 0x80 Unit Serial Number */
            data_len = 0x08;
            memcpy(*data, (uint8_t *)inquiry80, data_len);
        } else { /* Request Not supported */
            SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDFIELDINCBA);
            return false;
        }
    } else {
        if (g_app_msc[busid].cbw.CB[4] < SCSIRESP_INQUIRY_SIZEOF) {
            data_len = g_app_msc[busid].cbw.CB[4];
        }
        memcpy(*data, (uint8_t *)inquiry, data_len);
    }

    *len = data_len;
    return true;
}

static bool SCSI_modeSense6(uint8_t busid, uint8_t **data, uint32_t *len)
{
    uint8_t data_len = 4;
    if (g_app_msc[busid].cbw.dDataLength == 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }
    if (!SCSI_checkMedia(busid)) {
        return false;
    }
    if (g_app_msc[busid].cbw.CB[4] < SCSIRESP_MODEPARAMETERHDR6_SIZEOF) {
        data_len = g_app_msc[busid].cbw.CB[4];
    }

    uint8_t sense6[SCSIRESP_MODEPARAMETERHDR6_SIZEOF] = { 0x03, 0x00, 0x00, 0x00 };

    if (SCSI_isReadonly(busid)) {
        sense6[2] = 0x80;
    }
    memcpy(*data, (uint8_t *)sense6, data_len);
    *len = data_len;
    return true;
}

static bool SCSI_modeSense10(uint8_t busid, uint8_t **data, uint32_t *len)
{
    uint8_t data_len = 27;
    if (g_app_msc[busid].cbw.dDataLength == 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }
    if (!SCSI_checkMedia(busid)) {
        return false;
    }

    if (g_app_msc[busid].cbw.CB[8] < 27) {
        data_len = g_app_msc[busid].cbw.CB[8];
    }

    uint8_t sense10[27] = {
        0x00,
        0x26,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x08,
        0x12,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00
    };

    if (SCSI_isReadonly(busid)) {
        sense10[3] = 0x80;
    }

    memcpy(*data, (uint8_t *)sense10, data_len);
    *len = data_len;
    return true;
}

static bool SCSI_readFormatCapacity(uint8_t busid, uint8_t **data, uint32_t *len)
{
    if (g_app_msc[busid].cbw.dDataLength == 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }
    if (!SCSI_checkMedia(busid)) {
        return false;
    }
    memset(*data, 0, SCSIRESP_READFORMATCAPACITIES_SIZEOF);
    (*data)[3] = 8U; /* Capacity list length */
    SET_BE32(&(*data)[4], g_app_msc[busid].media.info.block_count);
    (*data)[8] = 0x02; /* Formatted media */
    SET_BE16(&(*data)[10], g_app_msc[busid].media.info.block_size);
    *len = SCSIRESP_READFORMATCAPACITIES_SIZEOF;
    return true;
}

static bool SCSI_readCapacity10(uint8_t busid, uint8_t **data, uint32_t *len)
{
    if (g_app_msc[busid].cbw.dDataLength == 0U) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return false;
    }
    if (!SCSI_checkMedia(busid)) {
        return false;
    }

    SET_BE32(*data, g_app_msc[busid].media.info.block_count - 1U);
    SET_BE32(&(*data)[4], g_app_msc[busid].media.info.block_size);
    *len = SCSIRESP_READCAPACITY10_SIZEOF;
    return true;
}

static int SCSI_startWriteOutDouble(uint8_t busid, uint8_t buffer_index,
                                    uint32_t epoch)
{
    uint32_t data_len;
    size_t flags;
    int ret;

    flags = usb_osal_enter_critical_section();
    if (g_app_msc[busid].stage != MSC_DATA_OUT ||
        g_app_msc[busid].command_epoch != epoch) {
        usb_osal_leave_critical_section(flags);
        return -1;
    }

    data_len = app_msc_write_pipeline_arm(
        &g_app_msc[busid].write_pipeline, buffer_index,
        CONFIG_APP_MSC_MAX_BUFSIZE);
    if (data_len == 0) {
        usb_osal_leave_critical_section(flags);
        return -1;
    }
    ret = usbd_ep_start_read(
        busid, mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr,
        app_msc_get_buffer(busid, buffer_index), data_len);
    if (ret < 0) {
        app_msc_write_pipeline_cancel_active(
            &g_app_msc[busid].write_pipeline);
    }
    usb_osal_leave_critical_section(flags);
    return ret;
}

/* READ/WRITE(10) and (12) differ only in how the block count is encoded. */
static bool SCSI_startTransfer(uint8_t busid, bool write, bool cdb12)
{
    struct app_msc_priv *msc = &g_app_msc[busid];
    uint32_t block_size;
    uint32_t block_count;

    if (!SCSI_checkMedia(busid)) {
        return false;
    }
    if (write && SCSI_isReadonly(busid)) {
        SCSI_SetSenseData(busid, SCSI_KCQWP_COMMANDNOTALLOWED);
        return false;
    }

    block_size = msc->media.info.block_size;
    block_count = msc->media.info.block_count;
    msc->start_sector = GET_BE32(&msc->cbw.CB[2]);
    msc->nsectors = cdb12 ? GET_BE32(&msc->cbw.CB[6])
                          : (uint32_t)GET_BE16(&msc->cbw.CB[7]);
    if (msc->start_sector > block_count ||
        msc->nsectors > block_count - msc->start_sector) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_LBAOUTOFRANGE);
        return false;
    }

    if ((msc->cbw.dDataLength % block_size) != 0 ||
        (msc->cbw.dDataLength / block_size) != msc->nsectors) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDFIELDINCBA);
        return false;
    }

    msc->transfer_generation = msc->media.info.generation;
    if (write) {
        msc->stage = MSC_DATA_OUT;
        app_msc_write_pipeline_start(&msc->write_pipeline,
                                     msc->cbw.dDataLength);
        return SCSI_startWriteOutDouble(busid, 0, msc->command_epoch) >= 0;
    }

    msc->stage = MSC_DATA_IN;
    app_msc_post_event(busid, MSC_THREAD_EVENT_READ_START);
    return true;
}

static bool SCSI_readChunk(uint8_t busid, uint8_t *buffer,
                           uint32_t transfer_len)
{
    int ret;
    uint32_t epoch = g_app_msc[busid].command_epoch;
    USB_LOG_DBG("read lba:%d\r\n", g_app_msc[busid].start_sector);

    if (!SCSI_checkTransferMedia(busid)) {
        return false;
    }

    ret = app_media_read(g_app_msc[busid].transfer_generation,
                        g_app_msc[busid].start_sector, buffer, transfer_len);
    if (g_app_msc[busid].command_epoch != epoch) {
        return false;
    }
    if (ret != 0) {
        USB_LOG_ERR("SD read failed: tag=%lu lba=%lu len=%lu ret=%d\r\n",
                    (unsigned long)g_app_msc[busid].cbw.dTag,
                    (unsigned long)g_app_msc[busid].start_sector,
                    (unsigned long)transfer_len, ret);
        if (SCSI_checkTransferMedia(busid)) {
            SCSI_SetSenseData(busid, SCSI_KCQHE_UREINRESERVEDAREA);
        }
        return false;
    }
    if (!SCSI_checkTransferMedia(busid)) {
        return false;
    }

    return true;
}

static void SCSI_commitChunk(uint8_t busid, uint32_t transfer_len)
{
    uint32_t blocks = transfer_len / g_app_msc[busid].media.info.block_size;

    g_app_msc[busid].start_sector += blocks;
    g_app_msc[busid].nsectors -= blocks;
    g_app_msc[busid].csw.dDataResidue -= transfer_len;
}

static bool SCSI_processReadDouble(uint8_t busid, uint32_t epoch)
{
    uint8_t buffer_index = 0;
    uint32_t transfer_len;
    uint32_t transfer_blocks;
    bool usb_active = false;
    bool last_chunk;
    bool read_ok;
    size_t flags;
    int ret;

    if (g_app_msc[busid].read_complete == NULL) {
        return false;
    }
    usb_osal_sem_reset(g_app_msc[busid].read_complete);

    /* Fill the alternate buffer while USB sends the previous buffer. */
    while (g_app_msc[busid].command_epoch == epoch &&
           g_app_msc[busid].stage == MSC_DATA_IN) {
        transfer_len = MIN(
            g_app_msc[busid].nsectors *
                g_app_msc[busid].media.info.block_size,
            CONFIG_APP_MSC_MAX_BUFSIZE);

        read_ok = SCSI_readChunk(busid,
                                 app_msc_get_buffer(busid, buffer_index),
                                 transfer_len);
        if (g_app_msc[busid].command_epoch != epoch) {
            return true;
        }
        if (!read_ok) {
            if (usb_active) {
                usb_osal_sem_take(g_app_msc[busid].read_complete,
                                  USB_OSAL_WAITING_FOREVER);
                if (g_app_msc[busid].command_epoch != epoch ||
                    g_app_msc[busid].stage != MSC_DATA_IN) {
                    return true;
                }
            }
            return false;
        }
        if (g_app_msc[busid].stage != MSC_DATA_IN) {
            return true;
        }

        if (usb_active) {
            ret = usb_osal_sem_take(g_app_msc[busid].read_complete,
                                    USB_OSAL_WAITING_FOREVER);
            usb_active = false;
            if (g_app_msc[busid].command_epoch != epoch ||
                g_app_msc[busid].stage != MSC_DATA_IN) {
                return true;
            }
            if (ret < 0 || !SCSI_checkTransferMedia(busid)) {
                return false;
            }
        }

        flags = usb_osal_enter_critical_section();
        if (g_app_msc[busid].command_epoch != epoch ||
            g_app_msc[busid].stage != MSC_DATA_IN) {
            usb_osal_leave_critical_section(flags);
            return true;
        }
        transfer_blocks = transfer_len / g_app_msc[busid].media.info.block_size;
        SCSI_commitChunk(busid, transfer_len);
        last_chunk = g_app_msc[busid].nsectors == 0;
        if (last_chunk) {
            g_app_msc[busid].stage = MSC_SEND_CSW;
        }

        ret = usbd_ep_start_write(
            busid, mass_ep_data[busid][MSD_IN_EP_IDX].ep_addr,
            app_msc_get_buffer(busid, buffer_index), transfer_len);
        if (ret < 0) {
            g_app_msc[busid].start_sector -= transfer_blocks;
            g_app_msc[busid].nsectors += transfer_blocks;
            g_app_msc[busid].csw.dDataResidue += transfer_len;
            g_app_msc[busid].stage = MSC_DATA_IN;
            SCSI_SetSenseData(busid, SCSI_KCQHE_UREINRESERVEDAREA);
            usb_osal_leave_critical_section(flags);
            return false;
        }
        usb_osal_leave_critical_section(flags);
        /* Completion may already have sent CSW and decoded the next CBW.
         * Never infer completion of this command from the shared stage. */
        if (last_chunk) {
            return true;
        }

        usb_active = true;
        buffer_index ^= 1U;
    }

    return true;
}

static bool SCSI_processWriteDouble(uint8_t busid, uint8_t buffer_index,
                                    uint32_t nbytes, uint32_t epoch)
{
    size_t flags;
    int ret;

    USB_LOG_DBG("write lba:%d\r\n", g_app_msc[busid].start_sector);

    if (g_app_msc[busid].command_epoch != epoch ||
        g_app_msc[busid].stage != MSC_DATA_OUT) {
        return true;
    }
    if (!SCSI_checkTransferMedia(busid)) {
        return false;
    }
    if (nbytes == 0 ||
        (nbytes % g_app_msc[busid].media.info.block_size) != 0) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDFIELDINCBA);
        return false;
    }

    /* Arm USB OUT first so it can run while the backend writes this buffer. */
    if (app_msc_write_pipeline_has_more(
            &g_app_msc[busid].write_pipeline) &&
        SCSI_startWriteOutDouble(busid, buffer_index ^ 1U, epoch) < 0) {
        if (g_app_msc[busid].command_epoch != epoch) {
            return true;
        }
        SCSI_SetSenseData(busid, SCSI_KCQHE_WRITEFAULT);
        return false;
    }

    ret = app_media_write(g_app_msc[busid].transfer_generation,
                         g_app_msc[busid].start_sector,
                         app_msc_get_buffer(busid, buffer_index), nbytes);
    if (g_app_msc[busid].command_epoch != epoch) {
        return true;
    }
    if (ret != 0) {
        USB_LOG_ERR("SD write failed: tag=%lu lba=%lu len=%lu ret=%d\r\n",
                    (unsigned long)g_app_msc[busid].cbw.dTag,
                    (unsigned long)g_app_msc[busid].start_sector,
                    (unsigned long)nbytes, ret);
        if (SCSI_checkTransferMedia(busid)) {
            SCSI_SetSenseData(busid, SCSI_KCQHE_WRITEFAULT);
        }
        return false;
    }
    if (g_app_msc[busid].stage != MSC_DATA_OUT) {
        return true;
    }
    if (!SCSI_checkTransferMedia(busid)) {
        return false;
    }

    flags = usb_osal_enter_critical_section();
    if (g_app_msc[busid].command_epoch != epoch ||
        g_app_msc[busid].stage != MSC_DATA_OUT) {
        usb_osal_leave_critical_section(flags);
        return true;
    }
    SCSI_commitChunk(busid, nbytes);

    if (g_app_msc[busid].nsectors == 0) {
        app_msc_send_csw(busid, CSW_STATUS_CMD_PASSED);
    }
    usb_osal_leave_critical_section(flags);

    return true;
}

static enum msc_command_result SCSI_CBWDecode(uint8_t busid, uint32_t nbytes)
{
    uint8_t *buf2send = app_msc_get_buffer(busid, 0);
    uint32_t len2send = 0;
    bool ret = false;
    bool direction_known;
    enum app_msc_bot_data_direction expected_direction;

    if (nbytes != sizeof(struct CBW)) {
        USB_LOG_ERR("size != sizeof(cbw)\r\n");
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return MSC_PROTOCOL_ERROR;
    }

    g_app_msc[busid].csw.dTag = g_app_msc[busid].cbw.dTag;
    g_app_msc[busid].csw.dDataResidue = g_app_msc[busid].cbw.dDataLength;

    g_app_msc[busid].out_data_received = 0;
    g_app_msc[busid].drain_remaining = 0;
    g_app_msc[busid].command_epoch =
        (g_app_msc[busid].command_epoch + 1U) & MSC_COMMAND_EPOCH_MASK;
    app_msc_reset_thread_events(busid);

    if ((g_app_msc[busid].cbw.dSignature != MSC_CBW_Signature) ||
        (g_app_msc[busid].cbw.bCBLength < 1) ||
        (g_app_msc[busid].cbw.bCBLength > 16) ||
        (g_app_msc[busid].cbw.bLUN != 0U) ||
        ((g_app_msc[busid].cbw.bmFlags & 0x7fU) != 0)) {
        SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
        return MSC_PROTOCOL_ERROR;
    } else {
        direction_known = SCSI_expectedDataDirection(
            g_app_msc[busid].cbw.CB[0], &expected_direction);
        if (direction_known &&
            !app_msc_bot_phase_valid(
                expected_direction,
                (g_app_msc[busid].cbw.bmFlags & 0x80U) != 0,
                g_app_msc[busid].cbw.dDataLength)) {
            SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
            return MSC_PROTOCOL_ERROR;
        }

        USB_LOG_DBG("Decode CB:0x%02x\r\n", g_app_msc[busid].cbw.CB[0]);
        switch (g_app_msc[busid].cbw.CB[0]) {
            case SCSI_CMD_TESTUNITREADY:
                ret = SCSI_testUnitReady(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_REQUESTSENSE:
                ret = SCSI_requestSense(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_INQUIRY:
                ret = SCSI_inquiry(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_STARTSTOPUNIT:
            case SCSI_CMD_PREVENTMEDIAREMOVAL:
                /* Removable media is managed by the SD monitor. */
                ret = true;
                break;
            case SCSI_CMD_MODESENSE6:
                ret = SCSI_modeSense6(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_MODESENSE10:
                ret = SCSI_modeSense10(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_READFORMATCAPACITIES:
                ret = SCSI_readFormatCapacity(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_READCAPACITY10:
                ret = SCSI_readCapacity10(busid, &buf2send, &len2send);
                break;
            case SCSI_CMD_READ10:
            case SCSI_CMD_READ12:
                ret = SCSI_startTransfer(busid, false,
                                         g_app_msc[busid].cbw.CB[0] == SCSI_CMD_READ12);
                break;
            case SCSI_CMD_WRITE10:
            case SCSI_CMD_WRITE12:
                ret = SCSI_startTransfer(busid, true,
                                         g_app_msc[busid].cbw.CB[0] == SCSI_CMD_WRITE12);
                break;
            case SCSI_CMD_VERIFY10:
                SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
                ret = false;
                break;
            case SCSI_CMD_SYNCHCACHE10:
                if (g_app_msc[busid].cbw.dDataLength != 0U) {
                    SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
                    ret = false;
                } else {
                    ret = SCSI_checkMedia(busid);
                }
                break;
            default:
                SCSI_SetSenseData(busid, SCSI_KCQIR_INVALIDCOMMAND);
                ret = false;
                break;
        }
    }
    if (!ret) {
        return MSC_COMMAND_FAILED;
    }

    if (g_app_msc[busid].stage == MSC_READ_CBW) {
        if (len2send) {
            USB_LOG_DBG("Send info len: %d\r\n", len2send);
            app_msc_send_info(busid, buf2send, len2send);
        } else {
            app_msc_send_csw(busid, CSW_STATUS_CMD_PASSED);
        }
    }
    return MSC_COMMAND_STARTED;
}

void app_msc_bulk_out(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    enum msc_command_result result;
    uint32_t drain_len;

    (void)ep;

    switch (g_app_msc[busid].stage) {
        case MSC_READ_CBW:
            result = SCSI_CBWDecode(busid, nbytes);
            if (result == MSC_PROTOCOL_ERROR) {
                USB_LOG_ERR("Command: 0x%02x decode err\r\n", g_app_msc[busid].cbw.CB[0]);
                app_msc_bot_abort(busid);
                return;
            }
            if (result == MSC_COMMAND_FAILED) {
                app_msc_command_failed(busid);
            }
            break;
        case MSC_DATA_OUT:
            if (nbytes >
                (g_app_msc[busid].cbw.dDataLength - g_app_msc[busid].out_data_received)) {
                app_msc_bot_abort(busid);
                return;
            }
            g_app_msc[busid].out_data_received += nbytes;
            switch (g_app_msc[busid].cbw.CB[0]) {
                case SCSI_CMD_WRITE10:
                case SCSI_CMD_WRITE12:
                    uint8_t buffer_index;

                    if (!app_msc_write_pipeline_complete(
                            &g_app_msc[busid].write_pipeline, nbytes,
                            &buffer_index)) {
                        app_msc_bot_abort(busid);
                        return;
                    }
                    g_app_msc[busid].write_nbytes[buffer_index] = nbytes;
                    if (app_msc_post_event(
                            busid,
                            buffer_index == 0U
                                ? MSC_THREAD_EVENT_WRITE_BUFFER_0
                                : MSC_THREAD_EVENT_WRITE_BUFFER_1) < 0) {
                        app_msc_bot_abort(busid);
                    }
                    break;
                default:
                    break;
            }
            break;
        case MSC_DRAIN_DATA_OUT:
            g_app_msc[busid].write_pipeline.usb_active = false;
            if (nbytes >
                (g_app_msc[busid].cbw.dDataLength -
                 g_app_msc[busid].out_data_received)) {
                app_msc_bot_abort(busid);
                return;
            }
            g_app_msc[busid].out_data_received += nbytes;
            g_app_msc[busid].drain_remaining =
                g_app_msc[busid].cbw.dDataLength -
                g_app_msc[busid].out_data_received;
            if (g_app_msc[busid].drain_remaining == 0) {
                app_msc_send_csw(busid, CSW_STATUS_CMD_FAILED);
            } else {
                drain_len = MIN(g_app_msc[busid].drain_remaining,
                                CONFIG_APP_MSC_MAX_BUFSIZE);
                usbd_ep_start_read(busid, mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr,
                                   app_msc_get_buffer(busid, 0), drain_len);
            }
            break;
        default:
            break;
    }
}

void app_msc_bulk_in(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)ep;
    (void)nbytes;

    switch (g_app_msc[busid].stage) {
        case MSC_DATA_IN:
            switch (g_app_msc[busid].cbw.CB[0]) {
                case SCSI_CMD_READ10:
                case SCSI_CMD_READ12:
                    usb_osal_sem_give(g_app_msc[busid].read_complete);
                    break;
                default:
                    break;
            }
            break;
        /*the device has to send a CSW*/
        case MSC_SEND_CSW:
            app_msc_send_csw(busid, CSW_STATUS_CMD_PASSED);
            break;

        case MSC_FAILED_DATA_IN:
            app_msc_send_csw(busid, CSW_STATUS_CMD_FAILED);
            break;

        /*the host has received the CSW*/
        case MSC_WAIT_CSW:
            g_app_msc[busid].stage = MSC_READ_CBW;
            USB_LOG_DBG("Start reading cbw\r\n");
            usbd_ep_start_read(busid, mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr, (uint8_t *)&g_app_msc[busid].cbw, USB_SIZEOF_MSC_CBW);
            break;

        default:
            break;
    }
}

static void usbdev_msc_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    uintptr_t event;
    int ret;
    uint32_t epoch;
    size_t flags;
    bool success;
    uint8_t busid = (uint8_t)CONFIG_USB_OSAL_THREAD_GET_ARGV;

    while (1) {
        ret = usb_osal_mq_recv(g_app_msc[busid].app_msc_mq, (uintptr_t *)&event, USB_OSAL_WAITING_FOREVER);
        if (ret < 0) {
            continue;
        }
        epoch = (uint32_t)(event >> MSC_THREAD_EVENT_BITS);
        event &= MSC_THREAD_EVENT_MASK;
        flags = usb_osal_enter_critical_section();
        if (epoch != g_app_msc[busid].command_epoch) {
            usb_osal_leave_critical_section(flags);
            continue;
        }
        g_app_msc[busid].worker_busy = true;
        usb_osal_leave_critical_section(flags);
        success = true;
        if (event == MSC_THREAD_EVENT_READ_START) {
            success = SCSI_processReadDouble(busid, epoch);
        } else if (event == MSC_THREAD_EVENT_WRITE_BUFFER_0 ||
                   event == MSC_THREAD_EVENT_WRITE_BUFFER_1) {
            uint8_t buffer_index =
                event == MSC_THREAD_EVENT_WRITE_BUFFER_0 ? 0U : 1U;

            success = SCSI_processWriteDouble(
                    busid, buffer_index,
                    g_app_msc[busid].write_nbytes[buffer_index], epoch);
        }
        flags = usb_osal_enter_critical_section();
        if (!success && epoch == g_app_msc[busid].command_epoch) {
            app_msc_command_failed(busid);
        }
        g_app_msc[busid].worker_busy = false;
        if (g_app_msc[busid].cbw_pending) {
            app_msc_start_cbw(busid);
        }
        usb_osal_leave_critical_section(flags);
    }
}

struct usbd_interface *app_msc_init_intf(uint8_t busid, struct usbd_interface *intf, const uint8_t out_ep, const uint8_t in_ep)
{
    struct app_msc_media_info info = { 0 };

    intf->class_interface_handler = msc_storage_class_interface_request_handler;
    intf->class_endpoint_handler = NULL;
    intf->vendor_handler = NULL;
    intf->notify_handler = app_msc_notify_handler;

    mass_ep_data[busid][MSD_OUT_EP_IDX].ep_addr = out_ep;
    mass_ep_data[busid][MSD_OUT_EP_IDX].ep_cb = app_msc_bulk_out;
    mass_ep_data[busid][MSD_IN_EP_IDX].ep_addr = in_ep;
    mass_ep_data[busid][MSD_IN_EP_IDX].ep_cb = app_msc_bulk_in;

    usbd_add_endpoint(busid, &mass_ep_data[busid][MSD_OUT_EP_IDX]);
    usbd_add_endpoint(busid, &mass_ep_data[busid][MSD_IN_EP_IDX]);

    memset((uint8_t *)&g_app_msc[busid], 0, sizeof(struct app_msc_priv));

    app_media_get_info(&info);
    app_msc_media_tracker_init(&g_app_msc[busid].media, &info,
                               CONFIG_APP_MSC_MAX_BUFSIZE);

    return intf;
}

bool app_msc_is_idle(uint8_t busid)
{
    size_t flags;
    bool idle;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return false;
    }
    flags = usb_osal_enter_critical_section();
    idle = g_app_msc[busid].stage == MSC_READ_CBW &&
           !g_app_msc[busid].worker_busy && !g_app_msc[busid].cbw_pending;
    usb_osal_leave_critical_section(flags);
    return idle;
}
