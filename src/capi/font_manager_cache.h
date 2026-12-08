// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_FONT_MANAGER_CACHE_H_
#define SRC_CAPI_FONT_MANAGER_CACHE_H_

#include <textra/textra_font.h>
#include <textra/textra_font_manager.h>
#include <textra/textra_typeface.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace ttoffice {
namespace tttext {

// Stores cache-owned C references. Callers serialize access and detach the
// cache from its manager before destruction, since providers may reenter.
class FontManagerCache {
 public:
  FontManagerCache() = default;
  void Clear();
  FontManagerCache(const FontManagerCache&) = delete;
  FontManagerCache& operator=(const FontManagerCache&) = delete;

  // Keys use typeface, size and subpixel. Drawing synthesis and scale do not
  // split entries; cached fonts keep neutral drawing properties.
  // The C API boundary retains an independent C reference to the same font
  // record before returning it. Active ShapeResults own their references.
  std::shared_ptr<textra_font_t> FindFont(const textra_font_t* key) const;

  // Native entries borrow their lookup token from the retained typeface via
  // the manager's platform_font callback. Declared faces retain their identity.
  std::shared_ptr<textra_font_t> FindNativeFont(textra_font_manager_t* manager,
                                                const void* native_font,
                                                float font_size,
                                                uint64_t native_hash) const;

  // First-time typefaces are recorded without retaining them. Cache their
  // fonts only after another request, avoiding churn from transient faces.
  bool ShouldCacheFont(const textra_typeface_t* face);

  // Retains a cache reference and releases the displaced entry after updating
  // the slot. The caller keeps its reference to the inserted resource.
  void CacheFont(textra_font_t* font, bool is_native);

 private:
  static constexpr size_t kFontCacheCapacity = 32;

  struct Entry {
    std::shared_ptr<textra_font_t> font;
    bool is_native = false;
  };
  std::array<Entry, kFontCacheCapacity> entries_{};
  std::array<uint32_t, kFontCacheCapacity> recent_typefaces_{};
  size_t next_recent_typeface_ = 0;
  size_t next_font_ = 0;
};

}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_CAPI_FONT_MANAGER_CACHE_H_
