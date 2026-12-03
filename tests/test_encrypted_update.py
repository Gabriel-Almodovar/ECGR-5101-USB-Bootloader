"""
PC tests for encrypted updates through the bootloader's packet handler.

Builds the real blusb.c, blcrc.c and fw_crypto.c with encryption on (the same
stand-ins as tests/test_crc.py replace flash and USB), then feeds it packets
from the real build_packets() in firmware_sender.py.

Run from the repository root:  python tests/test_encrypted_update.py
(needs gcc on PATH and: pip install cryptography)
"""
import os
import random
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
import fw_crypto  # noqa: E402
from firmware_sender import (ACK_IMAGE_BAD, ACK_NACK, ACK_OK, CHUNK_SIZE,  # noqa: E402
                             build_packets, calc_crc, gen_packet)

BL = os.path.join(ROOT, "Lab3_Bootloader", "Core")
TESTS = os.path.join(ROOT, "tests")

# update_state_t values from blusb.h
UPDATE_IDLE, UPDATE_IN_PROGRESS, UPDATE_COMPLETE, UPDATE_FAILED = 0, 1, 2, 3
ACK_LEN = 9

GCC = shutil.which("gcc")


def image(seed, length):
    rng = random.Random(seed)
    return bytes(rng.getrandbits(8) for _ in range(length))


def packets_from(plaintext, header, ciphertext):
    """Same layout as build_packets(), but from an already encrypted image, so a
    test can tamper with it first. Chunk CRCs are recomputed, like an attacker
    would."""
    chunks = [header.ljust(CHUNK_SIZE, b"\x00")]
    chunks += [ciphertext[o:o + CHUNK_SIZE] for o in range(0, len(ciphertext), CHUNK_SIZE)]
    return [gen_packet(c, i, calc_crc(plaintext), len(plaintext), i * CHUNK_SIZE)
            for i, c in enumerate(chunks)]


@unittest.skipIf(GCC is None, "gcc not found on PATH")
class EncryptedUpdateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.exe = os.path.join(cls.tmp, "blusb_encrypted" + (".exe" if os.name == "nt" else ""))
        # stubs come first so their blflash.h / usbd_cdc_if.h replace the real ones
        subprocess.run([GCC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                        "-I", os.path.join(TESTS, "stubs"), "-I", os.path.join(BL, "Inc"),
                        "-o", cls.exe,
                        os.path.join(TESTS, "blusb_host_harness.c"),
                        os.path.join(BL, "Src", "blusb.c"),
                        os.path.join(BL, "Src", "blcrc.c"),
                        os.path.join(BL, "Src", "fw_crypto.c")], check=True)
        cls.keys = fw_crypto.load_keys()

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_bootloader(self, frames):
        """Feeds frames to the bootloader; returns (acks, state, flash_image)."""
        stdin = b"".join(len(f).to_bytes(2, "little") + f for f in frames)
        out = subprocess.run([self.exe], input=stdin, capture_output=True, check=True).stdout
        n = len(frames) * ACK_LEN
        acks = [(int.from_bytes(out[i + 6:i + 8], "little"), out[i + 8]) for i in range(0, n, ACK_LEN)]
        flash_len = int.from_bytes(out[n + 1:n + 5], "little")
        return acks, out[n], out[n + 5:n + 5 + flash_len]

    def test_full_encrypted_transfer(self):
        # 1234 bytes: not a multiple of 8, 16 or CHUNK_SIZE
        plain = image(1, 1234)
        pkts = build_packets(plain, encrypt=True)
        acks, state, flash = self.run_bootloader(pkts)
        self.assertEqual(acks, [(i, ACK_OK) for i in range(len(pkts))])
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, plain)  # flash holds the decrypted image

    def test_ciphertext_is_not_the_plain_image(self):
        plain = image(2, 400)
        pkts = build_packets(plain, encrypt=True)
        sent = b"".join(p[24:] for p in pkts[1:])
        self.assertNotEqual(sent, plain)

    def test_resent_packet_after_lost_ack_is_not_decrypted_twice(self):
        plain = image(3, 400)
        pkts = build_packets(plain, encrypt=True)
        acks, state, flash = self.run_bootloader(pkts[:5] + [pkts[4]] + pkts[5:])
        self.assertEqual(acks[5], (4, ACK_OK))
        self.assertEqual(state, UPDATE_COMPLETE)
        self.assertEqual(flash, plain)

    def test_tampered_ciphertext_is_rejected_and_wiped(self):
        plain = image(4, 400)
        header, ciphertext = fw_crypto.encrypt_image(plain, *self.keys)
        tampered = bytearray(ciphertext)
        tampered[100] ^= 0x01
        # The image CRC is also forged to match the tampered result, so only
        # the encryption tag can catch it
        pkts = packets_from(plain, header, bytes(tampered))
        forged = bytearray(plain)
        forged[100] ^= 0x01
        pkts = [gen_packet(p[24:], i, calc_crc(bytes(forged)), len(plain), i * CHUNK_SIZE)
                for i, p in enumerate(pkts)]
        acks, state, flash = self.run_bootloader(pkts)
        self.assertTrue(all(a == ACK_OK for _, a in acks[:-1]))
        self.assertEqual(acks[-1][1], ACK_IMAGE_BAD)
        self.assertEqual(state, UPDATE_FAILED)
        self.assertEqual(set(flash), {0xFF})  # app's first page erased: can't launch

    def test_image_from_wrong_key_is_rejected(self):
        plain = image(5, 400)
        header, ciphertext = fw_crypto.encrypt_image(plain, os.urandom(16), os.urandom(16))
        acks, state, _ = self.run_bootloader(packets_from(plain, header, ciphertext))
        self.assertEqual(acks[-1][1], ACK_IMAGE_BAD)
        self.assertEqual(state, UPDATE_FAILED)

    def test_plain_image_is_refused_before_erasing(self):
        pkts = build_packets(image(6, 400), encrypt=False)
        acks, state, _ = self.run_bootloader(pkts[:1])
        self.assertEqual(acks[0][1], ACK_NACK)
        self.assertEqual(state, UPDATE_IDLE)  # never got as far as erasing

    def test_header_length_must_match_packets(self):
        plain = image(7, 400)
        header, ciphertext = fw_crypto.encrypt_image(plain, *self.keys)
        pkts = packets_from(plain + b"\x00" * 8, header, ciphertext)  # claims 8 more bytes
        acks, state, _ = self.run_bootloader(pkts[:1])
        self.assertEqual(acks[0][1], ACK_NACK)
        self.assertEqual(state, UPDATE_IDLE)


if __name__ == "__main__":
    unittest.main(verbosity=2)
