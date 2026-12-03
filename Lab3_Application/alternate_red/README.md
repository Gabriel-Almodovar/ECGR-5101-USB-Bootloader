# Alternate red-LED application

This folder contains a simple demonstration application for the USB
bootloader. It keeps the NUCLEO-L496ZG-P red LD3 LED continuously on, making
the application visibly different from the normal LD1 blinking application.

- Source: `main.c`
- Prebuilt image: `Lab3_Application_Red.bin`
- Flash address: `0x08010000` through the bootloader update protocol

From the repository root, send it with:

```fish
./.venv/bin/python -c 'import firmware_sender; firmware_sender.BIN_PATH = "./Lab3_Application/alternate_red/Lab3_Application_Red.bin"; firmware_sender.main()'
```
