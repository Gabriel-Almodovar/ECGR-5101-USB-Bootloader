/* Runs the bootloader's fw_crypto.c on the PC so it can be checked against
 * fw_crypto.py. Built and driven by tests/test_fw_crypto.py.
 *
 *   fw_crypto_host_test selftest
 *   fw_crypto_host_test decrypt <image.enc> <chunk size> <output.bin>
 *
 * decrypt prints TAG_OK or TAG_FAIL (or BAD_HEADER) and writes the decrypted
 * image, feeding it to FwCrypto_DecryptAt() in chunks the way USB would.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fw_crypto.h"

static unsigned char *ReadFile(const char *path, long *length)
{
  FILE *file = fopen(path, "rb");
  unsigned char *data;

  if (file == NULL)
  {
    return NULL;
  }
  fseek(file, 0, SEEK_END);
  *length = ftell(file);
  fseek(file, 0, SEEK_SET);
  data = malloc((size_t)*length + 1U);
  if ((data != NULL) && (fread(data, 1, (size_t)*length, file) != (size_t)*length))
  {
    free(data);
    data = NULL;
  }
  fclose(file);
  return data;
}

int main(int argc, char **argv)
{
  FwCrypto_Header header;
  unsigned char *image;
  long imageLength;
  unsigned long chunkSize;
  unsigned long offset;
  FILE *output;

  if ((argc == 2) && (strcmp(argv[1], "selftest") == 0))
  {
    puts(FwCrypto_SelfTest() ? "SELFTEST_OK" : "SELFTEST_FAIL");
    return 0;
  }

  if ((argc != 5) || (strcmp(argv[1], "decrypt") != 0))
  {
    fprintf(stderr, "usage: %s selftest | decrypt <image.enc> <chunk size> <output.bin>\n", argv[0]);
    return 2;
  }

  image = ReadFile(argv[2], &imageLength);
  chunkSize = strtoul(argv[3], NULL, 10);
  if ((image == NULL) || (chunkSize == 0U))
  {
    fprintf(stderr, "cannot read %s or bad chunk size\n", argv[2]);
    return 2;
  }

  if (!FwCrypto_ParseHeader(image, (uint32_t)imageLength, &header) ||
      ((long)(FW_CRYPTO_HEADER_SIZE + header.imageLength) != imageLength))
  {
    puts("BAD_HEADER");
    return 0;
  }

  FwCrypto_Start(&header);
  for (offset = 0U; offset < header.imageLength; offset += chunkSize)
  {
    unsigned long length = header.imageLength - offset;
    if (length > chunkSize)
    {
      length = chunkSize;
    }
    FwCrypto_DecryptAt((uint32_t)offset, &image[FW_CRYPTO_HEADER_SIZE + offset], (uint32_t)length);
  }

  puts(FwCrypto_VerifyImage(&header, &image[FW_CRYPTO_HEADER_SIZE]) ? "TAG_OK" : "TAG_FAIL");

  output = fopen(argv[4], "wb");
  if (output == NULL)
  {
    return 2;
  }
  fwrite(&image[FW_CRYPTO_HEADER_SIZE], 1, header.imageLength, output);
  fclose(output);
  free(image);
  return 0;
}
