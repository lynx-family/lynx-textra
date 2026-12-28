// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/text_layout.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>

#include "mocks.h"
#include "src/capi/textra_text_context_internal.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/shape_cache.h"
#include "src/textlayout/style/paragraph_style.h"
#include "src/textlayout/style_attributes.h"
#include "src/textlayout/utils/tt_rectf.h"
#include "test/capi/typeface_operations_test_support.h"
#include "test_utils.h"

using namespace ::testing;

namespace ttoffice {
namespace tttext {

class MockInlineObject : public RunDelegate {
 public:
  MockInlineObject(float width, float ascent, float descent)
      : width_(width), ascent_(ascent), descent_(descent) {}

  float GetAscent() const override { return ascent_; }
  float GetDescent() const override { return descent_; }
  float GetAdvance() const override { return width_; }

 private:
  float width_;
  float ascent_;
  float descent_;
};

class HeightSensitiveLayoutRegion : public LayoutRegion {
 public:
  HeightSensitiveLayoutRegion() : LayoutRegion(100.f, 200.f) {}

  std::vector<std::array<float, 2>> GetRangeList(float* top, float range_height,
                                                 float start_indent,
                                                 float end_indent) override {
    ++range_query_count_;
    // The fallback after repeated queries keeps a broken implementation from
    // hanging the test while still exposing a non-converging relayout loop.
    const bool use_tall_range = range_height >= 40.f || range_query_count_ > 6;
    return {{start_indent, (use_tall_range ? 80.f : 100.f) - end_indent}};
  }

  int GetRangeQueryCount() const { return range_query_count_; }

 private:
  int range_query_count_ = 0;
};

class TextLayoutTest : public ::testing::Test {
 public:
  TextLayout& KeepLayout(std::unique_ptr<TTShaper> shaper) {
    layouts_.push_back(std::make_unique<TextLayout>(std::move(shaper)));
    return *layouts_.back();
  }

 private:
  std::vector<std::unique_ptr<TextLayout>> layouts_;

 public:
  ::TypefaceRef CreateFixedSizeMockTypeface() {
    auto mock_typeface = std::make_shared<NiceMock<MockTypefaceHelper>>();
    testing::Mock::AllowLeak(mock_typeface.get());
    ON_CALL(*mock_typeface, OnCreateFontInfo(_, _))
        .WillByDefault(Invoke([](textra_font_metrics_t* info, float font_size) {
          *info = textra_font_metrics_make(-0.75 * font_size, 0.25 * font_size,
                                           font_size);
        }));
    ON_CALL(*mock_typeface, GetWidthBounds(_, _, _, _))
        .WillByDefault(Invoke([font = mock_typeface.get()](
                                  float* rect_ltrb, GlyphID glyphs[],
                                  uint32_t glyph_count, float font_size) {
          if (glyph_count == 1) {
            float ltwh[4];
            textra_typeface_get_width_bound(font, ltwh, glyphs[0], font_size);
            rect_ltrb[0] = ltwh[0];
            rect_ltrb[1] = ltwh[1];
            rect_ltrb[2] = ltwh[0] + ltwh[2];
            rect_ltrb[3] = ltwh[1] + ltwh[3];
            return;
          }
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
        }));
    ON_CALL(*mock_typeface, GetWidthBound(_, _, _))
        .WillByDefault(
            Invoke([](float* rect_ltwh, GlyphID glyph, float font_size) {
              rect_ltwh[0] = 0.f;
              rect_ltwh[1] = -0.75f * font_size;
              rect_ltwh[2] = font_size;
              rect_ltwh[3] = font_size;
              // Leave space for compression while retaining visible
              // punctuation.
              if (glyph == U'（' || glyph == U'）' || glyph == U'，') {
                rect_ltwh[2] = 0.1f * font_size;
                if (glyph == U'（') rect_ltwh[0] = 0.9f * font_size;
                if (glyph == U'，') rect_ltwh[0] = 0.45f * font_size;
              }
            }));
    return mock_typeface;
  }

  std::unique_ptr<MockTTShaper> CreateFixedSizeMockShaper(
      const ::TypefaceRef& typeface) {
    ShapeCache::GetInstance().Clear();
    auto test_fontmgr = std::make_shared<TestFontMgr>(
        std::vector<std::shared_ptr<Typeface>>{typeface});
    auto mock_shaper = std::make_unique<NiceMock<MockTTShaper>>(
        std::make_unique<FontmgrCollection>(WrapTestFontManager(test_fontmgr)));
    ON_CALL(*mock_shaper, OnShapeText(_, _))
        .WillByDefault(
            Invoke([typeface](const ShapeKey& key, ShapeResult* result) {
              const size_t char_count = key.text_.size();
              TestShapingResultReader reader(char_count);
              for (size_t i = 0; i < char_count; ++i) {
                reader.glyphs_[i] = static_cast<GlyphID>(key.text_[i]);
                const float font_size = key.style_.GetFontSize();
                reader.advances_[i] = {font_size, font_size};
              }
              reader.font_ = typeface;
              reader.font_size_ = key.style_.GetFontSize();
              result->AppendPlatformShapingResult(reader);
            }));
    return mock_shaper;
  }

  std::unique_ptr<MockTTShaper> GetFixedSizeMockShaper() {
    return CreateFixedSizeMockShaper(CreateFixedSizeMockTypeface());
  }

  // A helper method to set up a Paragraph with the specified content and lay it
  // out in LayoutRegions (with the specified with/height and modes), and
  // returns the layout results.
  std::tuple<std::unique_ptr<ParagraphImpl>, std::vector<LayoutResult>,
             std::vector<std::unique_ptr<LayoutRegion>>>
  LayoutContentWithRegionParams(float width, float height,
                                LayoutMode width_mode, LayoutMode height_mode,
                                const std::string& content) {
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetTextSize(1.f);
    para->AddTextRun(&style, content.c_str());

    std::vector<LayoutResult> results;
    std::vector<std::unique_ptr<LayoutRegion>> regions;

    LayoutResult last_result = LayoutResult::kBreakPage;
    while (last_result == LayoutResult::kBreakPage) {
      std::unique_ptr<LayoutRegion> new_region = std::make_unique<LayoutRegion>(
          width, height, width_mode, height_mode);
      last_result = layout.Layout(para.get(), new_region.get(), context);
      results.push_back(last_result);
      regions.push_back(std::move(new_region));
      context.layout_bottom = 0;
    }
    return std::make_tuple(std::move(para), std::move(results),
                           std::move(regions));
  };
};

TEST_F(TextLayoutTest, DifferentLayoutModes) {
  const float page_width = 3.f;
  const float page_height = 2.f;
  {
    // AtMost mode
    {
      // 2 chars -> dimension 2 x 1
      auto [para, results, regions] = LayoutContentWithRegionParams(
          page_width, page_height, LayoutMode::kAtMost, LayoutMode::kAtMost,
          "01");
      EXPECT_EQ(results.size(), 1u);
      EXPECT_EQ(results[0], LayoutResult::kNormal);
      EXPECT_EQ(regions.size(), 1u);
      EXPECT_EQ(regions[0]->GetLineCount(), 1u);
      EXPECT_FLOAT_EQ(regions[0]->GetLayoutedWidth(), 2.f);
      EXPECT_FLOAT_EQ(regions[0]->GetLayoutedHeight(), 1.f);
    }
    {
      // 5 chars -> dimension 3 x 2
      auto [para, results, regions] = LayoutContentWithRegionParams(
          page_width, page_height, LayoutMode::kAtMost, LayoutMode::kAtMost,
          "01234");
      EXPECT_EQ(results.size(), 1u);
      EXPECT_EQ(results, std::vector{LayoutResult::kNormal});
      EXPECT_EQ(regions.size(), 1u);
      EXPECT_EQ(regions[0]->GetLineCount(), 2u);
      EXPECT_FLOAT_EQ(regions[0]->GetLayoutedWidth(), page_width);
      EXPECT_FLOAT_EQ(regions[0]->GetLayoutedHeight(), page_height);
    }
  }
  {
    // Definite mode
    {
      // 2 chars -> 1 page, 1 lines
      auto [para, results, regions] = LayoutContentWithRegionParams(
          page_width, page_height, LayoutMode::kDefinite, LayoutMode::kDefinite,
          "01");
      EXPECT_EQ(results.size(), 1u);
      EXPECT_EQ(results[0], LayoutResult::kNormal);
      EXPECT_EQ(regions.size(), 1u);
      EXPECT_EQ(regions[0]->GetLineCount(), 1u);
    }
    {
      // 5 chars -> 1 page, 2 lines
      auto [para, results, regions] = LayoutContentWithRegionParams(
          page_width, page_height, LayoutMode::kDefinite, LayoutMode::kDefinite,
          "01234");
      EXPECT_EQ(results.size(), 1u);
      EXPECT_EQ(results, std::vector{LayoutResult::kNormal});
      EXPECT_EQ(regions.size(), 1u);
      EXPECT_EQ(regions[0]->GetLineCount(), 2u);
    }
    {
      // 10 chars -> 2 regions, 6 chars on first page and 4 chars on second page
      auto [para, results, regions] = LayoutContentWithRegionParams(
          page_width, page_height, LayoutMode::kDefinite, LayoutMode::kDefinite,
          "0123456789");
      EXPECT_EQ(results.size(), 2u);
      EXPECT_EQ(results,
                (std::vector{LayoutResult::kBreakPage, LayoutResult::kNormal}));
      EXPECT_EQ(regions.size(), 2u);
      EXPECT_EQ(regions[0]->GetLineCount(), 2u);
      EXPECT_EQ(regions[1]->GetLineCount(), 2u);
    }
  }
  // Note: LayoutMode::kIndefinite currently not supported
}

TEST_F(TextLayoutTest, ParagraphStyle_DefaultStyle) {
  const float text_size = 15.f;
  const textra_color_t text_color(TEXTRA_COLOR_BLUE);
  ParagraphStyle para_style;
  ttoffice::tttext::Style style;
  style.SetTextSize(text_size);
  style.SetForegroundColor(text_color);
  para_style.SetDefaultStyle(style);
  EXPECT_EQ(para_style.GetDefaultStyle().GetTextSize(), text_size);
  EXPECT_EQ(para_style.GetDefaultStyle().GetForegroundColor(), text_color);
}

TEST_F(TextLayoutTest, DominantBaselineTopAlignsSmallerRun) {
  const auto layout_helper = [this](DominantBaseline baseline) {
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto para = std::make_unique<ParagraphImpl>();
    ParagraphStyle para_style;
    ttoffice::tttext::Style default_style;
    default_style.SetTextSize(10.f);
    para_style.SetDefaultStyle(default_style);
    para_style.SetDominantBaseline(baseline);
    para->SetParagraphStyle(&para_style);
    ttoffice::tttext::Style large;
    large.SetTextSize(10.f);
    ttoffice::tttext::Style small;
    small.SetTextSize(5.f);
    para->AddTextRun(&large, "A");
    para->AddTextRun(&small, "B");
    auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
    layout.Layout(para.get(), region.get(), context);
    return std::make_pair(std::move(para), std::move(region));
  };

  auto [para_default, region_default] =
      layout_helper(DominantBaseline::kAlphabetic);
  auto* line_default = region_default->GetLine(0);
  float rect_default[4]{};
  line_default->GetBoundingRectByCharRange(rect_default, 1, 2);

  auto [para_top, region_top] = layout_helper(DominantBaseline::kTop);
  auto* line_top = region_top->GetLine(0);
  float rect_top[4]{};
  line_top->GetBoundingRectByCharRange(rect_top, 1, 2);

  EXPECT_GT(rect_default[1], line_default->GetLineTop());
  EXPECT_FLOAT_EQ(rect_top[1], line_top->GetLineTop());
}

TEST_F(TextLayoutTest, GetCharBoundingRectIncludesItalicExtraWidth) {
  const float text_size = 10.f;
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(text_size);
  style.SetItalic(true);
  para->AddTextRun(&style, "A");

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  float rect[4]{};
  region->GetLine(0)->GetCharBoundingRect(rect, 0);

  const auto expected_extra_width =
      std::abs(FAKE_ITALIC_SKEW) * 0.75f * text_size;
  EXPECT_FLOAT_EQ(rect[2], text_size + expected_extra_width);
}

TEST_F(TextLayoutTest, GetCharBoundingRectIncludesTextSkewExtraWidth) {
  const float text_size = 10.f;
  const float text_skew = 0.2f;
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(text_size);
  style.SetTextSkew(text_skew);
  para->AddTextRun(&style, "A");

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  float rect[4]{};
  region->GetLine(0)->GetCharBoundingRect(rect, 0);

  const auto expected_extra_width = text_skew * 0.75f * text_size;
  EXPECT_FLOAT_EQ(rect[2], text_size + expected_extra_width);
}

TEST_F(TextLayoutTest, TrimTailSpacePreservesRtlMixedTextSeparator) {
  const char* text = "«رحلة الذئاب» فعالية لمبدعي TikTok LIVE، ";
  for (auto direction : {WriteDirection::kRTL, WriteDirection::kAuto}) {
    for (auto alignment : {ParagraphHorizontalAlignment::kLeft,
                           ParagraphHorizontalAlignment::kRight,
                           ParagraphHorizontalAlignment::kJustify}) {
      for (bool trim : {false, true}) {
        SCOPED_TRACE(::testing::Message()
                     << static_cast<int>(direction) << "/"
                     << static_cast<int>(alignment) << "/" << trim);
        auto para = std::make_unique<ParagraphImpl>();
        ParagraphStyle para_style;
        ttoffice::tttext::Style style;
        style.SetTextSize(24.f);
        para_style.SetDefaultStyle(style);
        para_style.SetWriteDirection(direction);
        para_style.SetHorizontalAlign(alignment);
        para->SetParagraphStyle(&para_style);
        para->AddTextRun(nullptr, text);
        textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
        textra_text_context_set_feature(
            &context, TEXTRA_FEATURE_TRIM_LINE_TAIL_SPACE, trim);
        TextLayout layout(TestUtils::getRealShaper());
        LayoutRegion region(800.f, 200.f);
        layout.Layout(para.get(), &region, context);
        ASSERT_EQ(region.GetLineCount(), 1u);
        auto* line = region.GetLine(0);
        float separator[4]{};
        float trailing_space[4]{};
        line->GetCharBoundingRect(separator, 27);
        line->GetCharBoundingRect(trailing_space, 40);
        EXPECT_GT(separator[2], 0.f);
        if (trim) {
          EXPECT_FLOAT_EQ(trailing_space[2], 0.f);
        } else {
          EXPECT_GT(trailing_space[2], 0.f);
        }
      }
    }
  }
}

TEST_F(TextLayoutTest, TrimTailSpaceUsesResolvedVisualEdge) {
  struct TrimCase {
    const char* text;
    WriteDirection direction;
    uint32_t trailing_start;
  };
  const TrimCase cases[] = {
      {"ABC  ", WriteDirection::kLTR, 3},  {"אבג  ", WriteDirection::kRTL, 3},
      {"אבג  ", WriteDirection::kAuto, 3}, {"ABC  ", WriteDirection::kRTL, 3},
      {"אבג  ", WriteDirection::kLTR, 3},  {"  ", WriteDirection::kLTR, 0},
      {"  ", WriteDirection::kRTL, 0},
  };
  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.text);
    auto para = std::make_unique<ParagraphImpl>();
    ParagraphStyle para_style;
    ttoffice::tttext::Style style;
    style.SetTextSize(24.f);
    para_style.SetDefaultStyle(style);
    para_style.SetWriteDirection(test_case.direction);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(nullptr, test_case.text);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    TextLayout layout(TestUtils::getRealShaper());
    LayoutRegion region(800.f, 200.f);
    layout.Layout(para.get(), &region, context);
    ASSERT_EQ(region.GetLineCount(), 1u);
    auto* line = region.GetLine(0);
    if (test_case.trailing_start == 0) {
      // A fully trimmed line has no drawers; its char-bound API requires one.
      continue;
    }
    for (uint32_t c = test_case.trailing_start;
         c < test_case.trailing_start + 2; ++c) {
      float rect[4]{};
      line->GetCharBoundingRect(rect, c);
      EXPECT_FLOAT_EQ(rect[2], 0.f);
    }
    if (test_case.trailing_start != 0) {
      float rect[4]{};
      line->GetCharBoundingRect(rect, 0);
      EXPECT_GT(rect[2], 0.f);
    }
  }
}

TEST_F(TextLayoutTest, ParagraphStyle_HorizontalAlignment) {
  const char* text = "Hello world!";  // 12 characters, each 1 x 1 size
  const float page_width = 10.5f;     // Line fits 10 characters + 0.5 spacing

  const auto layout_helper =
      [this, page_width, text](ParagraphHorizontalAlignment alignment,
                               WriteDirection direction = WriteDirection::kLTR,
                               const char* content = nullptr,
                               bool use_real_shaper = false) {
        auto para = std::make_unique<ParagraphImpl>();
        ParagraphStyle para_style;
        ttoffice::tttext::Style style;
        style.SetTextSize(1.f);
        para_style.SetDefaultStyle(style);
        para_style.SetHorizontalAlign(alignment);
        para_style.SetWriteDirection(direction);
        para->SetParagraphStyle(&para_style);
        para->AddTextRun(nullptr, content == nullptr ? text : content);
        textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
        std::unique_ptr<TTShaper> shaper;
        if (use_real_shaper) {
          shaper = TestUtils::getRealShaper();
        } else {
          shaper = GetFixedSizeMockShaper();
        }
        TextLayout layout(std::move(shaper));
        auto region = std::make_unique<LayoutRegion>(page_width, 10.f);
        layout.Layout(para.get(), region.get(), context);
        return std::make_pair(std::move(para), std::move(region));
      };

  {
    auto [_, region] = layout_helper(ParagraphHorizontalAlignment::kLeft);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(first_line->GetLineLeft(), 0.f);
    EXPECT_FLOAT_EQ(second_line->GetLineLeft(), 0.f);
    EXPECT_LT(first_line->GetLineRight(), page_width);
    EXPECT_LT(second_line->GetLineRight(), page_width);
  }
  {
    auto [_, region] = layout_helper(ParagraphHorizontalAlignment::kCenter);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(
        (first_line->GetLineLeft() + first_line->GetLineRight()) / 2,
        page_width / 2);
    EXPECT_FLOAT_EQ(
        (second_line->GetLineLeft() + second_line->GetLineRight()) / 2,
        page_width / 2);
    EXPECT_GT(first_line->GetLineLeft(), 0.f);
    EXPECT_GT(second_line->GetLineLeft(), 0.f);
    EXPECT_LT(first_line->GetLineRight(), page_width);
    EXPECT_LT(second_line->GetLineRight(), page_width);
  }
  {
    auto [_, region] = layout_helper(ParagraphHorizontalAlignment::kRight);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_GT(first_line->GetLineLeft(), 0.f);
    EXPECT_GT(second_line->GetLineLeft(), 0.f);
    EXPECT_FLOAT_EQ(first_line->GetLineRight(), page_width);
    EXPECT_FLOAT_EQ(second_line->GetLineRight(), page_width);
  }
  {
    auto [_, region] = layout_helper(ParagraphHorizontalAlignment::kStart,
                                     WriteDirection::kLTR);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(first_line->GetLineLeft(), 0.f);
    EXPECT_FLOAT_EQ(second_line->GetLineLeft(), 0.f);
  }
  {
    auto [_, region] =
        layout_helper(ParagraphHorizontalAlignment::kEnd, WriteDirection::kLTR);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(first_line->GetLineRight(), page_width);
    EXPECT_FLOAT_EQ(second_line->GetLineRight(), page_width);
  }
  {
    auto [_, region] = layout_helper(ParagraphHorizontalAlignment::kStart,
                                     WriteDirection::kRTL);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(first_line->GetLineRight(), page_width);
    EXPECT_FLOAT_EQ(second_line->GetLineRight(), page_width);
  }
  {
    auto [_, region] =
        layout_helper(ParagraphHorizontalAlignment::kEnd, WriteDirection::kRTL);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(first_line->GetLineLeft(), 0.f);
    EXPECT_FLOAT_EQ(second_line->GetLineLeft(), 0.f);
  }
  {
    const char* auto_rtl_text = "123 \xD7\x90\xD7\x91";
    auto [_, region] =
        layout_helper(ParagraphHorizontalAlignment::kStart,
                      WriteDirection::kAuto, auto_rtl_text, true);
    EXPECT_EQ(region->GetLineCount(), 1u);
    EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineRight(), page_width);
  }
  {
    const char* auto_rtl_text = "123 \xD7\x90\xD7\x91";
    auto [_, region] =
        layout_helper(ParagraphHorizontalAlignment::kEnd, WriteDirection::kAuto,
                      auto_rtl_text, true);
    EXPECT_EQ(region->GetLineCount(), 1u);
    EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineLeft(), 0.f);
  }
  {
    auto [_, region] = layout_helper(ParagraphHorizontalAlignment::kJustify);
    EXPECT_EQ(region->GetLineCount(), 2u);
    auto* first_line = region->GetLine(0);
    auto* second_line = region->GetLine(1);
    EXPECT_FLOAT_EQ(first_line->GetLineLeft(), 0.f);
    EXPECT_FLOAT_EQ(second_line->GetLineLeft(), 0.f);
    EXPECT_FLOAT_EQ(first_line->GetLineRight(),
                    5);  // remove trailing space white
    // TODO: Fix implementation and uncomment the test below
    // (Also see ParagraphStyle_LastLineFollowHorizontalAlign)
    // EXPECT_LT(second_line->GetLineRight(), page_width);
  }
  // Note: kDistributed currently not implemented
}

TEST_F(TextLayoutTest, GetCharPosByCoordinateX_RTL) {
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  ParagraphStyle para_style;
  para_style.SetDefaultStyle(style);
  para_style.SetWriteDirection(WriteDirection::kRTL);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&style, "abcd");

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  TextLayout layout(
      TestUtils::CreateFixedBidiTestShaper({3, 2, 1, 0}, {1, 1, 1, 1}));
  auto region = std::make_unique<LayoutRegion>(10.f, 10.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  const auto left = line->GetLineLeft();
  const auto right = line->GetLineRight();

  EXPECT_EQ(line->GetCharPosByCoordinateX(left - 0.5f), 4u);
  EXPECT_EQ(line->GetCharPosByCoordinateX(left + 0.5f), 3u);
  EXPECT_EQ(line->GetCharPosByCoordinateX(left + 1.5f), 2u);
  EXPECT_EQ(line->GetCharPosByCoordinateX(left + 2.5f), 1u);
  EXPECT_EQ(line->GetCharPosByCoordinateX(left + 3.5f), 0u);
  EXPECT_EQ(line->GetCharPosByCoordinateX(right + 0.5f), 0u);
}

TEST_F(TextLayoutTest, ParagraphStyle_VerticalAlignment) {
  // Note: vertical_alignment_ currently not used and always align by baseline.
}

TEST_F(TextLayoutTest, ParagraphStyle_NumPr) {
  // Note: num_pr_ currently not used
}

TEST_F(TextLayoutTest, ParagraphStyle_Tabs) {
  // Note: tabs_ currently not used
}

TEST_F(TextLayoutTest, ParagraphStyle_Indent) {
  const char* ltr_text = "abcd";  // 4 characters, each 1 x 1 size
  const float page_width = 3.6f;  // Line fits 3 characters + 0.3 spacing
  const float page_height = 10.0f;
  const float text_size = 1.1f;
  const float start_indent = 0.2f;
  const int start_indent_chars = 2;
  const float end_indent = 0.4f;
  const int end_indent_chars = 1;

  auto layout_helper = [this, ltr_text, page_width, page_height, text_size](
                           ParagraphStyle& para_style,
                           WriteDirection direction = WriteDirection::kLTR) {
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetTextSize(text_size);
    para_style.SetDefaultStyle(style);
    para_style.SetWriteDirection(direction);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(nullptr, ltr_text);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);

    return std::make_pair(std::move(para), std::move(region));
  };

  auto check_indents = [page_width](
                           const LayoutRegion& region, float first_line_start,
                           float first_line_end, float hanging_line_start,
                           float hanging_line_end) {
    auto start_char_rect = [](const TextLine& line) {
      float rect[4];
      line.GetCharBoundingRect(rect, line.GetStartCharPos());
      return RectF::MakeLTWH(rect[0], rect[1], rect[2], rect[3]);
    };
    auto end_char_rect = [](const TextLine& line) {
      float rect[4];
      line.GetCharBoundingRect(rect, line.GetEndCharPos());
      return RectF::MakeLTWH(rect[0], rect[1], rect[2], rect[3]);
    };

    EXPECT_EQ(region.GetLineCount(), 2u);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetStartIndent(), first_line_start);
    EXPECT_FLOAT_EQ(region.GetLine(1)->GetStartIndent(), hanging_line_start);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetEndIndent(), first_line_end);
    EXPECT_FLOAT_EQ(region.GetLine(1)->GetEndIndent(), hanging_line_end);
    EXPECT_FLOAT_EQ(start_char_rect(*region.GetLine(0)).GetLeft(),
                    first_line_start);
    EXPECT_FLOAT_EQ(start_char_rect(*region.GetLine(1)).GetLeft(),
                    hanging_line_start);
    EXPECT_LE(end_char_rect(*region.GetLine(0)).GetRight() + first_line_end,
              page_width);
    EXPECT_LE(end_char_rect(*region.GetLine(1)).GetRight() + hanging_line_end,
              page_width);
  };

  {
    SCOPED_TRACE("Testing Indent::start_");
    // Note: start_ applies to hanging lines only (is this intentional?)
    ParagraphStyle para_style;
    para_style.SetStartIndentInPx(start_indent);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, 0.f, 0.f, start_indent, 0.f);
  }
  {
    SCOPED_TRACE("Testing Indent::start_chars_");
    // Note: start_chars_ applies to hanging lines only (is this intentional?)
    ParagraphStyle para_style;
    para_style.SetStartIndentInCharCnt(start_indent_chars);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, 0.f, 0.f, start_indent_chars * text_size, 0.f);
  }
  {
    SCOPED_TRACE("Testing Indent::end_");
    ParagraphStyle para_style;
    para_style.SetEndIndentInPx(end_indent);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, 0.f, end_indent, 0.f, end_indent);
  }
  {
    SCOPED_TRACE("Testing Indent::end_chars_");
    ParagraphStyle para_style;
    para_style.SetEndIndentInCharCnt(end_indent_chars);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, 0.f, end_indent_chars * text_size, 0.f,
                  end_indent_chars * text_size);
  }
  {
    SCOPED_TRACE("Testing Indent::first_line_");
    ParagraphStyle para_style;
    para_style.SetFirstLineIndentInPx(start_indent);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, start_indent, 0.f, 0.f, 0.f);
  }
  {
    SCOPED_TRACE("Testing Indent::first_line_chars_");
    ParagraphStyle para_style;
    para_style.SetFirstLineIndentInCharCnt(start_indent_chars);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, start_indent_chars * text_size, 0.f, 0.f, 0.f);
  }
  {
    SCOPED_TRACE("Testing Indent::hanging_");
    ParagraphStyle para_style;
    para_style.SetHangingIndentInPx(start_indent);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, 0.f, 0.f, start_indent, 0.f);
  }
  {
    SCOPED_TRACE("Testing Indent::hanging_chars_");
    ParagraphStyle para_style;
    para_style.SetHangingIndentInCharCnt(start_indent_chars);
    auto [_, region] = layout_helper(para_style);
    check_indents(*region, 0.f, 0.f, start_indent_chars * text_size, 0.f);
  }

  // TODO: add RTL text tests
}

TEST_F(TextLayoutTest, ParagraphStyle_Spacing) {
  const char* text = "This is a test paragraph spanning multiple lines of text";
  const float page_width = 10.0f;
  const float page_height = 20.0f;
  const float text_size = 1.0f;
  const float line_percent = 1.5f;

  auto layout_helper = [this, text, page_width, page_height,
                        text_size](const Spacing& spacing) {
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetTextSize(text_size);
    ParagraphStyle para_style;
    para_style.SetDefaultStyle(style);
    para_style.SetSpacing(spacing);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(nullptr, text);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);

    return std::make_pair(std::move(para), std::move(region));
  };

  {
    SCOPED_TRACE("Test default spacing");
    Spacing spacing;
    auto [_, region] = layout_helper(spacing);
    ASSERT_GT(region->GetLineCount(), 1u);
    float line0_y = region->GetLine(0)->GetLineBaseLine();
    float line1_y = region->GetLine(1)->GetLineBaseLine();
    EXPECT_FLOAT_EQ(line1_y - line0_y, text_size);
  }

  {
    SCOPED_TRACE("Test RulerType::kAuto and line_percent_");
    Spacing spacing;
    spacing.line_percent_ = line_percent;
    spacing.line_rule_ = RulerType::kAuto;
    auto [_, region] = layout_helper(spacing);
    ASSERT_GT(region->GetLineCount(), 1u);
    float line0_y = region->GetLine(0)->GetLineBaseLine();
    float line1_y = region->GetLine(1)->GetLineBaseLine();
    EXPECT_FLOAT_EQ(line1_y - line0_y, text_size * line_percent);
  }

  {
    SCOPED_TRACE("Test RulerType::kExact and line_px_");
    Spacing spacing;
    spacing.line_px_ = 2.f;
    spacing.line_rule_ = RulerType::kExact;
    auto [_, region] = layout_helper(spacing);
    ASSERT_GT(region->GetLineCount(), 1u);
    float line0_y = region->GetLine(0)->GetLineBaseLine();
    float line1_y = region->GetLine(1)->GetLineBaseLine();
    EXPECT_FLOAT_EQ(line1_y - line0_y, spacing.line_px_);
  }

  {
    SCOPED_TRACE("Test RulerType::kAtLeast with line_px_ > text_size");
    Spacing spacing;
    spacing.line_px_ = 2 * text_size;
    spacing.line_rule_ = RulerType::kAtLeast;
    auto [_, region] = layout_helper(spacing);
    ASSERT_GT(region->GetLineCount(), 1u);
    float line0_y = region->GetLine(0)->GetLineBaseLine();
    float line1_y = region->GetLine(1)->GetLineBaseLine();
    EXPECT_FLOAT_EQ(line1_y - line0_y, spacing.line_px_);
  }

  {
    SCOPED_TRACE("Test RulerType::kAtLeast with line_px_ < text_size");
    Spacing spacing;
    spacing.line_px_ = 0.5f * text_size;
    spacing.line_rule_ = RulerType::kAtLeast;
    auto [_, region] = layout_helper(spacing);
    ASSERT_GT(region->GetLineCount(), 1u);
    float line0_y = region->GetLine(0)->GetLineBaseLine();
    float line1_y = region->GetLine(1)->GetLineBaseLine();
    EXPECT_FLOAT_EQ(line1_y - line0_y, text_size);
  }
  // Note: Spacing::after_auto_spacing_ and before_auto_spacing_ are unused
  // Note: Spacing::before_px_ and after_px_ are unused
}

TEST_F(TextLayoutTest, InlineObjectRespectsAtLeastLineHeight) {
  constexpr float kObjectWidth = 20.f;
  constexpr float kObjectAscent = -6.f;
  constexpr float kObjectDescent = 4.f;
  constexpr float kLineHeight = 20.f;

  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  para_style.SetLineHeightInPxAtLeast(kLineHeight);
  para->SetParagraphStyle(&para_style);
  para->AddShapeRun(nullptr,
                    MakeTestRunDelegate(std::make_shared<MockInlineObject>(
                        kObjectWidth, kObjectAscent, kObjectDescent)),
                    false);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(100.f, 100.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);
  EXPECT_FLOAT_EQ(line->GetContentHeight(), kObjectDescent - kObjectAscent);
  EXPECT_FLOAT_EQ(line->GetLineHeight(), kLineHeight);
}

TEST_F(TextLayoutTest, ExactLineBoxOnlyExpandsInlineObjectLine) {
  constexpr float kLineHeight = 20.f;

  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(40.f);
  para_style.SetDefaultStyle(text_style);
  para_style.SetLineHeightInPx(kLineHeight, RulerType::kExact);
  para_style.SetInlineVerticalAlignmentMode(
      InlineVerticalAlignmentMode::kLineBox);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&text_style, "first\nsecond", 12);
  para->AddShapeRun(&text_style,
                    MakeTestRunDelegate(
                        std::make_shared<MockInlineObject>(20.f, -20.f, 10.f)),
                    false);
  para->AddTextRun(&text_style, "\nthird", 6);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(1000.f, 200.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 3u);
  EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineHeight(), kLineHeight);
  EXPECT_FLOAT_EQ(region->GetLine(1)->GetLineHeight(), 30.f);
  EXPECT_FLOAT_EQ(region->GetLine(2)->GetLineHeight(), kLineHeight);
  EXPECT_GE(region->GetLine(1)->GetLineBaseLine() - 20.f,
            region->GetLine(1)->GetLineTop());
  EXPECT_LE(region->GetLine(1)->GetLineBaseLine() + 10.f,
            region->GetLine(1)->GetLineBottom());
  EXPECT_LE(region->GetLine(0)->GetLineBottom(),
            region->GetLine(1)->GetLineTop());
  EXPECT_LE(region->GetLine(1)->GetLineBottom(),
            region->GetLine(2)->GetLineTop());
}

TEST_F(TextLayoutTest, ExactLineBoxKeepsInlineObjectOutOfTextMetrics) {
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(20.f);
  para_style.SetDefaultStyle(text_style);
  para_style.SetLineHeightInPx(20.f, RulerType::kExact);
  para_style.SetInlineVerticalAlignmentMode(
      InlineVerticalAlignmentMode::kLineBox);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&text_style, "A");
  para->AddShapeRun(
      &text_style,
      MakeTestRunDelegate(std::make_shared<MockInlineObject>(10.f, -60.f, 0.f)),
      false);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(100.f, 100.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(region->GetLine(0)->GetContentHeight(), 20.f);
  EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineHeight(), 65.f);
}

TEST_F(TextLayoutTest, ExactLineBoxJointlyFitsTopAndBottomObjects) {
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(20.f);
  ttoffice::tttext::Style top_style = text_style;
  top_style.SetVerticalAlignment(CharacterVerticalAlignment::kTop);
  ttoffice::tttext::Style bottom_style = text_style;
  bottom_style.SetVerticalAlignment(CharacterVerticalAlignment::kBottom);
  para_style.SetDefaultStyle(text_style);
  para_style.SetLineHeightInPx(20.f, RulerType::kExact);
  para_style.SetInlineVerticalAlignmentMode(
      InlineVerticalAlignmentMode::kLineBox);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&text_style, "A");
  auto top_object = std::make_shared<MockInlineObject>(10.f, -40.f, 0.f);
  auto bottom_object = std::make_shared<MockInlineObject>(10.f, -40.f, 0.f);
  para->AddShapeRun(&top_style, MakeTestRunDelegate(top_object), false);
  para->AddShapeRun(&bottom_style, MakeTestRunDelegate(bottom_object), false);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(100.f, 100.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  EXPECT_FLOAT_EQ(line->GetLineHeight(), 40.f);
  EXPECT_FLOAT_EQ(top_object->GetYOffset(), line->GetLineTop());
  EXPECT_FLOAT_EQ(bottom_object->GetYOffset(), line->GetLineBottom() - 40.f);
}

TEST_F(TextLayoutTest, ExactLineBoxRelayoutUsesResolvedObjectHeight) {
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(20.f);
  para_style.SetDefaultStyle(text_style);
  para_style.SetLineHeightInPx(20.f, RulerType::kExact);
  para_style.SetInlineVerticalAlignmentMode(
      InlineVerticalAlignmentMode::kLineBox);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&text_style, "A");
  para->AddShapeRun(
      &text_style,
      MakeTestRunDelegate(std::make_shared<MockInlineObject>(10.f, -60.f, 0.f)),
      false);
  para->AddTextRun(&text_style, "B");

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<HeightSensitiveLayoutRegion>();
  auto* region_ptr = region.get();
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  EXPECT_LE(region_ptr->GetRangeQueryCount(), 4);
  EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineHeight(), 65.f);
}

TEST_F(TextLayoutTest, ExactLineBoxMatchesCssVerticalAlignGeometry) {
  constexpr float kFontSize = 40.f;
  constexpr float kLineHeight = 20.f;
  struct Expectation {
    CharacterVerticalAlignment alignment;
    float object_height;
    float line_height;
    float object_top;
  };
  const Expectation expectations[] = {
      {CharacterVerticalAlignment::kBaseLine, 10.f, 20.f, 10.f},
      {CharacterVerticalAlignment::kSuperScript, 10.f, 23.2f, 0.f},
      {CharacterVerticalAlignment::kSubScript, 10.f, 28.f, 18.f},
      {CharacterVerticalAlignment::kMiddle, 10.f, 20.f, 5.f},
      {CharacterVerticalAlignment::kTextTop, 10.f, 30.f, 0.f},
      {CharacterVerticalAlignment::kTextBottom, 10.f, 30.f, 20.f},
      {CharacterVerticalAlignment::kTop, 10.f, 20.f, 0.f},
      {CharacterVerticalAlignment::kBottom, 10.f, 20.f, 10.f},
      {CharacterVerticalAlignment::kBaseLine, 60.f, 60.f, 0.f},
      {CharacterVerticalAlignment::kSuperScript, 60.f, 73.2f, 0.f},
      {CharacterVerticalAlignment::kSubScript, 60.f, 60.f, 0.f},
      {CharacterVerticalAlignment::kMiddle, 60.f, 60.f, 0.f},
      {CharacterVerticalAlignment::kTextTop, 60.f, 60.f, 0.f},
      {CharacterVerticalAlignment::kTextBottom, 60.f, 60.f, 0.f},
      {CharacterVerticalAlignment::kTop, 60.f, 60.f, 0.f},
      {CharacterVerticalAlignment::kBottom, 60.f, 60.f, 0.f},
  };

  for (const auto& expectation : expectations) {
    SCOPED_TRACE(static_cast<int>(expectation.alignment));
    SCOPED_TRACE(expectation.object_height);
    auto para = std::make_unique<ParagraphImpl>();
    ParagraphStyle para_style;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(kFontSize);
    ttoffice::tttext::Style object_style = text_style;
    object_style.SetVerticalAlignment(expectation.alignment);
    para_style.SetDefaultStyle(text_style);
    para_style.SetLineHeightInPx(kLineHeight, RulerType::kExact);
    para_style.SetInlineVerticalAlignmentMode(
        InlineVerticalAlignmentMode::kLineBox);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(&text_style, "A", 1);
    auto object = std::make_shared<MockInlineObject>(
        10.f, -expectation.object_height, 0.f);
    para->AddShapeRun(&object_style, MakeTestRunDelegate(object), false);
    para->AddTextRun(&text_style, "A", 1);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(1000.f, 300.f);
    layout.Layout(para.get(), region.get(), context);

    ASSERT_EQ(region->GetLineCount(), 1u);
    EXPECT_NEAR(region->GetLine(0)->GetLineHeight(), expectation.line_height,
                0.001f);
    EXPECT_NEAR(object->GetYOffset() - region->GetLine(0)->GetLineTop(),
                expectation.object_top, 0.001f);
  }
}

TEST_F(TextLayoutTest,
       LineBoxSuperAndSubUseContainingInlineFontInsteadOfObjectHeight) {
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style parent_style;
  parent_style.SetTextSize(40.f);
  para_style.SetDefaultStyle(parent_style);
  para_style.SetLineHeightInPx(20.f, RulerType::kExact);
  para_style.SetInlineVerticalAlignmentMode(
      InlineVerticalAlignmentMode::kLineBox);
  para->SetParagraphStyle(&para_style);

  // The object is inside a nested 12 px inline, while the paragraph root is
  // 40 px. Its computed style is the containing inline style available after
  // the DOM has been flattened into TTText runs.
  ttoffice::tttext::Style containing_inline_style;
  containing_inline_style.SetTextSize(12.f);
  containing_inline_style.SetVerticalAlignment(
      CharacterVerticalAlignment::kSuperScript);
  ttoffice::tttext::Style sub_style = containing_inline_style;
  sub_style.SetVerticalAlignment(CharacterVerticalAlignment::kSubScript);

  para->AddTextRun(&parent_style, "x");
  para->AddShapeRun(
      &containing_inline_style,
      MakeTestRunDelegate(std::make_shared<MockInlineObject>(20.f, -60.f, 0.f)),
      false);
  para->AddShapeRun(
      &sub_style,
      MakeTestRunDelegate(std::make_shared<MockInlineObject>(20.f, -60.f, 0.f)),
      false);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(100.f, 100.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);
  const float baseline = line->GetLineBaseLine();

  float super_rect[4]{};
  float sub_rect[4]{};
  line->GetCharBoundingRect(super_rect, 1);
  line->GetCharBoundingRect(sub_rect, 2);

  // CSS super/sub use the parent inline's font metrics. With the current
  // fallback ratios, a 12 px inherited font shifts by -3.96 px / +2.4 px even
  // though the replaced inline itself is 60 px tall.
  EXPECT_NEAR(super_rect[1] - baseline, -63.96f, 0.001f);
  EXPECT_NEAR(sub_rect[1] - baseline, -57.6f, 0.001f);
  EXPECT_NEAR(line->GetLineHeight(), 66.36f, 0.001f);
}

TEST_F(TextLayoutTest, ExactLineHeightDoesNotExpandInlineObjectLine) {
  constexpr float kLineHeight = 20.f;

  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(40.f);
  para_style.SetDefaultStyle(text_style);
  para_style.SetLineHeightInPx(kLineHeight, RulerType::kExact);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&text_style, "text", 4);
  para->AddShapeRun(&text_style,
                    MakeTestRunDelegate(
                        std::make_shared<MockInlineObject>(20.f, -20.f, 10.f)),
                    false);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  auto region = std::make_unique<LayoutRegion>(1000.f, 200.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineHeight(), kLineHeight);
}

// WriteDirection decides the position of the ellipsis
TEST_F(TextLayoutTest, ParagraphStyle_WriteDirection) {
  const char* text = "The quick brown fox jumps over the lazy dog.";
  const float page_width = 12.0f;
  const float page_height = 3.0f;
  const float text_size = 1.0f;
  const char* ellipsis = "...";

  // Helper to create a paragraph with text and a ghost run
  auto layout_helper = [this, text, text_size, page_width, page_height,
                        ellipsis](WriteDirection direction) {
    auto para = std::make_unique<ParagraphImpl>();

    ttoffice::tttext::Style style;
    style.SetTextSize(text_size);
    ParagraphStyle para_style;
    para_style.SetDefaultStyle(style);
    para_style.SetWriteDirection(direction);
    para_style.SetMaxLines(1);
    para_style.SetEllipsis(ellipsis);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(&style, text);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);
    return std::make_pair(std::move(para), std::move(region));
  };

  {
    // Test LTR direction
    auto [para, region] = layout_helper(WriteDirection::kLTR);
    EXPECT_EQ(region->GetLineCount(), 1u);
    auto* line = region->GetLine(0);
    float text_run_rect[4];
    line->GetCharBoundingRect(text_run_rect, line->GetStartCharPos());
    // Expected output: "The quick..."
    EXPECT_FLOAT_EQ(text_run_rect[0], 0.f);
    EXPECT_EQ(line->GetEndCharPos(), 9u);
  }
  {
    // Test RTL direction
    auto [_, region] = layout_helper(WriteDirection::kRTL);
    EXPECT_EQ(region->GetLineCount(), 1u);
    auto* line = region->GetLine(0);
    float text_run_rect[4];
    line->GetCharBoundingRect(text_run_rect, line->GetStartCharPos());
    // Expected output: "...The quick"
    EXPECT_FLOAT_EQ(text_run_rect[0], strlen(ellipsis) * text_size);
    EXPECT_EQ(line->GetEndCharPos(), 9u);
  }
}

TEST_F(TextLayoutTest, ParagraphStyle_EllipsisMixedBidiStripsFromRtlStart) {
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  ParagraphStyle para_style;
  para_style.SetDefaultStyle(style);
  para_style.SetWriteDirection(WriteDirection::kRTL);
  para_style.SetMaxLines(1);
  para_style.SetEllipsis(".");
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&style, "abcdef");

  TextLayout layout(TestUtils::CreateFixedBidiTestShaper({5, 4, 2, 3, 1, 0},
                                                         {1, 1, 2, 2, 1, 1}));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto region = std::make_unique<LayoutRegion>(4.f, 3.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  float retained_char_rect[4];
  float stripped_char_rect[4];
  line->GetCharBoundingRect(retained_char_rect, 1);
  line->GetCharBoundingRect(stripped_char_rect, 3);

  EXPECT_FLOAT_EQ(retained_char_rect[2], 1.f);
  EXPECT_FLOAT_EQ(stripped_char_rect[2], 0.f);
  EXPECT_EQ(line->GetEndCharPos(), 3u);
}

TEST_F(TextLayoutTest, ParagraphStyle_EllipsisWiderThanIndentedRange) {
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  ParagraphStyle para_style;
  para_style.SetDefaultStyle(style);
  para_style.SetFirstLineIndentInPx(3.f);
  para_style.SetMaxLines(1);
  para_style.SetEllipsis("..");
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&style, "ab");

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto region = std::make_unique<LayoutRegion>(4.f, 3.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  float text_rect[4];
  line->GetCharBoundingRect(text_rect, 0);
  EXPECT_FLOAT_EQ(text_rect[0], 3.f);
  EXPECT_FLOAT_EQ(text_rect[2], 1.f);
  EXPECT_EQ(line->GetEndCharPos(), 1u);
}

TEST_F(TextLayoutTest, ParagraphStyle_WriteDirectionUpdatesAfterLayout) {
  const char* text = "The quick brown fox jumps over the lazy dog.";
  const float page_width = 12.0f;
  const float page_height = 3.0f;
  const float text_size = 1.0f;
  const char* ellipsis = "...";

  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(text_size);
  auto& para_style = para->GetParagraphStyle();
  para_style.SetDefaultStyle(style);
  para_style.SetWriteDirection(WriteDirection::kLTR);
  para->AddTextRun(&style, text);

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto initial_region = std::make_unique<LayoutRegion>(page_width, page_height);
  layout.Layout(para.get(), initial_region.get(), context);

  para_style.SetWriteDirection(WriteDirection::kRTL);
  para_style.SetMaxLines(1);
  para_style.SetEllipsis(ellipsis);

  textra_text_context_t rtl_context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto rtl_region = std::make_unique<LayoutRegion>(page_width, page_height);
  layout.Layout(para.get(), rtl_region.get(), rtl_context);

  ASSERT_EQ(rtl_region->GetLineCount(), 1u);
  auto* line = rtl_region->GetLine(0);
  float text_run_rect[4];
  line->GetCharBoundingRect(text_run_rect, line->GetStartCharPos());
  EXPECT_FLOAT_EQ(text_run_rect[0], strlen(ellipsis) * text_size);
}

TEST_F(TextLayoutTest, ParagraphStyle_Ellipsis) {
  // Currently there's no suitable public API for pure unit testing
  // Currently relying on ParagraphImageTest::TestSupSub image tests
}

TEST_F(TextLayoutTest, ParagraphStyle_MaxLines) {
  const char* text = "0123456";            //   7 characters
  const float page_width = 2.0f;           // ÷ 2 characters per line
  const uint32_t expected_line_count = 4;  // = 4 lines
  const float page_height = 10.0f;
  const float text_size = 1.0f;

  auto layout_helper = [this, text, page_width, page_height,
                        text_size](int max_lines) {
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetTextSize(text_size);
    ParagraphStyle para_style;
    para_style.SetDefaultStyle(style);
    para_style.SetMaxLines(max_lines);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(nullptr, text);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);

    return std::make_pair(std::move(para), std::move(region));
  };

  // Test with no max_lines limit (0 means unlimited)
  auto [_0, region0] = layout_helper(0);
  EXPECT_EQ(region0->GetLineCount(), expected_line_count);
  // Test with max_lines = 1
  auto [_1, region1] = layout_helper(1);
  EXPECT_EQ(region1->GetLineCount(), 1u);
  // Test with max_lines = 2
  auto [_2, region2] = layout_helper(2);
  EXPECT_EQ(region2->GetLineCount(), 2u);
  // Test with max_lines = total lines (should be same as unlimited)
  auto [_3, region3] = layout_helper(expected_line_count);
  EXPECT_EQ(region3->GetLineCount(), expected_line_count);
  // Test with max_lines > total lines (should be same as unlimited)
  auto [_4, region4] = layout_helper(expected_line_count + 5);
  EXPECT_EQ(region4->GetLineCount(), expected_line_count);
}

TEST_F(TextLayoutTest, ParagraphStyle_LineHeightOverride) {
  const char* text = "This is a test paragraph\nwith multiple lines of text";
  const float page_width = 20.0f;
  const float page_height = 20.0f;
  // Our mock shaper returns textra_font_metrics_t with ascent = -0.75 and
  // descent = 0.25 So the metrics height is: |ascent| + descent = 0.75 + 0.25
  // = 1.0
  const float text_size = 2.0f;
  const float height_from_font_info = 1.0f * text_size;

  auto layout_helper = [this, text, page_width, page_height,
                        text_size](bool line_height_override) {
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetTextSize(text_size);
    ParagraphStyle para_style;
    para_style.SetDefaultStyle(style);
    para_style.SetLineHeightOverride(line_height_override);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(&style, text);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);
    return std::make_pair(std::move(para), std::move(region));
  };

  {
    // Test with line_height_override = false
    auto [_, region] = layout_helper(false);
    ASSERT_GT(region->GetLineCount(), 1u);
    EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineHeight(), height_from_font_info);
  }
  {
    // Test with line_height_override = true
    auto [_, region] = layout_helper(true);
    ASSERT_GT(region->GetLineCount(), 1u);
    EXPECT_FLOAT_EQ(region->GetLine(0)->GetLineHeight(), text_size);
  }
}

TEST_F(TextLayoutTest, LineHeightTrimRespectsAlignmentAndParagraphEdges) {
  struct TrimCase {
    LineHeightTrim trim;
    bool top;
    bool bottom;
  };
  const TrimCase trim_cases[] = {
      {LineHeightTrim::kNone, false, false},
      {LineHeightTrim::kFirstLineTop, true, false},
      {LineHeightTrim::kLastLineBottom, false, true},
      {LineHeightTrim::kBoth, true, true},
  };
  const std::pair<const char*, uint32_t> content_cases[] = {
      {"A", 1u}, {"ABC", 3u}, {"A\nB\nC", 3u}, {"A\n", 1u}};
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  for (auto rule : {RulerType::kExact, RulerType::kAtLeast, RulerType::kAuto}) {
    for (auto align :
         {ParagraphVerticalAlignment::kTop, ParagraphVerticalAlignment::kCenter,
          ParagraphVerticalAlignment::kBottom}) {
      const float top = align == ParagraphVerticalAlignment::kTop      ? 0.f
                        : align == ParagraphVerticalAlignment::kCenter ? 10.f
                                                                       : 20.f;
      for (const auto& trim_case : trim_cases) {
        for (const auto& [content, count] : content_cases) {
          SCOPED_TRACE(PrintToString(
              std::make_tuple(rule, align, trim_case.trim, content)));
          ParagraphImpl para;
          ParagraphStyle style;
          ttoffice::tttext::Style text_style;
          text_style.SetTextSize(10.f);
          style.SetDefaultStyle(text_style);
          style.SetVerticalAlign(align);
          style.SetLineHeightInPx(30.f, rule);
          style.SetLineHeightInPercent(3.f);
          style.SetLineHeightTrim(trim_case.trim);
          para.SetParagraphStyle(&style);
          para.AddTextRun(nullptr, content);
          textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
          LayoutRegion region(10.f, 200.f);
          layout.Layout(&para, &region, context);

          ASSERT_EQ(region.GetLineCount(), count);
          float expected_top = 0.f;
          for (uint32_t i = 0; i < count; ++i) {
            const float removed_top = trim_case.top && i == 0 ? top : 0.f;
            const float removed_bottom =
                trim_case.bottom && i + 1 == count ? 20.f - top : 0.f;
            const auto* line = region.GetLine(i);
            EXPECT_FLOAT_EQ(line->GetLineTop(), expected_top);
            EXPECT_FLOAT_EQ(line->GetLineHeight(),
                            30.f - removed_top - removed_bottom);
            EXPECT_FLOAT_EQ(line->GetLineBaseLine(),
                            expected_top + 7.5f + top - removed_top);
            if (i > 0) {
              EXPECT_FLOAT_EQ(line->GetLineBaseLine() -
                                  region.GetLine(i - 1)->GetLineBaseLine(),
                              30.f);
            }
            expected_top = line->GetLineBottom();
          }
          EXPECT_FLOAT_EQ(region.GetLayoutedHeight(), expected_top);
          EXPECT_FLOAT_EQ(context.layout_bottom, expected_top);
        }
      }
    }
  }
}

TEST_F(TextLayoutTest, LineHeightTrimKeepsShortLineHeightAndExplicitSpacing) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  for (float line_height : {5.f, 10.f, 30.f}) {
    SCOPED_TRACE(line_height);
    ParagraphImpl para;
    ParagraphStyle style;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    style.SetDefaultStyle(text_style);
    style.SetLineHeightInPxExact(line_height);
    style.SetLineHeightTrim(LineHeightTrim::kBoth);
    style.SetLineSpaceBeforePx(3.f);
    style.SetLineSpaceAfterPx(4.f);
    para.SetParagraphStyle(&style);
    para.AddTextRun(nullptr, "ABC");
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(10.f, 200.f);
    layout.Layout(&para, &region, context);

    ASSERT_EQ(region.GetLineCount(), 3u);
    const float edge_height =
        std::min(line_height, 10.f) + std::max(0.f, line_height - 10.f) / 2;
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineTop(), 3.f);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineHeight(), edge_height);
    EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineHeight(), line_height);
    EXPECT_FLOAT_EQ(region.GetLine(2)->GetLineHeight(), edge_height);
    for (uint32_t i = 1; i < 3; ++i) {
      EXPECT_FLOAT_EQ(region.GetLine(i)->GetLineTop() -
                          region.GetLine(i - 1)->GetLineBottom(),
                      7.f);
    }
  }
}

TEST_F(TextLayoutTest, LineHeightTrimAppliesToMaxLinesAndHeightMeasurement) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  for (uint32_t max_lines : {1u, 2u}) {
    SCOPED_TRACE(max_lines);
    ParagraphImpl para;
    ParagraphStyle style;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    style.SetDefaultStyle(text_style);
    style.SetLineHeightInPxExact(30.f);
    style.SetLineHeightTrim(LineHeightTrim::kBoth);
    style.SetMaxLines(max_lines);
    style.SetEllipsis(".");
    para.SetParagraphStyle(&style);
    para.AddTextRun(nullptr, "ABCDEFGHI");
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    context.features.values[0] = false;
    LayoutRegion region(30.f, 30.f * max_lines - 20.f);
    layout.Layout(&para, &region, context);

    ASSERT_EQ(region.GetLineCount(), max_lines);
    EXPECT_TRUE(region.DidExceedMaxLines());
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetContentTop(), 0.f);
    const auto* last = region.GetLine(max_lines - 1);
    EXPECT_FLOAT_EQ(last->GetContentBottom(), last->GetLineHeight());
    EXPECT_FLOAT_EQ(region.GetLayoutedHeight(), 30.f * max_lines - 20.f);
    EXPECT_FLOAT_EQ(context.layout_bottom, region.GetLayoutedHeight());
  }
}

TEST_F(TextLayoutTest, LineHeightTrimKeepsParagraphEdgesAcrossRegions) {
  ParagraphImpl para;
  ParagraphStyle style;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  style.SetDefaultStyle(text_style);
  style.SetLineHeightInPxExact(30.f);
  style.SetLineHeightTrim(LineHeightTrim::kBoth);
  para.SetParagraphStyle(&style);
  para.AddTextRun(nullptr, "ABC");
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  context.features.values[0] = false;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  LayoutRegion first(10.f, 50.f);
  layout.Layout(&para, &first, context);
  ASSERT_EQ(first.GetLineCount(), 2u);
  EXPECT_FLOAT_EQ(first.GetLine(0)->GetLineHeight(), 20.f);
  EXPECT_FLOAT_EQ(first.GetLine(1)->GetLineHeight(), 30.f);

  context.layout_bottom = 0.f;
  LayoutRegion second(10.f, 20.f);
  layout.Layout(&para, &second, context);
  ASSERT_EQ(second.GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(second.GetLine(0)->GetContentTop(), 10.f);
  EXPECT_FLOAT_EQ(second.GetLayoutedHeight(), 20.f);
}

TEST_F(TextLayoutTest, LineHeightTrimPreservesInlineObjectBounds) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  for (auto mode : {InlineVerticalAlignmentMode::kLegacy,
                    InlineVerticalAlignmentMode::kLineBox}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ParagraphImpl para;
    ParagraphStyle style;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    style.SetDefaultStyle(text_style);
    style.SetLineHeightInPxExact(40.f);
    style.SetLineHeightTrim(LineHeightTrim::kBoth);
    style.SetInlineVerticalAlignmentMode(mode);
    para.SetParagraphStyle(&style);
    para.AddTextRun(nullptr, "A");
    auto object = std::make_shared<MockInlineObject>(10.f, -20.f, 0.f);
    para.AddShapeRun(nullptr, MakeTestRunDelegate(object), false);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(100.f, 100.f);
    layout.Layout(&para, &region, context);

    ASSERT_EQ(region.GetLineCount(), 1u);
    const auto* line = region.GetLine(0);
    EXPECT_FLOAT_EQ(line->GetLineHeight(), 22.5f);
    EXPECT_GE(object->GetYOffset(), line->GetLineTop());
    EXPECT_LE(object->GetYOffset() + 20.f, line->GetLineBottom());
  }
}

TEST_F(TextLayoutTest, ParagraphStyle_OverflowWrap) {
  const char* long_word = "abcdefghijklmnopqrstuvwxyz";  // 26 characters
  const float page_width = 10.0f;  // Each line fits 10 characters
  const uint32_t line_count = 3;   // Expected line count if breaking word
  const float page_height = 20.0f;
  const float text_size = 1.0f;

  auto layout_helper = [this, long_word, page_width, page_height,
                        text_size](OverflowWrap overflow_wrap) {
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetTextSize(text_size);
    ParagraphStyle para_style;
    para_style.SetDefaultStyle(style);
    para_style.SetOverflowWrap(overflow_wrap);
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(nullptr, long_word);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);
    return std::make_pair(std::move(para), std::move(region));
  };

  {
    // In Normal mode, long word should not break
    auto [_, region] = layout_helper(OverflowWrap::kNormal);
    EXPECT_EQ(region->GetLineCount(), 1u);
    auto* line = region->GetLine(0);
    EXPECT_GT(line->GetLineRight(), page_width);
  }

  {
    // In BreakWord mode, long word should be break into several lines
    auto [_, region] = layout_helper(OverflowWrap::kBreakWord);
    EXPECT_EQ(region->GetLineCount(), line_count);
    for (size_t i = 0; i < region->GetLineCount(); ++i) {
      EXPECT_LE(region->GetLine(i)->GetLineRight(), page_width);
    }
  }
  {
    // In Anywhere mode, long word should be break into several lines
    auto [_, region] = layout_helper(OverflowWrap::kAnywhere);
    EXPECT_EQ(region->GetLineCount(), line_count);
    for (size_t i = 0; i < region->GetLineCount(); ++i) {
      EXPECT_LE(region->GetLine(i)->GetLineRight(), page_width);
    }
  }
}

TEST_F(TextLayoutTest, KeepAllMovesCJKWordToNextLine) {
  auto paragraph = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(10.f);
  style.SetWordBreak(WordBreakType::kKeepAll);
  paragraph->AddTextRun(&style, u8"ab 中文文本");
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(60.f, 200.f);
  layout.Layout(paragraph.get(), &region, context);

  ASSERT_EQ(region.GetLineCount(), 2u);
  EXPECT_EQ(region.GetLine(0)->GetEndCharPos(), 3u);
  EXPECT_EQ(region.GetLine(1)->GetStartCharPos(), 3u);
  EXPECT_EQ(region.GetLine(1)->GetEndCharPos(), 7u);
}

TEST_F(TextLayoutTest, KeepAllAllowsBreakAtBaselineChange) {
  for (auto overflow_wrap : {OverflowWrap::kNormal, OverflowWrap::kBreakWord,
                             OverflowWrap::kAnywhere}) {
    auto paragraph = std::make_unique<ParagraphImpl>();
    ParagraphStyle paragraph_style;
    paragraph_style.SetOverflowWrap(overflow_wrap);
    paragraph->SetParagraphStyle(&paragraph_style);
    ttoffice::tttext::Style style;
    style.SetTextSize(10.f);
    style.SetWordBreak(WordBreakType::kKeepAll);
    paragraph->AddTextRun(&style, u8"中文");
    style.SetBaselineOffset(2.f);
    paragraph->AddTextRun(&style, u8"文本");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(30.f, 200.f);
    layout.Layout(paragraph.get(), &region, context);

    ASSERT_EQ(region.GetLineCount(), 2u);
    EXPECT_EQ(region.GetLine(0)->GetEndCharPos(), 2u);
    EXPECT_EQ(region.GetLine(1)->GetStartCharPos(), 2u);
  }
}

TEST_F(TextLayoutTest, TextLine_GetTightBoundingRectByCharRange_GlyphBounds) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(2.f);
  para->AddTextRun(&style, "ab");
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);

  float rect[4]{};
  line->GetTightBoundingRectByCharRange(rect, 0, 2);
  EXPECT_FLOAT_EQ(rect[0], 0.f);
  EXPECT_FLOAT_EQ(rect[1], -1.5f);
  EXPECT_FLOAT_EQ(rect[2], 4.f);
  EXPECT_FLOAT_EQ(rect[3], 0.5f);

  line->GetTightBoundingRectByCharRange(rect, 1, 1);
  EXPECT_FLOAT_EQ(rect[0], 0.f);
  EXPECT_FLOAT_EQ(rect[1], 0.f);
  EXPECT_FLOAT_EQ(rect[2], 0.f);
  EXPECT_FLOAT_EQ(rect[3], 0.f);
}

TEST_F(TextLayoutTest,
       TextLine_GetTightBoundingRectByCharRange_ItalicMiddleCharBounds) {
  constexpr float text_size = 10.f;
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto para = std::make_unique<ParagraphImpl>();
  ttoffice::tttext::Style style;
  style.SetTextSize(text_size);
  style.SetItalic(true);
  para->AddTextRun(&style, "ab");
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);

  float rect[4]{};
  line->GetTightBoundingRectByCharRange(rect, 1, 2);
  EXPECT_FLOAT_EQ(rect[0], text_size * (1.f + 0.1875f));
  EXPECT_FLOAT_EQ(rect[1], -0.75f * text_size);
  EXPECT_FLOAT_EQ(rect[2], text_size * (2.f + 0.1875f));
  EXPECT_FLOAT_EQ(rect[3], 0.25f * text_size);
}

TEST_F(TextLayoutTest,
       TextLine_GetTightBoundingRectByCharRange_LineHeightModes_Consistent) {
  enum class Mode {
    kDefault,
    kExactLarge,
    kExactSmall,
    kAtLeastLarge,
    kAtLeastSmall,
    kPercentLarge,
    kPercentSmall,
  };

  auto layout_helper = [this](Mode mode) {
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto para = std::make_unique<ParagraphImpl>();
    ParagraphStyle para_style;
    ttoffice::tttext::Style style;
    style.SetTextSize(2.f);
    para_style.SetDefaultStyle(style);
    switch (mode) {
      case Mode::kDefault:
        break;
      case Mode::kExactLarge:
        para_style.SetLineHeightInPxExact(20.f);
        break;
      case Mode::kExactSmall:
        para_style.SetLineHeightInPxExact(1.f);
        break;
      case Mode::kAtLeastLarge:
        para_style.SetLineHeightInPxAtLeast(20.f);
        break;
      case Mode::kAtLeastSmall:
        para_style.SetLineHeightInPxAtLeast(1.f);
        break;
      case Mode::kPercentLarge:
        para_style.SetLineHeightInPercent(1.5f);
        break;
      case Mode::kPercentSmall:
        para_style.SetLineHeightInPercent(0.5f);
        break;
    }
    para->SetParagraphStyle(&para_style);
    para->AddTextRun(&style, "ab");
    auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
    layout.Layout(para.get(), region.get(), context);
    return std::make_pair(std::move(para), std::move(region));
  };

  auto [para_default, region_default] = layout_helper(Mode::kDefault);
  ASSERT_EQ(region_default->GetLineCount(), 1u);
  auto* line_default = region_default->GetLine(0);
  ASSERT_NE(line_default, nullptr);

  float rect_default_02[4]{};
  float rect_default_11[4]{};
  line_default->GetTightBoundingRectByCharRange(rect_default_02, 0, 2);
  line_default->GetTightBoundingRectByCharRange(rect_default_11, 1, 1);

  const Mode modes[] = {
      Mode::kExactLarge,   Mode::kExactSmall,   Mode::kAtLeastLarge,
      Mode::kAtLeastSmall, Mode::kPercentLarge, Mode::kPercentSmall,
  };
  for (auto mode : modes) {
    auto [para, region] = layout_helper(mode);
    ASSERT_EQ(region->GetLineCount(), 1u);
    auto* line = region->GetLine(0);
    ASSERT_NE(line, nullptr);

    float rect_02[4]{};
    float rect_11[4]{};
    line->GetTightBoundingRectByCharRange(rect_02, 0, 2);
    line->GetTightBoundingRectByCharRange(rect_11, 1, 1);
    for (int i = 0; i < 4; ++i) {
      EXPECT_FLOAT_EQ(rect_default_02[i], rect_02[i]);
      EXPECT_FLOAT_EQ(rect_default_11[i], rect_11[i]);
    }
  }
}

TEST_F(TextLayoutTest,
       TextLine_GetTightBoundingRectByCharRange_DominantBaselineTop) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style style;
  style.SetTextSize(2.f);
  para_style.SetDefaultStyle(style);
  para_style.SetDominantBaseline(DominantBaseline::kTop);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&style, "ab");
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);
  EXPECT_FLOAT_EQ(line->GetLineBaseLine(), line->GetLineTop());

  float rect[4]{};
  line->GetTightBoundingRectByCharRange(rect, 0, 2);
  EXPECT_FLOAT_EQ(rect[0], 0.f);
  EXPECT_FLOAT_EQ(rect[1], 0.f);
  EXPECT_FLOAT_EQ(rect[2], 4.f);
  EXPECT_FLOAT_EQ(rect[3], 2.f);
}

TEST_F(TextLayoutTest,
       TextLine_GetTightBoundingRectByCharRange_MixedFontSizes_MiddleBaseline) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style large;
  large.SetTextSize(10.f);
  ttoffice::tttext::Style small;
  small.SetTextSize(5.f);
  para_style.SetDefaultStyle(large);
  para_style.SetDominantBaseline(DominantBaseline::kMiddle);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&large, "A");
  para->AddTextRun(&small, "B");
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);

  float rect_large[4]{};
  line->GetTightBoundingRectByCharRange(rect_large, 0, 1);
  EXPECT_FLOAT_EQ(rect_large[0], 0.f);
  EXPECT_FLOAT_EQ(rect_large[1], -5.f);
  EXPECT_FLOAT_EQ(rect_large[2], 10.f);
  EXPECT_FLOAT_EQ(rect_large[3], 5.f);

  float rect_small[4]{};
  line->GetTightBoundingRectByCharRange(rect_small, 1, 2);
  EXPECT_FLOAT_EQ(rect_small[0], 10.f);
  EXPECT_FLOAT_EQ(rect_small[1], -2.5f);
  EXPECT_FLOAT_EQ(rect_small[2], 15.f);
  EXPECT_FLOAT_EQ(rect_small[3], 2.5f);
}

TEST_F(TextLayoutTest,
       TextLine_GetTightBoundingRectByCharRange_MixedFontSizes_TopBaseline) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style large;
  large.SetTextSize(10.f);
  ttoffice::tttext::Style small;
  small.SetTextSize(5.f);
  para_style.SetDefaultStyle(large);
  para_style.SetDominantBaseline(DominantBaseline::kTop);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&large, "A");
  para->AddTextRun(&small, "B");
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);

  float rect_large[4]{};
  line->GetTightBoundingRectByCharRange(rect_large, 0, 1);
  EXPECT_FLOAT_EQ(rect_large[0], 0.f);
  EXPECT_FLOAT_EQ(rect_large[1], 0.f);
  EXPECT_FLOAT_EQ(rect_large[2], 10.f);
  EXPECT_FLOAT_EQ(rect_large[3], 10.f);

  float rect_small[4]{};
  line->GetTightBoundingRectByCharRange(rect_small, 1, 2);
  EXPECT_FLOAT_EQ(rect_small[0], 10.f);
  EXPECT_FLOAT_EQ(rect_small[1], 0.f);
  EXPECT_FLOAT_EQ(rect_small[2], 15.f);
  EXPECT_FLOAT_EQ(rect_small[3], 5.f);
}

TEST_F(
    TextLayoutTest,
    TextLine_GetTightBoundingRectByCharRange_MixedFontSizes_AlphabeticBaseline) {
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto para = std::make_unique<ParagraphImpl>();
  ParagraphStyle para_style;
  ttoffice::tttext::Style large;
  large.SetTextSize(10.f);
  ttoffice::tttext::Style small;
  small.SetTextSize(5.f);
  para_style.SetDefaultStyle(large);
  para_style.SetDominantBaseline(DominantBaseline::kAlphabetic);
  para->SetParagraphStyle(&para_style);
  para->AddTextRun(&large, "A");
  para->AddTextRun(&small, "B");
  auto region = std::make_unique<LayoutRegion>(100.f, 50.f);
  layout.Layout(para.get(), region.get(), context);

  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  ASSERT_NE(line, nullptr);

  float rect_large[4]{};
  line->GetTightBoundingRectByCharRange(rect_large, 0, 1);
  EXPECT_FLOAT_EQ(rect_large[0], 0.f);
  EXPECT_FLOAT_EQ(rect_large[1], -7.5f);
  EXPECT_FLOAT_EQ(rect_large[2], 10.f);
  EXPECT_FLOAT_EQ(rect_large[3], 2.5f);

  float rect_small[4]{};
  line->GetTightBoundingRectByCharRange(rect_small, 1, 2);
  EXPECT_FLOAT_EQ(rect_small[0], 10.f);
  EXPECT_FLOAT_EQ(rect_small[1], -3.75f);
  EXPECT_FLOAT_EQ(rect_small[2], 15.f);
  EXPECT_FLOAT_EQ(rect_small[3], 1.25f);
}

TEST_F(TextLayoutTest, InlineObjectWithBaselineOffset) {
  const float page_width = 100.0f;
  const float page_height = 100.0f;
  const float width = 20.0f;
  const float ascent = -15.0f;
  const float descent = 5.0f;
  const float baseline_offset = 10.0f;

  auto layout_helper = [this, width, ascent, descent, baseline_offset,
                        page_width, page_height]() {
    auto para = std::make_unique<ParagraphImpl>();
    ttoffice::tttext::Style style;
    style.SetBaselineOffset(baseline_offset);

    auto inline_obj =
        std::make_shared<MockInlineObject>(width, ascent, descent);
    para->AddShapeRun(style, MakeTestRunDelegate(inline_obj), true, false, 0);

    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    auto region = std::make_unique<LayoutRegion>(page_width, page_height);
    layout.Layout(para.get(), region.get(), context);

    return std::make_pair(std::move(para), std::move(region));
  };

  auto [para, region] = layout_helper();
  ASSERT_EQ(region->GetLineCount(), 1u);
  auto* line = region->GetLine(0);
  auto baseline = line->GetLineBaseLine();

  float rect[4];
  line->GetCharBoundingRect(rect, 0);

  // rect: [left, top, width, height]
  EXPECT_FLOAT_EQ(rect[2], width);
  EXPECT_FLOAT_EQ(rect[3], descent - ascent);

  EXPECT_FLOAT_EQ(rect[1] - baseline, baseline_offset + ascent);
}

TEST_F(TextLayoutTest, PunctuationCompressionModesAndFallback) {
  struct TestCase {
    const char* text;
    PunctuationCompressOption options;
    std::vector<PunctuationCompressConfig> configs;
    float layout_width;
    float expected_width;
  };
  const std::vector<TestCase> cases{
      {u8"A，B",
       PunctuationCompressOption::kAll,
       {{U'，', PunctuationType::kCenter, 0.5f, 0.f, 0.f}},
       25.f,
       25.f},
      {u8"（AB）",
       PunctuationCompressOption::kLineEdge,
       {{U'（', PunctuationType::kOpen, 0.25f, 0.5f, 0.f},
        {U'）', PunctuationType::kClose, 0.25f, 0.5f, 0.f}},
       40.f,
       30.f},
      {u8"A）（B",
       PunctuationCompressOption::kAdjacent,
       {{U'（', PunctuationType::kOpen, 0.f, 0.f, 0.5f},
        {U'）', PunctuationType::kClose, 0.f, 0.f, 0.5f}},
       40.f,
       30.f},
      {u8"（A",
       PunctuationCompressOption::kLineEdge,
       {{U'（', PunctuationType::kOpen, 0.25f, 0.f, 0.f}},
       17.5f,
       17.5f},
      {"A",
       PunctuationCompressOption::kAll,
       {{U'A', PunctuationType::kNone, 0.5f, 0.f, 0.f}},
       10.f,
       10.f},
  };

  for (const auto& test : cases) {
    SCOPED_TRACE(test.text);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& paragraph_style = paragraph.GetParagraphStyle();
    paragraph_style.SetPunctuationCompressOptions(test.options);
    for (const auto& config : test.configs) {
      paragraph_style.UpdatePunctuationCompressConfig(config);
    }
    paragraph.AddTextRun(&text_style, test.text);

    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(test.layout_width, 100.f);
    layout.Layout(&paragraph, &region, context);

    ASSERT_EQ(region.GetLineCount(), 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), paragraph.GetCharCount());
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), test.expected_width);
  }
}

TEST_F(TextLayoutTest, PunctuationCompressionDoesNotReuseAdjacentKerning) {
  class PunctuationTypeface : public FixedMetricsTypefaceHelper {
   public:
    PunctuationTypeface() { BindProvider<PunctuationTypeface>(); }
    void GetWidthBounds(float* rect, GlyphID glyphs[], uint32_t count,
                        float size) {
      ASSERT_EQ(count, 1u);
      rect[0] = (glyphs[0] == U'、' ? 0.125f : 0.375f) * size;
      rect[1] = -0.75f * size;
      rect[2] = (glyphs[0] == U'、' ? 0.375f : 0.65f) * size;
      rect[3] = 0.25f * size;
    }
  };
  for (const auto option :
       {PunctuationCompressOption::kNone, PunctuationCompressOption::kAll,
        PunctuationCompressOption::kAdjacent,
        PunctuationCompressOption::kLineEdge}) {
    SCOPED_TRACE(static_cast<int>(option));
    auto typeface = std::make_shared<PunctuationTypeface>();
    auto shaper = CreateFixedSizeMockShaper(typeface);
    ON_CALL(*shaper, OnShapeText(_, _))
        .WillByDefault(
            Invoke([typeface](const ShapeKey& key, ShapeResult* result) {
              TestShapingResultReader reader(key.text_.size());
              for (size_t i = 0; i < key.text_.size(); ++i) {
                const auto ch = key.text_[i];
                reader.glyphs_[i] = static_cast<GlyphID>(ch);
                float advance = ch == U'、' || ch == U'〔' ? 30.f : 40.f;
                // Match the font's pair adjustment: 、 loses 20 before 〔.
                if (ch == U'、' && i + 1 < key.text_.size() &&
                    key.text_[i + 1] == U'〔') {
                  advance -= 20.f;
                }
                reader.advances_[i] = {advance, 0};
              }
              reader.font_ = typeface;
              reader.font_size_ = key.style_.GetFontSize();
              result->AppendPlatformShapingResult(reader);
            }));

    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(40.f);
    auto& style = paragraph.GetParagraphStyle();
    style.SetPunctuationCompressOptions(option);
    style.UpdatePunctuationCompressConfig(
        {U'、', PunctuationType::kClose, 1.f, 1.f, 1.f});
    style.UpdatePunctuationCompressConfig(
        {U'〔', PunctuationType::kOpen, 1.f, 1.f, 1.f});
    paragraph.AddTextRun(&text_style, u8"甲、〔乙");
    TextLayout layout(std::move(shaper));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(200.f, 100.f);
    layout.Layout(&paragraph, &region, context);

    ASSERT_EQ(region.GetLineCount(), 1u);
    auto* line = region.GetLine(0);
    float comma[4], bracket[4];
    line->GetCharBoundingRect(comma, 1);
    line->GetCharBoundingRect(bracket, 2);
    const bool disabled = option == PunctuationCompressOption::kNone;
    const bool edge_only = option == PunctuationCompressOption::kLineEdge;
    EXPECT_FLOAT_EQ(comma[2], disabled ? 10.f : edge_only ? 30.f : 15.f);
    EXPECT_FLOAT_EQ(bracket[2], disabled || edge_only ? 30.f : 15.f);
    EXPECT_FLOAT_EQ(line->GetLineRight(), disabled    ? 120.f
                                          : edge_only ? 140.f
                                                      : 110.f);
  }
}

TEST_F(TextLayoutTest, PunctuationCompressionRespectsInkBounds) {
  struct TestCase {
    float left;
    float right;
    float open_width;
    float close_width;
    float center_width;
  };
  for (const auto test : {TestCase{3.f, 7.f, 7.f, 7.f, 4.f},
                          {1.f, 7.f, 9.f, 7.f, 8.f},
                          {3.f, 9.f, 7.f, 9.f, 8.f},
                          {0.f, 10.f, 10.f, 10.f, 10.f},
                          {-1.f, 11.f, 10.f, 10.f, 10.f}}) {
    for (const auto type : {PunctuationType::kOpen, PunctuationType::kClose,
                            PunctuationType::kCenter}) {
      for (const auto ratio : {0.1f, 1.f}) {
        SCOPED_TRACE(static_cast<int>(type));
        SCOPED_TRACE(test.left);
        SCOPED_TRACE(test.right);
        SCOPED_TRACE(ratio);
        auto typeface = CreateFixedSizeMockTypeface();
        EXPECT_CALL(*static_cast<MockTypefaceHelper*>(typeface.get()),
                    GetWidthBound(_, _, 10.f))
            .Times(1)
            .WillOnce(Invoke([test](float* ltwh, GlyphID, float) {
              ltwh[0] = test.left;
              ltwh[1] = -7.5f;
              ltwh[2] = test.right - test.left;
              ltwh[3] = 10.f;
            }));
        ParagraphImpl paragraph;
        ttoffice::tttext::Style text_style;
        text_style.SetTextSize(10.f);
        auto& style = paragraph.GetParagraphStyle();
        style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
        style.UpdatePunctuationCompressConfig({U'，', type, ratio, 0.f, 0.f});
        paragraph.AddTextRun(&text_style, u8"，");
        auto& layout = KeepLayout(CreateFixedSizeMockShaper(typeface));
        textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
        LayoutRegion region(10.f, 100.f);
        layout.Layout(&paragraph, &region, context);

        const auto min_width = type == PunctuationType::kOpen ? test.open_width
                               : type == PunctuationType::kClose
                                   ? test.close_width
                                   : test.center_width;
        ASSERT_EQ(region.GetLineCount(), 1u);
        EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(),
                        std::max(10.f * (1.f - ratio), min_width));
        EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(typeface.get()));
      }
    }
  }
}

TEST_F(TextLayoutTest, PunctuationInkBoundsAreSharedAcrossRunsAndLayouts) {
  auto typeface = CreateFixedSizeMockTypeface();
  auto* mock_typeface = static_cast<MockTypefaceHelper*>(typeface.get());
  EXPECT_CALL(*mock_typeface, GetWidthBound(_, _, 10.f))
      .Times(1)
      .WillRepeatedly(Invoke([](float* ltwh, GlyphID, float) {
        ltwh[0] = 3.f;
        ltwh[1] = -7.5f;
        ltwh[2] = 4.f;
        ltwh[3] = 10.f;
      }));
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.AllowBreakAroundPunctuation(true);
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
  style.UpdatePunctuationCompressConfig(
      {U'，', PunctuationType::kCenter, 1.f, 0.f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A，，B");
  auto shaper = CreateFixedSizeMockShaper(typeface);
  auto* mock_shaper = shaper.get();
  TextLayout layout(std::move(shaper));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(28.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 1u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 4u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 28.f);
  ASSERT_TRUE(testing::Mock::VerifyAndClearExpectations(mock_typeface));
  EXPECT_CALL(*mock_typeface, GetWidthBound(_, _, _)).Times(0);

  textra_text_context_t repeat_context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion repeat_region(40.f, 100.f);
  layout.Layout(&paragraph, &repeat_region, repeat_context);
  ASSERT_EQ(repeat_region.GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(repeat_region.GetLine(0)->GetLineRight(), 28.f);

  ParagraphImpl next_paragraph;
  next_paragraph.SetParagraphStyle(&style);
  next_paragraph.AddTextRun(&text_style, u8"，，");
  textra_text_context_t next_context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion next_region(40.f, 100.f);
  layout.Layout(&next_paragraph, &next_region, next_context);
  ASSERT_EQ(next_region.GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(next_region.GetLine(0)->GetLineRight(), 8.f);

  // A new shaping result may select a different fallback font.
  auto next_typeface = CreateFixedSizeMockTypeface();
  EXPECT_CALL(*static_cast<MockTypefaceHelper*>(next_typeface.get()),
              GetWidthBound(_, _, 10.f))
      .Times(1)
      .WillRepeatedly(Invoke([](float* ltwh, GlyphID, float) {
        ltwh[0] = 1.f;
        ltwh[1] = -7.5f;
        ltwh[2] = 8.f;
        ltwh[3] = 10.f;
      }));
  ON_CALL(*mock_shaper, OnShapeText(_, _))
      .WillByDefault(
          Invoke([next_typeface](const ShapeKey& key, ShapeResult* result) {
            TestShapingResultReader reader(key.text_.size());
            for (auto index = 0u; index < key.text_.size(); ++index) {
              reader.glyphs_[index] = static_cast<GlyphID>(key.text_[index]);
              reader.advances_[index] = {10.f, 0.f};
            }
            reader.font_ = next_typeface;
            reader.font_size_ = key.style_.GetFontSize();
            result->AppendPlatformShapingResult(reader);
          }));
  textra_text_context_t second_context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  textra_text_context_set_feature(&second_context,
                                  TEXTRA_FEATURE_DISABLE_SHAPE_CACHE, true);
  LayoutRegion second_region(40.f, 100.f);
  layout.Layout(&paragraph, &second_region, second_context);
  ASSERT_EQ(second_region.GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(second_region.GetLine(0)->GetLineRight(), 36.f);
  EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(next_typeface.get()));
}

TEST_F(TextLayoutTest, PunctuationInkBoundsCacheSeparatesCharacters) {
  auto typeface = CreateFixedSizeMockTypeface();
  EXPECT_CALL(*static_cast<MockTypefaceHelper*>(typeface.get()),
              GetWidthBound(_, _, 10.f))
      .Times(2)
      .WillRepeatedly(Invoke([](float* ltwh, GlyphID glyph, float) {
        ltwh[0] = glyph == U'，' ? 3.f : 2.f;
        ltwh[1] = -7.5f;
        ltwh[2] = glyph == U'，' ? 4.f : 6.f;
        ltwh[3] = 10.f;
      }));
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
  for (const auto unicode : {U'，', U'。'}) {
    style.UpdatePunctuationCompressConfig(
        {unicode, PunctuationType::kCenter, 1.f, 0.f, 0.f});
  }
  paragraph.AddTextRun(&text_style, u8"，。，。");
  auto& layout = KeepLayout(CreateFixedSizeMockShaper(typeface));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(40.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 20.f);
  EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(typeface.get()));
}

TEST_F(TextLayoutTest, PunctuationInkBoundsAreSharedByGlyphAcrossCharacters) {
  auto typeface = CreateFixedSizeMockTypeface();
  auto* mock_typeface = static_cast<MockTypefaceHelper*>(typeface.get());
  EXPECT_CALL(*mock_typeface, GetWidthBound(_, _, _)).Times(0);
  EXPECT_CALL(*mock_typeface, GetWidthBounds(_, Pointee(1), 1u, 10.f))
      .Times(1)
      .WillOnce(Invoke([](float* ltrb, GlyphID[], uint32_t, float) {
        ltrb[0] = 3.f;
        ltrb[1] = -7.5f;
        ltrb[2] = 7.f;
        ltrb[3] = 2.5f;
      }));
  auto shaper = CreateFixedSizeMockShaper(typeface);
  ON_CALL(*shaper, OnShapeText(_, _))
      .WillByDefault(
          Invoke([typeface](const ShapeKey& key, ShapeResult* result) {
            TestShapingResultReader reader(key.text_.size());
            for (auto index = 0u; index < key.text_.size(); ++index) {
              reader.glyphs_[index] = 1;
              reader.advances_[index] = {10.f, 0.f};
            }
            reader.font_ = typeface;
            reader.font_size_ = key.style_.GetFontSize();
            result->AppendPlatformShapingResult(reader);
          }));
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
  for (const auto unicode : {U'，', U'。'}) {
    style.UpdatePunctuationCompressConfig(
        {unicode, PunctuationType::kCenter, 1.f, 0.f, 0.f});
  }
  paragraph.AddTextRun(&text_style, u8"，。，。");
  TextLayout layout(std::move(shaper));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(40.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 1u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 16.f);
  EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(mock_typeface));
}

TEST_F(TextLayoutTest, LineEndPunctuationCannotFitByCompressingInk) {
  auto typeface = CreateFixedSizeMockTypeface();
  EXPECT_CALL(*static_cast<MockTypefaceHelper*>(typeface.get()),
              GetWidthBound(_, _, 10.f))
      .Times(1)
      .WillOnce(Invoke([](float* ltwh, GlyphID, float) {
        ltwh[0] = 1.f;
        ltwh[1] = -7.5f;
        ltwh[2] = 7.f;
        ltwh[3] = 10.f;
      }));
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.AllowBreakAroundPunctuation(true);
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
  style.UpdatePunctuationCompressConfig(
      {U'）', PunctuationType::kClose, 0.f, 1.f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A）");
  auto& layout = KeepLayout(CreateFixedSizeMockShaper(typeface));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(15.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 2u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 1u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 10.f);
  EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineRight(), 8.f);
}

TEST_F(TextLayoutTest, PunctuationCompressionBoundsRespectTextSizeAndSkew) {
  struct TestCase {
    float scale;
    float skew;
    float expected_width;
  };
  auto typeface = CreateFixedSizeMockTypeface();
  for (const auto font_size : {10.f, 20.f}) {
    EXPECT_CALL(*static_cast<MockTypefaceHelper*>(typeface.get()),
                GetWidthBound(_, _, font_size))
        .Times(1)
        .WillOnce(Invoke([](float* ltwh, GlyphID, float size) {
          ltwh[0] = 0.3f * size;
          ltwh[1] = -0.75f * size;
          ltwh[2] = 0.4f * size;
          ltwh[3] = size;
        }));
  }
  for (const auto test : {TestCase{1.f, 0.f, 4.f},
                          {2.f, 0.f, 8.f},
                          {1.f, 0.2f, 8.5f},
                          {1.f, -0.2f, 8.5f}}) {
    SCOPED_TRACE(test.scale);
    SCOPED_TRACE(test.skew);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    text_style.SetTextScale(test.scale);
    text_style.SetTextSkew(test.skew);
    auto& style = paragraph.GetParagraphStyle();
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
    style.UpdatePunctuationCompressConfig(
        {U'，', PunctuationType::kCenter, 1.f, 0.f, 0.f});
    paragraph.AddTextRun(&text_style, u8"，");
    auto& layout = KeepLayout(CreateFixedSizeMockShaper(typeface));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(30.f, 100.f);
    layout.Layout(&paragraph, &region, context);

    ASSERT_EQ(region.GetLineCount(), 1u);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), test.expected_width);
  }
  EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(typeface.get()));
}

TEST_F(TextLayoutTest,
       AdjacentPunctuationCompressionIsIndependentOfLineBreaks) {
  for (const auto layout_width : {10.f, 20.f}) {
    SCOPED_TRACE(layout_width);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& paragraph_style = paragraph.GetParagraphStyle();
    paragraph_style.AllowBreakAroundPunctuation(true);
    paragraph_style.SetPunctuationCompressOptions(
        PunctuationCompressOption::kAdjacent);
    paragraph_style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.f, 0.25f});
    paragraph_style.UpdatePunctuationCompressConfig(
        {U'（', PunctuationType::kOpen, 0.f, 0.f, 0.25f});
    paragraph.AddTextRun(&text_style, u8"）（");

    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(layout_width, 100.f);
    layout.Layout(&paragraph, &region, context);

    const auto expected_lines = layout_width == 10.f ? 2u : 1u;
    ASSERT_EQ(region.GetLineCount(), expected_lines);
    for (auto index = 0u; index < expected_lines; ++index) {
      EXPECT_EQ(region.GetLine(index)->GetCharCount(), 2u / expected_lines);
      EXPECT_FLOAT_EQ(region.GetLine(index)->GetLineRight(),
                      expected_lines == 2u ? 7.5f : 15.f);
    }
  }
}

TEST_F(TextLayoutTest, LineEndCompressionDoesNotPullFollowingText) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& paragraph_style = paragraph.GetParagraphStyle();
  paragraph_style.AllowBreakAroundPunctuation(true);
  paragraph_style.SetPunctuationCompressOptions(
      PunctuationCompressOption::kLineEdge);
  paragraph_style.UpdatePunctuationCompressConfig(
      {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A）B");

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(25.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 2u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 2u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 15.f);
  EXPECT_EQ(region.GetLine(1)->GetCharCount(), 1u);
}

TEST_F(TextLayoutTest, LineEndCompressionAppendsNextPunctuationIfItFits) {
  for (const auto width : {14.f, 15.f, 25.f}) {
    SCOPED_TRACE(width);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.AllowBreakAroundPunctuation(true);
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
    paragraph.AddTextRun(&text_style, u8"A）B");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(width, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), width < 15.f ? 3u : 2u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), width < 15.f ? 1u : 2u);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(),
                    width < 15.f ? 10.f : 15.f);
  }
}

TEST_F(TextLayoutTest, AppendedPunctuationRecomputesFormerLineEndCompression) {
  for (const auto width : {20.f, 25.f}) {
    SCOPED_TRACE(width);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.AllowBreakAroundPunctuation(true);
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.75f, 0.f});
    paragraph.AddTextRun(&text_style, u8"A））B");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(width, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 2u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), width == 20.f ? 2u : 3u);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(),
                    width == 20.f ? 12.5f : 22.5f);
  }
}

TEST_F(TextLayoutTest, LineEndCompressionDoesNotAppendAcrossHardBreak) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
  style.UpdatePunctuationCompressConfig(
      {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A\n）");
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(25.f, 100.f);
  layout.Layout(&paragraph, &region, context);
  ASSERT_EQ(region.GetLineCount(), 2u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 2u);
  EXPECT_EQ(region.GetLine(1)->GetCharCount(), 1u);
}

TEST_F(TextLayoutTest, CompressionPostProcessFillsReleasedLineSpace) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& paragraph_style = paragraph.GetParagraphStyle();
  paragraph_style.AllowBreakAroundPunctuation(true);
  paragraph_style.SetPunctuationCompressOptions(
      PunctuationCompressOption::kAll);
  paragraph_style.UpdatePunctuationCompressConfig(
      {U'，', PunctuationType::kCenter, 0.5f, 0.f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A，B");

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(25.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 1u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 3u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 25.f);
}

TEST_F(TextLayoutTest, CompressionPostProcessRelayoutsNewPunctuation) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& paragraph_style = paragraph.GetParagraphStyle();
  paragraph_style.AllowBreakAroundPunctuation(true);
  paragraph_style.SetPunctuationCompressOptions(
      PunctuationCompressOption::kAll);
  paragraph_style.UpdatePunctuationCompressConfig(
      {U'，', PunctuationType::kCenter, 0.75f, 0.f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A，，B");

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(25.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 1u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 4u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 25.f);
}

TEST_F(TextLayoutTest, PunctuationCompressionIsRecomputedForEachLayout) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& paragraph_style = paragraph.GetParagraphStyle();
  paragraph_style.AllowBreakAroundPunctuation(true);
  paragraph_style.SetPunctuationCompressOptions(
      PunctuationCompressOption::kAll);
  paragraph_style.UpdatePunctuationCompressConfig(
      {U'，', PunctuationType::kCenter, 0.5f, 0.f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A，B");

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t first_context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion first_region(25.f, 100.f);
  layout.Layout(&paragraph, &first_region, first_context);
  ASSERT_EQ(first_region.GetLineCount(), 1u);

  textra_text_context_t second_context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion second_region(20.f, 100.f);
  layout.Layout(&paragraph, &second_region, second_context);

  ASSERT_EQ(second_region.GetLineCount(), 2u);
  EXPECT_EQ(second_region.GetLine(0)->GetCharCount(), 2u);
  EXPECT_FLOAT_EQ(second_region.GetLine(0)->GetLineRight(), 15.f);
}

TEST_F(TextLayoutTest,
       PunctuationBoundaryEmptyParagraphAndDisabledCompression) {
  for (const auto* text : {"", u8"（A）"}) {
    SCOPED_TRACE(text);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kNone);
    style.UpdatePunctuationCompressConfig(
        {U'（', PunctuationType::kOpen, 0.5f, 0.5f, 0.5f});
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.5f, 0.5f, 0.5f});
    paragraph.AddTextRun(&text_style, text);
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(30.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    // FormatRunList represents an empty paragraph with a newline.
    ASSERT_EQ(region.GetLineCount(), 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), text[0] == '\0' ? 1u : 3u);
    if (text[0] != '\0') {
      EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 30.f);
    }
  }
}

TEST_F(TextLayoutTest, PunctuationBoundarySingleCharacterAndRatioExtremes) {
  struct CharacterCase {
    const char* text;
    char32_t unicode;
    PunctuationType type;
  };
  for (const auto& item :
       {CharacterCase{u8"（", U'（', PunctuationType::kOpen},
        CharacterCase{u8"）", U'）', PunctuationType::kClose},
        CharacterCase{u8"，", U'，', PunctuationType::kCenter}}) {
    for (const auto ratio : {0.f, 0.5f, 1.f}) {
      SCOPED_TRACE(item.text);
      SCOPED_TRACE(ratio);
      ParagraphImpl paragraph;
      ttoffice::tttext::Style text_style;
      text_style.SetTextSize(10.f);
      auto& style = paragraph.GetParagraphStyle();
      style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
      style.UpdatePunctuationCompressConfig(
          {item.unicode, item.type, ratio, 0.f, 0.f});
      paragraph.AddTextRun(&text_style, item.text);
      auto& layout = KeepLayout(GetFixedSizeMockShaper());
      textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
      LayoutRegion region(10.f, 100.f);
      layout.Layout(&paragraph, &region, context);
      ASSERT_EQ(region.GetLineCount(), 1u);
      EXPECT_EQ(region.GetLine(0)->GetCharCount(), 1u);
      const auto expected_width = 10.f * (1.f - std::min(ratio, 0.9f));
      EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), expected_width);
      float rect[4];
      region.GetLine(0)->GetCharBoundingRect(rect, 0);
      EXPECT_FLOAT_EQ(rect[2], expected_width);
    }
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryLineEndExactFit) {
  // The gap is larger than the layout epsilon, so all three cases are distinct.
  for (const auto width : {14.999f, 15.f, 15.001f}) {
    SCOPED_TRACE(width);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.AllowBreakAroundPunctuation(true);
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
    paragraph.AddTextRun(&text_style, u8"A）");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(width, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), width < 15.f ? 2u : 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), width < 15.f ? 1u : 2u);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(),
                    width < 15.f ? 10.f : 15.f);
    if (width < 15.f) {
      EXPECT_EQ(region.GetLine(1)->GetCharCount(), 1u);
      EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineRight(), 5.f);
    }
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryAdjacentCompressionBeforeLineEnd) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.AllowBreakAroundPunctuation(true);
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kAdjacent |
                                      PunctuationCompressOption::kLineEdge);
  style.UpdatePunctuationCompressConfig(
      {U'）', PunctuationType::kClose, 0.f, 0.25f, 0.75f});
  paragraph.AddTextRun(&text_style, u8"A））B");
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(25.f, 100.f);
  layout.Layout(&paragraph, &region, context);
  ASSERT_EQ(region.GetLineCount(), 2u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 3u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 20.f);
  EXPECT_EQ(region.GetLine(1)->GetCharCount(), 1u);
  EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineRight(), 10.f);
}

TEST_F(TextLayoutTest, PunctuationBoundaryRulePriorityAndRatioFallback) {
  for (const auto use_fallback : {false, true}) {
    SCOPED_TRACE(use_fallback);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll |
                                        PunctuationCompressOption::kAdjacent |
                                        PunctuationCompressOption::kLineEdge);
    const auto edge_ratio = use_fallback ? 0.f : 0.5f;
    const auto adjacent_ratio = use_fallback ? 0.f : 0.25f;
    style.UpdatePunctuationCompressConfig(
        {U'（', PunctuationType::kOpen, 0.125f, edge_ratio, adjacent_ratio});
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.125f, edge_ratio, adjacent_ratio});
    paragraph.AddTextRun(&text_style, u8"（）（）");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(40.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 1u);
    auto* line = region.GetLine(0);
    EXPECT_EQ(line->GetCharCount(), 4u);
    EXPECT_FLOAT_EQ(line->GetLineRight(), use_fallback ? 35.f : 25.f);
    for (auto index = 0u; index < 4u; ++index) {
      float rect[4];
      line->GetCharBoundingRect(rect, index);
      EXPECT_FLOAT_EQ(rect[2], use_fallback
                                   ? 8.75f
                                   : (index == 0 || index == 3 ? 5.f : 7.5f));
    }
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryOrdinaryCharactersSeparateNeighbors) {
  struct TestCase {
    const char* text;
    uint32_t count;
    float width;
  };
  for (const auto& item :
       {TestCase{u8"）（", 2u, 15.f}, TestCase{u8"）A（", 3u, 30.f},
        TestCase{u8"） （", 3u, 30.f}, TestCase{u8"（）（", 3u, 25.f}}) {
    SCOPED_TRACE(item.text);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kAdjacent);
    style.UpdatePunctuationCompressConfig(
        {U'（', PunctuationType::kOpen, 0.f, 0.f, 0.25f});
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.f, 0.25f});
    paragraph.AddTextRun(&text_style, item.text);
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(40.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), item.count);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), item.width);
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryHardBreakVariants) {
  for (const auto* text : {u8"A\n）", u8"A\r）", u8"A\r\n）"}) {
    SCOPED_TRACE(text);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
    paragraph.AddTextRun(&text_style, text);
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(50.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 2u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), paragraph.GetCharCount() - 1);
    EXPECT_EQ(region.GetLine(1)->GetCharCount(), 1u);
    EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineRight(), 5.f);
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryAppendedRunUpdatesLineHeight) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style small;
  small.SetTextSize(10.f);
  ttoffice::tttext::Style large;
  large.SetTextSize(20.f);
  auto& style = paragraph.GetParagraphStyle();
  style.AllowBreakAroundPunctuation(true);
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
  style.UpdatePunctuationCompressConfig(
      {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
  paragraph.AddTextRun(&small, "A");
  paragraph.AddTextRun(&large, u8"）");
  paragraph.AddTextRun(&small, "B");
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(20.f, 100.f);
  layout.Layout(&paragraph, &region, context);
  ASSERT_EQ(region.GetLineCount(), 2u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 2u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), 20.f);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineHeight(), 20.f);
  EXPECT_EQ(region.GetLine(1)->GetCharCount(), 1u);
  EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineHeight(), 10.f);
}

TEST_F(TextLayoutTest, PunctuationBoundaryIndentAndAlignment) {
  for (const auto alignment : {ParagraphHorizontalAlignment::kLeft,
                               ParagraphHorizontalAlignment::kCenter,
                               ParagraphHorizontalAlignment::kRight}) {
    SCOPED_TRACE(static_cast<int>(alignment));
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.AllowBreakAroundPunctuation(true);
    style.SetStartIndentInPx(3.f);
    style.SetFirstLineIndentInPx(2.f);
    style.SetEndIndentInPx(5.f);
    style.SetHorizontalAlign(alignment);
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
    paragraph.AddTextRun(&text_style, u8"A）B");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(30.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 2u);
    auto* line = region.GetLine(0);
    // The first-line indent overrides the start indent: [2, 25], width 23.
    const auto expected_left =
        alignment == ParagraphHorizontalAlignment::kLeft
            ? 2.f
            : (alignment == ParagraphHorizontalAlignment::kCenter ? 6.f : 10.f);
    EXPECT_EQ(line->GetCharCount(), 2u);
    EXPECT_FLOAT_EQ(line->GetLineLeft(), expected_left);
    EXPECT_FLOAT_EQ(line->GetLineRight(), expected_left + 15.f);
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryLineEndStateResetsBetweenLayouts) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& style = paragraph.GetParagraphStyle();
  style.AllowBreakAroundPunctuation(true);
  style.SetPunctuationCompressOptions(PunctuationCompressOption::kLineEdge);
  paragraph.AddTextRun(&text_style, u8"A）B");
  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  for (const auto ratio : {0.5f, 0.75f, 0.5f}) {
    style.UpdatePunctuationCompressConfig(
        {U'）', PunctuationType::kClose, 0.f, ratio, 0.f});
    for (const auto width : {15.f, 30.f, 15.f}) {
      SCOPED_TRACE(ratio);
      SCOPED_TRACE(width);
      textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
      LayoutRegion region(width, 100.f);
      layout.Layout(&paragraph, &region, context);
      ASSERT_EQ(region.GetLineCount(), width == 30.f ? 1u : 2u);
      EXPECT_EQ(region.GetLine(0)->GetCharCount(), width == 30.f ? 3u : 2u);
      EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(),
                      width == 30.f ? 30.f : 20.f - 10.f * ratio);
    }
  }
}

TEST_F(TextLayoutTest, PunctuationBoundaryLongCascadePreservesAllCharacters) {
  for (const auto width : {25.f, 40.f}) {
    SCOPED_TRACE(width);
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(10.f);
    auto& style = paragraph.GetParagraphStyle();
    style.AllowBreakAroundPunctuation(true);
    style.SetPunctuationCompressOptions(PunctuationCompressOption::kAll);
    style.UpdatePunctuationCompressConfig(
        {U'，', PunctuationType::kCenter, 0.75f, 0.f, 0.f});
    paragraph.AddTextRun(&text_style, u8"A，，，，，，，，B");
    auto& layout = KeepLayout(GetFixedSizeMockShaper());
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(width, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), width == 25.f ? 2u : 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), width == 25.f ? 7u : 10u);
    EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineRight(), width);
    if (width == 25.f) {
      EXPECT_EQ(region.GetLine(1)->GetCharCount(), 3u);
      EXPECT_FLOAT_EQ(region.GetLine(1)->GetLineRight(), 15.f);
    }
  }
}

TEST_F(TextLayoutTest, RebuildDrawerPieceKeepsLineEndCompression) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style text_style;
  text_style.SetTextSize(10.f);
  auto& paragraph_style = paragraph.GetParagraphStyle();
  paragraph_style.SetPunctuationCompressOptions(
      PunctuationCompressOption::kLineEdge);
  paragraph_style.UpdatePunctuationCompressConfig(
      {U'）', PunctuationType::kClose, 0.f, 0.5f, 0.f});
  paragraph.AddTextRun(&text_style, u8"A）");

  auto& layout = KeepLayout(GetFixedSizeMockShaper());
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(30.f, 100.f);
  layout.Layout(&paragraph, &region, context);

  ASSERT_EQ(region.GetLineCount(), 1u);
  auto* line = region.GetLine(0);
  EXPECT_FLOAT_EQ(line->GetLineRight(), 15.f);
  line->ModifyHorizontalAlignment(ParagraphHorizontalAlignment::kJustify);
  EXPECT_FLOAT_EQ(line->GetLineRight(), 15.f);
}

TEST_F(TextLayoutTest, LineBreakerWithLittleRoundingBoundaries) {
  const LineBreakerWithLittleRounding small_breaker(165.f);
  EXPECT_FALSE(small_breaker.BreakLine(164.f));
  EXPECT_FALSE(small_breaker.BreakLine(165.f));
  EXPECT_FALSE(small_breaker.BreakLine(165.001175f));
  EXPECT_FALSE(small_breaker.BreakLine(165.0049f));
  EXPECT_TRUE(small_breaker.BreakLine(165.0051f));
  EXPECT_TRUE(small_breaker.BreakLine(165.5f));

  const LineBreakerWithLittleRounding strict_breaker(14.999f);
  EXPECT_TRUE(strict_breaker.BreakLine(15.f));

  const LineBreakerWithLittleRounding fractional_breaker(100.126f);
  EXPECT_FALSE(fractional_breaker.BreakLine(100.126f));
  EXPECT_TRUE(fractional_breaker.BreakLine(100.127f));

  const LineBreakerWithLittleRounding medium_breaker(10000.f);
  EXPECT_FALSE(medium_breaker.BreakLine(10000.04f));
  EXPECT_TRUE(medium_breaker.BreakLine(10000.06f));

  const LineBreakerWithLittleRounding large_breaker(100000.f);
  EXPECT_FALSE(large_breaker.BreakLine(100000.2f));
  EXPECT_TRUE(large_breaker.BreakLine(100000.3f));
}

TEST_F(TextLayoutTest, LineBreakerWithLittleRoundingPreventsEarlyWrap) {
  auto make_custom_advance_shaper = [this](float advance) {
    ShapeCache::GetInstance().Clear();
    auto typeface = CreateFixedSizeMockTypeface();
    auto test_fontmgr = std::make_shared<TestFontMgr>(
        std::vector<std::shared_ptr<Typeface>>{typeface});
    auto mock_shaper = std::make_unique<NiceMock<MockTTShaper>>(
        std::make_unique<FontmgrCollection>(WrapTestFontManager(test_fontmgr)));
    ON_CALL(*mock_shaper, OnShapeText(_, _))
        .WillByDefault(Invoke(
            [typeface, advance](const ShapeKey& key, ShapeResult* result) {
              const size_t char_count = key.text_.size();
              TestShapingResultReader reader(char_count);
              for (size_t i = 0; i < char_count; ++i) {
                reader.glyphs_[i] = static_cast<GlyphID>(key.text_[i]);
                reader.advances_[i] = {advance, key.style_.GetFontSize()};
              }
              reader.font_ = typeface;
              reader.font_size_ = key.style_.GetFontSize();
              result->AppendPlatformShapingResult(reader);
            }));
    return mock_shaper;
  };

  // FreeType 16.16 fixed-point drift at 15px (units_per_EM=1000): 15.0001068px.
  // 11 glyphs accumulate to 165.001175px against an exact 165px line width.
  constexpr float kDriftedAdvance = 15.0001068f;
  {
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(15.f);
    paragraph.AddTextRun(&text_style, "xx xx xx xx");
    auto& layout = KeepLayout(make_custom_advance_shaper(kDriftedAdvance));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(165.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), 11u);
  }

  // Multiple runs across styled spans must share line-level rounding rather
  // than failing against shrunk remaining width.
  {
    ParagraphImpl paragraph;
    ttoffice::tttext::Style style_a;
    style_a.SetTextSize(15.f);
    style_a.SetForegroundColor(0xFF000000u);
    ttoffice::tttext::Style style_b;
    style_b.SetTextSize(15.f);
    style_b.SetForegroundColor(0xFFFF0000u);
    paragraph.AddTextRun(&style_a, "xx xx ");
    paragraph.AddTextRun(&style_b, "xx ");
    paragraph.AddTextRun(&style_a, "xx");
    auto& layout = KeepLayout(make_custom_advance_shaper(kDriftedAdvance));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(165.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 1u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), 11u);
  }

  // Genuine overflow beyond rounding tolerance (11 * 15.001 = 165.011 > 165)
  // must still wrap.
  {
    ParagraphImpl paragraph;
    ttoffice::tttext::Style text_style;
    text_style.SetTextSize(15.f);
    paragraph.AddTextRun(&text_style, "xx xx xx xx");
    auto& layout = KeepLayout(make_custom_advance_shaper(15.001f));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    LayoutRegion region(165.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 2u);
    EXPECT_EQ(region.GetLine(0)->GetCharCount(), 9u);
    EXPECT_EQ(region.GetLine(1)->GetCharCount(), 2u);
  }
}

}  // namespace tttext
}  // namespace ttoffice
