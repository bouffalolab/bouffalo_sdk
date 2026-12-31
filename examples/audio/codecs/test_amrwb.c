#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <amrwb/pvamrwbdecoder.h>
#include <amrwb/pvamrwbdecoder_api.h>
#include "vectors/amrwb.h"

int test_amrwb(void)
{
    int32 size = pvDecoder_AmrWbMemRequirements();
    void *workspace = size > 0 ? calloc(1, (size_t)size) : NULL;
    if (!workspace) {
        return __LINE__;
    }
    void *decoder = NULL;
    int16 *scratch = NULL;
    RX_State_wb rx = {0};
    int16 bits[KAMRWB_NB_BITS_MAX];
    int16 pcm[AMR_WB_PCM_FRAME];
    int status = 0;

    pvDecoder_AmrWb_Init(&decoder, workspace, &scratch);
    /* Exclude the final SID mode. Each speech frame produces 320 PCM samples. */
    for (unsigned index = 0; index < NUM_OF_MODES - 1; ++index) {
        uint8_t packet[sizeof(amrwb_frames[0])];
        memcpy(packet, amrwb_frames[index], sizeof(packet));
        if (!decoder || !scratch || packet[0] != ((index << 3) | 4U)) {
            status = __LINE__;
            break;
        }
        int16 mode = (int16)index;
        int16 type = -1;
        int16 samples = 0;
        mime_unsorting(packet + 1, bits, &type, &mode, 1, &rx);
        if (type != 0 || mode != (int16)index ||
            pvDecoder_AmrWb(mode, bits, pcm, &samples, decoder, type, scratch) != 0 ||
            samples != AMR_WB_PCM_FRAME) {
            status = __LINE__;
            break;
        }
        /* OpenCORE returns 14-bit speech in a 16-bit container. */
        uint32_t checksum = 2166136261U;
        for (unsigned i = 0; i < AMR_WB_PCM_FRAME; ++i) {
            checksum = (checksum ^ ((uint16_t)pcm[i] & 0xfffcU)) * 16777619U;
        }
        if (checksum != amrwb_checksum[index]) {
            status = __LINE__;
            break;
        }
    }
    free(workspace);
    return status;
}
