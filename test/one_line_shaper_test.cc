// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#if defined(ENABLE_SKSHAPER)

#include <gtest/gtest.h>

#include <array>
#include <initializer_list>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "src/capi/textra_paint_internal.h"
#include "src/ports/shaper/skshaper/script_run_iterator.h"
#include "src/ports/shaper/skshaper/shaper_skshaper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/shape_cache.h"
#include "src/textlayout/single_line_paragraph_impl.h"
#include "src/textlayout/text_layout.h"
#include "test/callback_providers.h"
#include "test/capi/typeface_operations_test_support.h"
#include "test/mocks.h"

namespace ttoffice {
namespace tttext {
namespace {

// Use HarfBuzz's real Unicode clustering, with deterministic font coverage.
// The empty SFNT has no substitution tables; glyphs and metrics come from the
// Typeface callbacks, so these tests do not depend on installed fonts.
class CoverageTypeface final : public TypefaceProvider<CoverageTypeface> {
 public:
  explicit CoverageTypeface(std::initializer_list<Unichar> coverage)
      : TypefaceProvider<CoverageTypeface>(NextId()), coverage_(coverage) {}

  float GetHorizontalAdvance(GlyphID glyph, float size) const {
    if (glyph == 0) ++missing_advances;
    if (purge_cache_on_advance) {
      purge_cache_on_advance = false;
      SkShaper::PurgeCaches();
    }
    return size;
  }
  void GetHorizontalAdvances(GlyphID glyph_ids[], uint32_t count,
                             float widths[], float size) const {
    for (uint32_t i = 0; i < count; ++i)
      widths[i] = GetHorizontalAdvance(glyph_ids[i], size);
  }
  void GetWidthBound(float* rect, GlyphID, float size) const {
    rect[0] = rect[1] = 0;
    rect[2] = rect[3] = size;
  }
  void GetWidthBounds(float* rect, GlyphID[], uint32_t count, float size) {
    rect[0] = rect[1] = 0;
    rect[2] = size * static_cast<float>(count);
    rect[3] = count == 0 ? 0 : size;
  }
  const void* GetFontData() const {
    ++font_data_queries;
    return kFontData;
  }
  size_t GetFontDataSize() const { return sizeof(kFontData); }
  int GetFontIndex() const { return 0; }
  uint32_t GetUnitsPerEm() const { return 1000; }
  uint16_t UnicharToGlyph(Unichar codepoint, uint32_t = 0) const {
    ++glyph_queries;
    if (glyph_query_limit && glyph_queries >= glyph_query_limit) {
      // Resolve every remaining glyph so a stalled fallback can finish.
      if (glyph_queries == glyph_query_limit) {
        ADD_FAILURE() << "Fallback reached " << glyph_query_limit
                      << " glyph queries on one face";
      }
      return 1;
    }
    return coverage_.count(codepoint) != 0 ? 1 : 0;
  }
  void UnicharsToGlyphs(const Unichar* text, uint32_t count,
                        GlyphID* glyphs) const {
    for (uint32_t i = 0; i < count; ++i) {
      glyphs[i] = UnicharToGlyph(text[i]);
    }
  }

  size_t glyph_query_limit = 0;
  mutable size_t glyph_queries = 0;
  mutable size_t missing_advances = 0;
  mutable size_t font_data_queries = 0;
  mutable bool purge_cache_on_advance = false;

 public:
  void OnCreateFontInfo(textra_font_metrics_t* info, float size) const {
    info->ascent = -size;
    info->descent = 0;
  }

 private:
  static uint32_t NextId() {
    static uint32_t next_id = 0x70000000;
    return next_id++;
  }
  inline static constexpr unsigned char kFontData[12] = {0, 1, 0, 0};
  std::unordered_set<Unichar> coverage_;
};

class CoverageFontManager : public FontManagerProvider<CoverageFontManager> {
 public:
  CoverageFontManager(
      std::initializer_list<std::initializer_list<Unichar>> coverages) {
    for (const auto& coverage : coverages) {
      fonts.emplace_back(std::make_shared<CoverageTypeface>(coverage));
    }
  }
  int countFamilies() const { return 0; }
  TypefaceRef matchFamilyStyle(const char[], const textra_font_style_t&) {
    return fonts.empty() ? nullptr : fonts.front();
  }
  TypefaceRef matchFamilyStyleCharacter(const char[],
                                        const textra_font_style_t&,
                                        const char*[], int,
                                        uint32_t character) {
    for (const auto& font : fonts) {
      if (textra_typeface_unichar_to_glyph(font.get(), character, 0) != 0)
        return font;
    }
    return nullptr;
  }
  TypefaceRef makeFromFile(const char[], int) { return nullptr; }
  TypefaceRef legacyMakeTypeface(const char[], textra_font_style_t) const {
    return fonts.empty() ? nullptr : fonts.front();
  }

  std::vector<std::shared_ptr<CoverageTypeface>> fonts;
};

TEST(ShaperSynthesis, KeepsFallbackMeasurementFontsNeutral) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{{U'A'}, {U'中'}});
  manager->fonts[0]->font_style_ = {700, 5, TEXTRA_FONT_SLANT_ITALIC};
  manager->fonts[1]->font_style_ = {400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  FontDescriptor descriptor{};
  descriptor.font_style = {700, 5, TEXTRA_FONT_SLANT_ITALIC};
  ShapeStyle style(descriptor, 24);
  ShapeResult result(2, false);
  shaper.OnShapeText(ShapeKey(U"A中", 2, &style, false), &result);
  ASSERT_EQ(result.CharCount(), 2u);
  ASSERT_NE(result.FontByCharId(0), nullptr);
  ASSERT_NE(result.FontByCharId(1), nullptr);
  EXPECT_FLOAT_EQ(result.Advances(result.CharToGlyph(0))[0], 24);
  EXPECT_FLOAT_EQ(result.Advances(result.CharToGlyph(1))[0], 24);
}

TEST(ShaperSynthesis, DrawingMergesSynthesisWithoutMutatingSharedFonts) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{{U'A'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  TextLayout layout(std::make_unique<ShaperSkShaper>(collection));
  struct DrawingState {
    bool expected_synthesis = false;
    int calls = 0;
  } state;
  textra_backend_canvas_api_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.draw_glyphs =
      [](void* data, const textra_font_t* font, uint32_t, const uint16_t*,
         textra_write_direction_t direction, float, float, const float*,
         const float*, const textra_paint_t* paint) {
        auto& state = *static_cast<DrawingState*>(data);
        EXPECT_EQ(paint->fake_bold, state.expected_synthesis);
        EXPECT_EQ(paint->fake_italic, state.expected_synthesis);
        EXPECT_FLOAT_EQ(font->scale_x, 1);
        ++state.calls;
        return TEXTRA_STATUS_OK;
      };
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.callbacks = &callbacks;
  canvas.native_canvas = &state;
  LayoutDrawer drawer(&canvas);
  // Alternate automatic synthesis, explicit synthesis and regular drawing.
  for (int pass : {1, 0, 2, 0, 1}) {
    SCOPED_TRACE(::testing::Message() << "pass=" << pass);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    Style style;
    style.SetTextSize(24);
    FontDescriptor descriptor{};
    descriptor.font_style = pass == 1 ? textra_font_style_t{700, 5, 1}
                                      : textra_font_style_t{400, 5, 0};
    style.SetFontDescriptor(descriptor);
    style.SetBold(pass == 2);
    style.SetItalic(pass == 2);
    state.expected_synthesis = pass != 0;
    SingleLineParagraphImpl single;
    single.AddTextRun(&style, "A", 1);
    ASSERT_TRUE(layout.LayoutSingleLine(&single, context));
    const auto font = single.shaped->Font(0);
    ASSERT_NE(font, nullptr);
    for (int repeat = 0; repeat < 2; ++repeat) {
      ASSERT_TRUE(drawer.DrawSingleLine(single, 0, 0));
      EXPECT_FLOAT_EQ(font->scale_x, 1);
    }
    const int before_paragraph = state.calls;
    auto paragraph = Paragraph::Create();
    paragraph->AddTextRun(&style, "A");
    LayoutRegion region(100, 100);
    ASSERT_EQ(layout.Layout(paragraph.get(), &region, context),
              LayoutResult::kNormal);
    {
      SCOPED_TRACE("paragraph drawing");
      drawer.DrawLayoutPage(&region);
    }
    EXPECT_EQ(state.calls, before_paragraph + 1);
  }
  EXPECT_EQ(state.calls, 15);
}

TEST(ShapeResult, RetainsFontAndReusesNativeTypeface) {
  class Reader final : public PlatformShapingResultReader {
   public:
    uint32_t GlyphCount() const override { return 3; }
    uint32_t TextCount() const override { return 3; }
    GlyphID ReadGlyphID(uint32_t idx) const override { return idx + 1; }
    float ReadAdvanceX(uint32_t) const override { return 12; }
    uint32_t ReadIndices(uint32_t idx) const override { return idx; }
    TypefaceRef ReadFontId(uint32_t) const override {
      ++typeface_queries;
      return typeface;
    }
    FontRef ReadFont(uint32_t) const override { return font; }
    TypefaceRef typeface;
    FontRef font;
    mutable uint32_t typeface_queries = 0;
  } reader;
  auto face =
      std::make_shared<CoverageTypeface>(std::initializer_list<Unichar>{U'a'});
  reader.font = CreateTestFontRef(face, 12);
  ASSERT_NE(reader.font, nullptr);
  reader.typeface = RetainTypefaceRef(reader.font->typeface);
  std::weak_ptr<textra_font_t> retained = reader.font;
  {
    ShapeResult result(3, false);
    result.AppendPlatformShapingResult(reader, 12);
    EXPECT_EQ(reader.typeface_queries, 0u);
    EXPECT_EQ(result.Font(0), reader.font);
    EXPECT_EQ(result.Font(1), reader.font);
    EXPECT_EQ(result.FontByCharId(2), reader.font);
    ShapeResult copy(result);
    reader.font.reset();
    EXPECT_FALSE(retained.expired());
    EXPECT_EQ(copy.Font(0), result.Font(0));
  }
  EXPECT_TRUE(retained.expired());
  ShapeResult native_result(3, false);
  native_result.AppendPlatformShapingResult(reader, 12);
  ASSERT_NE(native_result.Font(0), nullptr);
  EXPECT_EQ(native_result.Font(0)->typeface, reader.typeface.get());
  EXPECT_EQ(native_result.Font(0)->font_size, 12);
  EXPECT_EQ(native_result.Font(0), native_result.Font(1));
  EXPECT_EQ(native_result.Font(0), native_result.Font(2));
}

TEST(CoverageTypefaceBounds, WritesOneAggregateRect) {
  CoverageTypeface typeface({U'A', U'B'});
  GlyphID glyphs[2]{1, 1};
  constexpr float kSize = 16;
  constexpr float kSentinel = 12345;
  for (uint32_t count : {0u, 1u, 2u}) {
    SCOPED_TRACE(count);
    std::array<float, 8> output;
    output.fill(kSentinel);
    textra_typeface_get_width_bounds(&(typeface), output.data(), glyphs, count,
                                     kSize);
    EXPECT_FLOAT_EQ(output[0], 0);
    EXPECT_FLOAT_EQ(output[1], 0);
    EXPECT_FLOAT_EQ(output[2], kSize * static_cast<float>(count));
    EXPECT_FLOAT_EQ(output[3], count == 0 ? 0 : kSize);
    for (size_t i = 4; i < output.size(); ++i) {
      EXPECT_FLOAT_EQ(output[i], kSentinel);
    }
  }
}

class TwoFontIterator final : public SkShaper::FontRunIterator {
 public:
  TwoFontIterator(FontRef first, FontRef second)
      : first_(first), second_(second) {}
  void consume() { end_ = end_ == 0 ? 3 : 4; }
  size_t endOfCurrentRun() const { return end_; }
  bool atEnd() const { return end_ == 4; }
  const FontRef& currentFont() const { return end_ <= 3 ? first_ : second_; }

 private:
  FontRef first_;
  FontRef second_;
  size_t end_ = 0;
};

class CollectRuns final : public SkShaper::RunHandler {
 public:
  void beginLine() {}
  void runInfo(const RunInfo&) {}
  void commitRunInfo() {}
  Buffer runBuffer(const RunInfo& info) {
    ranges.emplace_back(info.utf8Range.begin(), info.utf8Range.end());
    fonts.push_back(
        UnwrapTestTypeface(RetainTypefaceRef(info.fFont->typeface)));
    glyphs.resize(info.glyphCount);
    advances.resize(info.glyphCount);
    clusters.resize(info.glyphCount);
    return {glyphs.data(), advances.data(), clusters.data()};
  }
  void commitRunBuffer(const RunInfo&) {
    indices.insert(indices.end(), clusters.begin(), clusters.end());
    widths.insert(widths.end(), advances.begin(), advances.end());
  }
  void commitLine() {}
  std::vector<std::pair<size_t, size_t>> ranges;
  std::vector<TypefaceRef> fonts;
  std::vector<uint32_t> indices;
  std::vector<float> widths;

 private:
  std::vector<GlyphID> glyphs;
  std::vector<float> advances;
  std::vector<uint32_t> clusters;
};

class ShaperRunIntersectionTest : public testing::TestWithParam<bool> {};
TEST_P(ShaperRunIntersectionTest, CombinesFontAndScriptBoundaries) {
  auto shaper = GetParam() ? SkShaper::MakeShapeDontWrapOrReorder()
                           : SkShaper::MakeShapeDontWrapOrReorderForPlatform();
  if (!shaper) GTEST_SKIP() << "Backend not built/available";
  auto first = std::make_shared<CoverageTypeface>(
      std::initializer_list<Unichar>{U'A', U'中', U'B', U'C'});
  auto second =
      std::make_shared<CoverageTypeface>(std::initializer_list<Unichar>{U'C'});
  for (bool ltr : {false, true}) {
    TwoFontIterator fonts(CreateTestFontRef(first, 16),
                          CreateTestFontRef(second, 16));
    UnicodeScriptRunIterator scripts(U"A中BC", 4);
    CollectRuns collector;
    shaper->shape(U"A中BC", 4, &fonts, &scripts, ltr, 1000, &collector);
    EXPECT_EQ(collector.ranges, (std::vector<std::pair<size_t, size_t>>{
                                    {0, 1}, {1, 2}, {2, 3}, {3, 4}}));
    EXPECT_EQ(collector.indices, (std::vector<uint32_t>{0, 1, 2, 3}));
    ASSERT_EQ(collector.fonts.size(), 4u);
    EXPECT_EQ(collector.fonts[2], first);
    EXPECT_EQ(collector.fonts[3], second);
  }
}
INSTANTIATE_TEST_SUITE_P(Backends, ShaperRunIntersectionTest, testing::Bool());

std::vector<float> ShapeAtSize(
    const std::shared_ptr<CoverageTypeface>& typeface, float size) {
  auto shaper = SkShaper::MakeShapeDontWrapOrReorder();
  SkShaper::TrivialFontRunIterator fonts(CreateTestFontRef(typeface, size), 1);
  UnicodeScriptRunIterator scripts(U"A", 1);
  CollectRuns collector;
  shaper->shape(U"A", 1, &fonts, &scripts, true, 1000, &collector);
  return collector.widths;
}

class HarfBuzzFontCacheTest : public testing::Test {
 public:
  void SetUp() {
    if (!ShaperSkShaper::Preload()) GTEST_SKIP() << "HarfBuzz unavailable";
    SkShaper::PurgeCaches();
  }
  void TearDown() { SkShaper::PurgeCaches(); }
};

TEST_F(HarfBuzzFontCacheTest, ReusesBaseFontWithIndependentSizes) {
  auto typeface =
      std::make_shared<CoverageTypeface>(std::initializer_list<Unichar>{U'A'});
  const auto first = ShapeAtSize(typeface, 12);
  ASSERT_EQ(first.size(), 1u);
  EXPECT_FLOAT_EQ(first[0], 12);
  const auto data_queries = typeface->font_data_queries;
  EXPECT_GT(data_queries, 0u);
  for (float size : {48.f, 12.f, 24.f}) {
    const auto widths = ShapeAtSize(typeface, size);
    ASSERT_EQ(widths.size(), 1u);
    EXPECT_FLOAT_EQ(widths[0], size);
    EXPECT_EQ(typeface->font_data_queries, data_queries);
  }
}

TEST_F(HarfBuzzFontCacheTest, RetainsFontDataUntilPurge) {
  std::weak_ptr<CoverageTypeface> weak;
  {
    auto typeface = std::make_shared<CoverageTypeface>(
        std::initializer_list<Unichar>{U'A'});
    weak = typeface;
    ASSERT_EQ(ShapeAtSize(typeface, 16).size(), 1u);
  }
  EXPECT_FALSE(weak.expired());
  SkShaper::PurgeCaches();
  EXPECT_TRUE(weak.expired());
}

TEST_F(HarfBuzzFontCacheTest, EvictsOldFontsAndReleasesOwners) {
  std::vector<std::weak_ptr<CoverageTypeface>> fonts;
  for (uint32_t i = 0; i < 101; ++i) {
    auto typeface = std::make_shared<CoverageTypeface>(
        std::initializer_list<Unichar>{U'A'});
    ASSERT_EQ(ShapeAtSize(typeface, 16).size(), 1u);
    fonts.push_back(typeface);
    if (i == 99) EXPECT_FALSE(fonts.front().expired());
  }
  EXPECT_TRUE(fonts.front().expired());
  EXPECT_FALSE(fonts.back().expired());
  SkShaper::PurgeCaches();
  for (const auto& font : fonts) EXPECT_TRUE(font.expired());
}

TEST_F(HarfBuzzFontCacheTest, ActiveSubfontSurvivesCachePurge) {
  auto typeface =
      std::make_shared<CoverageTypeface>(std::initializer_list<Unichar>{U'A'});
  typeface->purge_cache_on_advance = true;
  const auto widths = ShapeAtSize(typeface, 16);
  ASSERT_EQ(widths.size(), 1u);
  EXPECT_FLOAT_EQ(widths[0], 16);
  EXPECT_FALSE(typeface->purge_cache_on_advance);
  std::weak_ptr<CoverageTypeface> weak = typeface;
  typeface.reset();
  EXPECT_TRUE(weak.expired());
}

class OneLineShaperFallbackTest : public testing::TestWithParam<bool> {};

TEST_P(OneLineShaperFallbackTest,
       MissingFontsPreserveTextAndRetryAfterLoading) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A\tB";
  auto missing = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(missing);
  EXPECT_EQ(missing->CharCount(), text.size());
  EXPECT_EQ(missing->GlyphCount(), 0u);
  EXPECT_EQ(UnwrapTestTypeface(missing->FontByCharId(0)), nullptr);
  ShapeResultPiece piece;
  piece.InitWithShapeResult(missing, 0, text.size());
  EXPECT_EQ(piece.CharCount(), text.size());
  EXPECT_EQ(piece.GlyphCount(), 0u);

  // Neither the failed family lookup nor the empty shape may be cached.
  manager->fonts.emplace_back(std::make_shared<CoverageTypeface>(
      std::initializer_list<Unichar>{U'A', U'B'}));
  auto loaded = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(loaded);
  EXPECT_NE(loaded, missing);
  ASSERT_GT(loaded->GlyphCount(), 0u);
  EXPECT_EQ(UnwrapTestTypeface(loaded->FontByCharId(0)),
            manager->fonts.front());
  EXPECT_NE(loaded->Glyphs(loaded->CharToGlyph(0)), 0);
}

TEST(OneLineShaperMissingFonts, LayoutAndDrawingPreserveLogicalText) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{});
  FontmgrCollection collection(WrapTestFontManager(manager));
  TextLayout engine(&collection, RenderingBackend::kSkity);
  ttoffice::tttext::Style style;
  style.SetTextSize(16);
  auto paragraph = Paragraph::Create();
  paragraph->AddTextRun(&style, "ABC");
  LayoutRegion region(100, 100);
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  EXPECT_EQ(engine.Layout(paragraph.get(), &region, context),
            LayoutResult::kNormal);
  EXPECT_EQ(paragraph->GetCharCount(), 3u);
  EXPECT_GT(region.GetLineCount(), 0u);
  testing::NiceMock<MockCanvasHelper> canvas;
  ON_CALL(canvas, CreatePainter()).WillByDefault([] {
    textra_paint_t* paint = nullptr;
    textra_paint_create(&paint);
    return PaintOwner(paint, textra_paint_destroy);
  });
  EXPECT_CALL(canvas, DrawGlyphs(testing::_, testing::_, testing::_, testing::_,
                                 testing::_, testing::_, testing::_, testing::_,
                                 testing::_))
      .Times(0);
  LayoutDrawer drawer(&canvas);
  drawer.DrawLayoutPage(&region);
}

TEST_P(OneLineShaperFallbackTest, SingleFontMixedScriptsKeepGlobalIndices) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {U'A', U'中', U'ا', U'ก', U'꧔'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A中اก꧔";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), text.size());
  ASSERT_EQ(result->GlyphCount(), text.size());
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_EQ(result->GlyphToChar(i), i);
    EXPECT_EQ(result->CharToGlyph(i), i);
    EXPECT_NE(result->Glyphs(i), 0);
  }
}

TEST_P(OneLineShaperFallbackTest, PreselectedFontsPreserveSpacesAndIndices) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{{U'A', U'B', U' '},
                                                            {U'中', U'文'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A 中文 B中文";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->GlyphCount(), text.size());
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_EQ(result->GlyphToChar(i), i);
    EXPECT_NE(result->Glyphs(i), 0);
    EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)),
              manager->fonts[text[i] == U'中' || text[i] == U'文' ? 1 : 0]);
  }
}

TEST_P(OneLineShaperFallbackTest, SupportedPrimaryStaysOnNormalPath) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {U'A', U'中', U'文', U' '}, {U'中', U'文'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A 中文";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), text.size());
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)), manager->fonts[0]);
  }
  EXPECT_EQ(manager->fonts[1]->glyph_queries, 0u);
}

TEST_P(OneLineShaperFallbackTest, FirstHanProbeDoesNotSuppressLaterFallback) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{{U'A', U'中', U' '},
                                                            {U'文'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  auto result = shaper.ShapeText(U"A中 文", 4, &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), 4u);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(1)), manager->fonts[0]);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(3)), manager->fonts[1]);
}

TEST_P(OneLineShaperFallbackTest, PreselectionPreservesMissingGlyphs) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{{U'A'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  auto result = shaper.ShapeText(U"A中", 2, &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), 2u);
  ASSERT_EQ(result->GlyphCount(), 2u);
  EXPECT_NE(result->Glyphs(result->CharToGlyph(0)), 0);
  EXPECT_EQ(result->Glyphs(result->CharToGlyph(1)), 0);
}

class OrderedFamilyManager final : public CoverageFontManager {
 public:
  OrderedFamilyManager() : CoverageFontManager({{U'A'}, {U'中'}, {U'中'}}) {
    BindProvider<OrderedFamilyManager>();
  }
  TypefaceRef matchFamilyStyle(const char family[],
                               const textra_font_style_t&) {
    return fonts[std::string(family) == "secondary" ? 1 : 0];
  }
  TypefaceRef matchFamilyStyleLiteral(const char family[],
                                      const textra_font_style_t& style) {
    return matchFamilyStyle(family, style);
  }
  TypefaceRef matchFamilyStyleCharacter(const char[],
                                        const textra_font_style_t&,
                                        const char*[], int, uint32_t ch) {
    return textra_typeface_unichar_to_glyph((fonts[2]).get(), ch, 0) ? fonts[2]
                                                                     : nullptr;
  }
};

TEST_P(OneLineShaperFallbackTest, PreselectionRespectsFamilyPriority) {
  auto manager = std::make_shared<OrderedFamilyManager>();
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      descriptor_cleanup(&descriptor, textra_font_descriptor_reset);
  textra_font_descriptor_add_family(&descriptor, "primary",
                                    sizeof("primary") - 1, TEXTRA_TRUE);
  textra_font_descriptor_add_family(&descriptor, "secondary",
                                    sizeof("secondary") - 1, TEXTRA_TRUE);
  const ShapeStyle style(descriptor, 16.f);
  auto result = shaper.ShapeText(U"A中", 2, &style, GetParam());
  ASSERT_TRUE(result);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(0)), manager->fonts[0]);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(1)), manager->fonts[1]);
}

TEST_P(OneLineShaperFallbackTest, PreselectionRespectsDisabledFallback) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{{U'A'}, {U'中'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  collection.SetAssetFontManager(WrapTestFontManager(manager));
  collection.disableFontFallback();
  ShaperSkShaper shaper(collection);
  FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      descriptor_cleanup(&descriptor, textra_font_descriptor_reset);
  textra_font_descriptor_add_family(&descriptor, "primary", 7, TEXTRA_TRUE);
  const ShapeStyle style(descriptor, 16.f);
  auto result = shaper.ShapeText(U"A中", 2, &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), 2u);
  ASSERT_EQ(result->GlyphCount(), 2u);
  EXPECT_EQ(result->Glyphs(result->CharToGlyph(1)), 0);
  EXPECT_EQ(manager->fonts[1]->glyph_queries, 0u);
}

TEST_P(OneLineShaperFallbackTest, MixedScriptMarksFallbackWithinShapingRun) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {U'এ'}, {U'ۣ', U'ۖ'}, {U'ิ'}, {U'꧔'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"এۣۖิ꧔";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  EXPECT_EQ(result->CharCount(), text.size());
  ASSERT_GT(result->GlyphCount(), 0u);
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_LT(result->CharToGlyph(i), result->GlyphCount());
    EXPECT_NE(result->Glyphs(result->CharToGlyph(i)), 0);
  }
  for (uint32_t i = 0; i < result->GlyphCount(); ++i) {
    EXPECT_LT(result->GlyphToChar(i), text.size());
  }
  EXPECT_LT(manager->fonts.front()->glyph_queries, 1000u);
}

TEST_P(OneLineShaperFallbackTest, FallbackDoesNotShapeUnrelatedBlocks) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {U'A'}, {0x1F600}, {U'ا'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A😀اA😀ا";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->GlyphCount(), text.size());
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_NE(result->Glyphs(result->CharToGlyph(i)), 0);
    EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)),
              manager->fonts[i % 3]);
  }
  // FontRef-manager coverage queries are allowed; an emoji candidate must not
  // actually shape the separate Arabic blocks and request .notdef advances.
  EXPECT_EQ(manager->fonts[1]->missing_advances, 0u);
}

void CheckTrailingHan(const ShapeResult& result) {
  // The test font maps each character in "兜兜..." to a separate glyph.
  constexpr uint32_t kSuffixLength = 5;
  ASSERT_GE(result.GlyphCount(), kSuffixLength);
  for (uint32_t i = 0; i < kSuffixLength; ++i) {
    const auto ch = result.CharCount() - kSuffixLength + i;
    const auto glyph = result.GlyphCount() - kSuffixLength + i;
    EXPECT_EQ(result.CharToGlyph(ch), glyph);
    EXPECT_EQ(result.GlyphToChar(glyph), ch);
  }
}

TEST_P(OneLineShaperFallbackTest, MixedMarksPreserveTrailingHan) {
  for (const std::u32string text : {U"ꕥ᭄້兜兜...", U"ᚠ᮫ི兜兜..."}) {
    auto manager = std::make_shared<CoverageFontManager>(
        std::initializer_list<std::initializer_list<Unichar>>{
            {text[0]}, {text[1]}, {text[2]}, {U'兜', U'.'}});
    for (const auto& font : manager->fonts) font->glyph_query_limit = 100;
    FontmgrCollection collection(WrapTestFontManager(manager));
    ShaperSkShaper shaper(collection);
    const ShapeStyle style(FontDescriptor(), 16.f);
    auto result =
        shaper.ShapeText(text.data(), text.size(), &style, GetParam());
    ASSERT_TRUE(result);
    ASSERT_EQ(result->CharCount(), text.size());
    CheckTrailingHan(*result);
    for (uint32_t i = 0; i < result->GlyphCount(); ++i) {
      EXPECT_LT(result->GlyphToChar(i), text.size());
      EXPECT_NE(result->Glyphs(i), 0);
    }
    for (uint32_t i = 0; i < text.size(); ++i) {
      ASSERT_LT(result->CharToGlyph(i), result->GlyphCount());
      EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)),
                manager->fonts[std::min(i, 3u)]);
    }
  }
}

TEST_P(OneLineShaperFallbackTest, OverlappingClustersStopFallback) {
  // U+0315 and U+1714 reorder into one HarfBuzz cluster. No single
  // candidate covers that cluster and its protected base together.
  const std::u32string text = U"\u10A0\u0315\u1714兜兜...";
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {text[0]}, {text[1]}, {text[2]}, {U'兜', U'.'}});
  for (const auto& font : manager->fonts) font->glyph_query_limit = 100;
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), text.size());
  CheckTrailingHan(*result);
  for (uint32_t i = 0; i < text.size(); ++i) {
    ASSERT_LT(result->CharToGlyph(i), result->GlyphCount());
    if (i >= 3) {
      EXPECT_NE(result->Glyphs(result->CharToGlyph(i)), 0);
      EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)), manager->fonts[3]);
    }
  }
}

TEST_P(OneLineShaperFallbackTest, OverlappingClustersTryCompleteFont) {
  const std::u32string text = U"\u10A0\u0315\u1714";
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {text[0]}, {text[1]}, {text[0], text[1], text[2]}});
  for (const auto& font : manager->fonts) font->glyph_query_limit = 100;
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), text.size());
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)), manager->fonts[2]);
  }
  for (uint32_t i = 0; i < result->GlyphCount(); ++i) {
    EXPECT_NE(result->Glyphs(i), 0);
  }
}

TEST_P(OneLineShaperFallbackTest, FailedFallbackDoesNotAdvanceAnotherBlock) {
  class UnresolvedEmojiManager final : public CoverageFontManager {
   public:
    UnresolvedEmojiManager() : CoverageFontManager({{U'A'}, {U'ا'}, {U'ا'}}) {
      BindProvider<UnresolvedEmojiManager>();
    }
    TypefaceRef matchFamilyStyleCharacter(const char[],
                                          const textra_font_style_t&,
                                          const char*[], int, uint32_t ch) {
      if (ch == 0x1F600) return fonts[1];  // Candidate cannot resolve emoji.
      return ch == U'ا' ? fonts[2] : nullptr;
    }
  };
  auto manager = std::make_shared<UnresolvedEmojiManager>();
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  auto result = shaper.ShapeText(U"A😀ا", 3, &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), 3u);
  ASSERT_EQ(result->GlyphCount(), 3u);
  EXPECT_EQ(result->Glyphs(result->CharToGlyph(1)), 0);
  EXPECT_NE(result->Glyphs(result->CharToGlyph(2)), 0);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(2)), manager->fonts[2]);
}

TEST_P(OneLineShaperFallbackTest, PartialFallbackKeepsItsChildrenFirst) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {U'A'}, {0x1F600}, {0x1F601}, {U'ا'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A😀😁ا";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), text.size());
  ASSERT_EQ(result->GlyphCount(), text.size());
  for (uint32_t i = 0; i < text.size(); ++i) {
    EXPECT_NE(result->Glyphs(result->CharToGlyph(i)), 0);
    EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(i)), manager->fonts[i]);
  }
}

TEST_P(OneLineShaperFallbackTest,
       EmojiSequenceKeepsOneFallbackFontBetweenScripts) {
  auto manager = std::make_shared<CoverageFontManager>(
      std::initializer_list<std::initializer_list<Unichar>>{
          {U'A'}, {U' ', 0x1F3F3, 0xFE0F, 0x200D, 0x1F308}, {U'ا'}});
  FontmgrCollection collection(WrapTestFontManager(manager));
  ShaperSkShaper shaper(collection);
  const ShapeStyle style(FontDescriptor(), 16.f);
  const std::u32string text = U"A🏳️‍🌈ا";
  auto result = shaper.ShapeText(text.data(), text.size(), &style, GetParam());
  ASSERT_TRUE(result);
  ASSERT_EQ(result->CharCount(), text.size());
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(0)), manager->fonts[0]);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(1)), manager->fonts[1]);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(4)), manager->fonts[1]);
  EXPECT_EQ(UnwrapTestTypeface(result->FontByCharId(5)), manager->fonts[2]);
  for (uint32_t i = 0; i < result->GlyphCount(); ++i) {
    EXPECT_LT(result->GlyphToChar(i), text.size());
  }
}

INSTANTIATE_TEST_SUITE_P(Directions, OneLineShaperFallbackTest,
                         testing::Bool());

}  // namespace
}  // namespace tttext
}  // namespace ttoffice

#endif  // ENABLE_SKSHAPER
