// PC-test stand-in for the CubeMX USB CDC header
#ifndef USBD_CDC_IF_H
#define USBD_CDC_IF_H
#include <stddef.h>
#include <stdint.h>
uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len);
#endif
