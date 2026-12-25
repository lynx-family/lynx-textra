// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_STRUCT_UTILS_H_
#define SRC_CAPI_TEXTRA_STRUCT_UTILS_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <textra/textra_common.h>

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

static inline int IsCompatibleAbiVersion(uint32_t caller, uint32_t engine) {
  // Accept packed versions from (engine major, 0) through the engine ABI.
  return caller >= (engine & 0xffff0000u) && caller <= engine;
}

// All callback tables start with two uint32_t fields: struct_size and version.
static inline textra_status_t ValidateCallbackTable(const void* table) {
  uint32_t version = 0;
  ReadField(table, StructSize(table), sizeof(uint32_t), &version,
            sizeof(version));
  if (!version) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!IsCompatibleAbiVersion(version, TEXTRA_ABI_VERSION))
    return TEXTRA_STATUS_UNSUPPORTED;
  return TEXTRA_STATUS_OK;
}

static inline void WriteField(void* record, size_t offset, const void* value,
                              size_t bytes) {
  uint32_t size = StructSize(record);
  if (size >= sizeof(size) && offset <= size && bytes <= size - offset)
    // NOLINTNEXTLINE(readability/casting) Shared C and C++ header.
    memcpy((char*)record + offset, value, bytes);
}

#endif  // SRC_CAPI_TEXTRA_STRUCT_UTILS_H_
