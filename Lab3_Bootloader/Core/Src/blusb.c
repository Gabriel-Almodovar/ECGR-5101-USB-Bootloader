#include "blusb.h"
#include "blflash.h"
#include "usbd_cdc_if.h"
#include <stdint.h>
#include <string.h>

uint8_t usb_buf[USB_BUF_SIZE];
uint8_t usb_offset = 40;

uint32_t bytes_written;
uint16_t next_packet;

const uint8_t MAGIC_BYTES[] = {0xDE, 0xAD, 0xBE, 0xEF};

void init_session(rx_packet_t *pkt) {
    erase_app_flash(pkt->total_length);
    bytes_written = 0;
    next_packet = 0;
}

int process_usb_frame(uint8_t *buf, uint32_t len) {
    tx_packet_t ack_pkt;

    if (len >= USB_BUF_SIZE) {
        return 1;
    }

    memset(&usb_buf, 0, USB_BUF_SIZE);
    memcpy(&usb_buf, buf, len);

    memcpy(&ack_pkt.header.magic, MAGIC_BYTES, 4);
    ack_pkt.header.length = sizeof(tx_packet_t);

    int status = parse_packet((rx_packet_t*)usb_buf, len, &ack_pkt);

    if (!status) {
        ack_pkt.ack = 1;
    } else {
        ack_pkt.ack = 0;
    }

    CDC_Transmit_FS((uint8_t*)&ack_pkt, sizeof(tx_packet_t));

    return 0;
}

int parse_packet(rx_packet_t *pkt, uint32_t len, tx_packet_t *ack_pkt) {
    ack_pkt->header.pkt_id = 0xFFFF; // 0xFFFF for NACK packet ID when invalid packet
    if (memcmp(pkt->header.magic, MAGIC_BYTES, 4)) {
        return 1;
    }
    if (pkt->header.length != (uint16_t)len) {
        return 1;
    }
    
    if (pkt->header.pkt_id == 0) {
        init_session(pkt);
    }

    if (pkt->header.pkt_id > next_packet) {
        return 1;
    }
    ack_pkt->header.pkt_id = pkt->header.pkt_id; // If valid packet but corrupted data, respond with actual ID
    if (pkt->header.pkt_id < next_packet) {
        return 0; // Already processed
    }
    if ((uint32_t)(pkt->header.pkt_id) * CHUNK_SIZE != pkt->offset) {
        return 1;
    }

    uint32_t content_length = (uint32_t)(pkt->header.length) - offsetof(rx_packet_t, content);

    if (content_length > CHUNK_SIZE) {
        return 1;
    }
    if (!validate_crc_checksum(pkt->content, content_length, pkt->crc_checksum)) {
        return 1;
    }

    // TODO: Flash chunk
    write_flash((uint8_t*)(APP_FLASH_START + pkt->offset), pkt->content, content_length);
    bytes_written += content_length;
    next_packet++;

    if (bytes_written == pkt->total_length && validate_crc_checksum((uint8_t*)APP_FLASH_START, pkt->total_length, pkt->total_crc_checksum)) {
        // Will jump after sending ACK
        __NOP();
    }

    return 0;
}

int validate_crc_checksum(uint8_t *data, uint32_t len, uint32_t crc) {
    return 1; // To be implemented
}