/**
 * @file hal_usb_ep.c
 * @brief USB device endpoint data path: write to an IN endpoint, read from an OUT endpoint.
 */
#include "hal_usb.h"
#include "bl702_usb.h"

static uint8_t usb_ep_is_enabled(usb_dc_device_t *d, uint8_t ep)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep);

    if (USB_EP_DIR_IS_OUT(ep)) {
        return d->out_ep[ep_idx].ep_ena;
    }
    return d->in_ep[ep_idx].ep_ena;
}

/**
 * @brief Write data to the specified endpoint
 *
 * This function is called to write data to the specified endpoint. The
 * supplied usbd_endpoint_callback function will be called when data is transmitted
 * out.
 *
 * @param dev
 * @param[in]  ep        Endpoint address corresponding to the one
 *                       listed in the device configuration table
 * @param[in]  data      Pointer to data to write
 * @param[in]  data_len  Length of the data requested to write. This may
 *                       be zero for a zero length status packet.
 * @param[out] ret_bytes Bytes scheduled for transmission. This value
 *                       may be NULL if the application expects all
 *                       bytes to be written
 *
 * @return 0 on success, negative errno code on fail.
 */
int usb_dc_ep_write(struct device *dev, const uint8_t ep, const uint8_t *data, uint32_t data_len, uint32_t *ret_bytes)
{
    uint8_t ep_idx;
    uint32_t timeout = 0x00FFFFFF;
    uintptr_t ep_tx_fifo_addr;

    usb_dc_device_t *d = (usb_dc_device_t *)dev;

    ep_idx = USB_EP_GET_IDX(ep);

    /* Check if IN ep */
    if (USB_EP_GET_DIR(ep) != USB_EP_DIR_IN) {
        return -USB_DC_EP_DIR_ERR;
    }

    /* Check if ep enabled */
    if (!usb_ep_is_enabled(d, ep)) {
        return -USB_DC_EP_EN_ERR;
    }

    if (!data && data_len) {
        return -USB_DC_ADDR_ERR;
    }

    /* Check if ep free */
    while (!USB_Is_EPx_RDY_Free(ep_idx) && (d->in_ep[ep_idx].ep_cfg.ep_type != USBD_EP_TYPE_ISOC)) {
        timeout--;

        if (!timeout) {
            return -USB_DC_EP_TIMEOUT_ERR;
        }
    }

    if (!data_len) {
        /* Zero length packet */
        if ((USB_EP_GET_IDX(ep) != 0)) {
            /* Clear NAK and enable ep */
            USB_Set_EPx_Rdy(USB_EP_GET_IDX(ep));
            return USB_DC_OK;
        }
        return USB_DC_OK;
    }

    if (data_len > d->in_ep[ep_idx].ep_cfg.ep_mps) {
        /* Check if transfer len is too big */
        data_len = d->in_ep[ep_idx].ep_cfg.ep_mps;
    }

    /* Wait for FIFO space available */
    do {
        uint32_t avail_space = USB_Get_EPx_TX_FIFO_CNT(ep_idx);

        if (avail_space >= d->in_ep[ep_idx].ep_cfg.ep_mps) {
            break;
        }

        //USB_DC_LOG_ERR("EP%d have remain data\r\n", ep_idx);
    } while (1);

    /*
     * Write data to FIFO, make sure that we are protected against
     * other USB register accesses.  According to "DesignWare Cores
     * USB 1.1/2.0 Device Subsystem-AHB/VCI Databook": "During FIFO
     * access, the application must not access the UDC/Subsystem
     * registers or vendor registers (for ULPI mode). After starting
     * to access a FIFO, the application must complete the transaction
     * before accessing the register."
     */
    ep_tx_fifo_addr = USB_BASE + USB_EP0_TX_FIFO_WDATA_OFFSET + ep_idx * 0x10;

    if ((data_len == 1) && (ep_idx == 0)) {
        USB_Set_EPx_Xfer_Size(EP_ID0, 1);
    } else if (ep_idx == 0) {
        USB_Set_EPx_Xfer_Size(EP_ID0, 64);
    }

    memcopy_to_fifo((void *)ep_tx_fifo_addr, (uint8_t *)data, data_len);
    /* Clear NAK and enable ep */
    if (USB_EP_GET_IDX(ep) != 0)
        USB_Set_EPx_Rdy(USB_EP_GET_IDX(ep));

    if (ret_bytes) {
        *ret_bytes = data_len;
    }

    return USB_DC_OK;
}

/**
 * @brief Read data from the specified endpoint
 *
 * This is similar to usb_dc_ep_read, the difference being that, it doesn't
 * clear the endpoint NAKs so that the consumer is not bogged down by further
 * upcalls till he is done with the processing of the data. The caller should
 * reactivate ep by invoking usb_dc_ep_read_continue() do so.
 *
 * @param dev
 * @param[in]  ep           Endpoint address corresponding to the one
 *                          listed in the device configuration table
 * @param[in]  data         Pointer to data buffer to write to
 * @param[in]  max_data_len Max length of data to read
 * @param[out] read_bytes   Number of bytes read. If data is NULL and
 *                          max_data_len is 0 the number of bytes
 *                          available for read should be returned.
 *
 * @return 0 on success, negative errno code on fail.
 */
int usb_dc_ep_read(struct device *dev, const uint8_t ep, uint8_t *data, uint32_t data_len, uint32_t *read_bytes)
{
    usb_dc_device_t *d = (usb_dc_device_t *)dev;
    uint8_t ep_idx = USB_EP_GET_IDX(ep);
    uint32_t read_count;
    uintptr_t ep_rx_fifo_addr;
    uint32_t timeout = 0x00FFFFFF;

    /* Check if OUT ep */
    if (USB_EP_GET_DIR(ep) != USB_EP_DIR_OUT) {
        return -USB_DC_EP_DIR_ERR;
    }

    /* Check if ep enabled */
    if (!usb_ep_is_enabled(d, ep)) {
        return -USB_DC_EP_EN_ERR;
    }

    if (!data && data_len) {
        return -USB_DC_ADDR_ERR;
    }

    /* Check if ep free */
    while (!USB_Is_EPx_RDY_Free(ep_idx) && (d->out_ep[ep_idx].ep_cfg.ep_type != USBD_EP_TYPE_ISOC)) {
        timeout--;

        if (!timeout) {
            return -USB_DC_EP_TIMEOUT_ERR;
        }
    }

    if (!data_len) {
        if ((USB_EP_GET_IDX(ep) != 0)) {
            /* Clear NAK and enable ep */
            USB_Set_EPx_Rdy(USB_EP_GET_IDX(ep));
            return USB_DC_OK;
        }
    }

    read_count = USB_Get_EPx_RX_FIFO_CNT(ep_idx);
    read_count = read_count < data_len ? read_count : data_len;

    /* Data in the FIFOs is always stored per 8-bit word*/
    ep_rx_fifo_addr = (USB_BASE + USB_EP0_RX_FIFO_RDATA_OFFSET + ep_idx * 0x10);
    fifocopy_to_mem((void *)ep_rx_fifo_addr, data, read_count);

    if (read_bytes) {
        *read_bytes = read_count;
    }

    return USB_DC_OK;
}

/**
 * @brief
 *
 * @param dev
 * @param rb
 * @param ep
 * @return int
 */
int usb_dc_receive_to_ringbuffer(struct device *dev, Ring_Buffer_Type *rb, uint8_t ep)
{
    uint8_t ep_idx;
    uint8_t recv_len;
    static bool overflow_flag = false;

    /* Check if OUT ep */
    if (USB_EP_GET_DIR(ep) != USB_EP_DIR_OUT) {
        return -USB_DC_EP_DIR_ERR;
    }

    /* Check if ep enabled */
    if (!usb_ep_is_enabled((usb_dc_device_t *)dev, ep)) {
        return -USB_DC_EP_EN_ERR;
    }

    ep_idx = USB_EP_GET_IDX(ep);

    recv_len = USB_Get_EPx_RX_FIFO_CNT(ep_idx);

    /*if rx fifo count equal 0,it means last is send nack and ringbuffer is smaller than 64,
    * so,if ringbuffer is larger than 64,set ack to recv next data.
    */
    if (overflow_flag && (Ring_Buffer_Get_Empty_Length(rb) > 64) && (!recv_len)) {
        overflow_flag = false;
        USB_Set_EPx_Rdy(ep_idx);
        return 0;
    } else {
        uintptr_t addr = USB_BASE + 0x11C + (ep_idx - 1) * 0x10;
        Ring_Buffer_Write_Callback(rb, recv_len, fifocopy_to_mem, (void *)addr);

        if (Ring_Buffer_Get_Empty_Length(rb) < 64) {
            overflow_flag = true;
            return -USB_DC_RB_SIZE_SMALL_ERR;
        }

        USB_Set_EPx_Rdy(ep_idx);
        return 0;
    }
}
/**
 * @brief
 *
 * @param dev
 * @param rb
 * @param ep
 * @return int
 */
int usb_dc_send_from_ringbuffer(struct device *dev, Ring_Buffer_Type *rb, uint8_t ep)
{
    uint8_t ep_idx;
    static bool zlp_flag = false;
    static uint32_t send_total_len = 0;

    ep_idx = USB_EP_GET_IDX(ep);

    /* Check if IN ep */
    if (USB_EP_GET_DIR(ep) != USB_EP_DIR_IN) {
        return -USB_DC_EP_DIR_ERR;
    }

    /* Check if ep enabled */
    if (!usb_ep_is_enabled((usb_dc_device_t *)dev, ep)) {
        return -USB_DC_EP_EN_ERR;
    }

    uintptr_t addr = USB_BASE + 0x118 + (ep_idx - 1) * 0x10;

    if (zlp_flag == false) {
        if ((USB_Get_EPx_TX_FIFO_CNT(ep_idx) == USB_FS_MAX_PACKET_SIZE) && Ring_Buffer_Get_Length(rb)) {
            uint32_t actual_len = Ring_Buffer_Read_Callback(rb, USB_FS_MAX_PACKET_SIZE, memcopy_to_fifo, (void *)addr);
            send_total_len += actual_len;

            if (!Ring_Buffer_Get_Length(rb) && (!(send_total_len % 64))) {
                zlp_flag = true;
            }

            USB_Set_EPx_Rdy(ep_idx);
            return 0;
        } else {
            return -USB_DC_RB_SIZE_SMALL_ERR;
        }
    } else {
        zlp_flag = false;
        send_total_len = 0;
        USB_Set_EPx_Rdy(ep_idx);
        return -USB_DC_ZLP_ERR;
    }
}

/**
 * @brief Read the SETUP packet from EP0.
 */
int usb_dc_ep_read_setup(struct device *dev, uint8_t *data, uint32_t data_len, uint32_t *read_bytes)
{
    return usb_dc_ep_read(dev, USB_CONTROL_OUT_EP0, data, data_len, read_bytes);
}
