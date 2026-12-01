// Copyright 2023 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_SHAPE_CACHE_H_
#define SRC_TEXTLAYOUT_SHAPE_CACHE_H_

#include <textra/font_info.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "src/textlayout/tt_shaper.h"

#if defined(ENABLE_CTSHAPER) || defined(ENABLE_CTSHAPER_SKITY)
#include "src/ports/shaper/coretext/font_cache.h"
#endif

#ifdef USE_LRU_CACHE
#include "src/textlayout/utils/lru_cache.h"
namespace android {
template <>
inline uint32_t hash_type<tttext::ShapeKey>(const tttext::ShapeKey& key) {
  return hash_type(static_cast<uint64_t>(key.hash_));
}
}  // namespace android

#endif

namespace std {
template <>
struct hash<const tttext::ShapeKey> {
  size_t operator()(const tttext::ShapeKey& record) const noexcept {
    return record.hash_;
  }
};

template <>
struct hash<tttext::ShapeKey> {
  size_t operator()(const tttext::ShapeKey& record) const noexcept {
    return record.hash_;
  }
};
}  // namespace std

namespace ttoffice {
namespace tttext {
class ShapeCache final {
 public:
  using Epoch = uint64_t;

  static ShapeCache& ForContext(TTTextContext* context);

  explicit ShapeCache(bool thread_safe)
      : mutex_(thread_safe ? std::make_unique<std::mutex>() : nullptr)
#if defined(ENABLE_CTSHAPER) || defined(ENABLE_CTSHAPER_SKITY)
        ,
        system_font_cache_(thread_safe),
        font_cache_(thread_safe)
#endif
  {
  }
  ~ShapeCache() = default;
  ShapeCache(const ShapeCache& other) = delete;
  void operator=(const ShapeCache& other) = delete;

  void AddToCache(const ShapeKey& key, const ShapeResultRef& result) {
    auto lock = Lock();
    AddToCacheLocked(key, result);
  }

  void AddToCache(const ShapeKey& key, const ShapeResultRef& result,
                  Epoch epoch) {
    auto lock = Lock();
    // A font-manager update may clear the cache while shaping is in flight.
    // Do not let a result made with the old font set repopulate the cache.
    if (epoch != epoch_) {
      return;
    }
    AddToCacheLocked(key, result);
  }

  std::shared_ptr<ShapeResult> Find(const ShapeKey& key,
                                    Epoch* epoch = nullptr) {
    // LRU lookups update recency and must also take an exclusive lock.
    auto lock = Lock();
    if (epoch != nullptr) {
      *epoch = epoch_;
    }
#ifdef USE_LRU_CACHE
    auto iter = shape_cache_.get(key);
    return iter == nullptr ? nullptr : *iter;
#else
    auto iter = shape_cache_.find(key);
    return iter == shape_cache_.end() ? nullptr : iter->second;
#endif
  }

  void Clear() {
#if defined(ENABLE_CTSHAPER)
    font_cache_.Clear();
#endif
    // Invalidate results last so an in-flight shape using a cleared font cannot
    // populate the new epoch.
    auto lock = Lock();
    shape_cache_.clear();
    ++epoch_;
  }

 private:
  std::unique_lock<std::mutex> Lock() {
    return mutex_ ? std::unique_lock<std::mutex>(*mutex_)
                  : std::unique_lock<std::mutex>();
  }

  void AddToCacheLocked(const ShapeKey& key, const ShapeResultRef& result) {
    // Multiple shapers may finish the same key after concurrent misses.
#ifdef USE_LRU_CACHE
    if (shape_cache_.get(key) == nullptr) {
      shape_cache_.put(key, result);
    }
#else
    shape_cache_.insert({key, result});
#endif
  }

#ifdef USE_LRU_CACHE
  android::LruCache<const ShapeKey, ShapeResultRef> shape_cache_{
      android::LruCache<const ShapeKey,
                        ShapeResultRef>::Capacity::kDefaultCapacity};
#else
  std::unordered_map<const ShapeKey, ShapeResultRef> shape_cache_;
#endif
  std::unique_ptr<std::mutex> mutex_;
  Epoch epoch_ = 0;

 public:
#if defined(ENABLE_CTSHAPER) || defined(ENABLE_CTSHAPER_SKITY)
  // The system and self-rendering shapers use different font cascades.
  CoreTextFontCache system_font_cache_;
  CoreTextFontCache font_cache_;
#endif
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_SHAPE_CACHE_H_
