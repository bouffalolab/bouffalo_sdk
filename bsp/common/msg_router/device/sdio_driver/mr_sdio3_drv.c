/**
 * @file mr_sdio3_drv.c
 * @brief SDIO3 driver wrapper implementation
 * @author mlwang
 * @date 2025-07-17
 */

#include "bflb_mtimer.h"
#include "bflb_gpio.h"
#include "bflb_irq.h"
#include "bflb_sdio3.h"

#if defined(BL616)
#include "bl616_glb.h"
#elif defined(BL616CL)
#include "bl616cl_glb.h"
#elif defined(BL602P)
#include "bl602p_glb.h"
#elif defined(BL618DG)
#include "bl618dg_glb.h"
#endif

#include "board.h"
#include "board_gpio.h"

#include "mr_frame_buff_ctrl.h"
#include "mr_msg_ctrl.h"

#define DBG_TAG "MR_SDIO3"
#include "log.h"

#define SDIO3_FN1_TEST_SIZE (512 * 3)
#define SDIO3_FN2_TEST_SIZE (512 * 3)

#ifndef SDIO3_FUNC_NUM_MAX
#define SDIO3_FUNC_NUM_MAX (1)
#endif

#define SDIO_TEST_FUNC_NUM (SDIO3_FUNC_NUM_MAX)

/*****************************************************************************
 * Macro Definitions
 *****************************************************************************/

/* #define SDIO3_DBG(a, ...) LOG_I(a, ##__VA_ARGS__) */
#define SDIO3_DBG(a, ...)

/** SDIO3 test size in bytes */
#define SDIO3_TEST_SIZE (512 * 3)

/*****************************************************************************
 * Global Variables
 *****************************************************************************/

/** Download push and completion counters */
static volatile uint32_t dnld_push_cnt, dnld_cpl_cnt;
/** Upload push and completion counters */
static volatile uint32_t upld_push_cnt, upld_cpl_cnt;
/** SDIO3 device handle */
static struct bflb_device_s *sdio3_hd;

static volatile bool sdio3_ready_flag = false;
static mr_msg_ctrl_priv_t *sdio3_msg_ctrl;

static struct bflb_sdio3_config_s sdio3_cfg = {
    .func_num = SDIO_TEST_FUNC_NUM,             /*!< function num: 1~2. */
    .ocr = 0xff0000,                            /*!< OCR, [14:0]:res, [23:15]:2.7v~3.6v */
    .cap_flag = SDIO3_CAP_FLAG_RD_WAIT,         /*!< capability flag */
    .func1_dnld_size_max = SDIO3_FN1_TEST_SIZE, /* dnld max size */
    .func2_dnld_size_max = SDIO3_FN2_TEST_SIZE, /* dnld max size */
};

/*****************************************************************************
 * Private Functions
 *****************************************************************************/

static void sdio3_irq_cb(void *arg, uint32_t irq_event, bflb_sdio3_trans_desc_t *trans_desc);

/**
 * @brief Prepare SDIO3 hardware resources
 * @retval None
 * @note Enables SDIO3 clock and configures board SDIO GPIO pins
 */
static void sdio3_hw_prepare(void)
{
#if defined(BL618DG)
    GLB_PER_Clock_UnGate(GLB_AHB_CLOCK_SDU);
#endif

    board_sdio_gpio_init();
}

/**
 * @brief Prepare SDIO3 driver for low power entry
 * @retval None
 * @note Marks SDIO3 not ready, disables IRQs, reports pending transfers as failed, then deinitializes SDIO3
 */
static void sdio3_lowpower_prepare(void)
{
    mr_msg_ctrl_priv_t *msg_ctrl = sdio3_msg_ctrl;
    mr_frame_elem_t *frame_elem;

    sdio3_ready_flag = false;

    if (sdio3_hd != NULL) {
        bflb_irq_disable(sdio3_hd->irq_num);
    }
    board_sdio_gpio_deinit();

    for (uint8_t func = 1; func <= SDIO_TEST_FUNC_NUM; func++) {
        bflb_sdio3_trans_desc_t trans_desc;

        while (bflb_sdio3_dnld_pop(sdio3_hd, &trans_desc, func) == 0) {
            frame_elem = (mr_frame_elem_t *)(trans_desc.user_arg);

            frame_elem->data_size = 0;
            mr_msg_dnld_recv_done_cb(msg_ctrl, frame_elem, false);
        }

        while (bflb_sdio3_upld_pop(sdio3_hd, &trans_desc, func) == 0) {
            frame_elem = (mr_frame_elem_t *)(trans_desc.user_arg);

            mr_msg_upld_send_done_cb(msg_ctrl, frame_elem, false);
        }
    }

    if (sdio3_hd != NULL) {
        bflb_sdio3_deinit(sdio3_hd);
    }
}

/**
 * @brief Restore SDIO3 driver after low power exit
 * @retval None
 * @note Reinitializes SDIO3 hardware, restores the IRQ callback, and advertises card/function readiness
 */
static void sdio3_lowpower_restore(void)
{
    if (sdio3_hd == NULL) {
        return;
    }

    sdio3_hw_prepare();
    bflb_sdio3_init(sdio3_hd, &sdio3_cfg);
    bflb_sdio3_irq_attach(sdio3_hd, sdio3_irq_cb, sdio3_msg_ctrl);

    /* card init ready */
    bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_INIT_READY, 0);
    /* card func ready */
    bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_SET_FUNC_CARD_READY, 1);
}

/**
 * @brief SDIO3 download completion interrupt callback
 * @param arg Callback argument
 * @param trans_desc Transaction descriptor
 * @param success Operation success flag
 * @retval None
 */
static void sdio3_dnld_irq_callback(void *arg, bflb_sdio3_trans_desc_t *trans_desc, bool success)
{
    if (arg == NULL || trans_desc == NULL) {
        return;
    }

    mr_msg_ctrl_priv_t *msg_ctrl = (mr_msg_ctrl_priv_t *)arg;
    mr_frame_elem_t *frame_elem = (mr_frame_elem_t *)(trans_desc->user_arg);

    frame_elem->data_size = trans_desc->data_len;
    mr_msg_dnld_recv_done_cb(msg_ctrl, frame_elem, success);

    dnld_cpl_cnt++;
}

/**
 * @brief SDIO3 upload completion interrupt callback
 * @param arg Callback argument
 * @param trans_desc Transaction descriptor
 * @param success Operation success flag
 * @retval None
 */
static void sdio3_upld_irq_callback(void *arg, bflb_sdio3_trans_desc_t *trans_desc, bool success)
{
    if (arg == NULL || trans_desc == NULL) {
        return;
    }

    mr_msg_ctrl_priv_t *msg_ctrl = (mr_msg_ctrl_priv_t *)arg;
    mr_frame_elem_t *frame_elem = (mr_frame_elem_t *)(trans_desc->user_arg);

    mr_msg_upld_send_done_cb(msg_ctrl, frame_elem, success);

    upld_cpl_cnt++;
}

/**
 * @brief SDIO3 soft reset interrupt callback
 * @param arg Callback argument
 * @retval None
 */
static void sdio3_reset_irq_callback(void *arg)
{
    LOG_W("\r\n***** sdio3 reset! *****\r\n");
    sdio3_lowpower_prepare();
    sdio3_lowpower_restore();
    mr_msg_host_reset_cb((mr_msg_ctrl_priv_t *)arg);
}

/**
 * @brief SDIO3 interrupt callback dispatcher
 * @param arg Callback argument
 * @param irq_event Interrupt event type
 * @param trans_desc Transaction descriptor
 * @retval None
 */
static void sdio3_irq_cb(void *arg, uint32_t irq_event, bflb_sdio3_trans_desc_t *trans_desc)
{
    switch (irq_event) {
        case SDIO3_IRQ_EVENT_DNLD_CPL:
            sdio3_dnld_irq_callback(arg, trans_desc, true);
            break;

        case SDIO3_IRQ_EVENT_UPLD_CPL:
            sdio3_upld_irq_callback(arg, trans_desc, true);
            break;

        case SDIO3_IRQ_EVENT_SOFT_RESET:
            sdio3_reset_irq_callback(arg);
            break;

        case SDIO3_IRQ_EVENT_ERR_CRC:
            LOG_E("sdio3 error: CRC ERROR!\r\n");
            sdio3_dnld_irq_callback(arg, trans_desc, false);
            break;
        case SDIO3_IRQ_EVENT_ERR_DNLD_ABORT:
            LOG_E("sdio3 error: DNLD_ABORT!\r\n");
            sdio3_dnld_irq_callback(arg, trans_desc, false);
            break;
        case SDIO3_IRQ_EVENT_ERR_UPLD_ABORT:
            LOG_E("sdio3 error: UPLD_ABORT!\r\n");
            sdio3_upld_irq_callback(arg, trans_desc, false);
            break;
        case SDIO3_IRQ_EVENT_ERR_UNKNOWN:
            LOG_E("sdio3 error: UNKNOW!\r\n");
            break;
        default:
            LOG_E("irq_event %d\r\n", irq_event);
            break;
    }
}

/**
 * @brief Initialize SDIO3 driver
 * @param msg_ctrl Pointer to message controller private structure
 * @retval 0 Success
 * @retval -1 Error
 */
static int sdio3_driver_init(mr_msg_ctrl_priv_t *msg_ctrl)
{
    LOG_I("sdio3_driver_init\r\n");

    sdio3_hw_prepare();

    /* Get SDIO3 device handle */
    sdio3_hd = bflb_device_get_by_name("sdio3");
    if (sdio3_hd == NULL) {
        LOG_E("get device failed\r\n");
        return -1;
    }

    sdio3_msg_ctrl = msg_ctrl;
    sdio3_ready_flag = false;

    /* Initialize SDIO3 */
    bflb_sdio3_init(sdio3_hd, &sdio3_cfg);
    /* Attach interrupt callback */
    bflb_sdio3_irq_attach(sdio3_hd, sdio3_irq_cb, msg_ctrl);

    /* card ready */
    bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_INIT_READY, 0);
    /* func ready */
    bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_SET_FUNC_CARD_READY, 1);

    LOG_I("sdio3 init done, max queue: %d, wait host ready...\r\n", SDIO3_FUNC_QUEUE_NUM_MAX);

    return 0;
}

/**
 * @brief Prepare SDIO driver for low power entry
 * @retval 0 Success
 * @retval -1 Driver is not initialized
 */
int mr_sdio_drv_lowpower_prepare(void)
{
    if (sdio3_hd == NULL || sdio3_msg_ctrl == NULL) {
        LOG_E("sdio3 prepare lowpower failed: driver is not initialized\r\n");
        return -1;
    }

    LOG_W("\r\n***** sdio3 prepare lowpower *****\r\n");
    sdio3_lowpower_prepare();

    return 0;
}

/**
 * @brief Restore SDIO driver after low power exit
 * @retval 0 Success
 * @retval -1 Driver is not initialized
 * @note Notifies the message controller to restart host synchronization after SDIO3 restore
 */
int mr_sdio_drv_lowpower_restore(void)
{
    if (sdio3_hd == NULL || sdio3_msg_ctrl == NULL) {
        LOG_E("sdio3 restore failed: driver is not initialized\r\n");
        return -1;
    }

    LOG_W("\r\n***** sdio3 restore request *****\r\n");
    sdio3_lowpower_restore();
    mr_msg_host_reset_cb(sdio3_msg_ctrl);

    return 0;
}

/**
 * @brief Check if SDIO3 is ready
 * @retval 0 SDIO3 is ready
 * @retval -1 SDIO3 is not ready
 */
static int sdio3_is_ready(void)
{
    if (bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_FUNC_HOST_READY, 1) == 0) {
        sdio3_ready_flag = false;
        return -1;
    }

    LOG_W("sdio3 host ready!\r\n");

    /* Display bus configuration */
    LOG_I("sdio3 bus width: %d\r\n", bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_BUS_WIDTH, 1));
    LOG_I("sdio3 block size: %d\r\n", bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_FUNC_BLK_SIZE, 1));
    LOG_I("sdio dnld max size %d\r\n", bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_DNLD_MAX_SIZE, 1));
    LOG_I("sdio upld max size %d\r\n", bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_UPLD_MAX_SIZE, 1));

    sdio3_ready_flag = true;
    return 0;
}

/**
 * @brief Check if SDIO3 download is busy
 * @retval 0 Download is not busy
 * @retval 1 Download is busy
 */
static int sdio3_dnld_is_busy(void)
{
    if (sdio3_ready_flag == false) {
        LOG_E("sdio3 not ready\r\n");
        return -1;
    }

    if (bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_DNLD_QUEUE_AVAILABLE, 1) > 0) {
        return 0;
    } else {
        return 1;
    }
}

/**
 * @brief Start SDIO3 download operation
 * @param frame_elem Frame element to download
 * @param arg User argument
 * @retval 0 Success
 * @retval -1 Error
 */
static int sdio3_dnld_start(mr_frame_elem_t *frame_elem)
{
    int ret;

    if (sdio3_ready_flag == false) {
        LOG_E("sdio3 not ready\r\n");
        return -1;
    }

    bflb_sdio3_trans_desc_t dnld_desc = {
        .func = 1,
        .buff = frame_elem->buff_addr,
        .buff_len = frame_elem->buff_size,
        .data_len = 0,
        .user_arg = frame_elem,
    };

    ret = bflb_sdio3_dnld_push(sdio3_hd, &dnld_desc);
    if (ret != 0) {
        LOG_E("sdio3 dnld push failed, ret: %d\r\n", ret);
        return ret;
    }

    dnld_push_cnt++;
    SDIO3_DBG("sdio3 dnld push, buff: %p, size: %d\r\n", frame_elem->buff_addr, frame_elem->data_size);

    return 0;
}

/**
 * @brief Check if SDIO3 upload is busy
 * @retval 0 Upload is not busy
 * @retval 1 Upload is busy
 */
static int sdio3_upld_is_busy(void)
{
    if (sdio3_ready_flag == false) {
        LOG_E("sdio3 not ready\r\n");
        return -1;
    }

    if (bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_UPLD_QUEUE_AVAILABLE, 1) > 0) {
        return 0;
    } else {
        return 1;
    }
}

/**
 * @brief Start SDIO3 upload operation
 * @param frame_elem Frame element to upload
 * @param arg User argument
 * @retval 0 Success
 * @retval -1 Error
 */
static int sdio3_upld_start(mr_frame_elem_t *frame_elem)
{
    int ret;
    uint16_t blk_size;

    if (sdio3_ready_flag == false) {
        LOG_E("sdio3 not ready\r\n");
        return -1;
    }

    bflb_sdio3_trans_desc_t upld_desc = {
        .func = 1,
        .buff = frame_elem->buff_addr,
        .buff_len = frame_elem->buff_size,
        .data_len = frame_elem->data_size,
        .user_arg = frame_elem,
    };

    blk_size = (uint16_t)bflb_sdio3_feature_control(sdio3_hd, SDIO3_CMD_GET_FUNC_BLK_SIZE, 1);
    if (blk_size == 0) {
        blk_size = 512; /* Default block size */
        LOG_E("sdio3 upld blk_size is 0, set to default 512\r\n");
    }

    if (upld_desc.data_len >= 64) {
        upld_desc.data_len = (upld_desc.data_len + blk_size - 1) & ~(blk_size - 1); /* Align up to blk_size */
        if (upld_desc.buff_len < upld_desc.data_len) {
            upld_desc.buff_len = upld_desc.data_len;
        }
    }

    ret = bflb_sdio3_upld_push(sdio3_hd, &upld_desc);
    if (ret != 0) {
        LOG_E("sdio3 upld push failed, ret: %d\r\n", ret);
        return ret;
    }

    upld_push_cnt++;
    SDIO3_DBG("sdio3 upld push, buff: %p, size: %d\r\n", frame_elem->buff_addr, frame_elem->data_size);

    return 0;
}

/* SDIO3 ops for message controller */
mr_msg_ctrl_ops_t msg_ctrl_sdio_ops = {
    .name = "SDIO3",
    .dev_init = sdio3_driver_init,
    .dev_deinit = NULL,
    .dev_is_ready = sdio3_is_ready,
    .dev_dnld_is_busy = sdio3_dnld_is_busy,
    .dev_upld_is_busy = sdio3_upld_is_busy,
    .dev_dnld_start = sdio3_dnld_start,
    .dev_upld_start = sdio3_upld_start,
};
