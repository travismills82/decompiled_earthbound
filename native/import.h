#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "layout.h"

typedef enum {
    EB_OK, EB_INVALID_SIZE, EB_WRONG_IMAGE, EB_CONVERSION_FAILED,
    EB_CANNOT_OPEN, EB_CANNOT_WRITE, EB_NO_MEMORY, EB_NO_CACHE, EB_BAD_CACHE
} EbResult;

extern uint8_t eb_data[PACK_BYTES];
const char *eb_message(EbResult status);
void eb_hash(const void *bytes, size_t size, char result[65]);
EbResult eb_convert(const uint8_t *bytes, size_t size, uint8_t *out);
