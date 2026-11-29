#ifndef BLUSB_H
#define BLUSB_H

#include <stdint.h>

#define USB_BUF_SIZE 1024
#define CHUNK_SIZE 40

#pragma pack(push, 1)
typedef struct {
    uint8_t magic[4];
    uint16_t length;
    uint16_t pkt_id;
} packet_header_t;

typedef struct {
    packet_header_t header;
    uint32_t crc_checksum;
    uint32_t total_crc_checksum;
    uint32_t total_length;
    uint32_t offset;
    uint8_t content[CHUNK_SIZE];
} rx_packet_t;

typedef struct {
    packet_header_t header;
    uint8_t ack;
} tx_packet_t;
#pragma pack(pop)


int process_usb_frame(uint8_t *buf, uint32_t len);
int parse_packet(rx_packet_t *pkt, uint32_t len, tx_packet_t *ack_pkt);
void init_session(rx_packet_t *pkt);
int validate_crc_checksum(uint8_t *data, uint32_t len, uint32_t crc);

#endif // BLUSB_H