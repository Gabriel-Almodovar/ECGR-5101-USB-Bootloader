#include "blusb.h"
#include "usbd_cdc_if.h"
#include <stdint.h>
#include <string.h>

uint8_t usb_buf[USB_BUF_SIZE];

int process_usb_frame(uint8_t *buf, uint32_t len) {
    if (len >= USB_BUF_SIZE) {
        return 1;
    }

    memcpy(&usb_buf, buf, len);

    CDC_Transmit_FS(usb_buf, (uint16_t)len);

    return 0;
}