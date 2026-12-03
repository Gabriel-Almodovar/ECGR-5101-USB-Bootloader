# ECGR-5101 USB Bootloader

## Video Demonstration

- https://youtube.com/shorts/0GEtx3ZQxck?si=V4YRIZr1XlWQXLBl

USB firmware bootloader for the STM32 NUCLEO-L496ZG-P.

## Memory layout

- Bootloader: `0x08000000`
- Application: `0x08010000`
- Application region: 960 KiB

## Features

- USB CDC firmware updates with acknowledgements, retries, CRC-32, and safe
  flash writes.
- Encrypted firmware updates using AES-128-CTR and AES-CMAC authentication.
- Fast blue LD2 heartbeat while the bootloader is active.
- Bootloader status and application-launch countdown messages.
- Automatic application launch after 10 seconds, or immediate launch when B1
  is pressed.

## Build

Build the bootloader and application with the included CMake presets:

```text
cmake --preset Debug
cmake --build --preset Debug
```

Run the commands inside each project directory:

```text
Lab3_Bootloader/
Lab3_Application/
```

These CMake commands also work in Windows PowerShell. Use `py` instead of
`python` if that is the Python command installed on the system.

Build outputs:

```text
Lab3_Bootloader/build/Debug/Lab3_Bootloader.elf
Lab3_Application/build/Debug/Lab3_Application.bin
```

## Flash the bootloader

Connect the board through the ST-LINK connector and run:

```text
STM32_Programmer_CLI -c port=SWD \
  -w Lab3_Bootloader/build/Debug/Lab3_Bootloader.elf \
  -v -rst
```

The programmer should report that the download was verified successfully.

On Windows, use `STM32_Programmer_CLI.exe` or the full path to the executable.
The Windows PowerShell command can be written on one line:

```text
STM32_Programmer_CLI.exe -c port=SWD -w Lab3_Bootloader/build/Debug/Lab3_Bootloader.elf -v -rst
```

## Send application firmware

Connect the board through its USB user/OTG connector. Set the serial port in
`firmware_sender.py`, then run:

```text
python -m pip install pyserial cryptography
python firmware_sender.py
```

The sender reports packet acknowledgements, encryption status, CRC verification,
and the countdown before the application launches.

The sender uses the application image at:

```text
Lab3_Application/build/Debug/Lab3_Application.bin
```

Windows serial ports use names such as `COM4`; Linux serial ports usually use
names such as `/dev/ttyACM0`.

## Alternate red-LED demonstration

The original application remains unchanged. A separate demonstration source
and prebuilt image are provided here:

```text
Lab3_Application/alternate_red/main.c
Lab3_Application/alternate_red/Lab3_Application_Red.bin
```

Send the alternate image with:

```text
python -c "import firmware_sender; firmware_sender.BIN_PATH = './Lab3_Application/alternate_red/Lab3_Application_Red.bin'; firmware_sender.main()"
```

After the countdown, the red LD3 LED remains on.

## Encryption demonstration

The encryption utility can display the encrypted image metadata:

```text
python fw_crypto.py encrypt \
  Lab3_Application/alternate_red/Lab3_Application_Red.bin \
  -o red_application.enc
```

The project uses demonstration keys for the assignment. They are not suitable
for production devices.

In Windows PowerShell, use the encryption command on one line if the wrapped
form is not accepted:

```text
python fw_crypto.py encrypt Lab3_Application/alternate_red/Lab3_Application_Red.bin -o red_application.enc
```

## Tests

Run the host-side protocol and encryption tests with:

```text
python -m unittest discover -s tests -v
```

The tests cover CRC compatibility, packet retries, image validation,
flash-write behavior, and encrypted updates.
