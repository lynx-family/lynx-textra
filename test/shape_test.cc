// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>

#include "mocks.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/paragraph_impl.h"
#include "src/textlayout/text_layout.h"
#include "test_src.h"
#include "test_utils.h"

#if defined(ENABLE_SKSHAPER)
TEST(ShapeTest, DefaultIgnorablesWithoutSpaceGlyphDrawNothing) {
  class TypefaceWithoutSpace : public FixedMetricsTypefaceHelper {
   public:
    TypefaceWithoutSpace() : FixedMetricsTypefaceHelper(0x71000000) {}

    const void* GetFontData() const override { return font_data_; }
    size_t GetFontDataSize() const override { return sizeof(font_data_); }
    uint16_t UnicharToGlyph(Unichar codepoint, uint32_t) const override {
      return codepoint == U'x' ? 1 : 0;
    }

   private:
    const unsigned char font_data_[12] = {0, 1, 0, 0};
  };

  auto typeface = std::make_shared<TypefaceWithoutSpace>();
  FontmgrCollection fonts(WrapTestFontManager(
      std::make_shared<TestFontMgr>(std::vector<TypefaceRef>{typeface})));
  auto shaper = std::make_unique<ShaperSkShaper>(fonts);
  const ShapeStyle shape_style({}, 12.f);
  const auto shaped = shaper->ShapeText(U"\u034F\u200C", 2, &shape_style, false);
  EXPECT_EQ(shaped->CharCount(), 2u);
  EXPECT_EQ(shaped->GlyphCount(), 0u);
  EXPECT_EQ(shaped->FontByCharId(0), nullptr);

  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetTextSize(12.f);
  paragraph.AddTextRun(&style, u8"\u034F\u200C");
  TextLayout layout(std::move(shaper));
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  LayoutRegion region(1.f, 100.f);
  layout.Layout(&paragraph, &region, context);
  ASSERT_EQ(region.GetLineCount(), 1u);
  EXPECT_EQ(region.GetLine(0)->GetCharCount(), 2u);
  EXPECT_FLOAT_EQ(region.GetLine(0)->GetLineWidth(), 0.f);

  testing::NiceMock<MockCanvasHelper> canvas;
  EXPECT_CALL(canvas, DrawGlyphs).Times(0);
  LayoutDrawer drawer(&canvas);
  drawer.DrawLayoutPage(&region);
}
#endif

TEST(ShapeTest, SmallShapeTest) {
  float width = 500;
  float height = 1000;
  ParagraphImpl paragraph;
  ttoffice::tttext::Style default_rpr;
  default_rpr.SetTextSize(24);
  paragraph.GetParagraphStyle().SetDefaultStyle(default_rpr);
  paragraph.AddTextRun(&default_rpr, "一二三");
  auto small_shape = std::make_unique<TestShape>(100, 50);
  paragraph.AddShapeRun({}, MakeTestRunDelegate(std::move(small_shape)), true);
  paragraph.AddTextRun(&default_rpr, "四五六");
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto layout_page = std::make_unique<LayoutRegion>(width, height);
  TextLayout layout(TestUtils::getRealShaper());
  layout.Layout(&paragraph, layout_page.get(), context);

  TestUtils::DrawLayoutPage(layout_page.get(), "small_shape_test_out.png");
}

TEST(ShapeTest, LargeShapeTest) {
  float width = 500;
  float height = 1000;
  ParagraphImpl paragraph;
  ttoffice::tttext::Style default_rpr;
  default_rpr.SetTextSize(24);
  paragraph.GetParagraphStyle().SetDefaultStyle(default_rpr);
  paragraph.AddTextRun(&default_rpr, "一二三");
  auto large_shape = std::make_unique<TestShape>(600, 300);
  paragraph.AddShapeRun({}, MakeTestRunDelegate(std::move(large_shape)), true);
  paragraph.AddTextRun(&default_rpr, "四五六");
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto layout_page = std::make_unique<LayoutRegion>(width, height);
  TextLayout layout(TestUtils::getRealShaper());
  layout.Layout(&paragraph, layout_page.get(), context);
  TestUtils::DrawLayoutPage(layout_page.get(), "large_shape_test_out.png");
}
