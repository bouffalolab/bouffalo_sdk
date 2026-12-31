#ifndef PLATFORM_AL_H_
#define PLATFORM_AL_H_

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#if defined(CONFIG_LPAPP)
#include <bl_lp.h>
#else
enum PSM_EVENT {
    PSM_EVENT_SCAN = 0,
    PSM_EVENT_CONNECT,
    PSM_EVENT_DISCONNECT,
    PSM_EVENT_PS,
    PSM_EVENT_AP,
    PSM_EVENT_APP,
    PSM_EVENT_LP_BUF_REUSED,
};
#endif

/* forward decl */
typedef struct bcn_param bcn_param_t;
struct wifi_mgmr_p2p_event;

typedef void *  platform_event_handler_t;
typedef void (*platform_event_func_t)( platform_event_handler_t xTimer );

/**
 ****************************************************************************************
 * @brief Get MAC Address
 *
 * @param[out] mac Buffer of hold mac address.
 * @return 0 on success and OTHERS if error occurred.
 ****************************************************************************************
 */

int platform_get_mac(uint8_t *mac);

/**
 ****************************************************************************************
 * @brief Get Random
 *
 * @param[out] Get random value.
 * @return 0 on success and OTHERS if error occurred.
 ****************************************************************************************
 */
int platform_get_random(unsigned char *buf, size_t len);

/**
****************************************************************************************
* @brief Wrapper of platform malloc/free
****************************************************************************************
*/
void *platform_malloc(uint32_t size);
void platform_free(void* mem_ptr);

/**
****************************************************************************************
* @brief Add and delete schedule event.
****************************************************************************************
*/
platform_event_handler_t platform_add_schedule_event(platform_event_func_t handler, void *arg, uint32_t ms, uint8_t repeat);
int platform_delete_schedule_event(platform_event_handler_t handler);

/**
****************************************************************************************
* @brief Post Event to upper layer
*
* @param[in] catalogue Type of event.
* @param[in] code Code of event.
****************************************************************************************
*/

void platform_post_event(int catalogue, int code1, int code2);
#ifdef CONFIG_MACSW_P2P
void platform_post_wifi_p2p_event(struct wifi_mgmr_p2p_event *event);
#endif

#define PLATFORM_HOOK(x, ...) do { \
    typeof(platform_hook_##x) * volatile hook = platform_hook_##x; \
    if (hook) { \
        hook(__VA_ARGS__); \
    } \
} while (0)
/**
****************************************************************************************
* @brief hook for receive beacon
****************************************************************************************
*/
void platform_hook_beacon(uint32_t rhd,uint32_t tim_offset,bcn_param_t* param) __attribute__((weak));

/**
****************************************************************************************
* @brief hook for prevent sleep
****************************************************************************************
*/
void platform_hook_prevent_sleep(uint32_t event, uint8_t prevent) __attribute__((weak));

/**
****************************************************************************************
* @brief hook for tcpip rx event
****************************************************************************************
*/
void platform_hook_tcpip_rx(void) __attribute__((weak));

#ifdef CFG_LPM
uint8_t platform_get_chip_version(void);
#endif

/* Return -1 when the platform has no HE MCS override. */
int platform_get_he_mcs(void);
/* Return -1 to use the MACSW bandwidth defaults. */
int platform_get_wifi_bw_caps(void);
#endif
