// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_STRUCT_UTILS_H_
#define SRC_CAPI_TEXTRA_STRUCT_UTILS_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint32_t StructSize(const void* record) {
  uint32_t size = 0;
  if (record) memcpy(&size, record, sizeof(size));
  return size;
}

// Missing fields leave the caller's default value unchanged.
static inline void ReadField(const void* record, uint32_t size, size_t offset,
                             void* output, size_t bytes) {
  if (offset <= size && bytes <= size - offset)
    memcpy(output, (const char*)record + offset, bytes);
}

static inline void WriteField(void* record, size_t offset, const void* value,
                              size_t bytes) {
  uint32_t size = StructSize(record);
  if (size >= sizeof(size) && offset <= size && bytes <= size - offset)
    memcpy((char*)record + offset, value, bytes);
}

#endif  // SRC_CAPI_TEXTRA_STRUCT_UTILS_H_
