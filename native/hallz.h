#pragma once
#include <stdint.h>
#include <stddef.h>

/* Re-encode using the same command ordering as ebtools/hallz/compress.py. */
size_t eb_compress(const uint8_t *bytes, size_t len, uint8_t *out, size_t limit);
