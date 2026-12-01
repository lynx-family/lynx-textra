// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_PORTS_SHAPER_CORETEXT_FONT_CACHE_H_
#define SRC_PORTS_SHAPER_CORETEXT_FONT_CACHE_H_

#include <CoreText/CoreText.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <type_traits>

#include "src/textlayout/tt_shaper.h"
#include "src/textlayout/utils/lru_cache.h"

namespace android {
template <>
inline hash_t hash_type(const tttext::ShapeStyle& key) {
  return hash_type(static_cast<uint64_t>(std::hash<tttext::ShapeStyle>{}(key)));
}
}  // namespace android

namespace ttoffice {
namespace tttext {

class CoreTextFontCache final {
 public:
  using Epoch = uint64_t;

  explicit CoreTextFontCache(bool thread_safe)
      : mutex_(thread_safe ? std::make_unique<std::mutex>() : nullptr) {}

  // Returns a caller-owned font reference.
  CTFontRef Find(const ShapeStyle& key, Epoch* epoch) {
    auto lock = Lock();
    *epoch = epoch_;
    auto* cached = cache_.get(key);
    return cached ? static_cast<CTFontRef>(CFRetain(cached->get())) : nullptr;
  }

  // Consumes font's reference and returns a caller-owned reference, possibly
  // to an existing font produced after a concurrent miss.
  CTFontRef AddToCache(const ShapeStyle& key, CTFontRef font, Epoch epoch) {
    auto lock = Lock();
    if (epoch != epoch_ || cache_.getMaxCapacity() == 0) {
      return font;
    }
    if (auto* cached = cache_.get(key)) {
      CFRelease(font);
      return static_cast<CTFontRef>(CFRetain(cached->get()));
    }
    cache_.put(key, CachedFont(static_cast<CTFontRef>(CFRetain(font))));
    return font;
  }

  void SetMaxEntries(size_t max_entries) {
    auto lock = Lock();
    // Zero disables the font cache. The underlying LRU uses zero for unlimited.
    if (max_entries == 0) cache_.clear();
    cache_.setMaxCapacity(max_entries);
  }

  size_t GetMaxEntries() {
    auto lock = Lock();
    return cache_.getMaxCapacity();
  }

  void Clear() {
    auto lock = Lock();
    cache_.clear();
    ++epoch_;
  }

 private:
  struct ReleaseFont {
    void operator()(CTFontRef font) const { CFRelease(font); }
  };
  using CachedFont =
      std::unique_ptr<std::remove_pointer_t<CTFontRef>, ReleaseFont>;
  using FontCache = android::LruCache<ShapeStyle, CachedFont>;

  std::unique_lock<std::mutex> Lock() {
    return mutex_ ? std::unique_lock<std::mutex>(*mutex_)
                  : std::unique_lock<std::mutex>();
  }

  FontCache cache_{FontCache::kDefaultCapacity};
  std::unique_ptr<std::mutex> mutex_;
  Epoch epoch_ = 0;
};

}  // namespace tttext
}  // namespace ttoffice

#endif  // SRC_PORTS_SHAPER_CORETEXT_FONT_CACHE_H_
