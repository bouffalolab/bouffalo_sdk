/** @file
 *  @brief protocol
 */
#include "encrypt_layer.h"

static int __pack_encrypt_read (void *p_drv, uint8_t pack_type,
                                uint8_t *dst_id, uint8_t *dst_buf,
                                size_t dst_capacity, uint8_t *dst_len,
                                uint8_t *src_buf, size_t src_len)
{
    struct encrypt *p_enc = p_drv;
    size_t header_len = p_enc->is_head ? 9 : 1;
    if (src_len < header_len) {
        return -PRO_ERROR;
    }
    src_buf += header_len;
    src_len -= header_len;

    if (pack_type == PROTOCOL_TYPE_CMD) {
        p_enc->pyld.pyld_type = PYLD_TYPE_CMD;
    } else {
        p_enc->pyld.pyld_type = PYLD_TYPE_DATA;
    }

    return payload_read(p_enc->pyld_handle, dst_buf, dst_id, dst_capacity,
                        dst_len, src_buf, src_len);
}

static int __pack_encrypt_write (void *p_drv, uint8_t pack_type,
                                 uint8_t src_id, uint8_t *dst_buf,
                                 uint8_t *dst_len, const uint8_t *src_buf,
                                 uint8_t src_len, int16_t remain_len)
{
    struct encrypt *p_enc;
    uint8_t  enc_ctrl = 0;
    uint32_t ctr = 0, mac = 0;

    p_enc = (struct encrypt *)p_drv;
    dst_buf[0] = enc_ctrl;

    if (p_enc->is_head) {
        put_cpu_le32(&dst_buf[1], ctr);
        put_cpu_le32(&dst_buf[5], mac);
        dst_buf += 9;
        *dst_len += 9;
        remain_len -= 9;
    } else {
        dst_buf += 1;
        *dst_len += 1;
        remain_len -= 1;
    }
    p_enc->pyld.pyld_type = PYLD_TYPE_DATA;

    return payload_write(p_enc->pyld_handle, dst_buf, dst_len,
                         src_id, src_buf, src_len, remain_len);
}

const static struct pro_enc_func __g_enc_func = {
    __pack_encrypt_read,
    __pack_encrypt_write
};

enc_handle_t pro_encrypt_init (struct encrypt *p_enc,
                               void *p_drv)
{
    p_enc->pyld_handle = pro_payload_init(&p_enc->pyld, (void *)&p_enc->pyld);
    p_enc->pfnc = &__g_enc_func;
    p_enc->p_drv = p_drv;
    return p_enc;
}
