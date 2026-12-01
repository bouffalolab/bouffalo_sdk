/*
 * Copyright (c) 2020 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef RPMSG_SERVICE_RPMSG_SERVICE_H_
#define RPMSG_SERVICE_RPMSG_SERVICE_H_

#include <openamp/open_amp.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief RPMsg service API
 * @defgroup rpmsg_service_api RPMsg service APIs
 * @ingroup ipc
 * @{
 */

/**
 * @brief Register IPC endpoint
 *
 * Registers IPC endpoint to enable communication with a remote device.
 * The endpoint is created when the slave device registers it.
 *
 * The same function registers endpoints for both master and slave devices.
 *
 * @param name String containing the name of the endpoint. Must be identical
 *             for master and slave
 * @param cb Callback executed when data are available on given endpoint
 *
 * @retval >=0 id of registered endpoint on success;
 * @retval -EINPROGRESS when requested to register an endpoint after endpoints
 *         creation procedure has started;
 * @retval -ENOMEM when there is not enough slots to register the endpoint;
 * @retval <0 an other negative errno code, reported by rpmsg.
 */
int rpmsg_service_register_endpoint(const char *name, rpmsg_ept_cb cb);

/**
 * @brief Send data using given IPC endpoint
 *
 * @param endpoint_id Id of registered endpoint, obtained by
 *                    @ref rpmsg_service_register_endpoint
 * @param data Pointer to the buffer to send through RPMsg service
 * @param len Number of bytes to send.
 *
 * @retval >=0 number of sent bytes;
 * @retval <0 an error code, reported by rpmsg.
 */
int rpmsg_service_send(int endpoint_id, const void *data, size_t len);

/**
 * @brief Try to send without waiting, preserving TX descriptors for control.
 *
 * Allocate/reclaim a TX buffer before inspecting transport capacity. A send is
 * allowed only when more than @p reserve descriptors remain free. Reserve zero
 * permits control replies to consume the remaining capacity; nonzero reserves
 * are supported on the master only (-ENOTSUP on the slave).
 *
 * All TX writers sharing this transport must use one serialized owner (including
 * calls to other send APIs). This is a capacity policy, not a concurrent-writer
 * arbitration mechanism. As with get_endpoint, peer unbind requires coordinated
 * reset. No OpenAMP buffer remains held after any return path.
 *
 * @retval >=0 number of sent bytes
 * @retval -EINVAL invalid endpoint, pointer or zero length
 * @retval -ENOTCONN endpoint is not bound
 * @retval -EMSGSIZE length exceeds the transport or INT_MAX
 * @retval -EAGAIN insufficient TX capacity
 * @retval <0 an error reported by OpenAMP
 */
int rpmsg_service_try_send_with_reserve(int endpoint_id, const void *data, size_t len, unsigned int reserve);

/**
 * @brief Check if endpoint is bound.
 *
 * Checks if remote endpoint has been created
 * and the master has bound its endpoint to it.
 *
 * @param endpoint_id Id of registered endpoint, obtained by
 *                    @ref rpmsg_service_register_endpoint
 *
 * @retval true endpoint is bound
 * @retval false endpoint not bound
 */
bool rpmsg_service_endpoint_is_bound(int endpoint_id);

/** Bound endpoint for nonblocking OpenAMP operations, or NULL before binding.
 * Register before start. The pointer is invalid after peer unbind; coordinated
 * AP/NP reset is required to restart the current SDK transport.
 */
struct rpmsg_endpoint *rpmsg_service_get_endpoint(int endpoint_id);

/**
 * @brief Start the RPMsg service
 *
 * Initializes the RPMsg backend and creates registered endpoints.
 *
 * @retval 0 on success;
 * @retval <0 an error code on failure.
 */
int rpmsg_service_start(void);

/**
 * @}
 */


#ifdef __cplusplus
}
#endif

#endif /* RPMSG_SERVICE_RPMSG_SERVICE_H_ */
