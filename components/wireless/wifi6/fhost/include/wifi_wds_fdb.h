#ifndef WIFI_WDS_FDB_H
#define WIFI_WDS_FDB_H

#include <stdint.h>
#include <string.h>
#include "wifi_wds.h"

/* The paged WDS host index uses slot IDs 1 to 256 and reserves 0 for the end of a chain.
 * Growth adds a page without moving entries. The caller handles locking, allocation and release. */
#define WDS_FDB_PAGE_SIZE 16
#define WDS_FDB_PAGES (WIFI_WDS_FDB_CAPACITY / WDS_FDB_PAGE_SIZE)
#define WDS_FDB_BUCKETS 64

typedef struct {
    uint32_t seen;
    uint8_t mac[6], port, live;
    uint16_t chain, older, newer;
} wds_fdb_slot_t;

typedef struct {
    wds_fdb_slot_t slots[WDS_FDB_PAGE_SIZE];
} wds_fdb_page_t;

typedef struct {
    wds_fdb_page_t *pages[WDS_FDB_PAGES];
    uint16_t buckets[WDS_FDB_BUCKETS];
    uint16_t recent[8];
    uint16_t allocated, issued, free_head, oldest, newest, used;
} wds_fdb_t;

static inline unsigned wds_fdb_bucket(const uint8_t mac[6])
{
    /* Mix all six bytes so sequential MACs and MACs that differ only in the vendor prefix are spread out. */
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 6; ++i)
        hash = (hash ^ mac[i]) * 16777619u;
    return (hash ^ (hash >> 16)) & (WDS_FDB_BUCKETS - 1);
}

static inline wds_fdb_slot_t *wds_fdb_slot(wds_fdb_t *t, uint16_t id)
{
    return &t->pages[(id - 1) / WDS_FDB_PAGE_SIZE]->slots[(id - 1) % WDS_FDB_PAGE_SIZE];
}

static inline uint16_t wds_fdb_find(wds_fdb_t *t, const uint8_t mac[6])
{
    /* TCP data and ACKs repeatedly look up the same MACs. Use the last byte to select a cached slot.
     * A live entry must match all six bytes to skip hashing and bucket traversal. */
    uint16_t *recent = &t->recent[mac[5] & 7];
    if (*recent) {
        wds_fdb_slot_t *s = wds_fdb_slot(t, *recent);
        if (s->live && memcmp(s->mac, mac, 6) == 0)
            return *recent;
    }
    for (uint16_t id = t->buckets[wds_fdb_bucket(mac)]; id; id = wds_fdb_slot(t, id)->chain) {
        if (memcmp(wds_fdb_slot(t, id)->mac, mac, 6) == 0) {
            *recent = id;
            return id;
        }
    }
    return 0;
}

static inline void wds_fdb_unlink_age(wds_fdb_t *t, wds_fdb_slot_t *s)
{
    if (s->older)
        wds_fdb_slot(t, s->older)->newer = s->newer;
    else
        t->oldest = s->newer;
    if (s->newer)
        wds_fdb_slot(t, s->newer)->older = s->older;
    else
        t->newest = s->older;
}

static inline void wds_fdb_append_age(wds_fdb_t *t, uint16_t id)
{
    wds_fdb_slot_t *s = wds_fdb_slot(t, id);
    s->older = t->newest;
    s->newer = 0;
    if (t->newest)
        wds_fdb_slot(t, t->newest)->newer = id;
    else
        t->oldest = id;
    t->newest = id;
}

static inline void wds_fdb_touch(wds_fdb_t *t, uint16_t id, uint8_t port, uint32_t now)
{
    wds_fdb_slot_t *s = wds_fdb_slot(t, id);
    /* Refresh on source traffic. If this entry is already newest, update its timestamp and port in place. */
    s->seen = now;
    s->port = port;
    if (id != t->newest) {
        wds_fdb_unlink_age(t, s);
        wds_fdb_append_age(t, id);
    }
}

static inline void wds_fdb_remove_oldest(wds_fdb_t *t)
{
    uint16_t id = t->oldest;
    wds_fdb_slot_t *s = wds_fdb_slot(t, id);
    uint16_t *link = &t->buckets[wds_fdb_bucket(s->mac)];
    while (*link != id)
        link = &wds_fdb_slot(t, *link)->chain;
    *link = s->chain;
    wds_fdb_unlink_age(t, s);
    s->live = 0;
    s->chain = t->free_head;
    t->free_head = id;
    --t->used;
}

static inline void wds_fdb_expire(wds_fdb_t *t, uint32_t now, uint32_t lifetime)
{
    /* Walk in receive order and stop at the first unexpired entry. Unsigned subtraction handles a timer wrap. */
    while (t->oldest && (uint32_t)(now - wds_fdb_slot(t, t->oldest)->seen) >= lifetime)
        wds_fdb_remove_oldest(t);
}

static inline void wds_fdb_attach(wds_fdb_t *t, wds_fdb_page_t *page)
{
    t->pages[t->allocated / WDS_FDB_PAGE_SIZE] = page;
    t->allocated += WDS_FDB_PAGE_SIZE;
}

static inline void wds_fdb_insert(wds_fdb_t *t, const uint8_t mac[6],
                                  uint8_t port, uint32_t now)
{
    /* The caller has checked capacity. Reuse an expired or evicted slot before issuing a new ID. */
    uint16_t id = t->free_head;
    if (id)
        t->free_head = wds_fdb_slot(t, id)->chain;
    else
        id = ++t->issued;
    wds_fdb_slot_t *s = wds_fdb_slot(t, id);
    memcpy(s->mac, mac, 6);
    s->port = port;
    s->seen = now;
    s->live = 1;
    unsigned bucket = wds_fdb_bucket(mac);
    s->chain = t->buckets[bucket];
    t->buckets[bucket] = id;
    t->recent[mac[5] & 7] = id;
    wds_fdb_append_age(t, id);
    ++t->used;
}

static inline void wds_fdb_reset(wds_fdb_t *t)
{
    /* Keep the pages for reconnects and reset issued so queries cannot see entries from the prior session. */
    memset(t->buckets, 0, sizeof(t->buckets));
    memset(t->recent, 0, sizeof(t->recent));
    t->issued = t->used = t->oldest = t->newest = t->free_head = 0;
}
#endif
