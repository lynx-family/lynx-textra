// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <textra/capi/textra_platform.h>

#include <cstdlib>

#include "src/capi/textra_internal.h"

namespace textra_capi {
thread_local Operation* operation = nullptr;

textra_status_t CopyString(const std::string& text, char* buffer,
                           uint32_t capacity, uint32_t* size) {
  if (!size || (!buffer && capacity)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (text.size() > UINT32_MAX) return TEXTRA_STATUS_OUT_OF_RANGE;
  *size = static_cast<uint32_t>(text.size());
  if (!buffer && !capacity) return TEXTRA_STATUS_OK;
  if (capacity < text.size()) return TEXTRA_STATUS_BUFFER_TOO_SMALL;
  if (!text.empty()) std::memcpy(buffer, text.data(), text.size());
  return TEXTRA_STATUS_OK;
}
uint64_t NextRegionId() {
  static std::atomic<uint64_t> next{1};
  const auto id = next.fetch_add(1, std::memory_order_relaxed);
  if (!id) std::abort();
  return id;
}
}  // namespace textra_capi

textra_layout_region::~textra_layout_region() {
  impl.reset();
  if (adopted && callbacks.destroy) callbacks.destroy(userdata);
}
textra_layout_drawer::~textra_layout_drawer() {
  if (adopted && callbacks.destroy) callbacks.destroy(userdata);
}

#if !defined(TEXTRA_ENABLE_ANDROID_BACKEND)
textra_status_t TEXTRA_CALL textra_android_runtime_initialize(void*) {
  return TEXTRA_STATUS_UNSUPPORTED;
}
#endif
