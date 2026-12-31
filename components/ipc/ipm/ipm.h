
#ifndef __DRIVERS_IPM_H_
#define __DRIVERS_IPM_H_

/**
 * @brief IPM Interface
 * @defgroup ipm_interface IPM Interface
 * @since 1.0
 * @version 1.0.0
 * @ingroup io_interfaces
 * @{
 */

#ifdef __cplusplus
extern "C" {
#endif
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <bflb_ipc.h>

typedef struct {
    struct bflb_device_s *ipc;
    void *data;
} ipm_device_t;

/* Global IPM handle defined in rpmsg_backend.c */
extern ipm_device_t ipm_handle;

#define IPC_SYNC_SUSPEND_CMD 0x01
#define IPC_SYNC_RESUME_CMD  0x02
#define IPC_SYNC_REBOOT_CMD  0x03
#define IPC_SYNC_SUSPEND_ACK 0x11
#define IPC_SYNC_RESUME_ACK  0x12
#define IPC_SYNC_REBOOT_ACK  0x13

/* Switch this core to RC32M, publish the reboot ACK and wait for POR. */
__NO_RETURN void ipc_on_reboot_sync(void);

#define IPC_CHANNEL_RPMSG    0
#define IPC_CHANNEL_MCS      1

/*
 * @brief Send a sync command to the other core
 *
 * @param cmd_code Command code (IPC_SYNC_SUSPEND_CMD, IPC_SYNC_RESUME_CMD, IPC_SYNC_SUSPEND_ACK, IPC_SYNC_RESUME_ACK)
 * @retval 0 On success
 * @retval -1 On error
 */
int ipc_sync_send(uint16_t cmd_code);

/*
 * @brief Send a sync command and wait for ACK
 *
 * @param cmd_code Suspend, resume or reboot command
 * @param expected_ack Corresponding suspend, resume or reboot ACK
 * @param timeout_ms Timeout in milliseconds
 * @retval 0 On success
 * @retval -1 On send failure or timeout
 */
int ipc_sync_send_wait_ack(uint16_t cmd_code, uint16_t expected_ack, uint32_t timeout_ms);

/*
 * @brief IPC interrupt handler for sync commands
 *
 * This function is called from ipm_isr to handle sync commands.
 * It processes suspend/resume commands and sends ACK responses.
 *
 * @retval 1 Interrupt handled internally, don't call driver callback
 * @retval 0 Not handled, call driver callback
 */
int ipc_sync_isr(void);

/**
 * @typedef ipm_callback_t
 * @brief Callback API for incoming IPM messages
 *
 * These callbacks execute in interrupt context. Therefore, use only
 * interrupt-safe APIS. Registration of callbacks is done via
 * @a ipm_register_callback
 *
 * @param ipmdev Driver instance
 * @param user_data Pointer to some private data provided at registration
 *        time.
 * @param id Message type identifier.
 * @param data Message data pointer. The correct amount of data to read out
 *        must be inferred using the message id/upper level protocol.
 * */

typedef void (*ipm_callback_t)(ipm_device_t *ipmdev, void *user_data, uint32_t id, volatile void *data);

/**
 * @brief Try to send a message over the IPM device.
 *
 * A message is considered consumed once the remote interrupt handler
 * finishes. If there is deferred processing on the remote side,
 * or if outgoing messages must be queued and wait on an
 * event/semaphore, a high-level driver can implement that.
 *
 * There are constraints on how much data can be sent or the maximum value
 * of id. Use the @a ipm_max_data_size_get and @a ipm_max_id_val_get routines
 * to determine them.
 *
 * The @a size parameter is used only on the sending side to determine
 * the amount of data to put in the message registers. It is not passed along
 * to the receiving side. The upper-level protocol dictates the amount of
 * data read back.
 *
 * @param ipmdev Driver instance
 * @param wait If nonzero, busy-wait for remote to consume the message. The
 *           message is considered consumed once the remote interrupt handler
 *           finishes. If there is deferred processing on the remote side,
 *           or you would like to queue outgoing messages and wait on an
 *           event/semaphore, you can implement that in a high-level driver
 * @param id Message identifier. Values are constrained by
 *        @a ipm_max_data_size_get since many boards only allow for a
 *        subset of bits in a 32-bit register to store the ID.
 * @param data Pointer to the data sent in the message.
 * @param size Size of the data.
 *
 * @retval -EBUSY    If the remote hasn't yet read the last data sent.
 * @retval -EMSGSIZE If the supplied data size is unsupported by the driver.
 * @retval -EINVAL   If there was a bad parameter, such as: too-large id value.
 *                   or the device isn't an outbound IPM channel.
 * @retval 0         On success.
 */
int ipm_send(ipm_device_t *ipmdev, int wait, uint32_t id, const void *data, int size);

/**
 * @brief Register a callback function for incoming messages.
 *
 * @param ipmdev Driver instance pointer.
 * @param cb Callback function to execute on incoming message interrupts.
 * @param user_data Application-specific data pointer which will be passed
 *        to the callback function when executed.
 */
void ipm_register_callback(ipm_device_t *ipmdev, ipm_callback_t cb, void *user_data);

/**
 * @brief Return the maximum number of bytes possible in an outbound message.
 *
 * IPM implementations vary on the amount of data that can be sent in a
 * single message since the data payload is typically stored in registers.
 *
 * @param ipmdev Driver instance pointer.
 *
 * @return Maximum possible size of a message in bytes.
 */
int ipm_max_data_size_get(ipm_device_t *ipmdev);

/**
 * @brief Return the maximum id value possible in an outbound message.
 *
 * Many IPM implementations store the message's ID in a register with
 * some bits reserved for other uses.
 *
 * @param ipmdev Driver instance pointer.
 *
 * @return Maximum possible value of a message ID.
 */
uint32_t ipm_max_id_val_get(ipm_device_t *ipmdev);

/**
 * @brief Enable interrupts and callbacks for inbound channels.
 *
 * @param ipmdev Driver instance pointer.
 * @param enable Set to 0 to disable and to nonzero to enable.
 *
 * @retval 0       On success.
 * @retval -EINVAL If it isn't an inbound channel.
 */
int ipm_set_enabled(ipm_device_t *ipmdev, int enable);

int ipm_init(ipm_device_t *dev);

/**
 * @brief Signal asynchronous command completion
 *
 * Some IPM backends have an ability to deliver a command
 * asynchronously.  The callback will be invoked in interrupt context,
 * but the message (including the provided data pointer) will stay
 * "active" and unacknowledged until later code (presumably in thread
 * mode) calls ipm_complete().
 *
 *
 * @param ipmdev Driver instance pointer.
 */

#ifdef __cplusplus
}
#endif

#endif /* __DRIVERS_IPM_H_ */
