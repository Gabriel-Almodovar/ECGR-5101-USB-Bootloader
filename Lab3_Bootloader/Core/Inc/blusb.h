#ifndef BLUSB_H
#define BLUSB_H

#include <stdint.h>

#define USB_BUF_SIZE 1024
#define CHUNK_SIZE 40

// 1 = only accept encrypted images (Bonus A): packet 0 carries the fw_crypto
// header, firmware starts at packet 1 and is decrypted before it is written.
// Must match ENCRYPT in firmware_sender.py.
#ifndef FW_ENCRYPTED_UPDATES
#define FW_ENCRYPTED_UPDATES 1
#endif

// Value of the ack byte in each tx_packet_t
#define ACK_NACK      0 // Packet rejected (bad header, bad chunk CRC, out of order); host should resend it
#define ACK_OK        1 // Packet accepted
#define ACK_IMAGE_BAD 2 // Last packet written, but the CRC over the whole image in flash failed

// Firmware update progress, set from the USB receive callback and read by main()
typedef enum {
    UPDATE_IDLE = 0,    // No update started since reset
    UPDATE_IN_PROGRESS, // Packet 0 accepted and app flash erased; app is incomplete
    UPDATE_COMPLETE,    // Whole image written and its CRC matches; safe to launch
    UPDATE_FAILED       // Whole image written but its CRC does not match; do not launch
} update_state_t;

extern volatile update_state_t update_state;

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
int init_session(rx_packet_t *pkt);
int validate_crc_checksum(uint8_t *data, uint32_t len, uint32_t crc);

#endif // BLUSB_H