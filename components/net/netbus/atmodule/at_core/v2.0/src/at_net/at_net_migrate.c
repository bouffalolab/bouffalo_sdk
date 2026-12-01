#include <errno.h>
#include <string.h>

#include "at_main.h"
#include "at_core.h"
#include "at_config.h"
#include "at_net_migrate.h"

typedef struct {
    uint8_t enable;
    char type[7];
    char remote_host[65];
    uint16_t remote_port;
    uint16_t keep_alive;
    uint16_t local_port;
    uint8_t ca_enable;
    uint8_t netif;
} net_trans_link_short_t;

typedef struct {
    uint8_t enable;
    char type[7];
    char remote_host[128];
    uint16_t remote_port;
    uint16_t keep_alive;
    uint16_t local_port;
    uint8_t retry_count;
} net_trans_link_parent_t;

typedef struct {
    net_trans_link_short_t link;
    uint8_t padding[2];
    uint8_t ble_profile[492];
} net_trans_link_short_ble_t;

typedef struct {
    net_trans_link link;
    uint8_t ble_profile[492];
} net_trans_link_long_ble_t;

typedef struct {
    net_ssl_client_conf_t links[AT_NET_CLIENT_HANDLE_MAX];
} net_ssl_client_record_t;

typedef struct {
    net_ssl_conf_t links[AT_NET_CLIENT_HANDLE_MAX];
} net_ssl_legacy_record_t;

_Static_assert(sizeof(net_trans_link_short_t) == 82, "short passthrough record size");
_Static_assert(sizeof(net_trans_link_parent_t) == 144, "parent passthrough record size");
_Static_assert(sizeof(net_trans_link_short_ble_t) == 576, "short passthrough record with BLE size");
_Static_assert(sizeof(net_trans_link_long_ble_t) == 636, "long passthrough record with BLE size");

static bool net_trans_link_prepare(net_trans_link *link)
{
    if (link->enable == 0) {
        memset(link, 0, sizeof(*link));
        return true;
    }
    if (!memchr(link->type, '\0', sizeof(link->type))) {
        return false;
    }

    bool ssl = !strcmp(link->type, "SSL") || !strcmp(link->type, "SSLv6");
    bool stream = ssl || !strcmp(link->type, "TCP") || !strcmp(link->type, "TCPv6");
    if (link->enable == 3) {
        if (!stream || link->ca_enable > 1 || link->netif > 3) {
            return false;
        }
        memset(link->remote_host, 0, sizeof(link->remote_host));
        link->keep_alive = 0;
        link->local_port = 0;
        if (!ssl) {
            link->ca_enable = 0;
        }
        return true;
    }

    if (link->enable != 1 || !link->remote_host[0] ||
        !memchr(link->remote_host, '\0', sizeof(link->remote_host))) {
        return false;
    }
    if (stream && link->keep_alive <= 7200) {
        link->local_port = 0;
    } else if (!strcmp(link->type, "UDP") || !strcmp(link->type, "UDPv6")) {
        link->keep_alive = 0;
    } else {
        return false;
    }
    link->ca_enable = 0;
    link->netif = 0;
    return true;
}

static bool net_trans_link_from_short(net_trans_link *link, const net_trans_link_short_t *record)
{
    if (record->enable == 1 &&
        !memchr(record->remote_host, '\0', sizeof(record->remote_host))) {
        return false;
    }
    link->enable = record->enable;
    memcpy(link->type, record->type, sizeof(record->type));
    memcpy(link->remote_host, record->remote_host, sizeof(record->remote_host));
    link->remote_port = record->remote_port;
    link->keep_alive = record->keep_alive;
    link->local_port = record->local_port;
    link->ca_enable = record->ca_enable;
    link->netif = record->netif;
    return true;
}

static bool net_trans_link_read_legacy(net_trans_link *link)
{
    const char *key = AT_CONFIG_KEY_LEGACY_TRANS_LINK;

    {
        net_trans_link_parent_t parent;
        if (at_config_read(key, &parent, sizeof(parent))) {
            if (parent.enable > 1) {
                return false;
            }
            link->enable = parent.enable;
            memcpy(link->type, parent.type, sizeof(parent.type));
            memcpy(link->remote_host, parent.remote_host, sizeof(parent.remote_host));
            link->remote_port = parent.remote_port;
            link->keep_alive = parent.keep_alive;
            link->local_port = parent.local_port;
            return true;
        }
        if (errno != EINVAL) {
            return false;
        }
    }
    {
        net_trans_link_short_ble_t record;
        if (at_config_read(key, &record.link, sizeof(record.link)) ||
            (errno == EINVAL && at_config_read(key, &record, sizeof(record)))) {
            return net_trans_link_from_short(link, &record.link);
        }
        if (errno != EINVAL) {
            return false;
        }
    }
    {
        net_trans_link_long_ble_t record;
        if (at_config_read(key, &record, sizeof(record))) {
            *link = record.link;
            return true;
        }
    }
    return false;
}

void at_net_trans_link_load(net_trans_link *link)
{
    net_trans_link record;
    if (at_config_read(AT_CONFIG_KEY_NET_TRANS_LINK, &record, sizeof(record))) {
        if (net_trans_link_prepare(&record)) {
            *link = record;
        }
        return;
    }
    if (errno != ENOENT) {
        return;
    }

    memset(&record, 0, sizeof(record));
    if (net_trans_link_read_legacy(&record) && net_trans_link_prepare(&record)) {
        *link = record;
        if (at_config_write(AT_CONFIG_KEY_NET_TRANS_LINK, &record, sizeof(record)) != 1) {
            AT_CMD_PRINTF("Failed to save migrated passthrough config\r\n");
        }
    }
}

static void net_ssl_conf_block(net_ssl_client_conf_t *conf)
{
    *conf = (net_ssl_client_conf_t){ .auth_mode = AT_NET_SSL_AUTH_RECONFIGURE };
}

static void net_ssl_conf_apply(net_ssl_client_conf_t *conf, const net_ssl_client_record_t *record)
{
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        const net_ssl_client_conf_t *stored = &record->links[id];
        if (stored->auth_mode >= 0 && stored->auth_mode <= 3 &&
            stored->pki_number >= 0 && stored->ca_number >= 0) {
            conf[id] = *stored;
        } else {
            net_ssl_conf_block(&conf[id]);
        }
    }
}

static bool net_ssl_conf_read_legacy(net_ssl_client_conf_t *conf)
{
    net_ssl_legacy_record_t record;
    if (!at_config_read(AT_CONFIG_KEY_LEGACY_SSLCONF, &record, sizeof(record))) {
        return false;
    }
    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        if (at_net_ssl_client_conf_migrate(&record.links[id], &conf[id]) != 0) {
            net_ssl_conf_block(&conf[id]);
        }
    }
    return true;
}

void at_net_ssl_client_conf_load(net_ssl_client_conf_t *conf)
{
    net_ssl_client_record_t record;
    if (at_config_read(AT_CONFIG_KEY_NET_SSLCONF, &record, sizeof(record))) {
        net_ssl_conf_apply(conf, &record);
        return;
    }

    if (errno == ENOENT) {
        bool migrated = at_config_read(AT_CONFIG_KEY_LEGACY_SSLCONF, &record, sizeof(record));
        if (migrated) {
            net_ssl_conf_apply(conf, &record);
        } else if (errno == ENOENT) {
            return;
        } else if (errno == EINVAL) {
            migrated = net_ssl_conf_read_legacy(conf);
        }

        if (migrated) {
            if (at_config_write(AT_CONFIG_KEY_NET_SSLCONF, conf, sizeof(record)) != 1) {
                AT_CMD_PRINTF("Failed to save migrated SSL client config\r\n");
            }
            return;
        }
    }

    for (int id = 0; id < AT_NET_CLIENT_HANDLE_MAX; id++) {
        net_ssl_conf_block(&conf[id]);
    }
}
