// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef TEST_TEST_UTILS_H_
#define TEST_TEST_UTILS_H_

#include <textra/textra.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <skity/graphic/alpha_type.hpp>
#include <skity/graphic/bitmap.hpp>
#include <skity/graphic/color.hpp>
#include <skity/graphic/color_type.hpp>
#include <skity/render/canvas.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "demos/darwin/macos/glfw/skity_adaptor.h"
#include "demos/darwin/macos/skity_png.h"
#include "demos/darwin/macos/ttreaderdemo/paragraph_test.h"
#include "src/ports/shaper/skshaper/shaper_skshaper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/paragraph_impl.h"
#include "src/textlayout/text_layout.h"
#include "src/textlayout/text_line.h"
#include "test/callback_providers.h"
#include "test/capi/backend_operations_test_support.h"

using namespace ttoffice::tttext;
#define CANVAS_WIDTH 500
#define CANVAS_HEIGHT 1000

class TestShapingResultReader final
    : public tttext::PlatformShapingResultReader {
 public:
  explicit TestShapingResultReader(uint32_t glyph_count) {
    glyphs_.resize(glyph_count);
    advances_.resize(glyph_count);
    positions_.resize(glyph_count);
    indices_.resize(glyph_count);
    for (uint32_t i = 0; i < glyph_count; ++i) {
      indices_[i] = i;
    }
    text_count_ = glyph_count;
  }
  uint32_t GlyphCount() const { return glyphs_.size(); }
  uint32_t TextCount() const { return text_count_; }
  GlyphID ReadGlyphID(uint32_t idx) const { return glyphs_.at(idx); }
  float ReadAdvanceX(uint32_t idx) const { return advances_.at(idx)[0]; }
  float ReadAdvanceY(uint32_t idx) const { return advances_.at(idx)[1]; }
  float ReadPositionX(uint32_t idx) const { return positions_.at(idx)[0]; }
  float ReadPositionY(uint32_t idx) const { return positions_.at(idx)[1]; }
  uint32_t ReadIndices(uint32_t idx) const { return indices_.at(idx); }
  TypefaceRef ReadFontId(uint32_t idx) const { return font_; }
  FontRef ReadFont(uint32_t idx) const override {
    if (!measurement_font_)
      measurement_font_ = CreateTestFontRef(font_, font_size_);
    return measurement_font_;
  }
  std::vector<std::array<float, 2>> advances_;
  std::vector<std::array<float, 2>> positions_;
  std::vector<GlyphID> glyphs_;
  std::vector<uint32_t> indices_;
  uint32_t text_count_;
  TypefaceRef font_;
  float font_size_ = 24;
  mutable FontRef measurement_font_;
};

class TestShaper : public TTShaper {
 public:
  explicit TestShaper(FontmgrCollection& font_collection) noexcept
      : TTShaper(font_collection) {}

  void OnShapeText(const ShapeKey& key, ShapeResult* result) const {
    const auto& text = key.text_;
    const auto& style = key.style_;
    size_t length = text.length();
    TestShapingResultReader reader(length);
    for (size_t i = 0; i < length; i++) {
      reader.glyphs_[i] = 0xFF;  // FIXME: hard-coded, glyph id zero usually
                                 // represents invalid glyph
      reader.advances_[i] = {1 * style.GetFontSize(),
                             0};  // FIXME: hard-coded [x, y]
    }
    reader.font_ = font_collection_.defaultFallback();
    reader.font_size_ = key.style_.GetFontSize();
    result->AppendPlatformShapingResult(reader);
  }
};

class FixedMetricsTypefaceHelper
    : public TypefaceProvider<FixedMetricsTypefaceHelper> {
 public:
  explicit FixedMetricsTypefaceHelper(uint32_t unique_id = 1)
      : TypefaceProvider<FixedMetricsTypefaceHelper>(unique_id) {}

  virtual float GetHorizontalAdvance(GlyphID glyph_id, float font_size) const {
    return font_size;
  }

  virtual void GetHorizontalAdvances(GlyphID glyph_ids[], uint32_t count,
                                     float widths[], float font_size) const {
    for (uint32_t i = 0; i < count; ++i) {
      widths[i] = GetHorizontalAdvance(glyph_ids[i], font_size);
    }
  }

  virtual void GetWidthBound(float* rect_ltwh, GlyphID glyph_id,
                             float font_size) const {
    rect_ltwh[0] = 0.f;
    rect_ltwh[1] = -0.75f * font_size;
    rect_ltwh[2] = font_size;
    rect_ltwh[3] = font_size;
  }

  virtual void GetWidthBounds(float* rect_ltrb, GlyphID glyphs[],
                              uint32_t glyph_count, float font_size) {
    if (glyph_count == 0) {
      rect_ltrb[0] = 0.f;
      rect_ltrb[1] = 0.f;
      rect_ltrb[2] = 0.f;
      rect_ltrb[3] = 0.f;
      return;
    }
    rect_ltrb[0] = 0.f;
    rect_ltrb[1] = -0.75f * font_size;
    rect_ltrb[2] = font_size * static_cast<float>(glyph_count);
    rect_ltrb[3] = 0.25f * font_size;
  }

  virtual const void* GetFontData() const { return nullptr; }
  virtual size_t GetFontDataSize() const { return 0; }
  virtual int GetFontIndex() const { return 0; }

  virtual uint16_t UnicharToGlyph(Unichar codepoint,
                                  uint32_t variationSelector = 0) const {
    return static_cast<uint16_t>(codepoint == 0 ? 0 : 1);
  }

  virtual void UnicharsToGlyphs(const Unichar* unichars, uint32_t count,
                                GlyphID* glyphs) const {
    for (uint32_t i = 0; i < count; ++i) {
      glyphs[i] = UnicharToGlyph(unichars[i]);
    }
  }

  virtual uint32_t GetUnitsPerEm() const { return 1000; }

 public:
  virtual void OnCreateFontInfo(textra_font_metrics_t* info,
                                float font_size) const {
    *info = textra_font_metrics_make(-0.75f * font_size, 0.25f * font_size,
                                     font_size);
  }
};

class FixedBidiTestShaper : public TTShaper {
 public:
  FixedBidiTestShaper(std::unique_ptr<FontmgrCollection> fonts,
                      TypefaceRef typeface, std::vector<uint32_t> visual_map,
                      std::vector<uint8_t> bidi_level) noexcept
      : TTShaper(*fonts),
        fonts_owner_(std::move(fonts)),
        typeface_(std::move(typeface)),
        visual_map_(std::move(visual_map)),
        bidi_level_(std::move(bidi_level)) {}

  void ProcessBidirection(const char32_t* text, uint32_t length,
                          WriteDirection write_direction, uint32_t* visual_map,
                          uint32_t* logical_map, uint8_t* dir_vec) {
    std::vector<uint32_t> inverse(length, 0);
    for (uint32_t i = 0; i < length; ++i) {
      visual_map[i] = i < visual_map_.size() ? visual_map_[i] : i;
      dir_vec[i] = i < bidi_level_.size() ? bidi_level_[i] : 0;
      if (visual_map[i] < length) {
        inverse[visual_map[i]] = i;
      }
    }
    for (uint32_t i = 0; i < length; ++i) {
      logical_map[i] = inverse[i];
    }
  }

  void OnShapeText(const ShapeKey& key, ShapeResult* result) const {
    const size_t char_count = key.text_.size();
    TestShapingResultReader reader(static_cast<uint32_t>(char_count));
    for (size_t i = 0; i < char_count; ++i) {
      reader.glyphs_[i] = static_cast<GlyphID>(i + 1);
      const float font_size = key.style_.GetFontSize();
      reader.advances_[i] = {font_size, 0.f};
    }
    reader.font_ = typeface_;
    reader.font_size_ = key.style_.GetFontSize();
    result->AppendPlatformShapingResult(reader);
  }

 private:
  std::unique_ptr<FontmgrCollection> fonts_owner_;
  TypefaceRef typeface_;
  std::vector<uint32_t> visual_map_;
  std::vector<uint8_t> bidi_level_;
};

class TestUtils {
 private:
  TestUtils() = default;
  ~TestUtils() = default;
  TestUtils(const TestUtils&);
  TestUtils& operator=(const TestUtils&);

 public:
  static TestUtils& getInstance() {
    static TestUtils instance;
    return instance;
  }
  // Get a dummy shaper that returns hard-coded values, used for unit test that
  // doesn't depend on shaper results.
  static std::unique_ptr<TTShaper> getTestShaper() {
    return std::make_unique<TestShaper>(getFontmgrCollection());
  }
  static TypefaceRef CreateFixedMetricsTypeface(uint32_t unique_id = 1) {
    return std::make_shared<FixedMetricsTypefaceHelper>(unique_id);
  }
  static std::unique_ptr<TTShaper> CreateFixedBidiTestShaper(
      std::vector<uint32_t> visual_map, std::vector<uint8_t> bidi_level,
      TypefaceRef typeface = CreateFixedMetricsTypeface()) {
    auto fonts = std::make_unique<FontmgrCollection>(WrapTestFontManager(
        std::make_shared<TestFontMgr>(std::vector<TypefaceRef>{typeface})));
    return std::make_unique<FixedBidiTestShaper>(
        std::move(fonts), std::move(typeface), std::move(visual_map),
        std::move(bidi_level));
  }
  // Get a working shaper, usually used in image comparison tests.
  static std::unique_ptr<ShaperSkShaper> getRealShaper() {
    return std::make_unique<ShaperSkShaper>(getFontmgrCollection());
  }
  static FontmgrCollection& getFontmgrCollection() {
    static FontmgrCollection font_collection = []() {
      auto options = CreateSkityTestFontManager();
      return FontmgrCollection(AdoptFontManager(
          CreatePlatformFontManager(TEXTRA_RENDERING_BACKEND_SKITY, &options)));
    }();
    return font_collection;
  }
  static void DrawLayoutPage(LayoutRegion* page, std::string out_file_name) {
    skity::Bitmap bitmap(page->GetPageWidth(), page->GetPageHeight(),
                         skity::AlphaType::kPremul_AlphaType,
                         skity::ColorType::kRGBA);
    std::shared_ptr<skity::Canvas> canvas =
        skity::Canvas::MakeSoftwareCanvas(&bitmap);
    canvas->DrawColor(skity::Color_WHITE);
    auto canvas_helper = CreateSkityCanvas(canvas.get());
    DrawLayoutRegionOnCanvas(*canvas_helper, *page);
    if (!textra_demo::WriteSkityPng(bitmap, out_file_name.c_str())) {
      throw std::runtime_error("Failed to write PNG: " + out_file_name);
    }
  }

  static void DrawLayoutRegionOnCanvas(Canvas& canvas_helper,
                                       LayoutRegion& region) {
    LayoutDrawer drawer(&canvas_helper);
    drawer.DrawLayoutPage(&region);
  }

  static void DrawLineRectOnCanvas(Canvas& canvas_helper,
                                   LayoutRegion& region) {
    for (uint32_t i = 0; i < region.GetLineCount(); i++) {
      TextLine* line = region.GetLine(i);
      float bounding_rect[4];
      line->GetBoundingRectForLine(bounding_rect);
      auto painter = TestCreatePaint();
      textra_paint_set_stroke_color(painter.get(), TEXTRA_COLOR_GREEN);
      textra_paint_set_stroke_width(painter.get(), 1);
      ttoffice::tttext::TestCanvasDrawRect(
          &(canvas_helper), bounding_rect[0], bounding_rect[1],
          bounding_rect[0] + bounding_rect[2],
          bounding_rect[1] + bounding_rect[3], painter.get());
    }
  }

  static std::unique_ptr<ParagraphImpl> GenerateParagraph(
      std::string& text, ParagraphHorizontalAlignment align) {
    auto paragraph = std::make_unique<ParagraphImpl>();
    //    paragraph->GetParagraphStyle().SetHorizontalAlign(align);
    ttoffice::tttext::Style r_pr;
    r_pr.SetTextSize(24);
    paragraph->GetParagraphStyle().SetDefaultStyle(r_pr);
    paragraph->AddTextRun(&r_pr, text.c_str());
    return paragraph;
  }
  static std::unique_ptr<ParagraphImpl> GenerateDefaultParagraphTestCase() {
    std::string default_text_str =
        "ld: warning: direct access in function "
        "'GrResourceCache::getNextTimestamp()' from file "
        "'/Users/user/project_android/textlayout/libs/x86_64/"
        "libskia.a(gpu.GrResourceCache.o)' to global weak symbol "
        "'GrResourceCache::CompareTimestamp(GrGpuResource* const&, "
        "GrGpuResource* "
        "const&)' from file "
        "'CMakeFiles/sk_app_demo.dir/__/__/include/skia/tools/sk_app/"
        "GLWindowContext.cpp.o' means the weak symbol cannot be overridden at "
        "runtime. This was likely caused by different translation units being "
        "compiled with different visibility settings."
        "沙漠，主要是指地面完全被沙子覆盖，并且动植物非常稀少，雨水稀少，空气很"
        "干燥的地区。沙漠的地表覆盖的是一层很厚的细沙状沙子，跟沙滩上沙子不同的"
        "是，一个是风的长期作用，而另一个则是水的长期作用。沙漠的地表会随着风自"
        "己变化和移动，沙丘会向前层层推进，最终变化成不同的形态。";

    auto para = GenerateParagraph(default_text_str,
                                  ParagraphHorizontalAlignment::kLeft);
    return para;
  }
  static std::unique_ptr<LayoutRegion> SimpleLayoutParagraphByWidth(
      Paragraph* paragraph, float width,
      LayoutMode width_mode = LayoutMode::kDefinite) {
    TextLayout layout(getTestShaper());
    auto region = std::make_unique<LayoutRegion>(
        width, std::numeric_limits<float>::max(), width_mode);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    layout.LayoutEx(paragraph, region.get(), context);
    return region;
  }
};
#endif  // TEST_TEST_UTILS_H_
