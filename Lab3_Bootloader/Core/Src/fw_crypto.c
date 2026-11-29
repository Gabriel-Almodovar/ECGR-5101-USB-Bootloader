#include "fw_crypto.h"

#include <string.h>

#include "fw_crypto_keys.h"

/* The STM32L496 has no AES peripheral, so AES-128 is done in software. Only
   the forward (encrypt) direction is needed: CTR mode decrypts by XORing with
   encrypted counter blocks, and CMAC is built on encryption too. */

#define AES_BLOCK_SIZE       (16U)
#define AES_KEY_SIZE         (16U)
#define AES_ROUNDS           (10U)
#define AES_ROUND_KEYS_SIZE  (AES_BLOCK_SIZE * (AES_ROUNDS + 1U))

#define FW_CRYPTO_MAGIC_0    ((uint8_t)'F')
#define FW_CRYPTO_MAGIC_1    ((uint8_t)'W')
#define FW_CRYPTO_MAGIC_2    ((uint8_t)'E')
#define FW_CRYPTO_MAGIC_3    ((uint8_t)'1')

typedef struct
{
  uint8_t roundKeys[AES_ROUND_KEYS_SIZE];
  uint8_t chain[AES_BLOCK_SIZE];
  uint8_t pending[AES_BLOCK_SIZE];
  uint32_t pendingLength;
} Cmac_Context;

static const uint8_t encryptionKey[AES_KEY_SIZE] = FW_CRYPTO_ENC_KEY_BYTES;
static const uint8_t macKey[AES_KEY_SIZE] = FW_CRYPTO_MAC_KEY_BYTES;

static uint8_t decryptRoundKeys[AES_ROUND_KEYS_SIZE];
static uint8_t decryptNonce[FW_CRYPTO_NONCE_SIZE];

static const uint8_t sbox[256] =
{
  0x63, 0x7C, 0x77, 0x7B, 0xF2, 0x6B, 0x6F, 0xC5, 0x30, 0x01, 0x67, 0x2B, 0xFE, 0xD7, 0xAB, 0x76,
  0xCA, 0x82, 0xC9, 0x7D, 0xFA, 0x59, 0x47, 0xF0, 0xAD, 0xD4, 0xA2, 0xAF, 0x9C, 0xA4, 0x72, 0xC0,
  0xB7, 0xFD, 0x93, 0x26, 0x36, 0x3F, 0xF7, 0xCC, 0x34, 0xA5, 0xE5, 0xF1, 0x71, 0xD8, 0x31, 0x15,
  0x04, 0xC7, 0x23, 0xC3, 0x18, 0x96, 0x05, 0x9A, 0x07, 0x12, 0x80, 0xE2, 0xEB, 0x27, 0xB2, 0x75,
  0x09, 0x83, 0x2C, 0x1A, 0x1B, 0x6E, 0x5A, 0xA0, 0x52, 0x3B, 0xD6, 0xB3, 0x29, 0xE3, 0x2F, 0x84,
  0x53, 0xD1, 0x00, 0xED, 0x20, 0xFC, 0xB1, 0x5B, 0x6A, 0xCB, 0xBE, 0x39, 0x4A, 0x4C, 0x58, 0xCF,
  0xD0, 0xEF, 0xAA, 0xFB, 0x43, 0x4D, 0x33, 0x85, 0x45, 0xF9, 0x02, 0x7F, 0x50, 0x3C, 0x9F, 0xA8,
  0x51, 0xA3, 0x40, 0x8F, 0x92, 0x9D, 0x38, 0xF5, 0xBC, 0xB6, 0xDA, 0x21, 0x10, 0xFF, 0xF3, 0xD2,
  0xCD, 0x0C, 0x13, 0xEC, 0x5F, 0x97, 0x44, 0x17, 0xC4, 0xA7, 0x7E, 0x3D, 0x64, 0x5D, 0x19, 0x73,
  0x60, 0x81, 0x4F, 0xDC, 0x22, 0x2A, 0x90, 0x88, 0x46, 0xEE, 0xB8, 0x14, 0xDE, 0x5E, 0x0B, 0xDB,
  0xE0, 0x32, 0x3A, 0x0A, 0x49, 0x06, 0x24, 0x5C, 0xC2, 0xD3, 0xAC, 0x62, 0x91, 0x95, 0xE4, 0x79,
  0xE7, 0xC8, 0x37, 0x6D, 0x8D, 0xD5, 0x4E, 0xA9, 0x6C, 0x56, 0xF4, 0xEA, 0x65, 0x7A, 0xAE, 0x08,
  0xBA, 0x78, 0x25, 0x2E, 0x1C, 0xA6, 0xB4, 0xC6, 0xE8, 0xDD, 0x74, 0x1F, 0x4B, 0xBD, 0x8B, 0x8A,
  0x70, 0x3E, 0xB5, 0x66, 0x48, 0x03, 0xF6, 0x0E, 0x61, 0x35, 0x57, 0xB9, 0x86, 0xC1, 0x1D, 0x9E,
  0xE1, 0xF8, 0x98, 0x11, 0x69, 0xD9, 0x8E, 0x94, 0x9B, 0x1E, 0x87, 0xE9, 0xCE, 0x55, 0x28, 0xDF,
  0x8C, 0xA1, 0x89, 0x0D, 0xBF, 0xE6, 0x42, 0x68, 0x41, 0x99, 0x2D, 0x0F, 0xB0, 0x54, 0xBB, 0x16
};

static const uint8_t roundConstants[AES_ROUNDS] =
{
  0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1B, 0x36
};

/* Multiply by x (i.e. 2) in GF(2^8) with the AES polynomial. */
static uint8_t Aes_Xtime(uint8_t value)
{
  return (uint8_t)((value << 1) ^ (((value & 0x80U) != 0U) ? 0x1BU : 0x00U));
}

static void Aes128_ExpandKey(const uint8_t key[AES_KEY_SIZE], uint8_t roundKeys[AES_ROUND_KEYS_SIZE])
{
  uint32_t index;
  uint32_t round = 0U;

  memcpy(roundKeys, key, AES_KEY_SIZE);

  for (index = AES_KEY_SIZE; index < AES_ROUND_KEYS_SIZE; index += 4U)
  {
    uint8_t word[4];
    uint32_t byte;

    memcpy(word, &roundKeys[index - 4U], sizeof(word));

    if ((index % AES_KEY_SIZE) == 0U)
    {
      /* RotWord, SubWord, then add the round constant. */
      const uint8_t first = word[0];
      word[0] = (uint8_t)(sbox[word[1]] ^ roundConstants[round]);
      word[1] = sbox[word[2]];
      word[2] = sbox[word[3]];
      word[3] = sbox[first];
      round++;
    }

    for (byte = 0U; byte < 4U; byte++)
    {
      roundKeys[index + byte] = (uint8_t)(roundKeys[index - AES_KEY_SIZE + byte] ^ word[byte]);
    }
  }
}

/* The state is kept in the standard AES byte order: column c, row r is at
   state[4c + r]. */
static void Aes128_EncryptBlock(const uint8_t roundKeys[AES_ROUND_KEYS_SIZE],
                                const uint8_t input[AES_BLOCK_SIZE],
                                uint8_t output[AES_BLOCK_SIZE])
{
  uint8_t state[AES_BLOCK_SIZE];
  uint8_t shifted[AES_BLOCK_SIZE];
  uint32_t round;
  uint32_t index;

  for (index = 0U; index < AES_BLOCK_SIZE; index++)
  {
    state[index] = (uint8_t)(input[index] ^ roundKeys[index]);
  }

  for (round = 1U; round <= AES_ROUNDS; round++)
  {
    uint32_t column;
    uint32_t row;

    /* SubBytes and ShiftRows: row r moves left by r columns. */
    for (column = 0U; column < 4U; column++)
    {
      for (row = 0U; row < 4U; row++)
      {
        shifted[(4U * column) + row] = sbox[state[(4U * ((column + row) & 3U)) + row]];
      }
    }

    if (round != AES_ROUNDS)
    {
      /* MixColumns (skipped in the last round). */
      for (column = 0U; column < 4U; column++)
      {
        const uint8_t a0 = shifted[(4U * column) + 0U];
        const uint8_t a1 = shifted[(4U * column) + 1U];
        const uint8_t a2 = shifted[(4U * column) + 2U];
        const uint8_t a3 = shifted[(4U * column) + 3U];
        const uint8_t all = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);

        state[(4U * column) + 0U] = (uint8_t)(a0 ^ all ^ Aes_Xtime((uint8_t)(a0 ^ a1)));
        state[(4U * column) + 1U] = (uint8_t)(a1 ^ all ^ Aes_Xtime((uint8_t)(a1 ^ a2)));
        state[(4U * column) + 2U] = (uint8_t)(a2 ^ all ^ Aes_Xtime((uint8_t)(a2 ^ a3)));
        state[(4U * column) + 3U] = (uint8_t)(a3 ^ all ^ Aes_Xtime((uint8_t)(a3 ^ a0)));
      }
    }
    else
    {
      memcpy(state, shifted, sizeof(state));
    }

    for (index = 0U; index < AES_BLOCK_SIZE; index++)
    {
      state[index] ^= roundKeys[(AES_BLOCK_SIZE * round) + index];
    }
  }

  memcpy(output, state, sizeof(state));
}

/* XOR data with the CTR keystream, starting skip bytes into counter block
   blockIndex. Counter block = nonce || blockIndex (big-endian). */
static void Ctr_Xor(const uint8_t roundKeys[AES_ROUND_KEYS_SIZE],
                    const uint8_t nonce[FW_CRYPTO_NONCE_SIZE],
                    uint32_t blockIndex,
                    uint32_t skip,
                    uint8_t *data,
                    uint32_t length)
{
  uint8_t counterBlock[AES_BLOCK_SIZE];
  uint8_t keystream[AES_BLOCK_SIZE];

  memcpy(counterBlock, nonce, FW_CRYPTO_NONCE_SIZE);

  while (length > 0U)
  {
    uint32_t index;

    counterBlock[12] = (uint8_t)(blockIndex >> 24);
    counterBlock[13] = (uint8_t)(blockIndex >> 16);
    counterBlock[14] = (uint8_t)(blockIndex >> 8);
    counterBlock[15] = (uint8_t)blockIndex;
    Aes128_EncryptBlock(roundKeys, counterBlock, keystream);

    for (index = skip; (index < AES_BLOCK_SIZE) && (length > 0U); index++)
    {
      *data ^= keystream[index];
      data++;
      length--;
    }

    skip = 0U;
    blockIndex++;
  }
}

/* RFC 4493 subkey step: shift left one bit, XOR 0x87 if a bit fell off. */
static void Cmac_DoubleSubkey(const uint8_t input[AES_BLOCK_SIZE], uint8_t output[AES_BLOCK_SIZE])
{
  const uint8_t carry = (uint8_t)(input[0] >> 7);
  uint32_t index;

  for (index = 0U; index < (AES_BLOCK_SIZE - 1U); index++)
  {
    output[index] = (uint8_t)((input[index] << 1) | (input[index + 1U] >> 7));
  }
  output[AES_BLOCK_SIZE - 1U] = (uint8_t)((input[AES_BLOCK_SIZE - 1U] << 1) ^ (carry * 0x87U));
}

static void Cmac_Start(Cmac_Context *context, const uint8_t key[AES_KEY_SIZE])
{
  Aes128_ExpandKey(key, context->roundKeys);
  memset(context->chain, 0, sizeof(context->chain));
  context->pendingLength = 0U;
}

static void Cmac_Update(Cmac_Context *context, const uint8_t *data, uint32_t length)
{
  while (length > 0U)
  {
    uint32_t copyLength;

    /* A full block is only processed once more data arrives, because the
       final block gets special treatment in Cmac_Finish(). */
    if (context->pendingLength == AES_BLOCK_SIZE)
    {
      uint32_t index;

      for (index = 0U; index < AES_BLOCK_SIZE; index++)
      {
        context->chain[index] ^= context->pending[index];
      }
      Aes128_EncryptBlock(context->roundKeys, context->chain, context->chain);
      context->pendingLength = 0U;
    }

    copyLength = AES_BLOCK_SIZE - context->pendingLength;
    if (copyLength > length)
    {
      copyLength = length;
    }

    memcpy(&context->pending[context->pendingLength], data, copyLength);
    context->pendingLength += copyLength;
    data += copyLength;
    length -= copyLength;
  }
}

static void Cmac_Finish(Cmac_Context *context, uint8_t tag[AES_BLOCK_SIZE])
{
  uint8_t subkey[AES_BLOCK_SIZE];
  uint8_t subkey1[AES_BLOCK_SIZE];
  uint32_t index;

  memset(subkey, 0, sizeof(subkey));
  Aes128_EncryptBlock(context->roundKeys, subkey, subkey);
  Cmac_DoubleSubkey(subkey, subkey1);

  if (context->pendingLength == AES_BLOCK_SIZE)
  {
    memcpy(subkey, subkey1, sizeof(subkey));
  }
  else
  {
    /* Incomplete (or empty) last block: pad with 10...0 and use K2. */
    context->pending[context->pendingLength] = 0x80U;
    memset(&context->pending[context->pendingLength + 1U], 0,
           AES_BLOCK_SIZE - context->pendingLength - 1U);
    Cmac_DoubleSubkey(subkey1, subkey);
  }

  for (index = 0U; index < AES_BLOCK_SIZE; index++)
  {
    context->chain[index] ^= (uint8_t)(context->pending[index] ^ subkey[index]);
  }
  Aes128_EncryptBlock(context->roundKeys, context->chain, tag);
}

static bool FwCrypto_TagsEqual(const uint8_t *a, const uint8_t *b, uint32_t length)
{
  uint8_t difference = 0U;
  uint32_t index;

  /* No early exit, so the time taken doesn't reveal how much of a forged tag
     was correct. */
  for (index = 0U; index < length; index++)
  {
    difference |= (uint8_t)(a[index] ^ b[index]);
  }

  return difference == 0U;
}

bool FwCrypto_ParseHeader(const uint8_t *raw, uint32_t rawLength, FwCrypto_Header *header)
{
  const uint32_t prefixLength = FW_CRYPTO_HEADER_SIZE - FW_CRYPTO_TAG_SIZE;

  if ((raw == NULL) || (header == NULL) || (rawLength < FW_CRYPTO_HEADER_SIZE))
  {
    return false;
  }

  if ((raw[0] != FW_CRYPTO_MAGIC_0) || (raw[1] != FW_CRYPTO_MAGIC_1) ||
      (raw[2] != FW_CRYPTO_MAGIC_2) || (raw[3] != FW_CRYPTO_MAGIC_3))
  {
    return false;
  }

  header->imageLength = (uint32_t)raw[4] |
                        ((uint32_t)raw[5] << 8) |
                        ((uint32_t)raw[6] << 16) |
                        ((uint32_t)raw[7] << 24);

  if ((header->imageLength == 0U) || (header->imageLength > FW_CRYPTO_MAX_IMAGE_SIZE))
  {
    return false;
  }

  memcpy(header->authPrefix, raw, prefixLength);
  memcpy(header->tag, &raw[prefixLength], FW_CRYPTO_TAG_SIZE);
  return true;
}

void FwCrypto_Start(const FwCrypto_Header *header)
{
  Aes128_ExpandKey(encryptionKey, decryptRoundKeys);
  memcpy(decryptNonce, &header->authPrefix[8], FW_CRYPTO_NONCE_SIZE);
}

void FwCrypto_DecryptAt(uint32_t offset, uint8_t *data, uint32_t length)
{
  Ctr_Xor(decryptRoundKeys, decryptNonce, offset / AES_BLOCK_SIZE, offset % AES_BLOCK_SIZE, data, length);
}

bool FwCrypto_VerifyImage(const FwCrypto_Header *header, const uint8_t *plaintext)
{
  Cmac_Context context;
  uint8_t tag[AES_BLOCK_SIZE];

  Cmac_Start(&context, macKey);
  Cmac_Update(&context, header->authPrefix, sizeof(header->authPrefix));
  Cmac_Update(&context, plaintext, header->imageLength);
  Cmac_Finish(&context, tag);

  return FwCrypto_TagsEqual(tag, header->tag, FW_CRYPTO_TAG_SIZE);
}

bool FwCrypto_SelfTest(void)
{
  /* FIPS-197 appendix C.1 */
  static const uint8_t fipsKey[AES_KEY_SIZE] =
  {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
  };
  static const uint8_t fipsPlaintext[AES_BLOCK_SIZE] =
  {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF
  };
  static const uint8_t fipsCiphertext[AES_BLOCK_SIZE] =
  {
    0x69, 0xC4, 0xE0, 0xD8, 0x6A, 0x7B, 0x04, 0x30, 0xD8, 0xCD, 0xB7, 0x80, 0x70, 0xB4, 0xC5, 0x5A
  };

  /* SP 800-38A F.5.1 (CTR) and RFC 4493 section 4 (CMAC) share this key and
     plaintext. */
  static const uint8_t nistKey[AES_KEY_SIZE] =
  {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6, 0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C
  };
  static const uint8_t nistPlaintext[64] =
  {
    0x6B, 0xC1, 0xBE, 0xE2, 0x2E, 0x40, 0x9F, 0x96, 0xE9, 0x3D, 0x7E, 0x11, 0x73, 0x93, 0x17, 0x2A,
    0xAE, 0x2D, 0x8A, 0x57, 0x1E, 0x03, 0xAC, 0x9C, 0x9E, 0xB7, 0x6F, 0xAC, 0x45, 0xAF, 0x8E, 0x51,
    0x30, 0xC8, 0x1C, 0x46, 0xA3, 0x5C, 0xE4, 0x11, 0xE5, 0xFB, 0xC1, 0x19, 0x1A, 0x0A, 0x52, 0xEF,
    0xF6, 0x9F, 0x24, 0x45, 0xDF, 0x4F, 0x9B, 0x17, 0xAD, 0x2B, 0x41, 0x7B, 0xE6, 0x6C, 0x37, 0x10
  };
  static const uint8_t ctrNonce[FW_CRYPTO_NONCE_SIZE] =
  {
    0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xFB
  };
  static const uint32_t ctrFirstBlock = 0xFCFDFEFFUL;
  static const uint8_t ctrCiphertext[64] =
  {
    0x87, 0x4D, 0x61, 0x91, 0xB6, 0x20, 0xE3, 0x26, 0x1B, 0xEF, 0x68, 0x64, 0x99, 0x0D, 0xB6, 0xCE,
    0x98, 0x06, 0xF6, 0x6B, 0x79, 0x70, 0xFD, 0xFF, 0x86, 0x17, 0x18, 0x7B, 0xB9, 0xFF, 0xFD, 0xFF,
    0x5A, 0xE4, 0xDF, 0x3E, 0xDB, 0xD5, 0xD3, 0x5E, 0x5B, 0x4F, 0x09, 0x02, 0x0D, 0xB0, 0x3E, 0xAB,
    0x1E, 0x03, 0x1D, 0xDA, 0x2F, 0xBE, 0x03, 0xD1, 0x79, 0x21, 0x70, 0xA0, 0xF3, 0x00, 0x9C, 0xEE
  };
  static const uint32_t cmacLengths[4] = { 0U, 16U, 40U, 64U };
  static const uint8_t cmacTags[4][AES_BLOCK_SIZE] =
  {
    { 0xBB, 0x1D, 0x69, 0x29, 0xE9, 0x59, 0x37, 0x28, 0x7F, 0xA3, 0x7D, 0x12, 0x9B, 0x75, 0x67, 0x46 },
    { 0x07, 0x0A, 0x16, 0xB4, 0x6B, 0x4D, 0x41, 0x44, 0xF7, 0x9B, 0xDD, 0x9D, 0xD0, 0x4A, 0x28, 0x7C },
    { 0xDF, 0xA6, 0x67, 0x47, 0xDE, 0x9A, 0xE6, 0x30, 0x30, 0xCA, 0x32, 0x61, 0x14, 0x97, 0xC8, 0x27 },
    { 0x51, 0xF0, 0xBE, 0xBF, 0x7E, 0x3B, 0x9D, 0x92, 0xFC, 0x49, 0x74, 0x17, 0x79, 0x36, 0x3C, 0xFE }
  };

  uint8_t roundKeys[AES_ROUND_KEYS_SIZE];
  uint8_t block[AES_BLOCK_SIZE];
  uint8_t buffer[64];
  Cmac_Context context;
  uint32_t test;
  bool passed = true;

  Aes128_ExpandKey(fipsKey, roundKeys);
  Aes128_EncryptBlock(roundKeys, fipsPlaintext, block);
  passed = passed && (memcmp(block, fipsCiphertext, sizeof(block)) == 0);

  /* Whole message at once. */
  Aes128_ExpandKey(nistKey, roundKeys);
  memcpy(buffer, nistPlaintext, sizeof(buffer));
  Ctr_Xor(roundKeys, ctrNonce, ctrFirstBlock, 0U, buffer, sizeof(buffer));
  passed = passed && (memcmp(buffer, ctrCiphertext, sizeof(buffer)) == 0);

  /* Uneven pieces that start mid-block, like out-of-step USB chunks. */
  memcpy(buffer, nistPlaintext, sizeof(buffer));
  Ctr_Xor(roundKeys, ctrNonce, ctrFirstBlock, 0U, buffer, 5U);
  Ctr_Xor(roundKeys, ctrNonce, ctrFirstBlock, 5U, &buffer[5], 30U);
  Ctr_Xor(roundKeys, ctrNonce, ctrFirstBlock + 2U, 3U, &buffer[35], 29U);
  passed = passed && (memcmp(buffer, ctrCiphertext, sizeof(buffer)) == 0);

  for (test = 0U; test < 4U; test++)
  {
    Cmac_Start(&context, nistKey);
    Cmac_Update(&context, nistPlaintext, cmacLengths[test]);
    Cmac_Finish(&context, block);
    passed = passed && (memcmp(block, cmacTags[test], sizeof(block)) == 0);
  }

  /* Same 64-byte CMAC fed in uneven pieces. */
  Cmac_Start(&context, nistKey);
  Cmac_Update(&context, nistPlaintext, 7U);
  Cmac_Update(&context, &nistPlaintext[7], 25U);
  Cmac_Update(&context, &nistPlaintext[32], 32U);
  Cmac_Finish(&context, block);
  passed = passed && (memcmp(block, cmacTags[3], sizeof(block)) == 0);

  return passed;
}
