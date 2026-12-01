#include "pbuf_custom_ref.h"
#include "lwip/mem.h"
#include "lwip/prot/ethernet.h"

struct pbuf_custom_ref {
    struct pbuf_custom pc;
    struct pbuf *orig;
};

#if defined(LWIP_PBUF_POOL_IN_WIFI_RAM) && LWIP_PBUF_POOL_IN_WIFI_RAM && \
    defined(BRIDGE_TX_HDR_POOL_SIZE) && BRIDGE_TX_HDR_POOL_SIZE > 0
#define BRIDGE_TX_HDR_POOL_ENABLED 1
#else
#define BRIDGE_TX_HDR_POOL_ENABLED 0
#endif

#if BRIDGE_TX_VIEW_ENABLED || BRIDGE_TX_HDR_POOL_ENABLED
#include "bflb_irq.h"
#endif

#if BRIDGE_TX_HDR_POOL_ENABLED
#include "compiler/compiler_ld.h"

/* pbuf_tx_ref_chain() needs a private Ethernet header pbuf.  A PBUF_POOL
 * allocation would reserve a full 1.9 KiB packet buffer for 14 bytes, so use
 * a small shared-RAM custom-pbuf pool instead. */
struct bridge_tx_hdr {
    struct pbuf_custom pc;
    u8_t payload[LWIP_MEM_ALIGN_SIZE(PBUF_LINK_ENCAPSULATION_HLEN +
                                     SIZEOF_ETH_HDR)];
    volatile u8_t in_use;
} __attribute__((aligned(MEM_ALIGNMENT)));

static struct bridge_tx_hdr bridge_tx_hdr_pool[BRIDGE_TX_HDR_POOL_SIZE]
    ATTR_WIFI_RAM_SECTION __attribute__((aligned(MEM_ALIGNMENT)));

static void bridge_tx_hdr_free(struct pbuf *p)
{
    struct bridge_tx_hdr *hdr = (struct bridge_tx_hdr *)p;
    uintptr_t irq = bflb_irq_save();

    LWIP_ASSERT("shared header double free", hdr->in_use);
    hdr->in_use = 0;
    bflb_irq_restore(irq);
}

static struct pbuf *bridge_tx_hdr_alloc(void)
{
    for (unsigned i = 0; i < BRIDGE_TX_HDR_POOL_SIZE; i++) {
        struct bridge_tx_hdr *hdr = &bridge_tx_hdr_pool[i];

        if (!__sync_bool_compare_and_swap(&hdr->in_use, 0, 1)) {
            continue;
        }

        hdr->pc.custom_free_function = bridge_tx_hdr_free;
        struct pbuf *p = pbuf_alloced_custom(PBUF_RAW_TX, SIZEOF_ETH_HDR, PBUF_RAM,
                                             &hdr->pc, hdr->payload, sizeof(hdr->payload));
        if (!p) {
            bridge_tx_hdr_free(&hdr->pc.pbuf);
        }

        return p;
    }

    return NULL;
}
#endif

static void pbuf_custom_ref_free(struct pbuf *p)
{
    struct pbuf_custom_ref *pcr = (struct pbuf_custom_ref *)p;

    /* Put the original pbuf. */
    if (pcr->orig != NULL) {
        pbuf_free(pcr->orig);
        pcr->orig = NULL;
    }

    /* Free the custom pbuf_custom_ref itself. */
    mem_free(pcr);
}

/*
 * Create a new reference to the original pbuf, where the payload of the new
 * pbuf points to orig->payload + offset, with the specified len.
 */
struct pbuf *pbuf_custom_ref_create(struct pbuf *orig, u16_t offset, u16_t len)
{
    struct pbuf *n;
    struct pbuf_custom_ref *pcr;

    if (orig == NULL || offset > orig->len ||
        len == 0 || len > (u16_t)(orig->len - offset))
        return NULL;

    pcr = mem_malloc(sizeof(struct pbuf_custom_ref));
    if (pcr == NULL)
        return NULL;

    pcr->pc.custom_free_function = pbuf_custom_ref_free;
    /* One ref on this node. Do not alias orig->next. */
    pbuf_ref(orig);
    pcr->orig = orig;
    n = pbuf_alloced_custom(PBUF_RAW, len, PBUF_REF, &pcr->pc,
                            (void *)((char *)orig->payload + offset), len);
    if (n == NULL) {
        pbuf_free(orig);
        pcr->orig = NULL;
        mem_free(pcr);
        return NULL;
    }
    return n;
}

struct pbuf *pbuf_tx_ref_chain(struct pbuf *orig)
{
    struct pbuf *head;
    struct pbuf *q;
    struct pbuf *ref;

    /*
     * Copy only the Ethernet header. A custom ref covers the rest of the
     * first pbuf, and each later pbuf gets its own ref. fhost_tx_req_do()
     * strips those 14 bytes and drops the empty segment.
     */
    if (orig == NULL || orig->len < SIZEOF_ETH_HDR ||
        orig->tot_len <= SIZEOF_ETH_HDR) {
        return NULL;
    }

    /* The bridge's Ethernet RX pbufs live in WiFi shared RAM.  Keep the
     * private Ethernet header in the same address range, otherwise
     * net_buf_tx_all_shram() rejects the chain and copies the full frame into
     * bc_tx_buf before WiFi TX. */
#if BRIDGE_TX_HDR_POOL_ENABLED
    head = bridge_tx_hdr_alloc();
    if (head == NULL) {
        head = pbuf_alloc(PBUF_RAW_TX, SIZEOF_ETH_HDR, PBUF_RAM);
    }
#else
    head = pbuf_alloc(PBUF_RAW_TX, SIZEOF_ETH_HDR, PBUF_RAM);
#endif
    if (head == NULL) {
        return NULL;
    }

    if (pbuf_copy_partial(orig, head->payload, SIZEOF_ETH_HDR, 0) !=
        SIZEOF_ETH_HDR) {
        pbuf_free(head);
        return NULL;
    }

    if (orig->len > SIZEOF_ETH_HDR) {
        ref = pbuf_custom_ref_create(orig, SIZEOF_ETH_HDR,
                                     (u16_t)(orig->len - SIZEOF_ETH_HDR));
        if (ref == NULL) {
            pbuf_free(head);
            return NULL;
        }
        pbuf_cat(head, ref);
    }

    for (q = orig->next; q != NULL; q = q->next) {
        if (q->len == 0)
            continue;
        ref = pbuf_custom_ref_create(q, 0, q->len);
        if (ref == NULL) {
            pbuf_free(head);
            return NULL;
        }
        pbuf_cat(head, ref);
    }

    if (head->tot_len <= SIZEOF_ETH_HDR) {
        pbuf_free(head);
        return NULL;
    }
    return head;
}

#if BRIDGE_TX_VIEW_ENABLED
/* Views own only metadata. The original pool pbuf owns the descriptor headroom
 * and payload until Wi-Fi confirmation releases the view. */
struct bridge_tx_view {
    struct pbuf_custom pc;
    struct pbuf *original;
    unsigned used;
};

static struct bridge_tx_view bridge_tx_views[PBUF_POOL_SIZE];

static void bridge_tx_view_free(struct pbuf *p)
{
    struct bridge_tx_view *v = (struct bridge_tx_view *)p;
    struct pbuf *original = v->original;
    v->original = NULL;
    pbuf_free(original);
    uintptr_t irq = bflb_irq_save();
    v->used = 0;
    bflb_irq_restore(irq);
}

struct pbuf *bridge_tx_view_create(struct pbuf *p)
{
    if (!p || p->next || p->ref != 1 || p->type_internal != (u8_t)PBUF_POOL ||
        p->len < SIZEOF_ETH_HDR || (((u8_t *)p->payload)[0] & 1) ||
        p->payload != LWIP_MEM_ALIGN((u8_t *)p + LWIP_MEM_ALIGN_SIZE(sizeof(struct pbuf)) +
                                      PBUF_LINK_ENCAPSULATION_HLEN)) {
        return NULL;
    }

    for (unsigned i = 0; i < PBUF_POOL_SIZE; i++) {
        uintptr_t irq = bflb_irq_save();
        if (bridge_tx_views[i].used) {
            bflb_irq_restore(irq);
            continue;
        }

        bridge_tx_views[i].used = 1;
        bflb_irq_restore(irq);
        struct bridge_tx_view *v = &bridge_tx_views[i];
        v->pc.custom_free_function = bridge_tx_view_free;
        v->original = p;
        pbuf_ref(p);
        struct pbuf *view = pbuf_alloced_custom(PBUF_RAW, p->len, PBUF_REF,
                                                &v->pc, p->payload, p->len);
        if (!view) {
            bridge_tx_view_free(&v->pc.pbuf);
            return NULL;
        }

        return view;
    }

    return NULL;
}
#endif
