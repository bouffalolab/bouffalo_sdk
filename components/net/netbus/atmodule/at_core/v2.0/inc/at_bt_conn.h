#ifndef AT_BT_CONN_H
#define AT_BT_CONN_H

#include <stddef.h>
#include "conn.h"

/* The caller must keep conn valid until this takes a reference. */
static inline struct bt_conn *at_bt_conn_acquire(struct bt_conn *conn)
{
    return conn ? bt_conn_ref(conn) : NULL;
}

static inline void at_bt_conn_release(struct bt_conn **conn)
{
    if (*conn) {
        struct bt_conn *owned = *conn;
        *conn = NULL;
        bt_conn_unref(owned);
    }
}

/* Own one reference until scope exit. The initializer must return an owned
 * reference or NULL. Release it explicitly before deleting the current task.
 */
#define AT_BT_CONN_REF(name, acquired) \
    struct bt_conn *name __attribute__((cleanup(at_bt_conn_release))) = (acquired)

#endif
