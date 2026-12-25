// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/layout_drawer.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "mocks.h"
#include "src/capi/textra_internal.h"
#include "src/capi/textra_text_context_internal.h"
#include "src/textlayout/layout_region.h"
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

TEST(LayoutDrawer, SkipsDrawingLineBreakGlyphs) {
  class CodepointGlyphShaper final : public TTShaper {
   public:
    CodepointGlyphShaper(FontmgrCollection& fonts,
                         std::vector<TypefaceRef> typefaces, bool force_rtl)
        : TTShaper(fonts),
          typefaces_(std::move(typefaces)),
          force_rtl_(force_rtl) {}

    void ProcessBidirection(const char32_t*, uint32_t length, WriteDirection,
                            uint32_t* visual_map, uint32_t* logical_map,
                            uint8_t* dir_vec) override {
      for (uint32_t index = 0; index < length; ++index) {
        const uint32_t visual_idx = force_rtl_ ? length - 1 - index : index;
        visual_map[index] = visual_idx;
        logical_map[visual_idx] = index;
        dir_vec[index] = force_rtl_ ? 1 : 0;
      }
    }

    void OnShapeText(const ShapeKey& key, ShapeResult* result) const override {
      class PerGlyphReader final : public PlatformShapingResultReader {
       public:
        std::vector<GlyphID> glyphs_;
        std::vector<float> advances_;
        std::vector<uint32_t> indices_;
        std::vector<FontRef> fonts_;
        uint32_t GlyphCount() const override {
          return static_cast<uint32_t>(glyphs_.size());
        }
        uint32_t TextCount() const override {
          return static_cast<uint32_t>(glyphs_.size());
        }
        GlyphID ReadGlyphID(uint32_t idx) const override { return glyphs_[idx]; }
        float ReadAdvanceX(uint32_t idx) const override { return advances_[idx]; }
        uint32_t ReadIndices(uint32_t idx) const override { return indices_[idx]; }
        TypefaceRef ReadFontId(uint32_t) const override { return nullptr; }
        FontRef ReadFont(uint32_t idx) const override { return fonts_[idx]; }
      } reader;
      const float size = key.style_.GetFontSize();
      for (uint32_t index = 0; index < key.text_.size(); ++index) {
        reader.glyphs_.push_back(static_cast<GlyphID>(key.text_[index]));
        reader.advances_.push_back(size);
        reader.indices_.push_back(index);
        const TypefaceRef& face =
            index < typefaces_.size() ? typefaces_[index] : typefaces_.back();
        reader.fonts_.push_back(face ? CreateTestFontRef(face, size) : nullptr);
      }
      result->AppendPlatformShapingResult(reader, size);
    }

   private:
    std::vector<TypefaceRef> typefaces_;
    bool force_rtl_;
  };

  struct DrawnBatch {
    TypefaceRef font;
    textra_write_direction_t dir;
    std::vector<uint16_t> glyphs;
    std::vector<float> pos_x;
  };

  auto run_case = [](const char* text, std::vector<TypefaceRef> typefaces,
                     bool force_rtl, textra_status_t* error_out = nullptr) {
    auto fonts = std::make_unique<FontmgrCollection>(WrapTestFontManager(
        std::make_shared<TestFontMgr>(std::vector<TypefaceRef>{})));
    ParagraphImpl paragraph;
    ttoffice::tttext::Style style;
    style.SetTextSize(10.f);
    paragraph.AddTextRun(&style, text);
    TextLayout layout(std::make_unique<CodepointGlyphShaper>(
        *fonts, std::move(typefaces), force_rtl));
    auto page = std::make_unique<LayoutRegion>(100.f, 100.f);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    textra_text_context_set_feature(
        &context, TEXTRA_FEATURE_TRIM_LINE_TAIL_SPACE, TEXTRA_FALSE);
    layout.Layout(&paragraph, page.get(), context);

    NiceMock<MockCanvasHelper> canvas_helper;
    ON_CALL(canvas_helper, CreatePainter()).WillByDefault(Invoke([]() {
      return TestCreatePaint();
    }));
    std::vector<DrawnBatch> batches;
    ON_CALL(canvas_helper, DrawGlyphs(_, _, _, _, _, _, _, _, _))
        .WillByDefault(Invoke([&batches](const textra_typeface_t* font,
                                         uint32_t glyph_count,
                                         const uint16_t* glyphs,
                                         textra_write_direction_t dir, float,
                                         float, float* x, float*,
                                         textra_paint_t*) {
          batches.push_back(
              {UnwrapTestTypeface(
                   RetainTypefaceRef(const_cast<textra_typeface_t*>(font))),
               dir, std::vector<uint16_t>(glyphs, glyphs + glyph_count),
               std::vector<float>(x, x + glyph_count)});
        }));
    textra_capi::OperationScope scope;
    LayoutDrawer drawer(&canvas_helper);
    drawer.DrawLayoutPage(page.get());
    if (error_out != nullptr) *error_out = scope.local.error;
    return batches;
  };

  const auto face_a = TestUtils::CreateFixedMetricsTypeface(101);
  const auto face_b = TestUtils::CreateFixedMetricsTypeface(102);

  const auto crlf_batches = run_case("A\rB\r\nC", {face_a}, false);
  ASSERT_EQ(crlf_batches.size(), 3u);
  EXPECT_EQ(crlf_batches[0].glyphs, (std::vector<uint16_t>{'A'}));
  EXPECT_EQ(crlf_batches[0].pos_x, (std::vector<float>{0.f}));
  EXPECT_EQ(crlf_batches[1].glyphs, (std::vector<uint16_t>{'B'}));
  EXPECT_EQ(crlf_batches[1].pos_x, (std::vector<float>{0.f}));
  EXPECT_EQ(crlf_batches[2].glyphs, (std::vector<uint16_t>{'C'}));
  EXPECT_EQ(crlf_batches[2].pos_x, (std::vector<float>{0.f}));

  const auto only_newline = run_case("\n", {face_a}, false);
  EXPECT_TRUE(only_newline.empty());

  const auto font_switch =
      run_case("AB\r\n", {face_a, face_b, face_a, face_a}, false);
  ASSERT_EQ(font_switch.size(), 2u);
  EXPECT_EQ(font_switch[0].font, face_a);
  EXPECT_EQ(font_switch[0].glyphs, (std::vector<uint16_t>{'A'}));
  EXPECT_EQ(font_switch[0].pos_x, (std::vector<float>{0.f}));
  EXPECT_EQ(font_switch[1].font, face_b);
  EXPECT_EQ(font_switch[1].glyphs, (std::vector<uint16_t>{'B'}));
  EXPECT_EQ(font_switch[1].pos_x, (std::vector<float>{10.f}));

  const auto rtl_batches =
      run_case("AB\r\n", {face_a, face_b, face_a, face_a}, true);
  ASSERT_EQ(rtl_batches.size(), 2u);
  EXPECT_EQ(rtl_batches[0].dir, TEXTRA_WRITE_DIRECTION_RTL);
  EXPECT_EQ(rtl_batches[0].font, face_b);
  EXPECT_EQ(rtl_batches[0].glyphs, (std::vector<uint16_t>{'B'}));
  EXPECT_EQ(rtl_batches[0].pos_x, (std::vector<float>{0.f}));
  EXPECT_EQ(rtl_batches[1].font, face_a);
  EXPECT_EQ(rtl_batches[1].glyphs, (std::vector<uint16_t>{'A'}));
  EXPECT_EQ(rtl_batches[1].pos_x, (std::vector<float>{10.f}));

  textra_status_t null_font_error = TEXTRA_STATUS_OK;
  const auto null_font_batches =
      run_case("A", {TypefaceRef{}}, false, &null_font_error);
  EXPECT_TRUE(null_font_batches.empty());
  EXPECT_EQ(null_font_error, TEXTRA_STATUS_UNSUPPORTED);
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
