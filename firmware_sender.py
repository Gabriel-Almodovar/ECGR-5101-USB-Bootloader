import serial

COM_PORT = "COM4"

ser = serial.Serial(port=COM_PORT, baudrate=115200, timeout=1)
print(f"Connected to {ser.name}")

def get_len_from_header(header, pkt):
    return len(pkt)

def send_packet(pkt):
    print(f"[+] Sending: {pkt}")
    ser.write(pkt)
    header_len = 0
    response_buf = ser.read(header_len)
    expected_len = get_len_from_header(response_buf, pkt)
    while len(response_buf) < expected_len:
        response_buf += ser.read_all()

    print(f"[+] Received: {response_buf}")

send_packet(b"Hello world!")