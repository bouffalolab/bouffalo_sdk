/* Copyright (C) 2026 Bouffalolab Group Holding Limited */
#include <math.h>
#include <string.h>
#include <vorbis/vorbisenc.h>

#define CHECK(expr)        \
    do {                   \
        if (!(expr)) {     \
            rc = __LINE__; \
            goto out;      \
        }                  \
    } while (0)

/* One period of a 500 Hz tone at 8 kHz. */
static float reference_sample(int index)
{
    return 0.5f * sinf((float)(index % 16) * 0.3926990817f);
}

enum { samples = 1024 };

/* Bound packet storage for this fixed mono test vector. */
typedef struct {
    unsigned char data[8192];
    ogg_packet packets[12];
    unsigned count;
} test_stream_t;

static int encode_stream(test_stream_t *stream)
{
    vorbis_info source;
    vorbis_comment tags;
    vorbis_dsp_state encoder = { 0 };
    vorbis_block analysis = { 0 };
    ogg_packet *packets = stream->packets;
    size_t used = 0;
    int rc = 0;

    vorbis_info_init(&source);
    vorbis_comment_init(&tags);
    vorbis_comment_add_tag(&tags, "DESCRIPTION", "Bouffalo audio codec self-test");
    CHECK(vorbis_encode_init_vbr(&source, 1, 8000, 0.3f) == 0);
    CHECK(vorbis_analysis_init(&encoder, &source) == 0);
    CHECK(vorbis_block_init(&encoder, &analysis) == 0);

    /* Complete the input before headerout, as analysis_buffer releases headers. */
    float **input = vorbis_analysis_buffer(&encoder, samples);
    CHECK(input && input[0]);
    for (int i = 0; i < samples; i++) {
        input[0][i] = reference_sample(i);
    }
    CHECK(vorbis_analysis_wrote(&encoder, samples) == 0);
    CHECK(vorbis_analysis_wrote(&encoder, 0) == 0);

    CHECK(vorbis_analysis_headerout(&encoder, &tags, &packets[0], &packets[1], &packets[2]) == 0);
    for (unsigned i = 0; ; ++i) {
        CHECK(i < sizeof(stream->packets) / sizeof(stream->packets[0]));
        ogg_packet *packet = &packets[i];
        if (i >= 3) {
            CHECK(vorbis_analysis_blockout(&encoder, &analysis) == 1);
            CHECK(vorbis_analysis(&analysis, packet) == 0);
        }
        CHECK(packet->packet && packet->bytes > 0 && (size_t)packet->bytes <= sizeof(stream->data) - used);
        memcpy(stream->data + used, packet->packet, packet->bytes);
        packet->packet = stream->data + used;
        used += packet->bytes;
        if (packet->e_o_s) {
            stream->count = i + 1;
            break;
        }
    }

out:
    vorbis_block_clear(&analysis);
    vorbis_dsp_clear(&encoder);
    vorbis_comment_clear(&tags);
    vorbis_info_clear(&source);
    return rc;
}

int test_vorbis(void)
{
    test_stream_t stream;
    vorbis_info sink;
    vorbis_comment received;
    vorbis_dsp_state decoder = { 0 };
    vorbis_block synthesis = { 0 };
    int count = 0;
    float squared_error = 0;

    /* Release all encoder memory before opening the independent decoder. */
    int rc = encode_stream(&stream);
    if (rc) {
        return rc;
    }

    vorbis_info_init(&sink);
    vorbis_comment_init(&received);
    for (int i = 0; i < 3; i++) {
        CHECK(vorbis_synthesis_headerin(&sink, &received, &stream.packets[i]) == 0);
    }
    CHECK(sink.rate == 8000 && sink.channels == 1);
    CHECK(vorbis_comment_query_count(&received, "description") == 1);
    const char *tag = vorbis_comment_query(&received, "description", 0);
    CHECK(tag && strcmp(tag, "Bouffalo audio codec self-test") == 0);
    CHECK(vorbis_synthesis_init(&decoder, &sink) == 0);
    CHECK(vorbis_block_init(&decoder, &synthesis) == 0);

    for (unsigned i = 3; i < stream.count; ++i) {
        CHECK(vorbis_synthesis(&synthesis, &stream.packets[i]) == 0);
        CHECK(vorbis_synthesis_blockin(&decoder, &synthesis) == 0);
        float **output = NULL;
        int n = vorbis_synthesis_pcmout(&decoder, &output);
        CHECK(n >= 0 && n <= samples - count);
        for (int i = 0; i < n; i++) {
            float diff = output[0][i] - reference_sample(count++);
            squared_error += diff * diff;
        }
        CHECK(vorbis_synthesis_read(&decoder, n) == 0);
    }
    CHECK(count == samples);
    /* Require at least 10 dB SNR for this lossy codec. Input power is 0.125. */
    CHECK(squared_error < 0.0125f * samples);

out:
    vorbis_block_clear(&synthesis);
    vorbis_dsp_clear(&decoder);
    vorbis_comment_clear(&received);
    vorbis_info_clear(&sink);
    return rc;
}
