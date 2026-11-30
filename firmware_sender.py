import serial

COM_PORT = "COM4"

ser = serial.Serial(port=COM_PORT, baudrate=115200, timeout=60)
print(f"Connected to {ser.name}")

MAGIC = b"\xDE\xAD\xBE\xEF"
CHUNK_SIZE = 40

def get_len_from_header(header, pkt):
    return len(pkt)

def calc_crc(data):
    return 0xdeadbeef # To be implemented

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

def send_packet(pkt, this_pkt_id):
    print(f"[+] Sending packet {this_pkt_id}")
    ser.write(pkt)

    header_len = 8
    response_buf = ser.read(header_len)
    header = response_buf[0:header_len]
    magic_bytes, expected_len, pkt_id = header[0:4], int.from_bytes(header[4:6], "little"), int.from_bytes(header[6:8], "little")

    if len(response_buf) == 0:
        print("[-] ACK timed out; retrying")
        return send_packet(pkt, this_pkt_id)

    if magic_bytes != MAGIC:
        print("[-] ERROR: Invalid magic bytes:", magic_bytes.hex())

    while len(response_buf) < expected_len:
        response_buf += ser.read_all()

    print(f"[+] Received {'ACK' if response_buf[-1] else 'NACK'} for {pkt_id}")

    if not response_buf[-1] or pkt_id != this_pkt_id:
        print(f"[-] NACK received; retrying")
        return send_packet(pkt, this_pkt_id)

with open("./Lab3_Application/build/Debug/Lab3_Application.bin", "rb") as file:
    firmware_data = file.read()
    payload_crc = calc_crc(firmware_data)
    payload_size = len(firmware_data)

    pkt_id = 0
    for offset in range(0, len(firmware_data), CHUNK_SIZE):
        chunk_len = CHUNK_SIZE
        if len(firmware_data) - offset < CHUNK_SIZE:
            chunk_len = len(firmware_data) - offset
        pkt = gen_packet(firmware_data[offset:offset + chunk_len], pkt_id, payload_crc, payload_size, offset)
        send_packet(pkt, pkt_id)
        pkt_id += 1