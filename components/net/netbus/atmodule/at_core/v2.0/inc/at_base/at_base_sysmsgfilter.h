#ifndef AT_BASE_SYSMSGFILTER_H
#define AT_BASE_SYSMSGFILTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BASE_SYSMSGFILTER_PART_MAX 64
#define BASE_SYSMSGFILTER_CFLAGS_MAX 7

typedef struct {
    uint16_t head_len;
    uint16_t tail_len;
    uint8_t cflags;
    uint8_t head[BASE_SYSMSGFILTER_PART_MAX + 1];
    uint8_t tail[BASE_SYSMSGFILTER_PART_MAX + 1];
} base_sysmsgfilter_rule;

int at_base_sysmsgfilter_init(void);
void at_base_sysmsgfilter_deinit(void);
void at_base_sysmsgfilter_reset(void);

/* Command helpers require successful base configuration initialization.
 * Set/update arguments are validated by the command handlers. */
int at_base_sysmsgfilter_set_enabled(unsigned int enabled);
int at_base_sysmsgfilter_get_enabled(void);
int at_base_sysmsgfilter_update(int operation, const base_sysmsgfilter_rule *rule);
int at_base_sysmsgfilter_get(unsigned int index, base_sysmsgfilter_rule *rule);

/* May run before base init. Valid data/output pointers are supplied by the write paths.
 * Return the unfiltered middle of this write; never combine separate writes. */
int at_base_sysmsgfilter_apply(const uint8_t *data, size_t length, size_t *offset, size_t *remaining);

#ifdef __cplusplus
}
#endif

#endif
