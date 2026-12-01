#ifndef AT_NET_OTA_H
#define AT_NET_OTA_H
#include <stdbool.h>
#include <stddef.h>

#define AT_OTA_TARGET_NAME_SIZE 65

typedef struct {
    const char *name;
    void *buffer;
    size_t capacity;
    /* Validate and atomically install the complete object. Return 0 on success. */
    int (*install)(const void *data, size_t size);
} at_ota_product_target_t;

/* Products may override this to expose additional CIUPDATE and Web OTA targets.
 * Names must be unique and use letters, digits, '-', '_' or '.', up to 64 bytes.
 * The table and buffers must have static lifetime. Built-in names are reserved.
 */
const at_ota_product_target_t *at_ota_product_targets(size_t *count);
const at_ota_product_target_t *at_ota_find_product_target(const char *name);

int at_setup_userota(int argc, const char **argv);
int at_query_cipfwver(int argc, const char **argv);
int at_query_ciupdate(int argc, const char **argv);
int at_setup_ciupdate(int argc, const char **argv);
int at_exec_ciupdate(int argc, const char **argv);
bool at_ota_claim(void);
void at_ota_release(void);
bool at_net_ota_busy(void);
bool at_base_ota_busy(void);
#endif
