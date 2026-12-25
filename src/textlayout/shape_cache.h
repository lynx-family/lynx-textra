// Copyright 2023 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_SHAPE_CACHE_H_
#define SRC_TEXTLAYOUT_SHAPE_CACHE_H_

#include <algorithm>
#include <cstdint>
#include <limits>
#include <list>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

#include "src/textlayout/font_descriptor_internal.h"
#include "src/textlayout/tt_shaper.h"
namespace ttoffice {
namespace tttext {
class ShapeResultPiece {
 public:
  ShapeResultPiece() = default;

 public:
  void InitWithShapeResult(const std::shared_ptr<ShapeResult>& result,
                           const uint32_t& start_char_pos,
                           const uint32_t& end_char_pos) {
    result_ = result;
    start_char_pos_ = start_char_pos;
    end_char_pos_ = end_char_pos;
  }

  bool Valid() const { return CharCount() > 0; }
  uint32_t CharCount() const { return end_char_pos_ - start_char_pos_; }
  uint32_t GlyphCount() const {
    if (CharCount() == 0 || result_ == nullptr || result_->GlyphCount() == 0) {
      return 0;
    }
    // Account for non-1:1 char/glyph mappings. The two end-position
    // calculations can each be biased for one-to-many or many-to-one
    // mappings, so use the larger value to cover the full glyph range.
    auto end_glyph_pos = std::max(result_->CharToGlyph(end_char_pos_ - 1) + 1,
                                  result_->CharToGlyph(end_char_pos_));
    return end_glyph_pos - result_->CharToGlyph(start_char_pos_);
  }
  const GlyphID& Glyphs(const uint32_t& glyph_idx) const {
    return result_->Glyphs(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const float* Advances(const uint32_t& glyph_idx) const {
    return result_->Advances(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const float* Positions(const uint32_t& glyph_idx) const {
    return result_->Positions(result_->CharToGlyph(start_char_pos_) +
                              glyph_idx);
  }
  float OffsetX(uint32_t glyph_idx) const {
    return result_->OffsetX(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const FontRef& Font(const uint32_t& glyph_idx) const {
    return result_->Font(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const FontRef& FontByCharId(const uint32_t& char_idx) const {
    return result_->FontByCharId(char_idx + start_char_pos_);
  }
  uint32_t CharToGlyph(const uint32_t& char_idx) const {
    return result_->CharToGlyph(char_idx + start_char_pos_) -
           result_->CharToGlyph(start_char_pos_);
  }
  uint32_t GlyphToChar(const uint32_t& glyph_idx) const {
    auto idx = glyph_idx + result_->CharToGlyph(start_char_pos_);
    return result_->GlyphToChar(idx) - start_char_pos_;
  }
  bool IsRTL() const { return result_->IsRTL(); }

  float MeasureWidth(uint32_t start_char, uint32_t char_count,
                     float letter_spacing) const {
    return result_->MeasureWidth(start_char_pos_ + start_char, char_count,
                                 letter_spacing);
  }

 private:
  std::shared_ptr<const ShapeResult> result_;
  uint32_t start_char_pos_{};
  uint32_t end_char_pos_{};
};
}  // namespace tttext
}  // namespace ttoffice
using ShapeResultRef = std::shared_ptr<tttext::ShapeResult>;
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
  friend class ShapeCacheTestAccess;

 public:
  using Epoch = uint64_t;

  static ShapeCache& GetInstance() {
    static ShapeCache* instance = new ShapeCache();
    return *instance;
  }

  ShapeCache(const ShapeCache& other) = delete;
  void operator=(const ShapeCache& other) = delete;

 private:
  ShapeCache() = default;
  ~ShapeCache() = default;

 public:
  void AddToCache(const ShapeKey& key, const ShapeResultRef& result,
                  Epoch epoch) {
    RetiredEntries retired;
    std::unique_lock lock(mutex_);
    // A font-manager update may clear the cache while shaping is in flight.
    // Do not let a result made with the old font set repopulate the cache.
    if (epoch != epoch_) {
      return;
    }
    if (result) {
      auto [iter, inserted] = shape_cache_.try_emplace(key);
      if (inserted) {
        lru_.push_front(&iter->first);
        iter->second = {result, lru_.begin()};
      }
    }
    TrimLocked(&retired);
  }

  std::shared_ptr<ShapeResult> Find(const ShapeKey& key,
                                    Epoch* epoch = nullptr) {
    RetiredEntries retired;
    std::unique_lock lock(mutex_);
    if (epoch != nullptr) *epoch = epoch_;
    auto iter = shape_cache_.find(key);
    auto result = iter == shape_cache_.end() ? nullptr : iter->second.result;
    if (iter != shape_cache_.end()) {
      lru_.splice(lru_.begin(), lru_, iter->second.lru);
    }
    TrimLocked(&retired);
    return result;
  }

  void Clear() {
    Cache retired;
    std::unique_lock lock(mutex_);
    shape_cache_.swap(retired);
    lru_.clear();
    ++epoch_;
  }

 private:
  struct Entry {
    ShapeResultRef result;
    std::list<const ShapeKey*>::iterator lru;
  };
  using Cache = std::unordered_map<ShapeKey, Entry>;
  // Extracted nodes keep provider resources alive until after the lock exits.
  using RetiredEntries = std::vector<Cache::node_type>;

  void TrimLocked(RetiredEntries* retired) {
    auto iter = lru_.end();
    while (shape_cache_.size() > max_entries_ && iter != lru_.begin()) {
      auto current = --iter;
      auto entry = shape_cache_.find(**current);
      if (entry->second.result.use_count() != 1) continue;
      iter = lru_.erase(current);
      retired->push_back(shape_cache_.extract(entry));
    }
  }

  Cache shape_cache_;
  std::list<const ShapeKey*> lru_;
// Soft limit: referenced results survive pressure and are reconsidered by
// subsequent lookups or insertions after their external owners release them.
#ifdef USE_LRU_CACHE
  size_t max_entries_ = 10000;
#else
  size_t max_entries_ = std::numeric_limits<size_t>::max();
#endif
  mutable std::shared_mutex mutex_{};
  Epoch epoch_ = 0;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_SHAPE_CACHE_H_
