# ECGR-5101 USB Bootloader

## Video Demonstration

- https://youtube.com/shorts/0GEtx3ZQxck?si=V4YRIZr1XlWQXLBl

USB firmware bootloader for the STM32 NUCLEO-L496ZG-P.

## Features

- USB CDC firmware updates with acknowledgements, retries, CRC-32, and safe
  flash writes.
- Encrypted firmware updates using AES-128-CTR and AES-CMAC authentication.
- Fast blue LD2 heartbeat while the bootloader is active.
- Bootloader status and application-launch countdown messages.
- Automatic application launch after 10 seconds, or immediate launch when B1
  is pressed.

## Windows workflow

Use VS Code for the STM32 project and its build/program actions. Use the VS
Code integrated Bash terminal only to run the Python firmware sender.

### 1. Open the project

Open this repository folder in VS Code:

```text
ECGR-5101-USB-Bootloader
```

Install the VS Code extensions needed for C/C++, CMake, and STM32 development.
Connect the board through its ST-LINK USB connector.

### 2. Build and program the bootloader

Open the `Lab3_Bootloader` CMake project, select the `Debug` preset, and use
the VS Code STM32/CMake build action. Then use the STM32 flash/program action
to program the board through ST-LINK.

The bootloader image is:

```text
Lab3_Bootloader/build/Debug/Lab3_Bootloader.elf
```

The programming operation should report that the download was verified
successfully. This initial ST-LINK operation installs the bootloader; it is
not the normal application-update path.

### 3. Build an application

Open the `Lab3_Application` CMake project, select the `Debug` preset, and use
the VS Code build action. The normal application image is:

```text
Lab3_Application/build/Debug/Lab3_Application.bin
```

Build the application in VS Code, but send it through the bootloader in the
next step. Do not program the application directly over ST-LINK when testing
the bootloader update process.

### 4. Send the application through the bootloader

Connect the board through its USB user/OTG connector. In VS Code, open an
integrated **Bash** terminal at the repository root and install the Python
packages once:

```bash
python -m pip install pyserial cryptography
```

In `firmware_sender.py`, set the Windows serial port, for example:

```python
COM_PORT = "COM4"
```

Then run the sender from the same Bash terminal:

```bash
python firmware_sender.py
```

The sender displays encryption information, packet acknowledgements, CRC
verification, and the countdown before the application launches.

### 5. Send the alternate red-LED application

The normal application uses the green LED. A separate red-LED demonstration
image is included here:

```text
Lab3_Application/alternate_red/main.c
Lab3_Application/alternate_red/Lab3_Application_Red.bin
```

Run this command from the VS Code Bash terminal to send it through the
bootloader:

```bash
python -c "import firmware_sender; firmware_sender.BIN_PATH = './Lab3_Application/alternate_red/Lab3_Application_Red.bin'; firmware_sender.main()"
```

After the countdown, the red LD3 LED remains on. This provides a visible way
to demonstrate that a different application was transferred.

## Memory layout

- Bootloader: `0x08000000`
- Application: `0x08010000`
- Application region: 960 KiB

## Encryption demonstration

The encryption utility can display encrypted image metadata:

```bash
python fw_crypto.py encrypt Lab3_Application/alternate_red/Lab3_Application_Red.bin -o red_application.enc
```

The project uses demonstration keys for the assignment. They are not suitable
for production devices.

## Tests

Run the host-side protocol and encryption tests from the VS Code Bash terminal:

```bash
python -m unittest discover -s tests -v
```

The tests cover CRC compatibility, packet retries, image validation,
flash-write behavior, and encrypted updates.
