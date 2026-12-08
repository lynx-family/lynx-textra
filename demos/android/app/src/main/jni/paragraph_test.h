// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_MACOS_TTREADERDEMO_PARAGRAPH_TEST_H_
#define DEMOS_DARWIN_MACOS_TTREADERDEMO_PARAGRAPH_TEST_H_

#include <textra/textra.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class ParagraphImageTest;
class ParagraphTest {
 public:
  using Canvas = textra_canvas_t;
  using Paragraph = textra_paragraph_t;
  using LayoutMode = textra_layout_mode_t;

  friend ParagraphImageTest;

 public:
  explicit ParagraphTest(const textra_text_layout_options_t& options);

 private:
  void DrawParagraph(
      Canvas* canvas, Paragraph& paragraph, float width,
      LayoutMode width_mode = TEXTRA_LAYOUT_MODE_DEFINITE,
      LayoutMode height_mode = TEXTRA_LAYOUT_MODE_DEFINITE,
      uint32_t char_start = 0,
      uint32_t char_end = std::numeric_limits<uint32_t>::max()) const;

  // public:
  //  static std::unique_ptr<TTPainter> CreatePainter();

 public:
  static std::vector<std::pair<uint32_t, std::string>> GetTestCaseIdAndName();
  void TestWithId(Canvas* canvas, float width, uint32_t test_id);
  void DefaultTest(Canvas* canvas);
  void TestSkParagraph(Canvas* canvas, const std::string& text);
  void TestTTParagraph(Canvas* canvas, const std::string& text,
                       float width) const;

 private:
  using TestCaseFunction = void (ParagraphTest::*)(Canvas*, float) const;
  static std::vector<std::pair<std::string, TestCaseFunction>> GetTestCases();
  void DisplayInfo(Canvas* canvas, float width) const;
  void BlockTest(Canvas* canvas, float width) const;
  void ParagraphBlockTest(Canvas* canvas, float width) const;
  void TestSupSub(Canvas* canvas, float width) const;
  void TestMultiStyleInWord(Canvas* canvas, float width) const;
  void TestMultiParagraph(Canvas* canvas, float width) const;
  void TestLargeImg(Canvas* canvas, float width) const;
  void TestOneString(Canvas* canvas, float width) const;
  void TestLineSpacing(Canvas* canvas, float width) const;
  void TestDecoration(Canvas* canvas, float width) const;
  void TestRTLDecorationBounds(Canvas* canvas, float width) const;
  void TestMaxLine(Canvas* canvas, float width) const;
  void TestPageHeight(Canvas* canvas, float width) const;
  void TestGhostContent(Canvas* canvas, float width) const;
  void TestLetterSpacing(Canvas* canvas, float width) const;
  void TestEllipsis(Canvas* canvas, float width) const;
  void TestWordBreak(Canvas* canvas, float width) const;
  void TestLigature(Canvas* canvas, float width) const;
  void ShapeWithOffsetYTest(Canvas* canvas, float width) const;
  void TestFontStyle(Canvas* canvas, float width) const;
  void TestCRLF(Canvas* canvas, float width) const;
  void TestLineBreak(Canvas* canvas, float width) const;
  void TestLayoutMode(Canvas* canvas, float width) const;
  void TestLayoutMode2(Canvas* canvas, float width) const;
  void TestRTLText(Canvas* canvas, float width) const;
  void TestLineHeight(Canvas* canvas, float width) const;
  void TestFontCollection(Canvas* canvas, float width) const;
  void TestLineHeightOverride(Canvas* canvas, float width) const;
  void TestEmoji(Canvas* canvas, float width) const;
  void TestIntrinsicWidth(Canvas* canvas, float width) const;
  void TestLongestLine(Canvas* canvas, float width) const;
  void TestAlignment(Canvas* canvas, float width) const;
  void TestStartEndAlignmentWithWriteDirection(Canvas* canvas,
                                               float width) const;
  void TestBaselineOffset(Canvas* canvas, float width) const;
  void TestPieceDraw(Canvas* canvas, float width) const;
  void TestWordBoundary(Canvas* canvas, float width) const;
  void TestRunDelegateEllipsis(Canvas* canvas, float width) const;
  void TestWhiteSpaceBreakLine(Canvas* canvas, float width) const;
  void TestLayoutedWidth(Canvas* canvas, float width) const;
  void TestCharacterVerticalAlignment(Canvas* canvas, float width) const;
  void TestParagraphVerticalAlignment(Canvas* canvas, float width) const;
  void TestItalicFont(Canvas* canvas, float width) const;
  void TestCJKBreak(Canvas* canvas, float width) const;
  void TestPunctuationCompression(Canvas* canvas, float width) const;
  void TestAlignWithBBox(Canvas* canvas, float width) const;
  void TestModifyHAlignAfterLayout(Canvas* canvas, float width) const;
  void TestApplyStyleInRange(Canvas* canvas, float width) const;
  void TestTextShadow(Canvas* canvas, float width) const;
  void TestHalfLeading(Canvas* canvas, float width) const;
  void TestDominateBaseline(Canvas* canvas, float width) const;

 private:
  uint32_t test_width = 490;
  uint32_t test_height = 1000;
  mutable bool draw_page_bound_ = true;
  mutable bool draw_layouted_bound_ = true;
  mutable bool draw_tight_bound_ = false;

 private:
  textra_text_layout_options_t options_{};
  std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)> painter_;
};

#endif  // DEMOS_DARWIN_MACOS_TTREADERDEMO_PARAGRAPH_TEST_H_
