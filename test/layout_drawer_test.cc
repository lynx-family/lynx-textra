// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/layout_drawer.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "mocks.h"
#include "src/capi/textra_text_context_internal.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/single_line_paragraph_impl.h"
#include "src/textlayout/text_layout.h"
#include "test_utils.h"

using namespace ttoffice::tttext;
using namespace ::testing;

namespace {

std::unique_ptr<LayoutRegion> LayoutVisualSplitLine(ParagraphImpl* paragraph) {
  TextLayout layout(TestUtils::CreateFixedBidiTestShaper({0, 1, 4, 5, 2, 3},
                                                         {0, 0, 1, 1, 0, 0}));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto page = std::make_unique<LayoutRegion>(100.f, 100.f);
  layout.Layout(paragraph, page.get(), context);
  return page;
}

}  // namespace

#if defined(ENABLE_SKSHAPER)
TEST(LayoutDrawer, LetterSpacingPreservesHarfBuzzCombiningMarkPosition) {
  constexpr float letter_spacing = 200.f;
  for (bool rtl : {false, true}) {
    SCOPED_TRACE(rtl);
    const auto* utf8 = rtl ? u8"\u05D0\u05B0\u05D1\u05B0" : u8"x\u0301y";
    const std::u32string_view text =
        rtl ? U"\u05D0\u05B0\u05D1\u05B0" : U"x\u0301y";
    const auto descriptor_owner =
        MakeTestFontDescriptor({rtl ? "NotoSansHebrew" : "Inter"});
    const FontDescriptor& descriptor = *descriptor_owner;
    const ShapeStyle shape_style(descriptor, 20.f);
    auto shaper = TestUtils::getRealShaper();
    const auto shaped =
        shaper->ShapeText(text.data(), text.size(), &shape_style, rtl);
    const auto glyph_count = static_cast<uint32_t>(text.size());
    ASSERT_EQ(shaped->GlyphCount(), glyph_count);
    ASSERT_FLOAT_EQ(shaped->Advances(1)[0], 0.f);
    ASSERT_NE(shaped->OffsetX(1), 0.f);

    ParagraphImpl paragraph;
    ttoffice::tttext::Style style;
    style.SetFontDescriptor(descriptor);
    style.SetTextSize(20.f);
    style.SetLetterSpacing(letter_spacing);
    paragraph.AddTextRun(&style, utf8);
    TextLayout layout(std::move(shaper));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    const auto width = shaped->MeasureWidth(0, text.size(), letter_spacing);
    LayoutRegion region(width + 1.f, 100.f);
    layout.Layout(&paragraph, &region, context);
    ASSERT_EQ(region.GetLineCount(), 1u);

    NiceMock<MockCanvasHelper> canvas;
    ON_CALL(canvas, CreatePainter()).WillByDefault(Invoke([]() {
      return TestCreatePaint();
    }));
    EXPECT_CALL(
        canvas,
        DrawGlyphs(_, glyph_count, _,
                   rtl ? TEXTRA_WRITE_DIRECTION_RTL : TEXTRA_WRITE_DIRECTION_LTR,
                   _, _, _, _, _))
        .WillOnce(Invoke([&](const textra_typeface_t*, uint32_t,
                             const uint16_t*, textra_write_direction_t, float,
                             float, float* x, float*, textra_paint_t*) {
          if (rtl) {
            const auto second_base = shaped->Advances(2)[0] + letter_spacing;
            EXPECT_FLOAT_EQ(x[0], shaped->OffsetX(3));
            EXPECT_FLOAT_EQ(x[1], shaped->OffsetX(2));
            EXPECT_FLOAT_EQ(x[2], second_base + shaped->OffsetX(1));
            EXPECT_FLOAT_EQ(x[3], second_base + shaped->OffsetX(0));
          } else {
            EXPECT_FLOAT_EQ(x[0], shaped->OffsetX(0));
            EXPECT_FLOAT_EQ(x[1], shaped->Advances(0)[0] + shaped->OffsetX(1));
            EXPECT_FLOAT_EQ(x[2], shaped->Advances(0)[0] + letter_spacing +
                                      shaped->OffsetX(2));
          }
        }));
    LayoutDrawer drawer(&canvas);
    drawer.DrawLayoutPage(&region);
  }
}
#endif

TEST(LayoutDrawer, LetterSpacingPreservesTrailingAdvanceCombiningClusters) {
  class TrailingAdvanceShaper : public TTShaper {
   public:
    TrailingAdvanceShaper(FontmgrCollection& fonts, TypefaceRef font)
        : TTShaper(fonts), font_(std::move(font)) {}

    void ProcessBidirection(const char32_t*, uint32_t length, WriteDirection,
                            uint32_t* visual_map, uint32_t* logical_map,
                            uint8_t* dir_vec) override {
      for (uint32_t index = 0; index < length; ++index) {
        visual_map[index] = index;
        logical_map[index] = index;
        dir_vec[index] = 0;
      }
    }

   private:
    void OnShapeText(const ShapeKey& key, ShapeResult* result) const override {
      TestShapingResultReader reader(4);
      for (uint32_t idx = 0; idx < 4; ++idx) {
        reader.glyphs_[idx] = static_cast<GlyphID>(idx + 1);
        reader.advances_[idx] = {(idx % 2 == 1) ? 100.f : 0.f, 0.f};
      }
      reader.font_ = font_;
      reader.font_size_ = key.style_.GetFontSize();
      result->AppendPlatformShapingResult(reader, key.style_.GetFontSize());
    }

    TypefaceRef font_;
  };

  auto typeface = std::make_shared<FixedMetricsTypefaceHelper>(0x72000000);
  FontmgrCollection fonts(WrapTestFontManager(
      std::make_shared<TestFontMgr>(std::vector<TypefaceRef>{typeface})));
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetTextSize(100.f);
  style.SetLetterSpacing(100.f);
  paragraph.AddTextRun(&style, u8"A\u0301A\u0301");
  TextLayout layout(std::make_unique<TrailingAdvanceShaper>(fonts, typeface));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(500.f, 200.f);
  layout.Layout(&paragraph, &region, context);
  ASSERT_EQ(region.GetLineCount(), 1u);

  NiceMock<MockCanvasHelper> canvas;
  ON_CALL(canvas, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));
  EXPECT_CALL(canvas,
              DrawGlyphs(_, 4u, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .WillOnce(Invoke([](const textra_typeface_t*, uint32_t, const uint16_t*,
                          textra_write_direction_t, float, float, float* x,
                          float*, textra_paint_t*) {
        EXPECT_FLOAT_EQ(x[0], 0.f);
        EXPECT_FLOAT_EQ(x[1], 0.f);
        EXPECT_FLOAT_EQ(x[2], 200.f);
        EXPECT_FLOAT_EQ(x[3], 200.f);
      }));
  LayoutDrawer drawer(&canvas);
  drawer.DrawLayoutPage(&region);
}

TEST(LayoutDrawer, LetterSpacingHandlesSingleLineNegativeAndMultiAdvance) {
  class CustomMetricsReader final : public PlatformShapingResultReader {
   public:
    CustomMetricsReader(std::vector<float> advances, std::vector<float> offsets,
                        FontRef font)
        : advances_(std::move(advances)),
          offsets_(std::move(offsets)),
          font_(std::move(font)) {}

    uint32_t GlyphCount() const override {
      return static_cast<uint32_t>(advances_.size());
    }
    uint32_t TextCount() const override { return GlyphCount(); }
    GlyphID ReadGlyphID(uint32_t idx) const override {
      return static_cast<GlyphID>(idx + 1);
    }
    float ReadAdvanceX(uint32_t idx) const override { return advances_[idx]; }
    float ReadOffsetX(uint32_t idx) const override { return offsets_[idx]; }
    uint32_t ReadIndices(uint32_t idx) const override { return idx; }
    TypefaceRef ReadFontId(uint32_t) const override { return nullptr; }
    FontRef ReadFont(uint32_t idx) const override { return font_; }

   private:
    std::vector<float> advances_;
    std::vector<float> offsets_;
    FontRef font_;
  };

  class CustomMetricsShaper final : public TTShaper {
   public:
    CustomMetricsShaper(FontmgrCollection& fonts, TypefaceRef font,
                        std::vector<float> advances, std::vector<float> offsets)
        : TTShaper(fonts),
          font_(std::move(font)),
          advances_(std::move(advances)),
          offsets_(std::move(offsets)) {}

    void ProcessBidirection(const char32_t*, uint32_t length, WriteDirection,
                            uint32_t* visual_map, uint32_t* logical_map,
                            uint8_t* dir_vec) override {
      for (uint32_t index = 0; index < length; ++index) {
        visual_map[index] = index;
        logical_map[index] = index;
        dir_vec[index] = 0;
      }
    }

    void OnShapeText(const ShapeKey& key, ShapeResult* result) const override {
      CustomMetricsReader reader(
          advances_, offsets_,
          CreateTestFontRef(font_, key.style_.GetFontSize()));
      result->AppendPlatformShapingResult(reader, key.style_.GetFontSize());
    }

   private:
    TypefaceRef font_;
    std::vector<float> advances_;
    std::vector<float> offsets_;
  };

  auto typeface = std::make_shared<FixedMetricsTypefaceHelper>(0x72000001);
  FontmgrCollection fonts(WrapTestFontManager(
      std::make_shared<TestFontMgr>(std::vector<TypefaceRef>{typeface})));
  auto draw_positions = [&](const char* utf8, float letter_spacing,
                            std::vector<float> advances,
                            std::vector<float> offsets, bool single_line) {
    ttoffice::tttext::Style style;
    style.SetTextSize(10.f);
    style.SetLetterSpacing(letter_spacing);
    TextLayout layout(std::make_unique<CustomMetricsShaper>(
        fonts, typeface, std::move(advances), std::move(offsets)));
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    std::vector<float> captured;
    NiceMock<MockCanvasHelper> canvas;
    ON_CALL(canvas, CreatePainter()).WillByDefault(Invoke([]() {
      return TestCreatePaint();
    }));
    EXPECT_CALL(canvas, DrawGlyphs(_, _, _, _, _, _, _, _, _))
        .WillOnce(Invoke([&](const textra_typeface_t*, uint32_t count,
                             const uint16_t*, textra_write_direction_t, float,
                             float, float* x, float*, textra_paint_t*) {
          captured.assign(x, x + count);
        }));
    LayoutDrawer drawer(&canvas);
    if (single_line) {
      SingleLineParagraphImpl paragraph;
      paragraph.AddTextRun(&style, utf8,
                           static_cast<uint32_t>(std::strlen(utf8)));
      EXPECT_TRUE(layout.LayoutSingleLine(&paragraph, context));
      EXPECT_TRUE(drawer.DrawSingleLine(paragraph, 0.f, 0.f));
    } else {
      ParagraphImpl paragraph;
      paragraph.AddTextRun(&style, utf8);
      LayoutRegion region(500.f, 100.f);
      layout.Layout(&paragraph, &region, context);
      drawer.DrawLayoutPage(&region);
    }
    return captured;
  };

  EXPECT_EQ(draw_positions(u8"A\u0301B", 20.f, {10.f, 0.f, 10.f},
                           {0.f, -4.f, 0.f}, true),
            (std::vector<float>{0.f, 6.f, 30.f}));
  EXPECT_EQ(draw_positions(u8"A\u0301B", -6.f, {10.f, 0.f, 10.f},
                           {0.f, -4.f, 0.f}, false),
            (std::vector<float>{0.f, 6.f, 4.f}));
  EXPECT_EQ(draw_positions(u8"\U0001F1FA\U0001F1F8", 20.f, {10.f, 10.f},
                           {0.f, 0.f}, false),
            (std::vector<float>{0.f, 30.f}));
}

TEST(LayoutDrawer, DrawTextLine) {
  // Arrange
  const char* text = "Hello World!";
  const uint32_t text_length = strlen(text);
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  para.AddTextRun(&style, text);
  TextLayout layout(TestUtils::getTestShaper());
  auto page = std::make_unique<LayoutRegion>(100.f, 100.f);
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  layout.Layout(&para, page.get(), context);

  ASSERT_GT(page->GetLineCount(), 0u);
  TextLine* text_line = page->GetLine(0);
  ASSERT_NE(text_line, nullptr);
  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));

  // Assert and Act
  EXPECT_CALL(
      canvas_helper,
      DrawGlyphs(_, text_length, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .Times(1);
  drawer.DrawTextLine(text_line, 0, text_length);
  Mock::VerifyAndClearExpectations(&canvas_helper);

  EXPECT_CALL(canvas_helper,
              DrawGlyphs(_, 1, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .Times(1);
  drawer.DrawTextLine(text_line, 0, 1);
  Mock::VerifyAndClearExpectations(&canvas_helper);
}

TEST(LayoutDrawer, DrawLayoutPage_Text) {
  // Arrange
  const float width = 100.f;
  const float height = 100.f;
  const char* text = "Hello World!";
  const uint32_t text_length = strlen(text);
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  para.AddTextRun(&style, "Hello World!");
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  std::unique_ptr<LayoutRegion> page =
      std::make_unique<LayoutRegion>(width, height);
  TextLayout layout(TestUtils::getTestShaper());
  layout.Layout(&para, page.get(), context);
  // Assert
  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  // Painters are engine-owned values; draw callbacks verify their contents.
  EXPECT_CALL(
      canvas_helper,
      DrawGlyphs(_, text_length, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .Times(1);
  // Act
  drawer.DrawLayoutPage(page.get());
}

TEST(LayoutDrawer, DrawLayoutPage_TextWithUnderline) {
  // Arrange
  const float width = 100.f;
  const float height = 100.f;
  const char* text = "Hello World!";
  const uint32_t text_length = strlen(text);
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  style.SetDecorationType(DecorationType::kUnderLine);
  style.SetDecorationStyle(LineType::kSolid);
  style.SetDecorationColor(TEXTRA_COLOR_BLACK);
  para.AddTextRun(&style, "Hello World!");
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  std::unique_ptr<LayoutRegion> page =
      std::make_unique<LayoutRegion>(width, height);
  TextLayout layout(TestUtils::getTestShaper());
  layout.Layout(&para, page.get(), context);
  // Assert
  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  EXPECT_CALL(canvas_helper, CreatePainter()).WillRepeatedly(Invoke([]() {
    return TestCreatePaint();
  }));
  EXPECT_CALL(canvas_helper, DrawLine(0, _, text_length, _, _))
      .WillOnce(Invoke([](float, float, float, float, textra_paint_t* painter) {
        EXPECT_EQ(painter->cap, TEXTRA_PAINT_CAP_ROUND);
      }));
  // Act
  drawer.DrawLayoutPage(page.get());
}

TEST(LayoutDrawer,
     DrawLayoutPage_TextWithDashedUnderlineUsesDecorationLengths) {
  // Arrange
  const float width = 100.f;
  const float height = 100.f;
  const char* text = "Hello World!";
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  style.SetDecorationType(DecorationType::kUnderLine);
  style.SetDecorationStyle(LineType::kDashed);
  style.SetDecorationColor(TEXTRA_COLOR_BLACK);
  style.SetDecorationElementLength(4.f);
  style.SetDecorationGapLength(2.f);
  style.SetDecorationSideMargin(1.f);
  para.AddTextRun(&style, text);
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  std::unique_ptr<LayoutRegion> page =
      std::make_unique<LayoutRegion>(width, height);
  TextLayout layout(TestUtils::getTestShaper());
  layout.Layout(&para, page.get(), context);
  // Assert
  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));
  EXPECT_CALL(canvas_helper, DrawLine(FloatEq(1.f), _, FloatEq(5.f), _, _))
      .Times(1);
  EXPECT_CALL(canvas_helper, DrawLine(FloatEq(7.f), _, FloatEq(11.f), _, _))
      .Times(1);
  // Act
  drawer.DrawLayoutPage(page.get());
}

TEST(LayoutDrawer, DrawLineBackgroundSplitsVisuallyDiscontinuousRange) {
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  para.AddTextRun(&style, "abcdef");

  ttoffice::tttext::Style background_style;
  background_style.SetBackgroundColor(textra_color_t(0xFF00FF00));
  para.ApplyStyleInRange(background_style, 0, 4);

  auto page = LayoutVisualSplitLine(&para);
  ASSERT_EQ(page->GetLineCount(), 1u);
  TextLine* text_line = page->GetLine(0);
  ASSERT_NE(text_line, nullptr);

  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));

  EXPECT_CALL(canvas_helper, DrawRect(FloatEq(0.f), _, FloatEq(2.f), _, _))
      .Times(1);
  EXPECT_CALL(canvas_helper, DrawRect(FloatEq(4.f), _, FloatEq(6.f), _, _))
      .Times(1);

  drawer.DrawTextLine(text_line, 0, text_line->GetCharCount());
}

TEST(LayoutDrawer, DrawLineDecorationSplitsVisuallyDiscontinuousRange) {
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  para.AddTextRun(&style, "abcdef");

  ttoffice::tttext::Style underline_style;
  underline_style.SetDecorationType(DecorationType::kUnderLine);
  underline_style.SetDecorationStyle(LineType::kSolid);
  underline_style.SetDecorationColor(TEXTRA_COLOR_BLACK);
  para.ApplyStyleInRange(underline_style, 0, 4);

  auto page = LayoutVisualSplitLine(&para);
  ASSERT_EQ(page->GetLineCount(), 1u);
  TextLine* text_line = page->GetLine(0);
  ASSERT_NE(text_line, nullptr);

  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));

  EXPECT_CALL(canvas_helper, DrawLine(FloatEq(0.f), _, FloatEq(2.f), _, _))
      .Times(1);
  EXPECT_CALL(canvas_helper, DrawLine(FloatEq(4.f), _, FloatEq(6.f), _, _))
      .Times(1);

  drawer.DrawTextLine(text_line, 0, text_line->GetCharCount());
}

TEST(LayoutDrawer, DrawTextRunPassesTextSkewToPainter) {
  // Arrange
  const char* text = "Hello";
  const uint32_t text_length = strlen(text);
  const float text_skew = -0.25f;
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  style.SetTextSkew(text_skew);
  para.AddTextRun(&style, text);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto page = std::make_unique<LayoutRegion>(100.f, 100.f);
  TextLayout layout(TestUtils::getTestShaper());
  layout.Layout(&para, page.get(), context);

  ASSERT_GT(page->GetLineCount(), 0u);
  TextLine* text_line = page->GetLine(0);
  ASSERT_NE(text_line, nullptr);

  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));

  EXPECT_CALL(
      canvas_helper,
      DrawGlyphs(_, text_length, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .WillOnce(Invoke([&](const Typeface*, uint32_t, const uint16_t*,
                           textra_write_direction_t direction, float, float,
                           float*, float*, textra_paint_t* painter) {
        EXPECT_FLOAT_EQ(painter->text_skew, text_skew);
      }));

  // Act
  drawer.DrawTextLine(text_line, 0, text_length);
}

TEST(LayoutDrawer, PunctuationCompressionOffsetsOpeningGlyph) {
  class PunctuationTypeface : public FixedMetricsTypefaceHelper {
   public:
    PunctuationTypeface() { BindProvider<PunctuationTypeface>(); }
    void GetWidthBounds(float* ltrb, GlyphID[], uint32_t, float) {
      ltrb[0] = 5.f;
      ltrb[1] = -7.5f;
      ltrb[2] = 10.f;
      ltrb[3] = 2.5f;
    }
  };
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetTextSize(10.f);
  auto& paragraph_style = paragraph.GetParagraphStyle();
  paragraph_style.SetPunctuationCompressOptions(
      PunctuationCompressOption::kLineEdge);
  paragraph_style.UpdatePunctuationCompressConfig(
      {U'（', PunctuationType::kOpen, 0.f, 0.5f, 0.f});
  paragraph.AddTextRun(&style, u8"（A");

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  textra_text_context_set_feature(&context, TEXTRA_FEATURE_DISABLE_SHAPE_CACHE,
                                  TEXTRA_TRUE);
  LayoutRegion region(20.f, 100.f);
  TextLayout layout(TestUtils::CreateFixedBidiTestShaper(
      {0, 1}, {0, 0}, std::make_shared<PunctuationTypeface>()));
  layout.Layout(&paragraph, &region, context);

  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));
  InSequence sequence;
  EXPECT_CALL(canvas_helper, DrawGlyphs(_, 1, _, TEXTRA_WRITE_DIRECTION_LTR,
                                        FloatEq(-5.f), _, _, _, _));
  EXPECT_CALL(canvas_helper, DrawGlyphs(_, 1, _, TEXTRA_WRITE_DIRECTION_LTR,
                                        FloatEq(5.f), _, _, _, _));

  drawer.DrawLayoutPage(&region);
}

TEST(LayoutDrawer, DrawTextLine_ExclusiveEndDoesNotDrawNextDecoration) {
  // Arrange
  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  para.AddTextRun(&style, "AB");

  ttoffice::tttext::Style underline_style;
  underline_style.SetDecorationType(DecorationType::kUnderLine);
  underline_style.SetDecorationStyle(LineType::kSolid);
  underline_style.SetDecorationColor(TEXTRA_COLOR_BLACK);
  para.ApplyStyleInRange(underline_style, 1, 1);

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto page = std::make_unique<LayoutRegion>(100.f, 100.f);
  TextLayout layout(TestUtils::getTestShaper());
  layout.Layout(&para, page.get(), context);

  ASSERT_EQ(page->GetLineCount(), 1u);
  TextLine* text_line = page->GetLine(0);
  ASSERT_NE(text_line, nullptr);

  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
    return TestCreatePaint();
  }));

  // The end position is exclusive, so drawing [0, 1) must not draw the
  // decoration starting at character 1.
  EXPECT_CALL(canvas_helper,
              DrawGlyphs(_, 1, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .Times(1);
  EXPECT_CALL(canvas_helper, DrawLine(_, _, _, _, _)).Times(0);
  drawer.DrawTextLine(text_line, 0, 1);
  Mock::VerifyAndClearExpectations(&canvas_helper);

  EXPECT_CALL(canvas_helper,
              DrawGlyphs(_, 2, _, TEXTRA_WRITE_DIRECTION_LTR, _, _, _, _, _))
      .Times(1);
  EXPECT_CALL(canvas_helper, DrawLine(_, _, _, _, _)).Times(1);
  drawer.DrawTextLine(text_line, 0, 2);
}

TEST(LayoutDrawer, DrawLayoutPage_RunDelegate) {
  // Arrange
  const float width = 100.f;
  const float height = 100.f;

  class MockTestShape : public TestShape {
   public:
    MockTestShape(float width, float height) : TestShape(width, height) {}
    MOCK_METHOD(void, Draw, (Canvas*, float, float), (override));
  };
  auto run_delegate = std::make_shared<NiceMock<MockTestShape>>(30.f, 10.f);

  ParagraphImpl para;
  ttoffice::tttext::Style style;
  style.SetTextSize(1.f);
  para.AddGhostShapeRun(&style, MakeTestRunDelegate(run_delegate));
  // Note: ParagraphImpl assumes that it has at least one character, otherwise
  // it crashes, thus adding "text" run to make it non-empty.
  para.AddTextRun(&style, "text");

  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  std::unique_ptr<LayoutRegion> page =
      std::make_unique<LayoutRegion>(width, height);
  TextLayout layout(TestUtils::getTestShaper());
  layout.Layout(&para, page.get(), context);

  // Assert
  NiceMock<MockCanvasHelper> canvas_helper;
  LayoutDrawer drawer(&canvas_helper);
  // Inline delegates draw through the callback canvas.
  EXPECT_CALL(*run_delegate, Draw(&canvas_helper, _, _)).Times(1);
  // Act
  drawer.DrawLayoutPage(page.get());
}
