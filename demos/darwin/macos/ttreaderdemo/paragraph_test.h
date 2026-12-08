// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_MACOS_TTREADERDEMO_PARAGRAPH_TEST_H_
#define DEMOS_DARWIN_MACOS_TTREADERDEMO_PARAGRAPH_TEST_H_

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/text_layout.h"

#include <cassert>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "test/capi/typeface_operations_test_support.h"

using namespace tttext;
class TestShape : public RunDelegate {
 private:
  float width_ = 20;
  float height_ = 20;

 public:
  TestShape() = default;
  TestShape(float width, float height) : width_(width), height_(height) {}
  float GetAscent() const { return -height_; }
  float GetDescent() const { return 0; }
  float GetAdvance() const { return width_; }
  void Draw(Canvas* canvas, float x, float y) {
    auto paint = std::make_unique<textra_paint_t>();
    paint->SetFillColor(0xFF00FF00);
    float left = x;
    float top = y;
    ttoffice::tttext::CanvasDrawRect(canvas, left, top, left + width_,
                                     top + height_, paint.get());
  }
};

struct TestFontState {
  FontManagerOwner source{nullptr, textra_font_manager_destroy};
  std::string family;
};
inline FontManagerOwner CreateTestFontManager(FontManagerOwner source,
                                              std::string family,
                                              RenderingBackend backend) {
  auto state = std::make_unique<TestFontState>();
  state->source = std::move(source);
  state->family = std::move(family);
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) { delete static_cast<TestFontState*>(p); };
    a.count_families = [](void*, void*, int32_t* out) -> textra_status_t {
      *out = 1;
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char*,
                              const textra_font_style_t* style,
                              void** out) -> textra_status_t {
      auto& s = *static_cast<TestFontState*>(p);
      return (s.source)->callbacks.match_family_style(
          (s.source)->userdata, (s.source)->native_manager, s.family.c_str(),
          style, out);
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_generic_family = a.match_family_style;
    a.legacy_make_typeface = a.match_family_style;
    a.legacy_make_typeface_literal = a.match_family_style;
    a.match_family_style_character =
        [](void*, void* p, const char*, const textra_font_style_t* style,
           const char* const*, uint32_t, uint32_t ch,
           void** out) -> textra_status_t {
      auto& s = *static_cast<TestFontState*>(p);
      auto face = ([&] {
        auto* source = (s.source).get();
        const auto font_style = textra_font_style_t(style->weight, style->width,
                                          static_cast<Slant>(style->slant));
        const textra_font_style_t style{font_style.weight,
                                        font_style.width,
                                        font_style.slant};
        void* face = nullptr;
        auto status = source->callbacks.match_family_style(
            source->userdata, source->native_manager, s.family.c_str(), &style,
            &face);
        return ttoffice::tttext::AdoptTypefaceRef(
            textra_font_manager_adopt_typeface(source, face, status));
      }());
      *out = nullptr;
      if (!face || !textra_typeface_unichar_to_glyph(face.get(), ch, 0))
        return TEXTRA_STATUS_OK;
      return (s.source)->callbacks.match_family_style(
          (s.source)->userdata, (s.source)->native_manager, s.family.c_str(),
          style, out);
    };
    a.make_from_file = [](void*, void*, const char*, int32_t,
                          void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = state.get();
  options.userdata = (state->source)->userdata;
  options.manager_callbacks = &callbacks;
  options.typeface_callbacks = &(state->source)->typeface_callbacks;
  auto result = AdoptFontManager(textra_font_manager_create_callback_resource(
      options.manager_callbacks, options.typeface_callbacks, options.userdata,
      options.font_manager, static_cast<uint32_t>(backend)));
  if (result) state.release();
  return result;
}

class ParagraphImageTest;
class ParagraphTest {
  friend ParagraphImageTest;

 public:
  explicit ParagraphTest(RenderingBackend type,
                         FontmgrCollection* font_collection);

 private:
  void DrawParagraph(
      Canvas* canvas, Paragraph& paragraph, float width,
      LayoutMode width_mode = LayoutMode::kDefinite,
      LayoutMode height_mode = LayoutMode::kDefinite, uint32_t char_start = 0,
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
  RenderingBackend shaper_type_;
  FontmgrCollection* font_collection_;
  std::unique_ptr<textra_paint_t> painter_;
};

#endif  // DEMOS_DARWIN_MACOS_TTREADERDEMO_PARAGRAPH_TEST_H_
