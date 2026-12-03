import sys
import time
import zlib

try:
    import serial
except ImportError:  # The packet-building helpers can still be used by host tests.
    serial = None

COM_PORT = "/dev/ttyACM0"
BIN_PATH = "./Lab3_Application/build/Debug/Lab3_Application.bin"

MAGIC = b"\xDE\xAD\xBE\xEF"
CHUNK_SIZE = 40
MAX_RETRIES = 10
AUTO_LAUNCH_DELAY_SECONDS = 10

# Must match FW_ENCRYPTED_UPDATES in the bootloader's blusb.h.
# Encryption needs: pip install cryptography
ENCRYPT = True

# Value of the ack byte in the bootloader's reply (see blusb.h)
ACK_NACK = 0
ACK_OK = 1
ACK_IMAGE_BAD = 2

def calc_crc(data):
    # CRC-32 (IEEE), the same algorithm as crc32_compute() in the bootloader's blcrc.c
    return zlib.crc32(data) & 0xFFFFFFFF

def gen_packet(chunk, pkt_id, payload_crc, payload_size, offset):
    pkt = MAGIC
    pkt += (len(chunk) + len(MAGIC) + 2 + 2 + 4 + 4 + 4 + 4).to_bytes(2, "little")
    pkt += pkt_id.to_bytes(2, "little")
    pkt += calc_crc(chunk).to_bytes(4, "little")
    pkt += payload_crc.to_bytes(4, "little")
    pkt += payload_size.to_bytes(4, "little")
    pkt += offset.to_bytes(4, "little")
    pkt += chunk
    return pkt

def build_packets(firmware_data, encrypt=ENCRYPT):
    # With encryption, packet 0 carries the fw_crypto header (padded to one
    # chunk) and the encrypted image follows from packet 1. The image CRC still
    # covers the plaintext, since that is what the bootloader writes to flash.
    payload_crc = calc_crc(firmware_data)
    payload_size = len(firmware_data)
    chunks = []
    if encrypt:
        import fw_crypto
        header, data = fw_crypto.encrypt_image(firmware_data, *fw_crypto.load_keys())
        chunks.append(header.ljust(CHUNK_SIZE, b"\x00"))
    else:
        data = firmware_data
    chunks += [data[off:off + CHUNK_SIZE] for off in range(0, len(data), CHUNK_SIZE)]
    return [gen_packet(chunk, pkt_id, payload_crc, payload_size, pkt_id * CHUNK_SIZE)
            for pkt_id, chunk in enumerate(chunks)]

def send_packet(ser, pkt, this_pkt_id):
    # Sends one packet until the bootloader accepts it; returns the ack byte
    # (ACK_OK or ACK_IMAGE_BAD). Gives up after MAX_RETRIES attempts.
    for attempt in range(1, MAX_RETRIES + 1):
        print(f"[+] Sending packet {this_pkt_id}" + (f" (attempt {attempt})" if attempt > 1 else ""))
        ser.write(pkt)

        header_len = 8
        response_buf = ser.read(header_len)

        if len(response_buf) < header_len:
            print("[-] ACK timed out; retrying")
            ser.reset_input_buffer()
            continue

        magic_bytes, expected_len, pkt_id = response_buf[0:4], int.from_bytes(response_buf[4:6], "little"), int.from_bytes(response_buf[6:8], "little")

        if magic_bytes != MAGIC:
            print("[-] ERROR: Invalid magic bytes:", magic_bytes.hex())
            ser.reset_input_buffer()
            continue

        if expected_len > header_len:
            response_buf += ser.read(expected_len - header_len)
        if len(response_buf) < expected_len:
            print("[-] Reply cut short; retrying")
            continue

        ack = response_buf[header_len]

        if pkt_id != this_pkt_id or ack == ACK_NACK:
            print(f"[-] NACK received for {pkt_id}; retrying")
            continue

        print(f"[+] Received ACK for {pkt_id}")
        return ack

    sys.exit(f"[-] Packet {this_pkt_id} failed {MAX_RETRIES} times; giving up")

def main():
    if serial is None:
        sys.exit("[-] pyserial is required to send firmware; install it with: pip install pyserial")

    with open(BIN_PATH, "rb") as file:
        firmware_data = file.read()

    pkts = build_packets(firmware_data)
    print(f"Firmware: {len(firmware_data)} bytes, CRC-32 0x{calc_crc(firmware_data):08X}, "
          f"{'encrypted, ' if ENCRYPT else ''}{len(pkts)} packets")

    ser = serial.Serial(port=COM_PORT, baudrate=115200, timeout=60)
    print(f"Connected to {ser.name}")
    print("[BOOT] USB bootloader update session active")

    ack = ACK_NACK
    for pkt_id, pkt in enumerate(pkts):
        ack = send_packet(ser, pkt, pkt_id)

    ser.close()

    if ack == ACK_IMAGE_BAD:
        sys.exit("[-] Bootloader rejected the flashed image (CRC or encryption tag mismatch); it will not launch it. Run the script again.")
    print("[+] Update complete; image CRC verified by the bootloader")

    for seconds_remaining in range(AUTO_LAUNCH_DELAY_SECONDS, 0, -1):
        print(f"[BOOT] Application launches in {seconds_remaining} second"
              f"{'s' if seconds_remaining != 1 else ''}")
        time.sleep(1)
    print("[BOOT] Launching application now")

if __name__ == "__main__":
    main()
