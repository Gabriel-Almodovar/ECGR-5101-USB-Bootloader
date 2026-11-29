#ifndef FW_CRYPTO_H
#define FW_CRYPTO_H

#include <stdbool.h>
#include <stdint.h>

/* Encrypted firmware images (Bonus A).
 *
 * fw_crypto.py on the PC encrypts the application .bin with AES-128-CTR and
 * authenticates it with AES-CMAC. The image starts with a 36-byte header:
 *
 *   offset  size  field
 *   0       4     magic "FWE1"
 *   4       4     image length, little-endian (plaintext == ciphertext length)
 *   8       12    nonce
 *   20      16    tag = AES-CMAC(mac key, header bytes 0..19 || plaintext)
 *
 * Expected use in the update flow:
 *   1. FwCrypto_ParseHeader() + FwCrypto_Start() when the update starts.
 *   2. FwCrypto_DecryptAt() on each received chunk, before it is written to flash.
 *   3. FwCrypto_VerifyImage() over the flashed application once every byte is
 *      written. If it returns false the image is forged or corrupted: erase the
 *      application region so it can never be launched.
 */

#define FW_CRYPTO_HEADER_SIZE      (36UL)
#define FW_CRYPTO_NONCE_SIZE       (12UL)
#define FW_CRYPTO_TAG_SIZE         (16UL)
#define FW_CRYPTO_MAX_IMAGE_SIZE   (960UL * 1024UL)

typedef struct
{
  uint32_t imageLength;
  uint8_t authPrefix[FW_CRYPTO_HEADER_SIZE - FW_CRYPTO_TAG_SIZE];
  uint8_t tag[FW_CRYPTO_TAG_SIZE];
} FwCrypto_Header;

/* Checks the magic and length. Returns false for a header that isn't ours. */
bool FwCrypto_ParseHeader(const uint8_t *raw, uint32_t rawLength, FwCrypto_Header *header);

/* Loads the decryption key and this image's nonce. */
void FwCrypto_Start(const FwCrypto_Header *header);

/* Decrypts length bytes in place. offset is the position of data[0] in the
   image, so chunks can arrive in any size and be resent without breaking. */
void FwCrypto_DecryptAt(uint32_t offset, uint8_t *data, uint32_t length);

/* Recomputes the CMAC over the decrypted image (e.g. straight from flash) and
   compares it with the header's tag in constant time. */
bool FwCrypto_VerifyImage(const FwCrypto_Header *header, const uint8_t *plaintext);

/* Runs the FIPS-197, SP 800-38A and RFC 4493 test vectors. */
bool FwCrypto_SelfTest(void);

#endif /* FW_CRYPTO_H */
