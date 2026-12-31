/* Copyright (C) 2026 Bouffalolab Group Holding Limited */
#include <string.h>
#include <ogg/ogg.h>

#define CHECK(expr)        \
    do {                   \
        if (!(expr)) {     \
            rc = __LINE__; \
            goto out;      \
        }                  \
    } while (0)

int test_ogg(void)
{
    enum { serial = 1234 };
    ogg_stream_state writer = { 0 }, reader = { 0 };
    ogg_sync_state sync = { 0 };
    ogg_page page, parsed;
    ogg_packet packet = { 0 }, received;
    unsigned char data[300]; /* Exercise a packet spanning two 255-byte lacing segments. */
    int rc = 0;

    for (unsigned i = 0; i < sizeof(data); i++) {
        data[i] = (unsigned char)i;
    }
    packet.packet = data;
    packet.bytes = sizeof(data);
    packet.b_o_s = 1;
    packet.e_o_s = 1;
    CHECK(ogg_stream_init(&writer, serial) == 0);
    CHECK(ogg_stream_init(&reader, serial) == 0);
    CHECK(ogg_sync_init(&sync) == 0);
    CHECK(ogg_stream_packetin(&writer, &packet) == 0);
    CHECK(ogg_stream_pageout(&writer, &page) == 1);

    /* Deliver the header first to exercise sync on an incomplete page. */
    char *buf = ogg_sync_buffer(&sync, page.header_len);
    CHECK(buf);
    memcpy(buf, page.header, page.header_len);
    CHECK(ogg_sync_wrote(&sync, page.header_len) == 0);
    CHECK(ogg_sync_pageout(&sync, &parsed) == 0);
    buf = ogg_sync_buffer(&sync, page.body_len);
    CHECK(buf);
    memcpy(buf, page.body, page.body_len);
    CHECK(ogg_sync_wrote(&sync, page.body_len) == 0);
    CHECK(ogg_sync_pageout(&sync, &parsed) == 1);
    CHECK(ogg_page_serialno(&parsed) == serial && ogg_page_bos(&parsed) && ogg_page_eos(&parsed));
    CHECK(ogg_stream_pagein(&reader, &parsed) == 0);
    CHECK(ogg_stream_packetout(&reader, &received) == 1);
    CHECK(received.bytes == packet.bytes && received.b_o_s && received.e_o_s);
    CHECK(memcmp(data, received.packet, sizeof(data)) == 0);
    CHECK(ogg_stream_packetout(&reader, &received) == 0);

out:
    ogg_sync_clear(&sync);
    ogg_stream_clear(&reader);
    ogg_stream_clear(&writer);
    return rc;
}
