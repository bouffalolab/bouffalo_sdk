#include <stdio.h>

int test_aac(void);
int test_mp3(void);
int test_amrnb(void);
int test_amrwb(void);
int test_opus(void);
int test_speex(void);
int test_vorbis(void);
int test_ogg(void);
int test_resampler(void);
int test_sonic(void);
int test_fvad(void);

static const struct {
    const char *name;
    int (*run)(void);
} tests[] = {
    { "AAC-LC decode", test_aac },
    { "MP3 decode", test_mp3 },
    { "AMR-NB decode", test_amrnb },
    { "AMR-WB decode", test_amrwb },
    { "Opus round trip", test_opus },
    { "Speex round trip", test_speex },
    { "Ogg packet round trip", test_ogg },
    { "Vorbis round trip", test_vorbis },
    { "SpeexDSP 48k to 16k", test_resampler },
    { "Sonic speed", test_sonic },
    { "libfvad detection", test_fvad },
};

int main(void)
{
    const unsigned total = sizeof(tests) / sizeof(tests[0]);
    unsigned failures = 0;

    for (unsigned i = 0; i < total; ++i) {
        printf("[codecs] RUN  %s\r\n", tests[i].name);
        int result = tests[i].run();
        if (result) {
            printf("[codecs] FAIL %s (line %d)\r\n", tests[i].name, result);
            ++failures;
        } else {
            printf("[codecs] PASS %s\r\n", tests[i].name);
        }
    }
    printf("[codecs] %u/%u passed\r\n", total - failures, total);
    return failures ? 1 : 0;
}
