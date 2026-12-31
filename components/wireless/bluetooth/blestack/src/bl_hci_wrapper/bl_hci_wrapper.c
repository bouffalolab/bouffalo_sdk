/*****************************************************************************************
*
* @file bl_hci_wrapper.c
*
* @brief Bouffalo Lab hci wrapper functions
*
* Copyright (C) Bouffalo Lab 2018
*
* History: 2018-08 crealted by llgong @ Shanghai
*
*****************************************************************************************/

#include <string.h>
#include <bt_log.h>
#include "hci_host.h"
#include "bl_hci_wrapper.h"
#include "hci_driver.h"
#include <bt_errno.h>
#include "byteorder.h"
#include "hci_onchip.h"


#define DATA_MSG_CNT 10

#if (CONFIG_BLE_USING_DYNAMIC_RAM)
static struct rx_msg_struct *data_msg;
static struct k_queue *p_msg_queue;
#define msg_queue (*p_msg_queue)
static uint8_t *g_hci_wrapper_mem_pool = NULL;
#else
struct rx_msg_struct data_msg[DATA_MSG_CNT];
struct k_queue msg_queue;
#endif /* CONFIG_BLE_USING_DYNAMIC_RAM */
#if defined(BFLB_BLE_NOTIFY_ADV_DISCARDED)
extern void ble_controller_notify_adv_discarded(uint8_t *adv_bd_addr, uint8_t adv_type);
#endif

struct rx_msg_struct* bl_find_valid_data_msg()
{
    struct rx_msg_struct empty_msg;
    memset(&empty_msg, 0, sizeof(struct rx_msg_struct));
    
    for(int i = 0; i < DATA_MSG_CNT; i++)
    {
        if(!memcmp(&data_msg[i], &empty_msg, sizeof(struct rx_msg_struct)))
        {
            return (data_msg + i);
        }
    }

    return NULL;
}

int bl_onchiphci_send_2_controller(struct net_buf *buf)
{
    uint16_t opcode;
    uint16_t dest_id = 0x00;
    uint8_t buf_type;
    uint8_t pkt_type;
    hci_pkt_struct pkt;

    buf_type = bt_buf_get_type(buf);
    switch(buf_type)
    {
        case BT_BUF_CMD:
        {
            struct bt_hci_cmd_hdr *chdr;

            if(buf->len < sizeof(struct bt_hci_cmd_hdr))
            {
                return -EINVAL;
            }

            chdr = (void *)buf->data;

            if(buf->len < chdr->param_len)
            {
                return -EINVAL;
            }

            pkt_type = BT_HCI_CMD;
            opcode = sys_le16_to_cpu(chdr->opcode);
            //move buf to the payload
            net_buf_pull(buf, sizeof(struct bt_hci_cmd_hdr));
            pkt.p.hci_cmd.opcode = opcode;
            pkt.p.hci_cmd.param_len = chdr->param_len;
            pkt.p.hci_cmd.params = buf->data;
		
            break;
        }

        case BT_BUF_ACL_OUT:
        {
            struct bt_hci_acl_hdr *acl;
            //connhandle +l2cap field
            uint16_t connhdl_l2cf, tlt_len;

            if(buf->len < sizeof(struct bt_hci_acl_hdr))
            {
                return -EINVAL;
            }
		
            pkt_type = BT_HCI_ACL_DATA;
            acl = (void *)buf->data;
            tlt_len = sys_le16_to_cpu(acl->len);
            connhdl_l2cf = sys_le16_to_cpu(acl->handle);
            //move buf to the payload
            net_buf_pull(buf, sizeof(struct bt_hci_acl_hdr));

            if(buf->len < tlt_len)
            {
                return -EINVAL;
            }

            //get connection_handle
            dest_id = bt_acl_handle(connhdl_l2cf);
            pkt.p.acl_data.conhdl = dest_id;
            pkt.p.acl_data.pb_bc_flag = bt_acl_flags(connhdl_l2cf);
            pkt.p.acl_data.len = tlt_len;
            pkt.p.acl_data.buffer = (uint8_t *)buf->data;

            break;
        }
	
        default:
            return -EINVAL;
    }

    return bt_onchiphci_send(pkt_type, dest_id, &pkt);
}

void bl_packet_to_host(uint8_t pkt_type, uint16_t src_id, uint8_t *param, uint8_t param_len, struct net_buf *buf)
{
    uint16_t tlt_len;
    bool prio = true;
    uint8_t nb_h2c_cmd_pkts = 0x01;

    uint8_t *buf_data = net_buf_tail(buf);
    bt_buf_set_rx_adv(buf, false);

    switch(pkt_type)
    {
        case BT_HCI_CMD_CMP_EVT:
        {
            tlt_len = BT_HCI_EVT_CC_PARAM_OFFSET + param_len;
            *buf_data++ = BT_HCI_EVT_CMD_COMPLETE;
            *buf_data++ = BT_HCI_CCEVT_HDR_PARLEN + param_len;
            *buf_data++ = nb_h2c_cmd_pkts;
            sys_put_le16(src_id, buf_data);
            buf_data += 2; 
            memcpy(buf_data, param, param_len);
            break;
        }
        case BT_HCI_CMD_STAT_EVT:
        {
            tlt_len = BT_HCI_CSEVT_LEN;
            *buf_data++ = BT_HCI_EVT_CMD_STATUS;
            *buf_data++ = BT_HCI_CSVT_PARLEN;
            *buf_data++ = *(uint8_t *)param;
            *buf_data++ = nb_h2c_cmd_pkts;
            sys_put_le16(src_id, buf_data);
            break;
        }
        case BT_HCI_LE_EVT:
        {
            prio = false;
            bt_buf_set_type(buf, BT_BUF_EVT);
#if defined(BFLB_BLE_PATCH_SCAN_ADDR_FILTER)
            if(param[0] == BT_HCI_EVT_LE_ADVERTISING_REPORT ||
               param[0] == BT_HCI_EVT_LE_DIRECT_ADV_REPORT)
#else
            if(param[0] == BT_HCI_EVT_LE_ADVERTISING_REPORT)
#endif
            {
                bt_buf_set_rx_adv(buf, true);
            }
            tlt_len = BT_HCI_EVT_LE_PARAM_OFFSET + param_len;
            *buf_data++ = BT_HCI_EVT_LE_META_EVENT;
            *buf_data++ = param_len;
            memcpy(buf_data, param, param_len);	
            break;
        }
        case BT_HCI_EVT:
        {
            /*
            Notice: If BFLB_BLE_NOT_ALLOCATE_RX_NETBUF_FOR_NUM_OF_COMPLETED_PKTS_EVT is enabled,
            directly handle BT_HCI_EVT_NUM_COMPLETED_PACKETS in bl_onchiphci_rx_packet_handler instead of bt_recv_prio.
            */
            #if !defined (BFLB_BLE_NOT_ALLOCATE_RX_NETBUF_FOR_NUM_OF_COMPLETED_PKTS_EVT)
            if(src_id != BT_HCI_EVT_NUM_COMPLETED_PACKETS)
            #endif
            {
                prio = false;
            }

            bt_buf_set_type(buf, BT_BUF_EVT);
            tlt_len = BT_HCI_EVT_LE_PARAM_OFFSET + param_len;
            *buf_data++ = src_id;
            *buf_data++ = param_len;
            memcpy(buf_data, param, param_len);
            break;
        }
       #if defined(CONFIG_BT_CONN)
        case BT_HCI_ACL_DATA:
        {
            prio = false;
            bt_buf_set_type(buf, BT_BUF_ACL_IN);
            tlt_len = bt_onchiphci_handle_rx_acl(param, buf_data);
            break;
        }
        #endif
        #if !defined(BL702) && !defined(BL602)
        case BT_HCI_DBG_EVT:
        {
            prio = false;
            bt_buf_set_type(buf, BT_BUF_EVT);
            tlt_len = BT_HCI_EVT_DBG_PARAM_OFFSET + param_len;
            *buf_data++ = BT_HCI_EVT_VENDOR;
            *buf_data++ = param_len;
            memcpy(buf_data, param, param_len);
            break;
        }
        #endif
        default:
        {
            net_buf_unref(buf);
            return;
        }
    }

    net_buf_add(buf, tlt_len);

    if(prio)
    {
        bt_recv_prio(buf);
    }
    else
    {
        hci_driver_enque_recvq(buf);
    }

}

void bl_trigger_queued_msg()
{
    struct net_buf *buf= NULL;
    struct rx_msg_struct *msg = NULL;
    uint8_t *param = NULL;

    do
    {
        unsigned int lock = irq_lock();

        if(k_queue_is_empty(&msg_queue))
        {
            irq_unlock(lock);
            break;
        }

        if(bt_buf_get_rx_avail_cnt() <= CONFIG_BT_RX_BUF_RSV_COUNT)
        {
            irq_unlock(lock);
            break;
        }

        buf = bt_buf_get_rx(BT_BUF_ACL_IN, K_NO_WAIT);
        if(!buf)
        {
            irq_unlock(lock);
            break;
        }

        msg = k_fifo_get(&msg_queue, K_NO_WAIT);

        BT_ASSERT(msg);

        bl_packet_to_host(msg->pkt_type, msg->src_id, msg->param, msg->param_len, buf);

        param = msg->param;

        memset(msg, 0, sizeof(struct rx_msg_struct));

        irq_unlock(lock);

        if(param)
        {
            k_free(param);
        }
    }
    while(buf);

}

static void bl_onchiphci_rx_packet_handler(uint8_t pkt_type, uint16_t src_id, uint8_t *param, uint8_t param_len)
{
    struct net_buf *buf = NULL;
    struct rx_msg_struct *rx_msg = NULL;

    if(pkt_type == BT_HCI_CMD_CMP_EVT || pkt_type == BT_HCI_CMD_STAT_EVT)
    {
        buf = bt_buf_get_cmd_complete(K_FOREVER);
        bl_packet_to_host(pkt_type, src_id, param, param_len, buf);
        return;
    }
    #if defined(CONFIG_BT_OBSERVER) || defined(CONFIG_BT_CENTRAL) || defined(CONFIG_BT_ALLROLES)
#if defined(BFLB_BLE_PATCH_SCAN_ADDR_FILTER)
    else if(pkt_type == BT_HCI_LE_EVT && (param[0] == BT_HCI_EVT_LE_ADVERTISING_REPORT ||
             param[0] == BT_HCI_EVT_LE_DIRECT_ADV_REPORT))
#else
    else if(pkt_type == BT_HCI_LE_EVT && param[0] == BT_HCI_EVT_LE_ADVERTISING_REPORT)
#endif
    {
        if(bt_buf_get_rx_avail_cnt() <= CONFIG_BT_RX_BUF_RSV_COUNT){
            BT_INFO("Discard adv report.");
            #if defined(BFLB_BLE_NOTIFY_ADV_DISCARDED)
            ble_controller_notify_adv_discarded(&param[4], param[2]);
            #endif
            return;
        }
        buf = bt_buf_get_rx(BT_BUF_ACL_IN, K_NO_WAIT);
        if(buf)
            bl_packet_to_host(pkt_type, src_id, param, param_len, buf);
        return;
    }
    #endif /*(CONFIG_BT_OBSERVER || CONFIG_BT_CENTRAL || CONFIG_BT_ALLROLES)*/
    else
    {
        #if defined(BFLB_BLE_NOT_ALLOCATE_RX_NETBUF_FOR_NUM_OF_COMPLETED_PKTS_EVT)
        if(pkt_type == BT_HCI_EVT && src_id == BT_HCI_EVT_NUM_COMPLETED_PACKETS){
            BT_ASSERT(param);
            extern void hci_num_completed_packets(struct bt_hci_evt_num_completed_packets *evt);
            hci_num_completed_packets((struct bt_hci_evt_num_completed_packets *)param);
            return;
        }else
        #endif
        {
            if(pkt_type != BT_HCI_ACL_DATA){
                /* Using the reserved buf (CONFIG_BT_RX_BUF_RSV_COUNT) firstly. */
                buf = bt_buf_get_rx(BT_BUF_ACL_IN, K_NO_WAIT);
                if(buf){
                    bl_packet_to_host(pkt_type, src_id, param, param_len, buf);
                    return;
                }
            }

            rx_msg = bl_find_valid_data_msg();
        }
    }

    BT_ASSERT(rx_msg);

    rx_msg->pkt_type = pkt_type;
    rx_msg->src_id = src_id;
    rx_msg->param_len = param_len;
    if(param_len)
    {
        rx_msg->param = k_malloc(param_len);
        memcpy(rx_msg->param, param, param_len);
    }

    k_fifo_put(&msg_queue, rx_msg);

    bl_trigger_queued_msg();

}

uint8_t bl_onchiphci_interface_init(void)
{
	int err;

#if (CONFIG_BLE_USING_DYNAMIC_RAM)
	const size_t data_msg_size = MEM_ALIGN_32(DATA_MSG_CNT * sizeof(struct rx_msg_struct));
	const size_t msg_queue_size = MEM_ALIGN_32(sizeof(struct k_queue));

	const size_t total_size = data_msg_size + msg_queue_size;

	g_hci_wrapper_mem_pool = (uint8_t *)k_malloc(total_size);
	if (!g_hci_wrapper_mem_pool) {
		BT_ERR("Failed to allocate hci_wrapper mem pool: %u bytes", total_size);
		return 1;
	}
	memset(g_hci_wrapper_mem_pool, 0, total_size);

	data_msg = (struct rx_msg_struct *)(g_hci_wrapper_mem_pool + 0);
	p_msg_queue = (struct k_queue *)(g_hci_wrapper_mem_pool + data_msg_size);
#else
	memset(data_msg, 0, DATA_MSG_CNT * sizeof(struct rx_msg_struct));
#endif /* CONFIG_BLE_USING_DYNAMIC_RAM */
	k_queue_init(&msg_queue, DATA_MSG_CNT);

	err = bt_onchiphci_interface_init(bl_onchiphci_rx_packet_handler);
	if (err) {
#if (CONFIG_BLE_USING_DYNAMIC_RAM)
		k_free(g_hci_wrapper_mem_pool);
		g_hci_wrapper_mem_pool = NULL;
		data_msg = NULL;
		p_msg_queue = NULL;
#endif
		return err;
	}

	return 0;
}

void bl_onchiphci_interface_deinit(void)
{
    struct rx_msg_struct *msg;

    do{
        msg = k_fifo_get(&msg_queue, K_NO_WAIT);
        if(msg)
        {
            if(msg->param)
            {
                k_free(msg->param);
            }
        }
        else
        {
            break;
        }
    }while(1);

    k_queue_free(&msg_queue);

#if (CONFIG_BLE_USING_DYNAMIC_RAM)
    if (g_hci_wrapper_mem_pool) {
        k_free(g_hci_wrapper_mem_pool);
        g_hci_wrapper_mem_pool = NULL;
    }
    data_msg = NULL;
    p_msg_queue = NULL;
#endif /* CONFIG_BLE_USING_DYNAMIC_RAM */
}
