/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "app_sd_monitor.h"

#include "app_media.h"
#include "sd_backend.h"

#include "FreeRTOS.h"
#include "task.h"

#ifdef CONFIG_MSC_READER_DETECT_GPIO
#include "bflb_gpio.h"
#include "bflb_irq.h"
#if CONFIG_MSC_READER_CD_GPIO < 0 || CONFIG_MSC_READER_CD_GPIO >= GPIO_PIN_MAX
#error "Select a valid, wired CONFIG_MSC_READER_CD_GPIO"
#endif
#endif

#include <stddef.h>
#include <string.h>

#define DBG_TAG "MSC_SD"
#include "log.h"

#define APP_SD_MONITOR_TASK_STACK_SIZE 1024U
#define APP_SD_MONITOR_TASK_PRIORITY   (configMAX_PRIORITIES - 3)

enum sd_monitor_action {
    SD_MONITOR_ACTION_NONE = 0,
    SD_MONITOR_ACTION_INITIALIZE = (1U << 0),
    SD_MONITOR_ACTION_HEALTH_CHECK = (1U << 1),
    SD_MONITOR_ACTION_ATTACH = (1U << 2),
    SD_MONITOR_ACTION_DETACH = (1U << 3),
    SD_MONITOR_ACTION_DEINITIALIZE = (1U << 4),
};

struct sd_monitor_state {
    enum sd_monitor_card_state card_state;
    uint8_t failure_count;
};

struct sd_monitor_controller_ops {
    int (*initialize)(void *context);
    int (*attach)(void *context, uint32_t *generation);
    int (*health_check)(void *context, uint32_t generation);
    void (*detach)(void *context);
    void (*deinitialize)(void *context);
};

struct sd_monitor_controller {
    struct sd_monitor_state state;
    const struct sd_monitor_controller_ops *ops;
    void *context;
    uint32_t generation;
};

struct app_sd_monitor_context {
    struct sd_backend backend;
};

static struct app_sd_monitor_context monitor_context;
static struct sd_monitor_controller monitor_controller;
static struct app_sd_monitor_status published_status;
static bool monitor_initialized;
static TaskHandle_t monitor_task_handle;

#ifdef CONFIG_MSC_READER_DETECT_GPIO
static struct bflb_device_s *cd_gpio;

static void app_sd_cd_isr(uint8_t pin)
{
    BaseType_t woken = pdFALSE;

    (void)pin;
    vTaskNotifyGiveFromISR(monitor_task_handle, &woken);
    portYIELD_FROM_ISR(woken);
}

static bool app_sd_cd_present(void)
{
    bool high = bflb_gpio_read(cd_gpio, CONFIG_MSC_READER_CD_GPIO);

#ifdef CONFIG_MSC_READER_CD_ACTIVE_LOW
    return !high;
#else
    return high;
#endif
}

static void app_sd_cd_debounce(void)
{
    /* Restart the settling interval for every edge, including bounce that
     * occurs while the task is doing SD I/O. */
    while (ulTaskNotifyTake(pdTRUE,
             pdMS_TO_TICKS(CONFIG_MSC_READER_CD_DEBOUNCE_MS)) != 0U) {
    }
}
#endif

/* Card-detect state transitions and backend actions. */
static void sd_monitor_state_init(struct sd_monitor_state *state)
{
    if (state == NULL) {
        return;
    }

    state->card_state = SD_MONITOR_CARD_ABSENT;
    state->failure_count = 0;
}

static enum sd_monitor_action sd_monitor_state_poll_action(
    const struct sd_monitor_state *state)
{
    if (state == NULL) {
        return SD_MONITOR_ACTION_NONE;
    }
    if (state->card_state == SD_MONITOR_CARD_ABSENT) {
        return SD_MONITOR_ACTION_INITIALIZE;
    }
    if (state->card_state == SD_MONITOR_CARD_READY) {
        return SD_MONITOR_ACTION_HEALTH_CHECK;
    }
    return SD_MONITOR_ACTION_NONE;
}

static enum sd_monitor_action sd_monitor_state_on_init_result(
    struct sd_monitor_state *state, bool success)
{
    if (state == NULL || state->card_state != SD_MONITOR_CARD_ABSENT) {
        return SD_MONITOR_ACTION_NONE;
    }

    state->failure_count = 0;
    if (success) {
        state->card_state = SD_MONITOR_CARD_ATTACHING;
        return SD_MONITOR_ACTION_ATTACH;
    }
    return SD_MONITOR_ACTION_DEINITIALIZE;
}

static enum sd_monitor_action sd_monitor_state_on_attach_result(
    struct sd_monitor_state *state, bool success)
{
    if (state == NULL || state->card_state != SD_MONITOR_CARD_ATTACHING) {
        return SD_MONITOR_ACTION_NONE;
    }

    if (success) {
        state->card_state = SD_MONITOR_CARD_READY;
        return SD_MONITOR_ACTION_NONE;
    }
    state->card_state = SD_MONITOR_CARD_ABSENT;
    return SD_MONITOR_ACTION_DEINITIALIZE;
}

static enum sd_monitor_action sd_monitor_state_on_health_result(
    struct sd_monitor_state *state, bool success)
{
    if (state == NULL || state->card_state != SD_MONITOR_CARD_READY) {
        return SD_MONITOR_ACTION_NONE;
    }

    if (success) {
        state->failure_count = 0;
        return SD_MONITOR_ACTION_NONE;
    }

    if (state->failure_count < SD_MONITOR_REMOVE_FAILURE_LIMIT) {
        state->failure_count++;
    }
    if (state->failure_count < SD_MONITOR_REMOVE_FAILURE_LIMIT) {
        return SD_MONITOR_ACTION_NONE;
    }

    state->card_state = SD_MONITOR_CARD_ABSENT;
    return SD_MONITOR_ACTION_DETACH | SD_MONITOR_ACTION_DEINITIALIZE;
}

static bool sd_monitor_controller_ops_valid(
    const struct sd_monitor_controller_ops *ops)
{
    return ops != NULL && ops->initialize != NULL && ops->attach != NULL &&
           ops->health_check != NULL && ops->detach != NULL &&
           ops->deinitialize != NULL;
}

static void sd_monitor_controller_execute(
    struct sd_monitor_controller *controller,
    enum sd_monitor_action action)
{
    enum sd_monitor_action next_action;
    uint32_t generation = 0;
    int ret;

    if ((action & SD_MONITOR_ACTION_DETACH) != 0) {
        controller->ops->detach(controller->context);
        controller->generation = 0;
    }
    if ((action & SD_MONITOR_ACTION_DEINITIALIZE) != 0) {
        controller->ops->deinitialize(controller->context);
    }
    if ((action & SD_MONITOR_ACTION_INITIALIZE) != 0) {
        ret = controller->ops->initialize(controller->context);
        next_action = sd_monitor_state_on_init_result(&controller->state,
                                                       ret == 0);
        sd_monitor_controller_execute(controller, next_action);
    }
    if ((action & SD_MONITOR_ACTION_HEALTH_CHECK) != 0) {
        ret = controller->ops->health_check(controller->context,
                                            controller->generation);
        next_action = sd_monitor_state_on_health_result(&controller->state,
                                                         ret == 0);
        sd_monitor_controller_execute(controller, next_action);
    }
    if ((action & SD_MONITOR_ACTION_ATTACH) != 0) {
        ret = controller->ops->attach(controller->context, &generation);
        if (ret == 0 && generation == 0U) {
            ret = -1;
        }
        if (ret == 0) {
            controller->generation = generation;
        }
        next_action = sd_monitor_state_on_attach_result(&controller->state,
                                                         ret == 0);
        if (ret != 0) {
            controller->generation = 0;
        }
        sd_monitor_controller_execute(controller, next_action);
    }
}

static int sd_monitor_controller_init(
    struct sd_monitor_controller *controller,
    const struct sd_monitor_controller_ops *ops, void *context)
{
    if (controller == NULL || !sd_monitor_controller_ops_valid(ops)) {
        return -1;
    }

    sd_monitor_state_init(&controller->state);
    controller->ops = ops;
    controller->context = context;
    controller->generation = 0;
    return 0;
}

static void sd_monitor_controller_poll(struct sd_monitor_controller *controller)
{
    if (controller == NULL || controller->ops == NULL) {
        return;
    }

    sd_monitor_controller_execute(
        controller, sd_monitor_state_poll_action(&controller->state));
}

#ifdef CONFIG_MSC_READER_DETECT_GPIO
static void sd_monitor_controller_remove(struct sd_monitor_controller *controller)
{
    if (controller == NULL || controller->ops == NULL ||
        controller->state.card_state == SD_MONITOR_CARD_ABSENT) {
        return;
    }
    /* A debounced CD pin is authoritative; the two-CMD13 rule only applies
     * when no card-detect pin is wired. */
    controller->state.card_state = SD_MONITOR_CARD_ABSENT;
    controller->state.failure_count = 0;
    sd_monitor_controller_execute(controller,
        SD_MONITOR_ACTION_DETACH | SD_MONITOR_ACTION_DEINITIALIZE);
}
#endif

static int app_sd_initialize(void *context)
{
    struct app_sd_monitor_context *monitor = context;

    return sd_backend_init(&monitor->backend);
}

static int app_sd_attach(void *context, uint32_t *generation)
{
    struct app_sd_monitor_context *monitor = context;
    struct app_msc_media_info info;

    if (app_media_attach_backend(
            sd_backend_ops(), &monitor->backend,
            sd_backend_block_count(&monitor->backend),
            sd_backend_block_size(&monitor->backend),
            sd_backend_write_protected(&monitor->backend)) < 0) {
        return -1;
    }
    if (!app_media_get_info(&info) || !info.present || !info.ready) {
        app_media_remove();
        return -1;
    }

    *generation = info.generation;
    return 0;
}

static int app_sd_health_check(void *context, uint32_t generation)
{
    (void)context;
    return app_media_check_health(generation);
}

static void app_sd_detach(void *context)
{
    (void)context;
    app_media_remove();
}

static void app_sd_deinitialize(void *context)
{
    struct app_sd_monitor_context *monitor = context;

    sd_backend_deinit(&monitor->backend);
}

static const struct sd_monitor_controller_ops monitor_ops = {
    .initialize = app_sd_initialize,
    .attach = app_sd_attach,
    .health_check = app_sd_health_check,
    .detach = app_sd_detach,
    .deinitialize = app_sd_deinitialize,
};

static void app_sd_monitor_publish_status(void)
{
    taskENTER_CRITICAL();
    published_status.card_state = monitor_controller.state.card_state;
    published_status.failure_count =
        monitor_controller.state.failure_count;
    published_status.sd_initialized =
        sd_backend_is_initialized(&monitor_context.backend);
    published_status.sd_block_count =
        sd_backend_block_count(&monitor_context.backend);
    published_status.sd_bus_clock_hz =
        sd_backend_bus_clock_hz(&monitor_context.backend);
    published_status.sd_bus_width =
        sd_backend_bus_width(&monitor_context.backend);
    taskEXIT_CRITICAL();
}

static void app_sd_monitor_log_poll(
    enum sd_monitor_card_state previous_state)
{
    struct app_msc_media_info info;

    if (previous_state == SD_MONITOR_CARD_ABSENT &&
        monitor_controller.state.card_state == SD_MONITOR_CARD_READY) {
        if (app_media_get_info(&info)) {
            LOG_I("SD detected: generation=%u blocks=%u capacity_bytes=%llu "
                  "bus_width=%u clock=%u\r\n",
                  (unsigned int)info.generation,
                  (unsigned int)info.block_count,
                  (unsigned long long)info.block_count * info.block_size,
                  (unsigned int)sd_backend_bus_width(
                      &monitor_context.backend),
                  (unsigned int)sd_backend_bus_clock_hz(
                      &monitor_context.backend));
        }
        return;
    }

    if (previous_state == SD_MONITOR_CARD_READY &&
        monitor_controller.state.card_state == SD_MONITOR_CARD_ABSENT) {
        if (app_media_get_info(&info)) {
            LOG_W("SD removed: generation=%u capacity_bytes=0\r\n",
                  (unsigned int)info.generation);
        }
    }
}

static void app_sd_monitor_task(void *argument)
{
    enum sd_monitor_card_state previous_state;

    (void)argument;
#ifdef CONFIG_MSC_READER_DETECT_GPIO
    bflb_gpio_int_init(cd_gpio, CONFIG_MSC_READER_CD_GPIO,
                      GPIO_INT_TRIG_MODE_SYNC_FALLING_RISING_EDGE);
    bflb_gpio_int_mask(cd_gpio, CONFIG_MSC_READER_CD_GPIO, true);
    bflb_gpio_int_clear(cd_gpio, CONFIG_MSC_READER_CD_GPIO);
    bflb_gpio_irq_attach(CONFIG_MSC_READER_CD_GPIO, app_sd_cd_isr);
    bflb_irq_enable(cd_gpio->irq_num);
    LOG_I("SD detection: GPIO%d interrupts\r\n", CONFIG_MSC_READER_CD_GPIO);
    app_sd_cd_debounce();
#else
    LOG_I("SD detection: polling every %u ms\r\n",
          (unsigned int)APP_SD_POLL_INTERVAL_MS);
#endif

    while (1) {
        previous_state = monitor_controller.state.card_state;
#ifdef CONFIG_MSC_READER_DETECT_GPIO
        if (!app_sd_cd_present()) {
            sd_monitor_controller_remove(&monitor_controller);
        } else if (previous_state == SD_MONITOR_CARD_ABSENT) {
            sd_monitor_controller_poll(&monitor_controller);
        }
#else
        sd_monitor_controller_poll(&monitor_controller);
#endif
        app_sd_monitor_log_poll(previous_state);
        app_sd_monitor_publish_status();
#ifdef CONFIG_MSC_READER_DETECT_GPIO
        /* Retry an inserted card that has not finished initialization.
         * A ready or absent card needs only the next GPIO edge. */
        TickType_t wait = app_sd_cd_present() &&
                         monitor_controller.state.card_state == SD_MONITOR_CARD_ABSENT
                         ? pdMS_TO_TICKS(APP_SD_POLL_INTERVAL_MS)
                         : portMAX_DELAY;
        if (ulTaskNotifyTake(pdTRUE, wait) != 0U) {
            app_sd_cd_debounce();
        }
#else
        vTaskDelay(pdMS_TO_TICKS(APP_SD_POLL_INTERVAL_MS));
#endif
    }
}

int app_sd_monitor_init(void)
{
    if (monitor_initialized) {
        return 0;
    }

    memset(&monitor_context, 0, sizeof(monitor_context));
    memset(&published_status, 0, sizeof(published_status));
#ifdef CONFIG_MSC_READER_DETECT_GPIO
    cd_gpio = bflb_device_get_by_name("gpio");
    if (cd_gpio == NULL) {
        return -1;
    }
    bflb_gpio_init(cd_gpio, CONFIG_MSC_READER_CD_GPIO,
#ifdef CONFIG_MSC_READER_CD_ACTIVE_LOW
                   GPIO_INPUT | GPIO_PULLUP | GPIO_SMT_EN);
#else
                   GPIO_INPUT | GPIO_PULLDOWN | GPIO_SMT_EN);
#endif
#endif
    if (sd_monitor_controller_init(&monitor_controller, &monitor_ops,
                                   &monitor_context) < 0) {
        return -1;
    }
    app_sd_monitor_publish_status();

    if (xTaskCreate(app_sd_monitor_task, "msc_sd",
                    APP_SD_MONITOR_TASK_STACK_SIZE, NULL,
                    APP_SD_MONITOR_TASK_PRIORITY, &monitor_task_handle) != pdPASS) {
        return -1;
    }
    monitor_initialized = true;
    return 0;
}

bool app_sd_monitor_get_status(struct app_sd_monitor_status *status)
{
    if (!monitor_initialized || status == NULL) {
        return false;
    }

    taskENTER_CRITICAL();
    *status = published_status;
    taskEXIT_CRITICAL();
    return true;
}
