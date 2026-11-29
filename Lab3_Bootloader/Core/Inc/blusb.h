#ifndef BLUSB_H
#define BLUSB_H

#include <stdint.h>

#define USB_BUF_SIZE 1024


int process_usb_frame(uint8_t *buf, uint32_t len);

#endif // BLUSB_H