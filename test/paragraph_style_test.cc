// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/text_layout.h"
#include "src/capi/textra_text_context_internal.h"

#include "test_src.h"
#include "test_utils.h"

TEST(ParagraphStyleTest, LineHeightTrimDefaultsAndCopies) {
  ParagraphStyle style;
  EXPECT_EQ(style.GetLineHeightTrim(), LineHeightTrim::kNone);

  for (auto trim : {LineHeightTrim::kNone, LineHeightTrim::kFirstLineTop,
                    LineHeightTrim::kLastLineBottom, LineHeightTrim::kBoth}) {
    style.SetLineHeightTrim(trim);
    EXPECT_EQ(style.GetLineHeightTrim(), trim);
    ParagraphStyle copied(style);
    EXPECT_EQ(copied.GetLineHeightTrim(), trim);
    ParagraphStyle assigned;
    assigned = style;
    EXPECT_EQ(assigned.GetLineHeightTrim(), trim);
  }
}

TEST(ParagraphStyleTest, InlineVerticalAlignmentModeIsOptIn) {
  ParagraphStyle style;
  EXPECT_EQ(style.GetInlineVerticalAlignmentMode(),
            InlineVerticalAlignmentMode::kLegacy);

  style.SetInlineVerticalAlignmentMode(InlineVerticalAlignmentMode::kLineBox);
  EXPECT_EQ(style.GetInlineVerticalAlignmentMode(),
            InlineVerticalAlignmentMode::kLineBox);
}

TEST(ParagraphStyleTest, LineGapTest) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::LineGapTest(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(), "line_gap_test_out.png");
}

TEST(ParagraphStyleTest, LineHeightTest1) {
  auto paragraph = TestUtils::GenerateDefaultParagraphTestCase();
  paragraph->GetParagraphStyle().SetLineHeightInPxAtLeast(30);
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto layout_page =
      std::make_unique<LayoutRegion>(CANVAS_WIDTH, CANVAS_HEIGHT);
  TextLayout layout(TestUtils::getRealShaper());
  layout.Layout(paragraph.get(), layout_page.get(), context);
  TestUtils::DrawLayoutPage(layout_page.get(), "line_height_test1_out.png");
}

TEST(ParagraphStyleTest, LineHeightTest2) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::LineHeightTest2(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(), "line_height_test2_out.png");
}

TEST(ParagraphStyleTest, VerticalAlignmentTest1) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::VerticalAlignmentTest1(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "vertical_alignment_test1_out.png");
}

TEST(ParagraphStyleTest, VerticalAlignmentTest2) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::VerticalAlignmentTest2(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "vertical_alignment_test2_out.png");
}

TEST(ParagraphStyleTest, VerticalAlignmentTest3) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::VerticalAlignmentTest3(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "vertical_alignment_test3_out.png");
}

TEST(ParagraphStyleTest, VerticalAlignmentTest4) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::VerticalAlignmentTest4(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "vertical_alignment_test4_out.png");
}

TEST(ParagraphStyleTest, HorizontalAlignmentTest1) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::HorizontalAlignmentTest1(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "horizontal_alignment_test1_out.png");
}

TEST(ParagraphStyleTest, HorizontalAlignmentTest2) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::HorizontalAlignmentTest2(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "horizontal_alignment_test2_out.png");
}

TEST(ParagraphStyleTest, HorizontalAlignmentTest3) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::HorizontalAlignmentTest3(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "horizontal_alignment_test3_out.png");
}

TEST(ParagraphStyleTest, HorizontalAlignmentTest4) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::HorizontalAlignmentTest4(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "horizontal_alignment_test4_out.png");
}

TEST(ParagraphStyleTest, HorizontalAlignmentTest5) {
  std::unique_ptr<Paragraph> paragraph = TTParagraph::Create();
  auto layout_page = ParagraphStyleTestClass::HorizontalAlignmentTest5(
      *paragraph, CANVAS_WIDTH, CANVAS_HEIGHT);
  TestUtils::DrawLayoutPage(layout_page.get(),
                            "horizontal_alignment_test5_out.png");
}
