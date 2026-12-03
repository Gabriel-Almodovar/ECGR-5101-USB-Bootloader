#include "blusb.h"
#include "blcrc.h"
#include "blflash.h"
#include "fw_crypto.h"
#include "usbd_cdc_if.h"
#include <stdint.h>
#include <string.h>

uint8_t usb_buf[USB_BUF_SIZE];
uint8_t usb_offset = 40;

uint32_t bytes_written;
uint16_t next_packet;

volatile update_state_t update_state = UPDATE_IDLE;

const uint8_t MAGIC_BYTES[] = {0xDE, 0xAD, 0xBE, 0xEF};

#if FW_ENCRYPTED_UPDATES
static FwCrypto_Header fw_header;

// Packet 0 carries the encryption header instead of firmware. Check its CRC
// and the header before init_session() erases anything.
static int start_encrypted_session(rx_packet_t *pkt, uint32_t content_length) {
    if (!validate_crc_checksum(pkt->content, content_length, pkt->crc_checksum)) {
        return 1;
    }
    if (!FwCrypto_ParseHeader(pkt->content, content_length, &fw_header) ||
        fw_header.imageLength != pkt->total_length) {
        return 1; // Not an encrypted image, or the header doesn't match the packets
    }
    FwCrypto_Start(&fw_header);
    return 0;
}
#endif

// The finished image failed its check. Erase the app's first page (its vector
// table) so Boot_IsApplicationValid() rejects it, even after a reset.
static int reject_image(void) {
    update_state = UPDATE_FAILED;
    erase_app_flash(1);
    return ACK_IMAGE_BAD;
}

int init_session(rx_packet_t *pkt) {
    bytes_written = 0;
    next_packet = 0;

    // From here until the full image CRC passes, the app region is not a
    // complete program, so main() must not launch it.
    update_state = UPDATE_IN_PROGRESS;

    return erase_app_flash(pkt->total_length);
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

    ack_pkt.ack = (uint8_t)parse_packet((rx_packet_t*)usb_buf, len, &ack_pkt);

    CDC_Transmit_FS((uint8_t*)&ack_pkt, sizeof(tx_packet_t));

    return 0;
}

// Returns the ack byte to send back: ACK_OK, ACK_NACK or ACK_IMAGE_BAD
int parse_packet(rx_packet_t *pkt, uint32_t len, tx_packet_t *ack_pkt) {
    ack_pkt->header.pkt_id = 0xFFFF; // 0xFFFF for NACK packet ID when invalid packet
    if (memcmp(pkt->header.magic, MAGIC_BYTES, 4)) {
        return ACK_NACK;
    }
    if (pkt->header.length != (uint16_t)len) {
        return ACK_NACK;
    }

    uint32_t content_length = (uint32_t)(pkt->header.length) - offsetof(rx_packet_t, content);

    if (content_length > CHUNK_SIZE) {
        return ACK_NACK;
    }

    if (pkt->header.pkt_id == 0) {
#if FW_ENCRYPTED_UPDATES
        if (start_encrypted_session(pkt, content_length)) {
            return ACK_NACK;
        }
#endif
        if (init_session(pkt)) {
            return ACK_NACK; // Image too big for the app region, or erase failed
        }
    }

    if (pkt->header.pkt_id > next_packet) {
        return ACK_NACK;
    }
    ack_pkt->header.pkt_id = pkt->header.pkt_id; // If valid packet but corrupted data, respond with actual ID
    if (pkt->header.pkt_id < next_packet) {
        // Already processed; the host is resending because our ACK was lost.
        // If that was the last packet, repeat the result of the image check.
        return (update_state == UPDATE_FAILED) ? ACK_IMAGE_BAD : ACK_OK;
    }
    if ((uint32_t)(pkt->header.pkt_id) * CHUNK_SIZE != pkt->offset) {
        return ACK_NACK;
    }

    if (!validate_crc_checksum(pkt->content, content_length, pkt->crc_checksum)) {
        return ACK_NACK;
    }

#if FW_ENCRYPTED_UPDATES
    if (pkt->header.pkt_id == 0) {
        next_packet++; // Header packet: nothing to write
        return ACK_OK;
    }
    // Firmware starts at packet 1, so its flash offset is one chunk behind the
    // packet's offset. Decrypt in place, after the chunk CRC passed.
    uint32_t flash_offset = pkt->offset - CHUNK_SIZE;
    FwCrypto_DecryptAt(flash_offset, pkt->content, content_length);
#else
    uint32_t flash_offset = pkt->offset;
#endif

    write_flash((uint8_t*)(APP_FLASH_START + flash_offset), pkt->content, content_length);
    bytes_written += content_length;
    next_packet++;

    if (bytes_written == pkt->total_length) {
        // Last packet: check the CRC of what actually ended up in flash, not
        // of what we received, so a bad flash write is caught too.
        if (!validate_crc_checksum((uint8_t*)APP_FLASH_START, pkt->total_length, pkt->total_crc_checksum)) {
            return reject_image();
        }
#if FW_ENCRYPTED_UPDATES
        // The CRC only catches accidents; the tag proves the image was made
        // with our key and not altered.
        if (!FwCrypto_VerifyImage(&fw_header, (const uint8_t*)APP_FLASH_START)) {
            return reject_image();
        }
#endif
        update_state = UPDATE_COMPLETE;
    }

    return ACK_OK;
}

// Returns 1 if the CRC-32 of data matches crc, 0 if not
int validate_crc_checksum(uint8_t *data, uint32_t len, uint32_t crc) {
    return crc32_compute(data, len) == crc;
}
