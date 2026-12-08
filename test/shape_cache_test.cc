// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/shape_cache.h"

#include <gtest/gtest.h>

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/font_descriptor_internal.h"
#include "src/textlayout/tt_shaper.h"

namespace ttoffice {
namespace tttext {
class ShapeCacheTestAccess {
 public:
  static void Add(ShapeCache& cache, const ShapeKey& key,
                  const ShapeResultRef& result) {
    ShapeCache::Epoch epoch = 0;
    cache.Find(key, &epoch);
    cache.AddToCache(key, result, epoch);
  }

  static size_t GetMaxEntries(ShapeCache& cache) {
    std::shared_lock lock(cache.mutex_);
    return cache.max_entries_;
  }

  static size_t GetEntryCount(ShapeCache& cache) {
    std::shared_lock lock(cache.mutex_);
    return cache.shape_cache_.size();
  }

  static void SetMaxEntries(ShapeCache& cache, size_t max_entries) {
    ShapeCache::RetiredEntries retired;
    std::unique_lock lock(cache.mutex_);
    cache.max_entries_ = max_entries;
    cache.TrimLocked(&retired);
  }

  static void Trim(ShapeCache& cache) {
    ShapeCache::RetiredEntries retired;
    std::unique_lock lock(cache.mutex_);
    cache.TrimLocked(&retired);
  }
};
}  // namespace tttext
}  // namespace ttoffice

using namespace ttoffice::tttext;

namespace {

class LigatureShapeResultReader final : public PlatformShapingResultReader {
 public:
  explicit LigatureShapeResultReader(FontRef font = {})
      : font_(std::move(font)) {}
  uint32_t GlyphCount() const override { return 2; }
  uint32_t TextCount() const override { return 3; }
  GlyphID ReadGlyphID(uint32_t idx) const override { return glyphs_.at(idx); }
  float ReadAdvanceX(uint32_t idx) const override {
    return advances_.at(idx)[0];
  }
  float ReadAdvanceY(uint32_t idx) const override {
    return advances_.at(idx)[1];
  }
  float ReadPositionX(uint32_t idx) const override { return 0.f; }
  float ReadPositionY(uint32_t idx) const override { return 0.f; }
  uint32_t ReadIndices(uint32_t idx) const override {
    return char_indices_.at(idx);
  }
  TypefaceRef ReadFontId(uint32_t idx) const override { return nullptr; }
  FontRef ReadFont(uint32_t idx) const override { return font_; }

 private:
  FontRef font_;
  std::vector<GlyphID> glyphs_{10, 20};
  std::vector<std::array<float, 2>> advances_{{5.f, 0.f}, {6.f, 0.f}};
  std::vector<uint32_t> char_indices_{0, 2};
};

}  // namespace

TEST(ShapeCache, AddToCacheAndFind) {
  FontDescriptor font1 = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      font1_cleanup(&font1, textra_font_descriptor_reset);
  FontDescriptor font2 = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      font2_cleanup(&font2, textra_font_descriptor_reset);
  font2.font_style = {700, 5, 0};
  ShapeKey key1(U"1", 2, FontDescriptor(font1), 10.f, false);
  ShapeKey key2(U"A", 2, FontDescriptor(font1), 10.f, false);
  ShapeKey key3(U"1", 2, FontDescriptor(font2), 10.f, false);
  ShapeKey key4(U"1", 2, FontDescriptor(font1), 20.f, false);
  ShapeKey key5(U"1", 2, FontDescriptor(font1), 10.f, true);

  const auto create_fake_shape_result = [] {
    return std::make_shared<ShapeResult>(1, false);
  };
  const ShapeResultRef result1 = create_fake_shape_result();
  const ShapeResultRef result2 = create_fake_shape_result();
  const ShapeResultRef result3 = create_fake_shape_result();
  const ShapeResultRef result4 = create_fake_shape_result();
  const ShapeResultRef result5 = create_fake_shape_result();

  ShapeCache& cache = ShapeCache::GetInstance();
  ShapeCacheTestAccess::Add(cache, key1, result1);
  ShapeCacheTestAccess::Add(cache, key2, result2);
  ShapeCacheTestAccess::Add(cache, key3, result3);
  ShapeCacheTestAccess::Add(cache, key4, result4);
  ShapeCacheTestAccess::Add(cache, key5, result5);

  EXPECT_EQ(cache.Find(key1), result1);
  EXPECT_EQ(cache.Find(key2), result2);
  EXPECT_EQ(cache.Find(key3), result3);
  EXPECT_EQ(cache.Find(key4), result4);
  EXPECT_EQ(cache.Find(key5), result5);
}

TEST(ShapeCache, Singleton) {
  ShapeCache& cache1 = ShapeCache::GetInstance();
  ShapeCache& cache2 = ShapeCache::GetInstance();
  EXPECT_EQ(&cache1, &cache2);
}

TEST(ShapeCache, ClearRemovesAllEntries) {
  ShapeKey key(U"clear", 5, FontDescriptor(), 10.f, false);
  auto result = std::make_shared<ShapeResult>(1, false);
  ShapeCache& cache = ShapeCache::GetInstance();
  cache.Clear();
  ShapeCacheTestAccess::Add(cache, key, result);

  EXPECT_EQ(cache.Find(key), result);
  cache.Clear();
  EXPECT_EQ(cache.Find(key), nullptr);
}

TEST(ShapeCache, ClearRejectsAnInFlightResultFromThePreviousEpoch) {
  ShapeKey key(U"stale", 5, FontDescriptor(), 10.f, false);
  auto result = std::make_shared<ShapeResult>(1, false);
  ShapeCache& cache = ShapeCache::GetInstance();
  cache.Clear();

  ShapeCache::Epoch epoch = 0;
  EXPECT_EQ(cache.Find(key, &epoch), nullptr);
  cache.Clear();
  cache.AddToCache(key, result, epoch);

  EXPECT_EQ(cache.Find(key), nullptr);
}

TEST(ShapeResultPiece, GlyphCountIncludesLigatureGlyphs) {
  auto result = std::make_shared<ShapeResult>(3, false);
  LigatureShapeResultReader reader;
  result->AppendPlatformShapingResult(reader);

  ShapeResultPiece empty_piece;
  EXPECT_EQ(empty_piece.GlyphCount(), 0u);

  ShapeResultPiece first_char;
  first_char.InitWithShapeResult(result, 0, 1);
  EXPECT_EQ(first_char.GlyphCount(), 1u);

  ShapeResultPiece second_char;
  second_char.InitWithShapeResult(result, 1, 2);
  EXPECT_EQ(second_char.GlyphCount(), 1u);

  ShapeResultPiece ligature_chars;
  ligature_chars.InitWithShapeResult(result, 0, 2);
  EXPECT_EQ(ligature_chars.GlyphCount(), 1u);

  ShapeResultPiece full_range;
  full_range.InitWithShapeResult(result, 0, 3);
  EXPECT_EQ(full_range.GlyphCount(), 2u);
}

namespace {
class ShapeCacheLimit {
 public:
  explicit ShapeCacheLimit(size_t capacity)
      : previous_(
            ShapeCacheTestAccess::GetMaxEntries(ShapeCache::GetInstance())) {
    ShapeCache::GetInstance().Clear();
    ShapeCacheTestAccess::SetMaxEntries(ShapeCache::GetInstance(), capacity);
  }
  ~ShapeCacheLimit() {
    ShapeCache::GetInstance().Clear();
    ShapeCacheTestAccess::SetMaxEntries(ShapeCache::GetInstance(), previous_);
  }

 private:
  size_t previous_;
};

ShapeKey CacheTestKey(const char32_t* text) {
  return ShapeKey(text, std::char_traits<char32_t>::length(text),
                  FontDescriptor(), 10.f, false);
}
}  // namespace

TEST(ShapeCache, EvictsUnusedResultsInLeastRecentlyUsedOrder) {
  ShapeCacheLimit limit(2);
  auto& cache = ShapeCache::GetInstance();
  const auto first = CacheTestKey(U"first");
  const auto second = CacheTestKey(U"second");
  const auto third = CacheTestKey(U"third");
  ShapeCacheTestAccess::Add(cache, first,
                            std::make_shared<ShapeResult>(1, false));
  ShapeCacheTestAccess::Add(cache, second,
                            std::make_shared<ShapeResult>(1, false));
  ASSERT_NE(cache.Find(first), nullptr);
  ShapeCacheTestAccess::Add(cache, third,
                            std::make_shared<ShapeResult>(1, false));
  EXPECT_EQ(cache.Find(second), nullptr);
  EXPECT_NE(cache.Find(first), nullptr);
  EXPECT_NE(cache.Find(third), nullptr);
  EXPECT_EQ(ShapeCacheTestAccess::GetEntryCount(cache), 2u);
}

TEST(ShapeCache, KeepsResultsReferencedByParagraphPieces) {
  ShapeCacheLimit limit(1);
  auto& cache = ShapeCache::GetInstance();
  const auto first = CacheTestKey(U"first");
  const auto second = CacheTestKey(U"second");
  ShapeResultPiece piece;
  {
    auto result = std::make_shared<ShapeResult>(1, false);
    piece.InitWithShapeResult(result, 0, 1);
    ShapeCacheTestAccess::Add(cache, first, result);
  }
  auto active = std::make_shared<ShapeResult>(1, false);
  ShapeCacheTestAccess::Add(cache, second, active);
  EXPECT_EQ(ShapeCacheTestAccess::GetEntryCount(cache), 2u);
  EXPECT_NE(cache.Find(first), nullptr);
  piece = ShapeResultPiece();
  ShapeCacheTestAccess::Trim(cache);
  EXPECT_EQ(cache.Find(first), nullptr);
  EXPECT_EQ(cache.Find(second), active);
  EXPECT_EQ(ShapeCacheTestAccess::GetEntryCount(cache), 1u);
}

TEST(ShapeCache, LookupReferencePinsResultUntilReleased) {
  ShapeCacheLimit limit(1);
  auto& cache = ShapeCache::GetInstance();
  const auto first = CacheTestKey(U"first");
  const auto second = CacheTestKey(U"second");
  ShapeCacheTestAccess::Add(cache, first,
                            std::make_shared<ShapeResult>(1, false));
  auto retained = cache.Find(first);
  ShapeCacheTestAccess::Add(cache, second,
                            std::make_shared<ShapeResult>(1, false));
  EXPECT_EQ(cache.Find(first), retained);
  retained.reset();
  ShapeCacheTestAccess::Trim(cache);
  EXPECT_EQ(ShapeCacheTestAccess::GetEntryCount(cache), 1u);
}

TEST(ShapeCache, DuplicateInsertionKeepsPublishedResult) {
  ShapeCacheLimit limit(2);
  auto& cache = ShapeCache::GetInstance();
  const auto key = CacheTestKey(U"same");
  auto first = std::make_shared<ShapeResult>(1, false);
  ShapeCacheTestAccess::Add(cache, key, first);
  ShapeCacheTestAccess::Add(cache, key,
                            std::make_shared<ShapeResult>(1, false));
  EXPECT_EQ(cache.Find(key), first);
  EXPECT_EQ(ShapeCacheTestAccess::GetEntryCount(cache), 1u);
}

TEST(ShapeCache, ClearingCachePreservesFontsUsedByParagraphPieces) {
  ShapeCacheLimit limit(1);
  auto& cache = ShapeCache::GetInstance();
  int destroys = 0;
  textra_backend_typeface_api_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.destroy = [](void* userdata, void*) {
    ++*static_cast<int*>(userdata);
    // Provider resources must be released outside the ShapeCache mutex.
    ShapeCacheTestAccess::GetEntryCount(ShapeCache::GetInstance());
  };
  std::weak_ptr<textra_font_t> observer;
  ShapeResultPiece piece;
  {
    auto* face = CreateTypefaceResource(&callbacks, &destroys, &destroys, 0, 0);
    ASSERT_NE(face, nullptr);
    FontRef font(textra_font_create(face, 24), textra_font_unref);
    textra_typeface_unref(face);
    observer = font;
    auto result = std::make_shared<ShapeResult>(3, false);
    LigatureShapeResultReader reader(font);
    result->AppendPlatformShapingResult(reader);
    ShapeCacheTestAccess::Add(cache, CacheTestKey(U"retained"), result);
    piece.InitWithShapeResult(result, 0, 3);
  }
  cache.Clear();
  EXPECT_FALSE(observer.expired());
  EXPECT_EQ(destroys, 0);
  piece = ShapeResultPiece();
  EXPECT_TRUE(observer.expired());
  EXPECT_EQ(destroys, 1);
}
