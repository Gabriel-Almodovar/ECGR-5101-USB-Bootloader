# ECGR-5101-USB-Bootloader
USB Bootloader project for ECGR 4101 Advanced Embedded Systems, Lab Group 13

Demo video: TODO: add the unlisted YouTube link

# Project Overview
The bootloader lets the board's application be updated over USB without an ST-LINK programmer. Flash is split into two regions: the bootloader lives at `0x08000000` (64 KB, pages 0 to 31) and the application at `0x08010000` (960 KB, pages 32 to 511). After reset, the bootloader shows up on the PC as a USB COM port and waits for a new firmware image. The Python script `firmware_sender.py` sends the application's `.bin` file in small packets. The bootloader checks each packet, writes it into the application region, checks the whole image, and then launches the application when the User button is pressed. The test application (`Lab3_Application`) blinks LD1 slowly (`FAST_BLINK 0`) or quickly (`FAST_BLINK 1`), so a successful update shows up as the LED switching to a fast blink.

# Hardware and Connection
- NUCLEO-L496ZG-P
- ST-LINK USB port: flashing the bootloader and the first application
- USB OTG FS user port: firmware updates from the PC (USB CDC virtual COM port)
- USB OTG FS: PA11 (D-) / PA12 (D+)
- User button B1: PC13
- LD1 (application blink): PC7
- Bootloader flash: `0x08000000` to `0x0800FFFF`; application flash: `0x08010000` to `0x080FFFFF` (set in each project's `STM32L496xx_FLASH.ld`)

# Controls
- Reset button: restarts the bootloader, which opens a 10-second update window
- Update: within those 10 seconds, run `python firmware_sender.py` from the repository root (set `COM_PORT` at the top of the script to the board's COM port first)
- B1: launches the installed application right away
- No input for 10 seconds: the bootloader launches the installed application on its own
- During an update, and after a failed one, neither B1 nor the timeout will launch the application

# Software Architecture

```mermaid
flowchart LR
    BIN["Lab3_Application.bin"] --> PY["firmware_sender.py<br/>packets + CRC-32"]
    PY -- "USB CDC packet" --> RX["CDC_Receive_FS<br/>usbd_cdc_if.c"]
    RX --> PKT["parse_packet<br/>blusb.c"]
    PKT -- "ACK / NACK / IMAGE BAD" --> PY
    PKT --> FL["erase + program<br/>blflash.c"]
    PKT --> CRC["CRC-32<br/>blcrc.c"]
    FL --> APP[("Application flash<br/>0x08010000")]
    MAIN["main.c loop"] --> POL["launch policy<br/>B1 / 10 s timeout"]
    POL --> JMP["boot_jump.c<br/>check, VTOR, MSP, jump"]
    JMP --> APP
```

**Update mode.** After reset, `main()` starts the USB CDC device and a 10-second launch window. Packet 0 from the PC starts an update; from then until the whole image passes its CRC check, B1 and the timeout cannot launch the application, because the application region does not hold a complete program. The end of the transfer is found by length: every packet carries the total image size, and the update ends when that many bytes are written.

**Python script and packets.** `firmware_sender.py` splits the `.bin` into 40-byte chunks. Each packet is a 24-byte header (magic bytes `DE AD BE EF`, packet length, packet ID, CRC-32 of the chunk, CRC-32 of the whole image, total image length, chunk offset) plus the chunk, 64 bytes in all, which is one USB full-speed packet. The script sends one packet, then waits for the board's 9-byte reply before sending the next, so it never sends faster than the board can write flash. A NACK, a timeout or a reply for the wrong packet makes the script resend that packet, up to 10 times. If the board's reply was lost and a packet arrives twice, the board acknowledges the repeat without writing it again.

**Writing flash.** Packets arrive in `CDC_Receive_FS()` and go to `parse_packet()` in `blusb.c`. On packet 0 the bootloader unlocks flash, clears the error flags and erases the application pages the image will use, starting at page 32. The application region spans both flash banks, so if an image is large enough to reach bank 2 (past `0x08080000`), those pages are erased in a second step. Each chunk is checked against its CRC-32 and programmed with `HAL_FLASH_Program()` in 8-byte double words, the smallest unit the STM32L4 can program. Every chunk is 40 bytes (5 double words), so each one starts on an 8-byte boundary. If the image size is not a multiple of 8, the last double word is padded; the padding is past the end of the image and is not part of the CRC. Flash is locked again after each erase and write.

**CRC check.** After the last packet, the bootloader recomputes the CRC-32 (the same CRC as Python's `zlib.crc32`) over the image as it now sits in flash and compares it with the CRC the script sent. If they match, the update is complete. If not, the board replies IMAGE BAD, the script reports the failure, and the image is never launched.

**Jump to the application.** When B1 is pressed (or the timeout passes), `boot_jump.c` first checks that the application looks real: its initial stack pointer must be in SRAM and its reset handler address inside the application region. Then the bootloader stops USB, de-initializes the UART, resets the clocks with `HAL_RCC_DeInit()`, stops SysTick, and disables and clears every NVIC interrupt. It sets `SCB->VTOR` to `0x08010000` so interrupts use the application's vector table, loads the main stack pointer from the application's first vector table entry, and calls the application's reset handler from the second.

**Bonus A (encryption).** `fw_crypto.py` encrypts the image with AES-128-CTR and adds an AES-CMAC tag, and `fw_crypto.c` decrypts it in the bootloader and checks the tag. The keys are compiled into the bootloader, so every board built from this code shares them, and anyone who has them can make firmware the bootloader will accept.

# Team Members
- Full name
  - Dylan Stull
  - Gabriel Almodovar
  - Luke Robinson
  - Austin Stitz
  - Austin Stoeckert
