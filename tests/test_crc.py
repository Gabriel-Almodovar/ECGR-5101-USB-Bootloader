"""
PC tests for the CRC-32 check in the bootloader's packet handler.

Builds the real Lab3_Bootloader/Core/Src/blusb.c and blcrc.c with the PC's gcc
(the flash and USB calls are replaced by stand-ins in tests/stubs and
tests/blusb_host_harness.c), then feeds it packets made by the real
gen_packet() in firmware_sender.py.

Run from the repository root:  python tests/test_crc.py
"""
import os
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
from firmware_sender import (ACK_IMAGE_BAD, ACK_NACK, ACK_OK, CHUNK_SIZE,  # noqa: E402
                             calc_crc, gen_packet)

BL = os.path.join(ROOT, "Lab3_Bootloader", "Core")
TESTS = os.path.join(ROOT, "tests")

# update_state_t values from blusb.h
UPDATE_IN_PROGRESS, UPDATE_COMPLETE, UPDATE_FAILED = 1, 2, 3
APP_FLASH_LEN = 960 * 1024
ACK_LEN = 9

GCC = shutil.which("gcc")


def build(out_dir, name, sources):
    exe = os.path.join(out_dir, name + (".exe" if os.name == "nt" else ""))
    # stubs come first so their blflash.h / usbd_cdc_if.h replace the real ones
    # These tests send plain images; tests/test_encrypted_update.py covers encryption
    cmd = [GCC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-DFW_ENCRYPTED_UPDATES=0",
           "-I", os.path.join(TESTS, "stubs"), "-I", os.path.join(BL, "Inc"),
           "-o", exe] + sources
    subprocess.run(cmd, check=True)
    return exe


def packets_for(image, total_crc=None):
    total_crc = calc_crc(image) if total_crc is None else total_crc
    return [gen_packet(image[off:off + CHUNK_SIZE], i, total_crc, len(image), off)
            for i, off in enumerate(range(0, len(image), CHUNK_SIZE))]


@unittest.skipIf(GCC is None, "gcc not found on PATH")
class CrcTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.crc_exe = build(cls.tmp, "crc_check",
                            [os.path.join(TESTS, "crc_host_check.c"),
                             os.path.join(BL, "Src", "blcrc.c")])
        cls.bl_exe = build(cls.tmp, "blusb_harness",
                           [os.path.join(TESTS, "blusb_host_harness.c"),
                            os.path.join(BL, "Src", "blusb.c"),
                            os.path.join(BL, "Src", "blcrc.c")])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def c_crc(self, data):
        out = subprocess.run([self.crc_exe], input=data, capture_output=True, check=True)
        return int(out.stdout.strip(), 16)

    def run_bootloader(self, frames):
        """Feeds frames to the bootloader; returns (acks, state, flash_image)."""
        stdin = b"".join(len(f).to_bytes(2, "little") + f for f in frames)
        out = subprocess.run([self.bl_exe], input=stdin, capture_output=True, check=True).stdout
        n = len(frames) * ACK_LEN
        acks = []
        for i in range(0, n, ACK_LEN):
            reply = out[i:i + ACK_LEN]
            self.assertEqual(reply[0:4], b"\xDE\xAD\xBE\xEF")
            self.assertEqual(int.from_bytes(reply[4:6], "little"), ACK_LEN)
            acks.append((int.from_bytes(reply[6:8], "little"), reply[8]))
        state = out[n]
        flash_len = int.from_bytes(out[n + 1:n + 5], "little")
        return acks, state, out[n + 5:n + 5 + flash_len]

    # --- CRC algorithm -------------------------------------------------------

    def test_standard_check_value(self):
        self.assertEqual(self.c_crc(b"123456789"), 0xCBF43926)
        self.assertEqual(calc_crc(b"123456789"), 0xCBF43926)

    def test_c_matches_python_zlib(self):
        rng = random.Random(1)
        for length in [0, 1, 7, 8, 39, 40, 41, 1000, 65536]:
            data = bytes(rng.getrandbits(8) for _ in range(length))
            self.assertEqual(self.c_crc(data), zlib.crc32(data), f"length {length}")

    # --- Packet handler ------------------------------------------------------

    def test_full_transfer(self):
        # 1234 bytes: not a multiple of 8 or of CHUNK_SIZE, so the short last chunk is exercised
        image = bytes(random.Random(2).getrandbits(8) for _ in range(1234))
        pkts = packets_for(image)
        acks, state, flash = self.run_bootloader(pkts)
        self.assertEqual(acks, [(i, ACK_OK) for i in range(len(pkts))])
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, image)

    def test_corrupted_chunk_is_nacked_then_accepted_on_resend(self):
        image = bytes(random.Random(3).getrandbits(8) for _ in range(400))
        pkts = packets_for(image)
        bad = bytearray(pkts[3])
        bad[-1] ^= 0x01  # flip one data bit, keep the old chunk CRC
        frames = pkts[:3] + [bytes(bad)] + pkts[3:]
        acks, state, flash = self.run_bootloader(frames)
        self.assertEqual(acks[3], (3, ACK_NACK))
        self.assertTrue(all(a == ACK_OK for _, a in acks[:3] + acks[4:]))
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, image)

    def test_resent_packet_after_lost_ack_is_not_rewritten(self):
        image = bytes(random.Random(4).getrandbits(8) for _ in range(400))
        pkts = packets_for(image)
        frames = pkts[:5] + [pkts[4]] + pkts[5:]
        acks, state, flash = self.run_bootloader(frames)
        self.assertEqual(acks[5], (4, ACK_OK))
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, image)

    def test_resent_first_packet_after_lost_ack_does_not_restart_session(self):
        image = bytes(random.Random(8).getrandbits(8) for _ in range(400))
        pkts = packets_for(image)
        acks, state, flash = self.run_bootloader([pkts[0], pkts[0]] + pkts[1:])
        self.assertEqual(acks[1], (0, ACK_OK))
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, image)

    def test_wrong_image_crc_is_reported_and_blocks_launch(self):
        image = bytes(random.Random(5).getrandbits(8) for _ in range(400))
        pkts = packets_for(image, total_crc=calc_crc(image) ^ 0xFFFFFFFF)
        frames = pkts + [pkts[-1]]  # host resends the last packet too
        acks, state, _ = self.run_bootloader(frames)
        self.assertTrue(all(a == ACK_OK for _, a in acks[:-2]))
        self.assertEqual(acks[-2][1], ACK_IMAGE_BAD)
        self.assertEqual(acks[-1][1], ACK_IMAGE_BAD)
        self.assertEqual(state, UPDATE_FAILED)

    def test_partial_transfer_stays_in_progress(self):
        image = bytes(random.Random(6).getrandbits(8) for _ in range(400))
        acks, state, _ = self.run_bootloader(packets_for(image)[:4])
        self.assertTrue(all(a == ACK_OK for _, a in acks))
        self.assertEqual(state, UPDATE_IN_PROGRESS)

    def test_image_too_big_for_app_region_is_rejected(self):
        pkt = gen_packet(b"\x00" * CHUNK_SIZE, 0, 0, APP_FLASH_LEN + 8, 0)
        acks, _, _ = self.run_bootloader([pkt])
        self.assertEqual(acks[0][1], ACK_NACK)

    def test_second_update_after_complete_one(self):
        rng = random.Random(7)
        first = bytes(rng.getrandbits(8) for _ in range(300))
        second = bytes(rng.getrandbits(8) for _ in range(500))
        acks, state, flash = self.run_bootloader(packets_for(first) + packets_for(second))
        self.assertTrue(all(a == ACK_OK for _, a in acks))
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, second)


if __name__ == "__main__":
    unittest.main(verbosity=2)
