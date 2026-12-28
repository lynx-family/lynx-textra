// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>

#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/textlayout/layout_definition.h"
#include "src/textlayout/paragraph_impl.h"
#include "src/textlayout/run/base_run.h"
#include "src/textlayout/run/ghost_run.h"
#include "src/textlayout/tt_shaper.h"
#include "test/callback_providers.h"
#include "test/test_utils.h"

using namespace ttoffice::tttext;

namespace {
class TestTypeface final : public TypefaceProvider<TestTypeface> {
 public:
  explicit TestTypeface(float ascent, textra_font_style_t font_style =
                                          textra_font_style_t{400, 5, 0})
      : TypefaceProvider<TestTypeface>(1), ascent_(ascent) {
    font_style_ = font_style;
    this->font_style = {font_style_.weight, font_style_.width,
                        font_style_.slant};
  }

  float GetHorizontalAdvance(GlyphID glyph_id, float font_size) const {
    return 0;
  }
  void GetHorizontalAdvances(GlyphID glyph_ids[], uint32_t count,
                             float widths[], float font_size) const {}
  void GetWidthBound(float* rect_ltwh, GlyphID glyph_id,
                     float font_size) const {}
  void GetWidthBounds(float* rect_ltrb, GlyphID glyph_ids[],
                      uint32_t glyph_count, float font_size) {}
  const void* GetFontData() const { return nullptr; }
  size_t GetFontDataSize() const { return 0; }
  int GetFontIndex() const { return 0; }
  uint16_t UnicharToGlyph(Unichar codepoint,
                          uint32_t variationSelector = 0) const {
    return 0;
  }
  void UnicharsToGlyphs(const Unichar* unichars, uint32_t count,
                        GlyphID* glyphs) const {}
  uint32_t GetUnitsPerEm() const { return 0; }

 public:
  void OnCreateFontInfo(textra_font_metrics_t* info, float font_size) const {
    info->ascent = ascent_;
    info->descent = 0;
    info->font_size = font_size;
  }

 private:
  float ascent_;
};

class TestableBaseRun final : public BaseRun {
 public:
  using BaseRun::BaseRun;

  void SetShapeResult(const ShapeResultRef& result, uint32_t char_count) {
    shape_result_.InitWithShapeResult(result, 0, char_count);
  }
};

class TestableParagraphImpl final : public ParagraphImpl {
 public:
  void SetBidiLevelsForTest(std::vector<uint8_t> bidi_levels) {
    bidi_level_ = std::move(bidi_levels);
  }
};

class MultiFontShapingResultReader final
    : public tttext::PlatformShapingResultReader {
 public:
  MultiFontShapingResultReader(float advance, std::vector<TypefaceRef> fonts)
      : advance_(advance), fonts_(std::move(fonts)) {}

  uint32_t GlyphCount() const { return fonts_.size(); }
  uint32_t TextCount() const { return fonts_.size(); }
  GlyphID ReadGlyphID(uint32_t idx) const { return idx + 1; }
  float ReadAdvanceX(uint32_t idx) const { return advance_; }
  uint32_t ReadIndices(uint32_t idx) const { return idx; }
  TypefaceRef ReadFontId(uint32_t idx) const { return fonts_.at(idx); }
  FontRef ReadFont(uint32_t idx) const override {
    return CreateTestFontRef(fonts_.at(idx), 24);
  }

 private:
  float advance_;
  std::vector<TypefaceRef> fonts_;
};

ShapeResultRef MakeShapeResult(uint32_t char_count, float advance,
                               const TypefaceRef& typeface) {
  TestShapingResultReader reader(char_count);
  for (uint32_t i = 0; i < char_count; i++) {
    reader.glyphs_[i] = i + 1;
    reader.advances_[i] = {advance, 0};
  }
  reader.font_ = typeface;

  auto result = std::make_shared<ShapeResult>(char_count, false);
  result->AppendPlatformShapingResult(reader);
  return result;
}

ShapeResultRef MakeMultiFontShapeResult(float advance,
                                        std::vector<TypefaceRef> fonts) {
  MultiFontShapingResultReader reader(advance, std::move(fonts));
  auto result = std::make_shared<ShapeResult>(reader.TextCount(), false);
  result->AppendPlatformShapingResult(reader);
  return result;
}
}  // namespace

TEST(BaseRun, Constructor) {
  ParagraphImpl paragraph;
  const ttoffice::tttext::Style style;
  const uint32_t start_char_pos = 0;
  const uint32_t end_char_pos = 2;
  const RunType type = RunType::kTextRun;

  BaseRun run(&paragraph, style, start_char_pos, end_char_pos, type);
  EXPECT_EQ(run.GetParagraph(), &paragraph);
  // EXPECT_EQ(run.GetLayoutStyle(), style); // no operator==
  EXPECT_FLOAT_EQ(run.GetStartCharPos(), start_char_pos);
  EXPECT_FLOAT_EQ(run.GetEndCharPos(), end_char_pos);
  EXPECT_EQ(run.GetType(), type);
}

TEST(BaseRun, FontFamilyOrderParticipatesInShapingMerge) {
  TestableParagraphImpl paragraph;
  paragraph.SetBidiLevelsForTest({0, 0});
  ttoffice::tttext::Style style_ab;
  style_ab.SetFontDescriptor(
      *ttoffice::tttext::MakeTestFontDescriptor({"A", "B"}));
  ttoffice::tttext::Style style_ba;
  style_ba.SetFontDescriptor(
      *ttoffice::tttext::MakeTestFontDescriptor({"B", "A"}));
  BaseRun run_ab(&paragraph, style_ab, 0, 1, RunType::kTextRun);
  BaseRun run_ba(&paragraph, style_ba, 1, 2, RunType::kTextRun);

  EXPECT_FALSE(run_ba.CanBeAppendToShaping(run_ab));
}

TEST(BaseRun, AssignmentOperator) {
  ParagraphImpl paragraph;
  const ttoffice::tttext::Style style;
  const uint32_t start_char_pos = 0;
  const uint32_t end_char_pos = 2;
  const RunType type = RunType::kTextRun;
  BaseRun expected_run(&paragraph, style, start_char_pos, end_char_pos, type);
  BaseRun actual_run;
  actual_run = expected_run;
  // EXPECT_EQ(actual_run.GetParagraph(), &paragraph); // Should it copy?
  // EXPECT_EQ(actual_run.GetLayoutStyle(), style); // no operator==
  EXPECT_FLOAT_EQ(actual_run.GetStartCharPos(), start_char_pos);
  EXPECT_FLOAT_EQ(actual_run.GetEndCharPos(), end_char_pos);
  EXPECT_EQ(actual_run.GetType(), type);
}

TEST(BaseRun, GetTypeMethod) {
  using CheckRunTypeMethod = bool (BaseRun::*)() const;
  const std::unordered_map<RunType, CheckRunTypeMethod> map = {
      {RunType::kTextRun, &BaseRun::IsTextRun},
      {RunType::kGhostRun, &BaseRun::IsGhostRun},
      {RunType::kSpaceRun, &BaseRun::IsTextRun},
      {RunType::kTabRun, &BaseRun::IsTextRun},
      {RunType::kPunctuationRun, &BaseRun::IsTextRun},
      {RunType::kInlineObject, &BaseRun::IsObjectRun},
      {RunType::kFloatObject, &BaseRun::IsObjectRun},
      {RunType::kBlockStart, &BaseRun::IsBlockRun},
      {RunType::kBlockEnd, &BaseRun::IsBlockRun},
      {RunType::kControlRun, &BaseRun::IsControlRun},
      {RunType::kCRRun, &BaseRun::IsControlRun},
      {RunType::kFFRun, &BaseRun::IsControlRun},
      {RunType::kLFRun, &BaseRun::IsControlRun},
      {RunType::kNLFRun, &BaseRun::IsControlRun},
      {RunType::kCRLFRun, &BaseRun::IsControlRun},
  };
  for (const auto& pair : map) {
    ParagraphImpl paragraph;
    BaseRun run(&paragraph, ttoffice::tttext::Style(), 0, 2, pair.first);
    EXPECT_TRUE((run.*pair.second)());
  }
}

TEST(BaseRun, BoundaryType) {
  ParagraphImpl paragraph;
  BaseRun run(&paragraph, ttoffice::tttext::Style(), 0, 2, RunType::kTextRun);
  run.SetBoundaryType(BoundaryType::kWord);
  EXPECT_EQ(run.GetBoundaryType(), BoundaryType::kWord);
}

TEST(TextRun, LastNoneSpaceCharPos) {
  ParagraphImpl paragraph;
  const char content[] = " 1 3 ";
  paragraph.AddTextRun(nullptr, content);
  BaseRun run(&paragraph, ttoffice::tttext::Style(), 0, strlen(content),
              RunType::kTextRun);
  EXPECT_EQ(run.LastNoneSpaceCharPos(), 4u);
}

TEST(GhostRun, GhostContent) {
  ParagraphImpl paragraph;
  std::unique_ptr<TTShaper> shaper = TestUtils::getTestShaper();
  paragraph.SetShaper(shaper.get());
  std::u32string ghost_content(U"ghost content");
  GhostRun run(&paragraph, ttoffice::tttext::Style(), 0, ghost_content.c_str(),
               ghost_content.size());
  EXPECT_EQ(run.GetGhostContent().ToString(), "ghost content");
}

TEST(ObjectRun, RunDelegate) {
  ParagraphImpl paragraph;
  BaseRun run(&paragraph, ttoffice::tttext::Style(), 0, 2,
              RunType::kInlineObject);
  auto delegate = std::make_shared<TestShape>();
  auto resource = MakeTestRunDelegate(delegate);
  run.SetRunDelegate(resource);
  EXPECT_EQ(run.GetRunDelegate(), resource.get());
}

TEST(BaseRun, GetWidthAddsTextSkewExtraWidth) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetTextSkew(-0.25f);
  TestableBaseRun run(&paragraph, style, 0, 2, RunType::kTextRun);
  auto typeface = std::make_shared<TestTypeface>(-20.f);
  run.SetShapeResult(MakeShapeResult(2, 10.f, typeface), 2);

  EXPECT_FLOAT_EQ(run.GetWidth(0, 2), 25.f);
}

TEST(BaseRun, GetWidthIncludesPunctuationCompression) {
  ParagraphImpl paragraph;
  paragraph.GetParagraphStyle().SetPunctuationCompressOptions(
      PunctuationCompressOption::kAll);
  paragraph.AddTextRun(nullptr, u8"，");
  ttoffice::tttext::Style style;
  style.SetTextSkew(-0.25f);
  TestableBaseRun run(&paragraph, style, 0, 1, RunType::kPunctuationRun);
  auto typeface = std::make_shared<TestTypeface>(-20.f);
  run.SetShapeResult(MakeShapeResult(1, 10.f, typeface), 1);

  run.SetPunctuationCompression(5.f, -2.5f);

  EXPECT_FLOAT_EQ(run.GetPunctuationCompression(), 5.f);
  EXPECT_FLOAT_EQ(run.GetPunctuationDrawOffset(), -2.5f);
  EXPECT_FLOAT_EQ(run.GetWidth(0, 1), 10.f);
}

TEST(BaseRun, GetWidthAddsItalicExtraWidth) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetItalic(true);
  TestableBaseRun run(&paragraph, style, 0, 2, RunType::kTextRun);
  auto typeface = std::make_shared<TestTypeface>(-20.f);
  run.SetShapeResult(MakeShapeResult(2, 10.f, typeface), 2);

  EXPECT_FLOAT_EQ(run.GetWidth(0, 2), 25.f);
}

TEST(BaseRun, GetWidthUsesFirstRunFontForSkewExtraWidth) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetTextSkew(-0.25f);
  TestableBaseRun run(&paragraph, style, 0, 2, RunType::kTextRun);
  auto first_typeface = std::make_shared<TestTypeface>(-20.f);
  auto second_typeface = std::make_shared<TestTypeface>(-100.f);
  run.SetShapeResult(
      MakeMultiFontShapeResult(10.f, {first_typeface, second_typeface}), 2);

  EXPECT_FLOAT_EQ(run.GetWidth(0, 2), 25.f);
  EXPECT_FLOAT_EQ(run.GetWidth(1, 1), 15.f);
}

TEST(BaseRun, MeasureRunByWidthIncludesSkewExtraWidth) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetTextSkew(-0.25f);
  TestableBaseRun run(&paragraph, style, 0, 2, RunType::kTextRun);
  auto typeface = std::make_shared<TestTypeface>(-20.f);
  run.SetShapeResult(MakeShapeResult(2, 10.f, typeface), 2);

  uint32_t break_pos = 0;
  EXPECT_FLOAT_EQ(run.MeasureRunByWidth(break_pos, 14.f), 0.f);
  EXPECT_EQ(break_pos, 0u);

  break_pos = 0;
  EXPECT_FLOAT_EQ(run.MeasureRunByWidth(break_pos, 24.f), 15.f);
  EXPECT_EQ(break_pos, 1u);
}

TEST(BaseRun, MeasureRunByWidthIgnoresNonPositiveAdvance) {
  ParagraphImpl paragraph;
  ttoffice::tttext::Style style;
  style.SetLetterSpacing(5.f);
  TestableBaseRun run(&paragraph, style, 0, 4, RunType::kTextRun);
  auto typeface = std::make_shared<TestTypeface>(-20.f);
  TestShapingResultReader reader(4);
  const float advances[4] = {10.f, 0.f, -5.f, 10.f};
  for (uint32_t i = 0; i < 4; ++i) {
    reader.glyphs_[i] = static_cast<GlyphID>(i + 1);
    reader.advances_[i] = {advances[i], 0.f};
  }
  reader.font_ = typeface;
  auto result = std::make_shared<ShapeResult>(4, false);
  result->AppendPlatformShapingResult(reader, 24.f);
  run.SetShapeResult(result, 4);

  uint32_t break_pos = 0;
  EXPECT_FLOAT_EQ(run.MeasureRunByWidth(break_pos, 25.f), 15.f);
  EXPECT_EQ(break_pos, 3u);
}
