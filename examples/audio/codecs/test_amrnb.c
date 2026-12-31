#include <stdint.h>
#include <string.h>
#include <amrnb/gsmamr_dec.h>
#include "vectors/amrnb.h"

int test_amrnb(void)
{
    void *decoder = NULL;
    Word16 pcm[L_FRAME];
    int status = 0;

    if (GSMInitDecode(&decoder, NULL) != 0 || !decoder) {
        return __LINE__;
    }

    /* Exercise all eight AMR-NB speech rates using consecutive 20 ms frames. */
    for (unsigned mode = AMR_475; mode <= AMR_122; ++mode) {
        uint8_t packet[sizeof(amrnb_frames[0])];
        memcpy(packet, amrnb_frames[mode], sizeof(packet));
        if (packet[0] != ((mode << 3) | 4U) ||
            AMRDecode(decoder, (enum Frame_Type_3GPP)mode, packet + 1, pcm, MIME_IETF) != WmfDecBytesPerFrame[mode]) {
            status = __LINE__;
            break;
        }
        uint32_t checksum = 2166136261U;
        for (unsigned i = 0; i < L_FRAME; ++i) {
            checksum = (checksum ^ (uint16_t)pcm[i]) * 16777619U;
        }
        if (checksum != amrnb_checksum[mode]) {
            status = __LINE__;
            break;
        }
    }
    GSMDecodeFrameExit(&decoder);
    return status;
}
