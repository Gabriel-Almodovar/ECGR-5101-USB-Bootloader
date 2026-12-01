"""Cross-checks fw_crypto.py (PC) against the bootloader's fw_crypto.c.

Compiles fw_crypto.c for the PC with gcc, then encrypts random images in Python
and has the C code decrypt and verify them, including tampered images that
must be rejected.

    python tests/test_fw_crypto.py
"""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))

import fw_crypto  # noqa: E402

BOOT_CORE = REPO / "Lab3_Bootloader" / "Core"


class FwCryptoTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.workdir = Path(tempfile.mkdtemp(prefix="fw_crypto_test_"))
        cls.exe = cls.workdir / "fw_crypto_host_test.exe"
        gcc = shutil.which("gcc")
        if gcc is None:
            raise unittest.SkipTest("gcc not found; C side not tested")
        subprocess.run(
            [gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
             "-I", str(BOOT_CORE / "Inc"),
             str(BOOT_CORE / "Src" / "fw_crypto.c"),
             str(REPO / "tests" / "fw_crypto_host_test.c"),
             "-o", str(cls.exe)],
            check=True,
        )
        cls.enc_key, cls.mac_key = fw_crypto.load_keys()

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.workdir, ignore_errors=True)

    def run_c(self, image_bytes, chunk_size):
        image_path = self.workdir / "image.enc"
        out_path = self.workdir / "out.bin"
        image_path.write_bytes(image_bytes)
        if out_path.exists():
            out_path.unlink()
        result = subprocess.run([str(self.exe), "decrypt", str(image_path), str(chunk_size), str(out_path)],
                                check=True, capture_output=True, text=True)
        decrypted = out_path.read_bytes() if out_path.exists() else None
        return result.stdout.strip(), decrypted

    def test_c_self_test_vectors(self):
        result = subprocess.run([str(self.exe), "selftest"], check=True, capture_output=True, text=True)
        self.assertEqual(result.stdout.strip(), "SELFTEST_OK")

    def test_python_round_trip(self):
        plaintext = os.urandom(1000)
        header, ciphertext = fw_crypto.encrypt_image(plaintext, self.enc_key, self.mac_key)
        self.assertEqual(len(header), fw_crypto.HEADER_SIZE)
        self.assertNotEqual(ciphertext, plaintext)
        self.assertEqual(fw_crypto.decrypt_image(header, ciphertext, self.enc_key, self.mac_key), plaintext)

    def test_c_decrypts_python_images(self):
        # Odd sizes cover partial AES blocks and partial flash double words;
        # odd chunk sizes make chunks start mid-block.
        for size in (1, 7, 8, 15, 16, 17, 255, 256, 257, 4099, 20000):
            for chunk in (1, 13, 64, 256):
                with self.subTest(size=size, chunk=chunk):
                    plaintext = os.urandom(size)
                    header, ciphertext = fw_crypto.encrypt_image(plaintext, self.enc_key, self.mac_key)
                    status, decrypted = self.run_c(header + ciphertext, chunk)
                    self.assertEqual(status, "TAG_OK")
                    self.assertEqual(decrypted, plaintext)

    def test_c_rejects_flipped_ciphertext_bit(self):
        header, ciphertext = fw_crypto.encrypt_image(os.urandom(3000), self.enc_key, self.mac_key)
        tampered = bytearray(ciphertext)
        tampered[1234] ^= 0x01
        status, _ = self.run_c(header + bytes(tampered), 256)
        self.assertEqual(status, "TAG_FAIL")

    def test_c_rejects_changed_tag_or_nonce(self):
        header, ciphertext = fw_crypto.encrypt_image(os.urandom(500), self.enc_key, self.mac_key)
        for position in (8, 19, 20, 35):  # nonce bytes and tag bytes
            with self.subTest(position=position):
                tampered = bytearray(header)
                tampered[position] ^= 0x80
                status, _ = self.run_c(bytes(tampered) + ciphertext, 256)
                self.assertEqual(status, "TAG_FAIL")

    def test_c_rejects_image_from_wrong_key(self):
        header, ciphertext = fw_crypto.encrypt_image(os.urandom(500), os.urandom(16), os.urandom(16))
        status, _ = self.run_c(header + ciphertext, 256)
        self.assertEqual(status, "TAG_FAIL")

    def test_c_rejects_bad_headers(self):
        header, ciphertext = fw_crypto.encrypt_image(os.urandom(64), self.enc_key, self.mac_key)
        bad_magic = b"XXXX" + header[4:]
        self.assertEqual(self.run_c(bad_magic + ciphertext, 256)[0], "BAD_HEADER")
        too_big = header[:4] + struct.pack("<I", fw_crypto.MAX_IMAGE_SIZE + 1) + header[8:]
        self.assertEqual(self.run_c(too_big + ciphertext, 256)[0], "BAD_HEADER")

    def test_python_rejects_oversized_image(self):
        with self.assertRaises(ValueError):
            fw_crypto.encrypt_image(bytes(fw_crypto.MAX_IMAGE_SIZE + 1), self.enc_key, self.mac_key)


if __name__ == "__main__":
    unittest.main(verbosity=2)
