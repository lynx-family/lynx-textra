// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/tt_shaper.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <textra/font_info.h>
#include <textra/platform/skity/skity_typeface_helper.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <initializer_list>
#include <mutex>
#include <numeric>
#include <skity/text/font_arguments.hpp>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#if defined(ENABLE_CTSHAPER)
#include "src/ports/shaper/coretext/shaper_core_text.h"
#include "src/ports/shaper/coretext/shaper_core_text_self_rendering.h"
#endif
#include "mocks.h"
#include "src/textlayout/icu_substitute/bidi/algorithm/bidi.h"
#include "src/textlayout/icu_substitute/bidi/bidi_wrapper.h"
#include "src/textlayout/shape_cache.h"
#include "test_utils.h"

using namespace ttoffice::tttext;
using namespace ::testing;

namespace {

class SelectiveTypefaceHelper final : public FixedMetricsTypefaceHelper {
 public:
  SelectiveTypefaceHelper(uint32_t unique_id, TypefaceRef backing_typeface,
                          std::initializer_list<Unichar> supported_characters)
      : FixedMetricsTypefaceHelper(unique_id),
        backing_typeface_(std::move(backing_typeface)),
        supported_characters_(supported_characters) {}

  uint16_t UnicharToGlyph(Unichar codepoint, uint32_t = 0) const override {
    return supported_characters_.count(codepoint) == 0 ? 0 : 1;
  }

  void UnicharsToGlyphs(const Unichar* unichars, uint32_t count,
                        GlyphID* glyphs) const override {
    for (uint32_t i = 0; i < count; ++i) {
      glyphs[i] = UnicharToGlyph(unichars[i]);
    }
  }

  const void* GetFontData() const override {
    return backing_typeface_->GetFontData();
  }

  size_t GetFontDataSize() const override {
    return backing_typeface_->GetFontDataSize();
  }

  int GetFontIndex() const override {
    return backing_typeface_->GetFontIndex();
  }

 private:
  TypefaceRef backing_typeface_;
  std::unordered_set<Unichar> supported_characters_;
};

class AdjacentFlagFontManager final : public IFontManager {
 public:
  AdjacentFlagFontManager()
      : primary_typeface_(std::make_shared<SelectiveTypefaceHelper>(
            1, TFH_DEFAULT, std::initializer_list<Unichar>{})),
        first_flag_typeface_(std::make_shared<SelectiveTypefaceHelper>(
            2, TFH_DEFAULT,
            std::initializer_list<Unichar>{0x1F3F3, 0xFE0F, 0x200D, 0x1F308})),
        second_flag_typeface_(std::make_shared<SelectiveTypefaceHelper>(
            3, TFH_DEFAULT, std::initializer_list<Unichar>{0x1F1E8, 0x1F1F3})) {
  }

  int countFamilies() const override { return 0; }

  TypefaceRef matchFamilyStyle(const char[], const FontStyle&) override {
    return primary_typeface_;
  }

  TypefaceRef matchFamilyStyleCharacter(const char[], const FontStyle&,
                                        const char*[], int,
                                        uint32_t character) override {
    if (first_flag_typeface_->UnicharToGlyph(character) != 0) {
      return first_flag_typeface_;
    }
    if (second_flag_typeface_->UnicharToGlyph(character) != 0) {
      return second_flag_typeface_;
    }
    return nullptr;
  }

  TypefaceRef makeFromFile(const char[], int) override { return nullptr; }

  TypefaceRef legacyMakeTypeface(const char[], FontStyle) const override {
    return primary_typeface_;
  }

  const TypefaceRef& first_flag_typeface() const {
    return first_flag_typeface_;
  }

  const TypefaceRef& second_flag_typeface() const {
    return second_flag_typeface_;
  }

 private:
  TypefaceRef primary_typeface_;
  TypefaceRef first_flag_typeface_;
  TypefaceRef second_flag_typeface_;
};

class SessionCacheFontManager final : public IFontManager {
 public:
  int countFamilies() const override { return 1; }
  TypefaceRef matchFamilyStyle(const char[], const FontStyle&) override {
    std::unique_lock lock(mutex_);
    ++calls_;
    entered_ = true;
    entered_cv_.notify_all();
    while (blocked_) release_cv_.wait(lock);
    return typeface_;
  }
  TypefaceRef matchFamilyStyleCharacter(const char[], const FontStyle&,
                                        const char*[], int, uint32_t) override {
    return typeface_;
  }
  TypefaceRef makeFromFile(const char[], int) override { return nullptr; }
  TypefaceRef legacyMakeTypeface(const char[], FontStyle) const override {
    return typeface_;
  }
  void BlockNextResolve() {
    std::lock_guard lock(mutex_);
    blocked_ = true;
    entered_ = false;
  }
  void WaitUntilEntered() {
    std::unique_lock lock(mutex_);
    entered_cv_.wait(lock, [this] { return entered_; });
  }
  void Release() {
    std::lock_guard lock(mutex_);
    blocked_ = false;
    release_cv_.notify_all();
  }
  int calls() const {
    std::lock_guard lock(mutex_);
    return calls_;
  }

 private:
  TypefaceRef typeface_ = std::make_shared<FixedMetricsTypefaceHelper>(9001);
  mutable std::mutex mutex_;
  std::condition_variable entered_cv_, release_cv_;
  int calls_ = 0;
  bool entered_ = false, blocked_ = false;
};

FontDescriptor SessionCacheDescriptor() {
  return {{"OfficeSessionCache"}, FontStyle::Normal(), 0};
}

class CountingTypefaceHelper final : public ITypefaceHelper {
 public:
  CountingTypefaceHelper(uint32_t unique_id, TypefaceRef backing_typeface,
                         bool allow_table_access, uint32_t short_table = 0)
      : ITypefaceHelper(unique_id),
        backing_typeface_(std::move(backing_typeface)),
        allow_table_access_(allow_table_access),
        short_table_(short_table) {
    font_style_ = backing_typeface_->FontStyle();
  }

  float GetHorizontalAdvance(GlyphID glyph_id, float font_size) const override {
    return backing_typeface_->GetHorizontalAdvance(glyph_id, font_size);
  }
  void GetHorizontalAdvances(GlyphID glyph_ids[], uint32_t count,
                             float widths[], float font_size) const override {
    backing_typeface_->GetHorizontalAdvances(glyph_ids, count, widths,
                                             font_size);
  }
  void GetWidthBound(float* rect_ltwh, GlyphID glyph_id,
                     float font_size) const override {
    backing_typeface_->GetWidthBound(rect_ltwh, glyph_id, font_size);
  }
  void GetWidthBounds(float* rect_ltrb, GlyphID glyphs[], uint32_t glyph_count,
                      float font_size) override {
    backing_typeface_->GetWidthBounds(rect_ltrb, glyphs, glyph_count,
                                      font_size);
  }
  const void* GetFontData() const override {
    ++font_data_calls_;
    if (allow_table_access_) {
      return nullptr;
    }
    return backing_typeface_->GetFontData();
  }
  size_t GetFontDataSize() const override {
    ++font_data_calls_;
    if (allow_table_access_) {
      return 0;
    }
    return backing_typeface_->GetFontDataSize();
  }
  int GetFontIndex() const override {
    return backing_typeface_->GetFontIndex();
  }
  bool SupportsTableAccess() const override { return allow_table_access_; }
  size_t GetTableData(uint32_t tag, size_t offset, size_t length,
                      void* data) const override {
    ++table_data_calls_;
    if (!allow_table_access_) {
      return 0;
    }
    const size_t size =
        backing_typeface_->GetTableData(tag, offset, length, data);
    // Announce one extra byte so the following read returns a short table.
    return !data && tag == short_table_ && size ? size + 1 : size;
  }
  uint16_t UnicharToGlyph(Unichar codepoint,
                          uint32_t variationSelector = 0) const override {
    return backing_typeface_->UnicharToGlyph(codepoint, variationSelector);
  }
  void UnicharsToGlyphs(const Unichar* unichars, uint32_t count,
                        GlyphID* glyphs) const override {
    backing_typeface_->UnicharsToGlyphs(unichars, count, glyphs);
  }
  uint32_t GetUnitsPerEm() const override {
    return backing_typeface_->GetUnitsPerEm();
  }

  int font_data_calls() const { return font_data_calls_.load(); }
  int table_data_calls() const { return table_data_calls_.load(); }

 protected:
  void OnCreateFontInfo(FontInfo* info, float font_size) const override {
    *info = backing_typeface_->GetFontInfo(font_size);
  }

 private:
  TypefaceRef backing_typeface_;
  bool allow_table_access_;
  const uint32_t short_table_;
  mutable std::atomic<int> font_data_calls_{0};
  mutable std::atomic<int> table_data_calls_{0};
};

class SingleTypefaceFontManager final : public IFontManager {
 public:
  explicit SingleTypefaceFontManager(TypefaceRef typeface)
      : typeface_(std::move(typeface)) {}

  int countFamilies() const override { return 1; }
  TypefaceRef matchFamilyStyle(const char[], const FontStyle&) override {
    return typeface_;
  }
  TypefaceRef matchFamilyStyleCharacter(const char[], const FontStyle&,
                                        const char*[], int, uint32_t) override {
    return typeface_;
  }
  TypefaceRef makeFromFile(const char[], int) override { return nullptr; }
  TypefaceRef legacyMakeTypeface(const char[], FontStyle) const override {
    return typeface_;
  }

 private:
  TypefaceRef typeface_;
};

ShapeResult ShapeWithTypeface(const TypefaceRef& typeface,
                              std::u32string_view text, float size) {
  FontmgrCollection collection(
      std::make_shared<SingleTypefaceFontManager>(typeface));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), size);
  const auto length = static_cast<uint32_t>(text.size());
  ShapeResult result(length, false);
  shaper.OnShapeText(ShapeKey(text.data(), length, &style, false), &result);
  return result;
}

}  // namespace

TEST(BidiWrapper, BuildsMapsForLongParagraph) {
  constexpr uint32_t kTextLength = 10000;
  const std::u32string text(kTextLength, U'a');
  std::vector<uint8_t> bidi_levels(kTextLength);
  std::vector<uint32_t> visual_map(kTextLength);
  std::vector<uint32_t> logical_map(kTextLength);

  BidiWrapper::GetInstance().SetPara(text.data(), kTextLength,
                                     WriteDirection::kLTR, bidi_levels.data(),
                                     visual_map.data(), logical_map.data());

  for (uint32_t index = 0; index < kTextLength; ++index) {
    EXPECT_EQ(bidi_levels[index], 0u);
    EXPECT_EQ(visual_map[index], index);
    EXPECT_EQ(logical_map[index], index);
  }
}

TEST(BidiWrapper, BuildsInverseMapsForMixedDirectionText) {
  const std::u32string text = U"abc \u05D0\u05D1\u05D2 def";
  std::vector<uint8_t> bidi_levels(text.size());
  std::vector<uint32_t> visual_map(text.size());
  std::vector<uint32_t> logical_map(text.size());

  BidiWrapper::GetInstance().SetPara(text.data(), text.size(),
                                     WriteDirection::kLTR, bidi_levels.data(),
                                     visual_map.data(), logical_map.data());

  EXPECT_EQ(bidi_levels[4], 1u);
  EXPECT_EQ(bidi_levels[5], 1u);
  EXPECT_EQ(bidi_levels[6], 1u);
  for (uint32_t index = 0; index < text.size(); ++index) {
    EXPECT_EQ(logical_map[visual_map[index]], index);
  }
}

TEST(ShapeStyle, Constructor) {
  FontDescriptor font_descriptor;
  ShapeStyle style(font_descriptor, 10.f);
  EXPECT_EQ(style.GetFontDescriptor(), font_descriptor);
  EXPECT_FLOAT_EQ(style.GetFontSize(), 10.f);
}

TEST(ShapeStyle, CopyAndAssignment) {
  ShapeStyle source(FontDescriptor(), 10.f);
  ShapeStyle copy_by_constructor(source);  // NOLINT(performance-*)
  EXPECT_EQ(copy_by_constructor, source);
  ShapeStyle copy_by_assignment;
  copy_by_assignment = source;
  EXPECT_EQ(copy_by_assignment, source);
}

TEST(ShapeStyle, SetFontDescriptor) {
  FontDescriptor old_font;
  ShapeStyle old_style(old_font, 10.f);
  EXPECT_EQ(old_style.GetFontDescriptor(), old_font);
  ShapeStyle new_style = old_style;

  FontDescriptor new_font;
  new_font.font_style_ = FontStyle::Bold();
  new_style.SetFontDescriptor(new_font);
  EXPECT_EQ(new_style.GetFontDescriptor(), new_font);

  EXPECT_FALSE(old_style == new_style);
}

TEST(ShapeStyle, FamilyOrderAndAllFieldsParticipateInIdentity) {
  FontDescriptor descriptor_ab{{"A", "B"}, FontStyle::Normal(), 0};
  FontDescriptor descriptor_ba{{"B", "A"}, FontStyle::Normal(), 0};

  ShapeStyle style_ab(descriptor_ab, 10.f);
  ShapeStyle style_ba(descriptor_ba, 10.f);
  ShapeStyle different_size(descriptor_ab, 11.f);
  auto bold_descriptor = descriptor_ab;
  bold_descriptor.font_style_ = FontStyle::Bold();
  ShapeStyle different_weight(bold_descriptor, 10.f);

  EXPECT_FALSE(style_ab == style_ba);
  EXPECT_NE(std::hash<ShapeStyle>()(style_ab),
            std::hash<ShapeStyle>()(style_ba));
  EXPECT_FALSE(style_ab == different_size);
  EXPECT_FALSE(style_ab == different_weight);
}

TEST(ShapeKey, Constructor) {
  const std::u32string text = U"Hello world";
  const float font_size = 10.f;
  {
    ShapeStyle style(FontDescriptor(), font_size);
    ShapeKey key(text.c_str(), text.size(), &style, true);
    EXPECT_EQ(key.style_, style);
    EXPECT_EQ(key.text_, text);
    EXPECT_TRUE(key.rtl_);
  }
  {
    ShapeKey key(text.c_str(), text.size(), FontDescriptor(), font_size, true);
    EXPECT_EQ(key.text_, text);
    EXPECT_EQ(key.style_, ShapeStyle(FontDescriptor(), font_size));
    EXPECT_TRUE(key.rtl_);
  }
}

TEST(ShapeKey, UsedAsMapKey) {
  const std::u32string text1 = U"Hello world";
  const std::u32string text2 = U"Different text";
  const ShapeStyle style1(FontDescriptor(), 10.f);
  const ShapeStyle style2(FontDescriptor(), 11.f);

  ShapeKey key1(text1.c_str(), text1.size(), &style1, false);
  ShapeKey key2(text1.c_str(), text1.size(), &style1, false);  // Same as key1
  ShapeKey key3(text2.c_str(), text2.size(), &style1, false);  // Different text
  ShapeKey key4(text1.c_str(), text1.size(), &style2,
                false);                                       // Different style
  ShapeKey key5(text1.c_str(), text1.size(), &style1, true);  // Different RTL

  std::unordered_map<ShapeKey, int> shape_map;
  shape_map[key1] = 1;
  shape_map[key2] = 2;  // overrides shape_map[key1]
  shape_map[key3] = 3;
  shape_map[key4] = 4;
  shape_map[key5] = 5;

  EXPECT_EQ(shape_map.size(), 4u);
  EXPECT_EQ(shape_map[key1], 2);
  EXPECT_EQ(shape_map[key2], 2);  // key2 is identical to key1
  EXPECT_EQ(shape_map[key3], 3);
  EXPECT_EQ(shape_map[key4], 4);
  EXPECT_EQ(shape_map[key5], 5);
}

TEST(ShapeKey, FamilyOrderAlwaysParticipatesInIdentity) {
  const std::u32string text = U"same text";
  const ShapeStyle style_ab(FontDescriptor{{"A", "B"}, FontStyle::Normal(), 0},
                            10.f);
  const ShapeStyle style_ba(FontDescriptor{{"B", "A"}, FontStyle::Normal(), 0},
                            10.f);

  ShapeKey system_ab(text.c_str(), text.size(), &style_ab, false);
  ShapeKey system_ba(text.c_str(), text.size(), &style_ba, false);
  EXPECT_FALSE(system_ab == system_ba);
  EXPECT_NE(std::hash<ShapeKey>()(system_ab), std::hash<ShapeKey>()(system_ba));
}

#if defined(ENABLE_CTSHAPER)
namespace ttoffice {
namespace tttext {
class ShaperCoreTextSelfRenderingTestAccess {
 public:
  static CTFontDescriptorRef CopyFontDescriptorWithoutCascade(
      CTFontDescriptorRef descriptor) {
    return ShaperCoreTextSelfRendering::CopyFontDescriptorWithoutCascade(
        descriptor);
  }

  static CFArrayRef CreateOrderedCascadeDescriptors(
      const std::vector<CTFontDescriptorRef>& descriptors) {
    return ShaperCoreTextSelfRendering::CreateOrderedCascadeDescriptors(
        descriptors);
  }

  static bool FontCoversStringRangeExactly(CTFontRef font, CFStringRef string,
                                           CFRange range) {
    return ShaperCoreTextSelfRendering::FontCoversStringRangeExactly(
        font, string, range);
  }

  static size_t CacheKeyHash(const FontDescriptor& descriptor) {
    ShaperCoreTextSelfRendering::CachedSafeFontKey key{descriptor, 10.f};
    return ShaperCoreTextSelfRendering::CachedSafeFontKey::Hasher()(key);
  }

  static bool CacheKeysEqual(const FontDescriptor& lhs_descriptor,
                             const FontDescriptor& rhs_descriptor) {
    ShaperCoreTextSelfRendering::CachedSafeFontKey lhs{lhs_descriptor, 10.f};
    ShaperCoreTextSelfRendering::CachedSafeFontKey rhs{rhs_descriptor, 10.f};
    return lhs == rhs;
  }
};
}  // namespace tttext
}  // namespace ttoffice

TEST(ShaperCoreTextSelfRendering, CacheKeyUsesFamilyOrder) {
  const FontDescriptor descriptor_ab{{"A", "B"}, FontStyle::Normal(), 0};
  const FontDescriptor descriptor_ba{{"B", "A"}, FontStyle::Normal(), 0};

  EXPECT_FALSE(ShaperCoreTextSelfRenderingTestAccess::CacheKeysEqual(
      descriptor_ab, descriptor_ba));
  EXPECT_NE(ShaperCoreTextSelfRenderingTestAccess::CacheKeyHash(descriptor_ab),
            ShaperCoreTextSelfRenderingTestAccess::CacheKeyHash(descriptor_ba));
}

TEST(ShaperCoreText, SafeFontCacheConfigurationRemainsIndependent) {
  const size_t system_max_entries =
      ShaperCoreText::GetSafeFontCacheMaxEntries();
  const size_t self_rendering_max_entries =
      ShaperCoreTextSelfRendering::GetSafeFontCacheMaxEntries();

  ShaperCoreText::SetSafeFontCacheMaxEntries(17);
  ShaperCoreTextSelfRendering::SetSafeFontCacheMaxEntries(23);

  EXPECT_EQ(ShaperCoreText::GetSafeFontCacheMaxEntries(), 17u);
  EXPECT_EQ(ShaperCoreTextSelfRendering::GetSafeFontCacheMaxEntries(), 23u);

  ShaperCoreText::SetSafeFontCacheMaxEntries(system_max_entries);
  ShaperCoreTextSelfRendering::SetSafeFontCacheMaxEntries(
      self_rendering_max_entries);
}

TEST(ShaperCoreTextSelfRendering, BuildsInverseMapsForMixedDirectionText) {
  const std::u32string text = U"abc \u05D0\u05D1\u05D2 def";
  std::vector<uint8_t> bidi_levels(text.size());
  std::vector<uint32_t> visual_map(text.size());
  std::vector<uint32_t> logical_map(text.size());
  ShaperCoreTextSelfRendering shaper(TestUtils::getFontmgrCollection());

  shaper.ProcessBidirection(text.data(), text.size(), WriteDirection::kLTR,
                            visual_map.data(), logical_map.data(),
                            bidi_levels.data());

  EXPECT_EQ(bidi_levels[4], 1u);
  EXPECT_EQ(bidi_levels[5], 1u);
  EXPECT_EQ(bidi_levels[6], 1u);
  for (uint32_t index = 0; index < text.size(); ++index) {
    EXPECT_EQ(logical_map[visual_map[index]], index);
  }
}

TEST(ShaperCoreTextSelfRendering,
     OrderedCascadeStripsNestedCascadesAndPreservesOrder) {
  CTFontDescriptorRef descriptor_a =
      CTFontDescriptorCreateWithNameAndSize(CFSTR("Helvetica"), 0.0);
  CTFontDescriptorRef descriptor_b =
      CTFontDescriptorCreateWithNameAndSize(CFSTR("Courier"), 0.0);
  const void* nested_values[] = {descriptor_b};
  CFArrayRef nested_cascade = CFArrayCreate(kCFAllocatorDefault, nested_values,
                                            1, &kCFTypeArrayCallBacks);
  const void* cascade_keys[] = {kCTFontCascadeListAttribute};
  const void* cascade_values[] = {nested_cascade};
  CFDictionaryRef nested_attributes = CFDictionaryCreate(
      kCFAllocatorDefault, cascade_keys, cascade_values, 1,
      &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CTFontDescriptorRef descriptor_a_with_nested_cascade =
      CTFontDescriptorCreateCopyWithAttributes(descriptor_a, nested_attributes);

  CTFontDescriptorRef descriptor_without_cascade =
      ShaperCoreTextSelfRenderingTestAccess::CopyFontDescriptorWithoutCascade(
          descriptor_a_with_nested_cascade);
  CFArrayRef stripped_cascade =
      static_cast<CFArrayRef>(CTFontDescriptorCopyAttribute(
          descriptor_without_cascade, kCTFontCascadeListAttribute));
  ASSERT_NE(stripped_cascade, nullptr);
  EXPECT_EQ(CFArrayGetCount(stripped_cascade), 0);

  CFArrayRef ordered_cascade =
      ShaperCoreTextSelfRenderingTestAccess::CreateOrderedCascadeDescriptors(
          {descriptor_a_with_nested_cascade, descriptor_b});
  ASSERT_EQ(CFArrayGetCount(ordered_cascade), 6);
  CTFontDescriptorRef ordered_a = static_cast<CTFontDescriptorRef>(
      const_cast<void*>(CFArrayGetValueAtIndex(ordered_cascade, 0)));
  CTFontDescriptorRef ordered_b = static_cast<CTFontDescriptorRef>(
      const_cast<void*>(CFArrayGetValueAtIndex(ordered_cascade, 1)));
  CFStringRef ordered_a_name = static_cast<CFStringRef>(
      CTFontDescriptorCopyAttribute(ordered_a, kCTFontNameAttribute));
  CFStringRef ordered_b_name = static_cast<CFStringRef>(
      CTFontDescriptorCopyAttribute(ordered_b, kCTFontNameAttribute));
  ASSERT_NE(ordered_a_name, nullptr);
  ASSERT_NE(ordered_b_name, nullptr);
  EXPECT_TRUE(CFEqual(ordered_a_name, CFSTR("Helvetica")));
  EXPECT_TRUE(CFEqual(ordered_b_name, CFSTR("Courier")));

  CFRelease(ordered_b_name);
  CFRelease(ordered_a_name);
  CFRelease(ordered_cascade);
  CFRelease(stripped_cascade);
  CFRelease(descriptor_without_cascade);
  CFRelease(descriptor_a_with_nested_cascade);
  CFRelease(nested_attributes);
  CFRelease(nested_cascade);
  CFRelease(descriptor_b);
  CFRelease(descriptor_a);
}

TEST(ShaperCoreTextSelfRendering, ExactCoverageRejectsCoreTextSystemFallback) {
  CTFontRef latin_font =
      CTFontCreateWithName(CFSTR("Helvetica"), 16.0, nullptr);
  CTFontRef cjk_font =
      CTFontCreateWithName(CFSTR("PingFang SC"), 16.0, nullptr);
  ASSERT_NE(latin_font, nullptr);
  ASSERT_NE(cjk_font, nullptr);

  CFStringRef text = CFSTR("\u4E2D");
  const CFRange range = CFRangeMake(0, CFStringGetLength(text));
  EXPECT_FALSE(
      ShaperCoreTextSelfRenderingTestAccess::FontCoversStringRangeExactly(
          latin_font, text, range));
  EXPECT_TRUE(
      ShaperCoreTextSelfRenderingTestAccess::FontCoversStringRangeExactly(
          cjk_font, text, range));

  CFRelease(cjk_font);
  CFRelease(latin_font);
}
#endif

TEST(ShapeResult, Constructor) {
  const uint32_t char_count = 10;
  ShapeResult result(char_count, false);
  EXPECT_EQ(result.CharCount(), 0u);
  EXPECT_EQ(result.GlyphCount(), 0u);
  EXPECT_FALSE(result.IsRTL());
}

TEST(ShapeResult, CopyConstructor) {
  const uint32_t char_count = 10;
  ShapeResult source(char_count, true);
  ShapeResult copy(source);
  EXPECT_EQ(copy.CharCount(), source.CharCount());
  EXPECT_EQ(copy.GlyphCount(), source.GlyphCount());
  EXPECT_EQ(copy.IsRTL(), source.IsRTL());
}

TEST(ShapeResult, AppendPlatformShapingResult) {
  TestShapingResultReader shaping_result(4);
  std::vector<std::array<float, 2>> advances = {
      {5.f, 0.f}, {10.f, 0.f}, {15.f, 0.f}, {20.f, 0.f}};
  shaping_result.glyphs_ = {1, 2, 3, 4};
  shaping_result.advances_ = advances;
  shaping_result.positions_ = {
      {0.f, 1.f}, {5.f, 2.f}, {15.f, 3.f}, {30.f, 4.f}};
  TypefaceRef typeface = nullptr;
  shaping_result.font_ = typeface;

  ShapeResult result(shaping_result.glyphs_.size(), false);
  result.AppendPlatformShapingResult(shaping_result);
  EXPECT_EQ(result.CharCount(), shaping_result.TextCount());
  for (uint32_t i = 0; i < result.CharCount(); i++) {
    EXPECT_EQ(result.Glyphs(i), shaping_result.glyphs_[i]);
    EXPECT_FLOAT_EQ(result.Advances(i)[0], shaping_result.advances_[i][0]);
    EXPECT_FLOAT_EQ(result.Advances(i)[1], shaping_result.advances_[i][1]);
    EXPECT_FLOAT_EQ(result.Positions(i)[0], shaping_result.positions_[i][0]);
    EXPECT_FLOAT_EQ(result.Positions(i)[1], shaping_result.positions_[i][1]);
    EXPECT_EQ(result.Font(i), shaping_result.font_);
    EXPECT_EQ(result.FontByCharId(i), typeface);
    EXPECT_EQ(result.CharToGlyph(i), i);
    EXPECT_EQ(result.GlyphToChar(i), i);
  }
}

TEST(ShapeResult, MeasureWidth) {
  ShapeResult result(0, false);
  EXPECT_FLOAT_EQ(result.MeasureWidth(0, 0, 0.0f), 0.0f);

  TestShapingResultReader shaping_result(4);
  shaping_result.glyphs_ = {1, 2, 3, 4};
  std::vector<std::array<float, 2>> advances = {
      {5.f, 0.f}, {10.f, 0.f}, {15.f, 0.f}, {20.f, 0.f}};
  shaping_result.advances_ = advances;
  TypefaceRef typeface = nullptr;
  shaping_result.font_ = typeface;
  result.AppendPlatformShapingResult(shaping_result);

  // Test MeasureWidth without letter spacing
  for (uint32_t idx = 1; idx <= advances.size(); idx++) {
    float expected_width = std::accumulate(
        advances.cbegin(), advances.cbegin() + idx, 0.f,
        [](float sum, auto coordinate) { return sum + coordinate[0]; });
    EXPECT_FLOAT_EQ(result.MeasureWidth(0, idx, 0.f), expected_width);
  }
  // Test MeasureWidth with letter spacing
  const float letter_spacing = 2.f;
  for (uint32_t idx = 1; idx <= advances.size(); idx++) {
    float expected_width =
        std::accumulate(
            advances.cbegin(), advances.cbegin() + idx, 0.f,
            [](float sum, auto coordinate) { return sum + coordinate[0]; }) +
        letter_spacing * idx;
    EXPECT_FLOAT_EQ(result.MeasureWidth(0, idx, letter_spacing),
                    expected_width);
  }
}

TEST(ShapeResult, MeasureWidthIncludesMultiGlyphClusterAdvances) {
  TestShapingResultReader shaping_result(4);
  shaping_result.glyphs_ = {1, 2, 3, 4};
  shaping_result.indices_ = {0, 0, 0, 1};
  shaping_result.text_count_ = 2;
  shaping_result.advances_ = {
      {5.f, 0.f}, {10.f, 0.f}, {15.f, 0.f}, {20.f, 0.f}};
  TypefaceRef typeface = nullptr;
  shaping_result.font_ = typeface;

  ShapeResult result(shaping_result.text_count_, false);
  result.AppendPlatformShapingResult(shaping_result);

  EXPECT_EQ(result.CharToGlyph(0), 0u);
  EXPECT_EQ(result.CharToGlyph(1), 3u);
  EXPECT_EQ(result.CharToGlyph(2), 4u);
  EXPECT_FLOAT_EQ(result.MeasureWidth(0, 1, 0.f), 30.f);
  EXPECT_FLOAT_EQ(result.MeasureWidth(0, 2, 0.f), 50.f);

  const float letter_spacing = 2.f;
  EXPECT_FLOAT_EQ(result.MeasureWidth(0, 1, letter_spacing), 32.f);
  EXPECT_FLOAT_EQ(result.MeasureWidth(0, 2, letter_spacing), 54.f);
}

TEST(TTShaper, Constructor) {
  FontmgrCollection expected = TestUtils::getFontmgrCollection();
  TestShaper shaper(expected);
  const FontmgrCollection& actual = shaper.GetFontCollection();
  EXPECT_EQ(actual.getFontManagersCount(), expected.getFontManagersCount());
  EXPECT_EQ(actual.GetDefaultFontManager(), expected.GetDefaultFontManager());
  EXPECT_EQ(actual.GetAssetFontManager(), expected.GetAssetFontManager());
  EXPECT_EQ(actual.GetDynamicFontManager(), expected.GetDynamicFontManager());
  EXPECT_EQ(actual.GetTestFontManager(), expected.GetTestFontManager());
}

TEST(TTShaper, ShapeTextCallsOnShapeText) {
  FontmgrCollection font_collection = TestUtils::getFontmgrCollection();
  MockTTShaper mock_shaper(font_collection);
  const std::u32string text = U"test";
  ShapeStyle style(FontDescriptor(), 12.0f);
  const bool rtl = false;
  // The key also retains the shaper's font-resource generation. Match the
  // supplied input and verify the mock's default backend/context metadata.
  auto key_matches = ::testing::Truly([&](const ShapeKey& key) {
    return key.text_ == text && key.style_ == style && key.rtl_ == rtl &&
           key.backend_ == RenderingBackend::kInvalid && key.font_resources_ &&
           !key.android_metrics_round_;
  });
  EXPECT_CALL(mock_shaper, OnShapeText(key_matches, _))
      .WillOnce(Invoke([&text](const ShapeKey& _, ShapeResult* result) {
        TestShapingResultReader shaping_result(text.length());
        result->AppendPlatformShapingResult(shaping_result);
      }));
  auto result = mock_shaper.ShapeText(text.c_str(), text.length(), &style, rtl);
  // Check the returned ShapeResult is set by OnShapeText
  EXPECT_EQ(result->CharCount(), text.length());
}

TEST(TTShaper, UsesSeparateFallbackFontsForAdjacentFlagClusters) {
  auto font_manager = std::make_shared<AdjacentFlagFontManager>();
  FontmgrCollection font_collection(font_manager);
  ShaperSkShaper shaper(font_collection);
  const std::u32string text = U"🏳️‍🌈🇨🇳";
  const ShapeStyle style(FontDescriptor(), 12.f);
  const ShapeKey key(text.c_str(), text.size(), &style, false);
  ShapeResult result(text.size(), false);

  shaper.OnShapeText(key, &result);

  ASSERT_EQ(result.CharCount(), text.size());
  EXPECT_EQ(result.FontByCharId(0), font_manager->first_flag_typeface());
  EXPECT_EQ(result.FontByCharId(1), font_manager->first_flag_typeface());
  EXPECT_EQ(result.FontByCharId(2), font_manager->first_flag_typeface());
  EXPECT_EQ(result.FontByCharId(3), font_manager->first_flag_typeface());
  EXPECT_EQ(result.FontByCharId(4), font_manager->second_flag_typeface());
  EXPECT_EQ(result.FontByCharId(5), font_manager->second_flag_typeface());
}

TEST(TTShaper, HarfBuzzUsesPerTableLoadingWithoutCallingGetFontData) {
  if (!TFH_DEFAULT->SupportsTableAccess()) {
    GTEST_SKIP() << "Default typeface helper does not expose per-table access";
  }

  auto table_typeface =
      std::make_shared<CountingTypefaceHelper>(9101, TFH_DEFAULT, true);
  auto blob_typeface =
      std::make_shared<CountingTypefaceHelper>(9102, TFH_DEFAULT, false);

  const auto table_result =
      ShapeWithTypeface(table_typeface, U"Hello world fi", 16.f);
  const auto blob_result =
      ShapeWithTypeface(blob_typeface, U"Hello world fi", 16.f);

  EXPECT_EQ(table_typeface->font_data_calls(), 0);
  EXPECT_GT(table_typeface->table_data_calls(), 0);
  EXPECT_EQ(blob_typeface->font_data_calls(), 2);  // One pointer and one size.

  ASSERT_EQ(table_result.GlyphCount(), blob_result.GlyphCount());
  ASSERT_GT(table_result.GlyphCount(), 0u);
  for (uint32_t i = 0; i < table_result.GlyphCount(); ++i) {
    EXPECT_EQ(table_result.Glyphs(i), blob_result.Glyphs(i));
    EXPECT_FLOAT_EQ(table_result.Advances(i)[0], blob_result.Advances(i)[0]);
  }
}

TEST(TTShaper, HarfBuzzIgnoresShortSubstitutionTableReads) {
  const auto short_gsub = std::make_shared<CountingTypefaceHelper>(
      9103, TFH_DEFAULT, true, skity::SetFourByteTag('G', 'S', 'U', 'B'));
  EXPECT_EQ(ShapeWithTypeface(TFH_DEFAULT, U"fi", 16.f).GlyphCount(), 1u);
  EXPECT_EQ(ShapeWithTypeface(short_gsub, U"fi", 16.f).GlyphCount(), 2u);
  EXPECT_EQ(short_gsub->font_data_calls(), 0);
}

TEST(TTShaper, HarfBuzzUsesNativeWeightForVariableKerning) {
  constexpr float size = 64.f;
  for (float weight : {400.f, 900.f}) {
    skity::VariationPosition position;
    position.AddCoordinate(skity::SetFourByteTag('w', 'g', 'h', 't'), weight);
    position.AddCoordinate(skity::SetFourByteTag('o', 'p', 's', 'z'), 14.f);
    skity::FontArguments args;
    const auto varied =
        TF_HELVETICA->MakeVariation(args.SetVariationDesignPosition(position));
    ASSERT_TRUE(varied);
    const auto typeface =
        std::make_shared<skity::textlayout::SkityTypefaceHelper>(varied);
    const auto result = ShapeWithTypeface(typeface, U"AV", size);
    ASSERT_EQ(result.GlyphCount(), 2u);
    // In the bundled Inter, the AV pair has -140 / -180 design units of
    // kerning at these weights. Subtract the native, unkerned A advance to
    // isolate the adjustment made by HarfBuzz's GPOS implementation.
    const float native_advance =
        typeface->GetHorizontalAdvance(result.Glyphs(0), size);
    const float kern =
        (weight == 400.f ? -140.f : -180.f) * size / varied->GetUnitsPerEm();
    EXPECT_NEAR(result.Advances(0)[0] - native_advance, kern, 0.01f);
  }
}

TEST(FontmgrCollectionSessionCache, CopiesShareResolveAndClearInvalidatesAll) {
  auto manager = std::make_shared<SessionCacheFontManager>();
  FontmgrCollection first(manager);
  auto second = first;
  const auto descriptor = SessionCacheDescriptor();
  ASSERT_EQ(first.findTypefaces(descriptor).size(), 1u);
  ASSERT_EQ(second.findTypefaces(descriptor).size(), 1u);
  EXPECT_EQ(manager->calls(), 1);
  first.clearCaches();
  ASSERT_EQ(second.findTypefaces(descriptor).size(), 1u);
  EXPECT_EQ(manager->calls(), 2);
}

TEST(FontmgrCollectionSessionCache, PolicyMutationDetachesCopiedCache) {
  auto manager = std::make_shared<SessionCacheFontManager>();
  FontmgrCollection first(manager);
  auto second = first;
  const auto descriptor = SessionCacheDescriptor();
  ASSERT_EQ(first.findTypefaces(descriptor).size(), 1u);
  second.SetDefaultSystemFontFamily("DifferentDefault");
  ASSERT_EQ(second.findTypefaces(descriptor).size(), 1u);
  EXPECT_EQ(manager->calls(), 2);
  ASSERT_EQ(first.findTypefaces(descriptor).size(), 1u);
  EXPECT_EQ(manager->calls(), 2);
}

TEST(FontmgrCollectionSessionCache, ClearRejectsInflightOldEpochResult) {
  auto manager = std::make_shared<SessionCacheFontManager>();
  FontmgrCollection first(manager);
  auto second = first;
  const auto descriptor = SessionCacheDescriptor();
  manager->BlockNextResolve();
  std::thread resolving(
      [&] { EXPECT_EQ(first.findTypefaces(descriptor).size(), 1u); });
  manager->WaitUntilEntered();
  second.clearCaches();
  manager->Release();
  resolving.join();
  ASSERT_EQ(second.findTypefaces(descriptor).size(), 1u);
  EXPECT_EQ(manager->calls(), 2);
}

TEST(BidiContext, StoresAndClearsContext) {
  Bidi bidi(0, 0);
  bidi.setContext("before", "after");
  EXPECT_EQ(bidi.prologue, "before");
  EXPECT_EQ(bidi.epilogue, "after");
  bidi.setContext("", "");
  EXPECT_TRUE(bidi.prologue.empty());
  EXPECT_TRUE(bidi.epilogue.empty());
}
