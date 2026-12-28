// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <gtest/gtest.h>
#include <textra/textra.h>

#include <cstring>
#include <limits>
#include <memory>
#include <string>

#include "src/capi/textra_paragraph_style_internal.h"
#include "src/capi/textra_style_internal.h"
#include "src/textlayout/style/paragraph_style.h"
namespace {
namespace tt = ttoffice::tttext;
using Owner = std::unique_ptr<textra_paragraph_style_t,
                              decltype(&textra_paragraph_style_destroy)>;
Owner CreateStyle() {
  textra_paragraph_style_t* value = nullptr;
  EXPECT_EQ(textra_paragraph_style_create(&value), TEXTRA_STATUS_OK);
  return {value, textra_paragraph_style_destroy};
}
TEST(ParagraphStyleStorage, DefaultsAndCppFacadeMatch) {
  auto c = CreateStyle();
  tt::ParagraphStyle cpp;
  const auto& view = cpp.GetCStyle();
  EXPECT_EQ(c->horizontal_alignment, view.horizontal_alignment);
  EXPECT_EQ(c->vertical_alignment, TEXTRA_VERTICAL_ALIGNMENT_CENTER);
  EXPECT_EQ(c->write_direction, TEXTRA_WRITE_DIRECTION_AUTO);
  EXPECT_EQ(c->spacing.line_rule, TEXTRA_LINE_HEIGHT_RULE_AUTO);
  EXPECT_EQ(c->spacing.line_percent, 1);
  EXPECT_EQ(c->overflow_wrap, TEXTRA_OVERFLOW_WRAP_ANYWHERE);
  EXPECT_EQ(c->max_lines, UINT32_MAX);
  EXPECT_EQ(c->default_style->shape_style->text_size,
            cpp.GetDefaultStyle().GetTextSize());
  textra_bool_t allowed = TEXTRA_TRUE;
  EXPECT_EQ(textra_paragraph_style_get_break_around_punctuation_allowed(
                c.get(), &allowed),
            TEXTRA_STATUS_OK);
  EXPECT_FALSE(allowed);
  cpp.SetHorizontalAlign(tt::ParagraphHorizontalAlignment::kCenter);
  cpp.SetStartIndentInCharCnt(3);
  EXPECT_EQ(cpp.GetCStyle().horizontal_alignment,
            TEXTRA_HORIZONTAL_ALIGNMENT_CENTER);
  EXPECT_EQ(cpp.GetCStyle().indent.start_chars, 3);
  cpp.SetStartIndentInPx(12);
  EXPECT_EQ(cpp.GetStartIndentInCharCnt(), 0);
  EXPECT_EQ(cpp.GetStartIndentInPx(), 12);
  cpp.SetLineHeightInPxExact(24);
  cpp.SetLineHeightInPercent(1.5);
  EXPECT_EQ(cpp.GetLineHeightRule(), tt::RulerType::kExact);
  EXPECT_EQ(cpp.GetSpacing().line_percent_, 1.5);
  EXPECT_EQ(cpp.GetSpacing().line_px_, 24);
}
TEST(ParagraphStyleStorage, CloneOwnsTextDefaultStyleAndPunctuation) {
  auto source = CreateStyle();
  const char text[] = {'A', 0, '\xf0', '\x9f', '\x98', '\x80'};
  ASSERT_EQ(
      textra_paragraph_style_set_ellipsis(source.get(), text, sizeof(text)),
      TEXTRA_STATUS_OK);
  textra_punctuation_compress_config_t config{};
  config.struct_size = sizeof(config);
  config.codepoint = 0x3002;
  config.type = TEXTRA_PUNCTUATION_TYPE_CLOSE;
  config.default_ratio = 0.5;
  ASSERT_EQ(
      textra_paragraph_style_update_punctuation_config(source.get(), &config),
      TEXTRA_STATUS_OK);
  config.codepoint = 0x3001;
  ASSERT_EQ(
      textra_paragraph_style_update_punctuation_config(source.get(), &config),
      TEXTRA_STATUS_OK);
  textra_paragraph_style_t* raw = nullptr;
  ASSERT_EQ(textra_paragraph_style_clone(source.get(), &raw), TEXTRA_STATUS_OK);
  Owner copy(raw, textra_paragraph_style_destroy);
  EXPECT_NE(source->default_style, copy->default_style);
  EXPECT_NE(source->ellipsis_utf8, copy->ellipsis_utf8);
  EXPECT_NE(source->ellipsis, copy->ellipsis);
  EXPECT_NE(source->punctuation_configs, copy->punctuation_configs);
  source.reset();
  char buffer[sizeof(text)];
  uint32_t bytes = 0;
  ASSERT_EQ(textra_paragraph_style_copy_ellipsis(copy.get(), buffer,
                                                 sizeof(buffer), &bytes),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(bytes, sizeof(text));
  EXPECT_EQ(std::memcmp(text, buffer, bytes), 0);
  ASSERT_EQ(copy->ellipsis_count, 3u);
  EXPECT_EQ(copy->ellipsis[1], 0u);
  EXPECT_EQ(copy->ellipsis[2], 0x1f600u);
  EXPECT_EQ(copy->punctuation_configs[0].codepoint, 0x3001u);
  EXPECT_EQ(copy->punctuation_configs[1].codepoint, 0x3002u);
  EXPECT_EQ(FindParagraphPunctuationConfig(copy.get(), 0x3002)->default_ratio,
            0.5);
  EXPECT_EQ(FindParagraphPunctuationConfig(copy.get(), 0), nullptr);
  const char invalid[] = {'\xf0', '\x9f'};
  EXPECT_EQ(
      textra_paragraph_style_set_ellipsis(copy.get(), invalid, sizeof(invalid)),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(copy->ellipsis_count, 3u);
}
TEST(ParagraphStyleStorage, CppCopiesViewsWithoutAliasingOwnedRecords) {
  tt::ParagraphStyle source;
  tt::Style defaults;
  defaults.SetTextSize(25);
  source.SetDefaultStyle(defaults);
  source.SetEllipsis(u"…😀");
  source.SetSpacingBeforeInPx(4);
  tt::PunctuationCompressConfig punctuation{U'。', tt::PunctuationType::kClose,
                                            0.4f, 0.6f, 0.2f};
  source.UpdatePunctuationCompressConfig(punctuation);
  tt::ParagraphStyle copy(source);
  source.SetEllipsis("changed");
  defaults.SetTextSize(50);
  source.SetDefaultStyle(defaults);
  EXPECT_EQ(copy.GetEllipsis(), U"…😀");
  EXPECT_EQ(copy.GetDefaultStyle().GetTextSize(), 25);
  EXPECT_EQ(copy.GetSpacing().before_px_, 4);
  EXPECT_NE(copy.GetCStyle().default_style, source.GetCStyle().default_style);
  const auto* copied = copy.FindPunctuationCompressConfig(U'。');
  ASSERT_NE(copied, nullptr);
  EXPECT_FLOAT_EQ(copied->line_edge_compress_ratio, 0.6f);
  const auto* same = &copy;
  copy = *same;
  EXPECT_EQ(copy.GetEllipsis(), U"…😀");
}
TEST(ParagraphStyleStorage, DelegateRetainedAcrossCAndCppCopies) {
  int destroyed = 0;
  textra_run_callbacks_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = [](void*, textra_run_metrics_t* metrics) {
    metrics->ascent = -10;
    metrics->descent = 2;
    metrics->advance = 8;
    return TEXTRA_STATUS_OK;
  };
  callbacks.destroy = [](void* userdata) { ++*static_cast<int*>(userdata); };
  textra_run_delegate_t* delegate = nullptr;
  ASSERT_EQ(textra_run_delegate_create(&callbacks, &destroyed, &delegate),
            TEXTRA_STATUS_OK);
  {
    auto source = CreateStyle();
    ASSERT_EQ(
        textra_paragraph_style_set_ellipsis_delegate(source.get(), delegate),
        TEXTRA_STATUS_OK);
    const uint32_t* text = nullptr;
    uint32_t count = 99;
    EXPECT_EQ(
        textra_paragraph_style_get_ellipsis_utf32(source.get(), &text, &count),
        TEXTRA_STATUS_NOT_FOUND);
    EXPECT_EQ(text, nullptr);
    EXPECT_EQ(count, 0u);
    textra_run_delegate_destroy(delegate);
    tt::ParagraphStyle wrapper;
    wrapper.Assign(*source);
    source.reset();
    EXPECT_EQ(destroyed, 0);
    ASSERT_NE(wrapper.GetEllipsisDelegate(), nullptr);
    tt::ParagraphStyle copy(wrapper);
    wrapper.SetEllipsis("text");
    EXPECT_EQ(destroyed, 0);
    EXPECT_NE(copy.GetEllipsisDelegate(), nullptr);
  }
  EXPECT_EQ(destroyed, 1);
}
TEST(ParagraphStyleStorage, InvalidMaxJustifyRatioPreservesPreviousValue) {
  tt::ParagraphStyle style;
  EXPECT_EQ(style.GetMaxJustifyRatio(), 1.f);
  style.SetMaxJustifyRatio(0.5f);
  style.SetMaxJustifyRatio(1.5f);
  EXPECT_EQ(style.GetMaxJustifyRatio(), 0.5f);
}
TEST(ParagraphStyleStorage, FloatPropertiesSetSpacingAndIndents) {
  auto style = CreateStyle();
  const auto check = [&](auto id, auto getter, float expected) {
    SCOPED_TRACE(id);
    ASSERT_EQ(
        textra_paragraph_style_set_float_property(style.get(), id, expected),
        TEXTRA_STATUS_OK);
    float actual = 0;
    ASSERT_EQ(getter(style.get(), &actual), TEXTRA_STATUS_OK);
    EXPECT_EQ(actual, expected);
  };
  check(TEXTRA_PROPERTY_SPACING_BEFORE,
        textra_paragraph_style_get_spacing_before, -2.f);
  check(TEXTRA_PROPERTY_SPACING_AFTER, textra_paragraph_style_get_spacing_after,
        4.f);
  check(TEXTRA_PROPERTY_LINE_SPACE_BEFORE,
        textra_paragraph_style_get_line_space_before, 1.5f);
  check(TEXTRA_PROPERTY_LINE_SPACE_AFTER,
        textra_paragraph_style_get_line_space_after, -3.f);
  ASSERT_EQ(textra_paragraph_style_set_start_indent_in_chars(style.get(), 3),
            TEXTRA_STATUS_OK);
  check(TEXTRA_PROPERTY_START_INDENT, textra_paragraph_style_get_start_indent,
        8.f);
  EXPECT_EQ(style->indent.start_chars, 0);
  check(TEXTRA_PROPERTY_END_INDENT, textra_paragraph_style_get_end_indent, 9.f);
  check(TEXTRA_PROPERTY_FIRST_LINE_INDENT,
        textra_paragraph_style_get_first_line_indent, 10.f);
  check(TEXTRA_PROPERTY_HANGING_INDENT,
        textra_paragraph_style_get_hanging_indent, 11.f);
}
TEST(ParagraphStyleStorage, FloatPropertiesPreserveLineHeightRules) {
  auto style = CreateStyle();
  const auto set = [&](auto id, float value) {
    return textra_paragraph_style_set_float_property(style.get(), id, value);
  };
  ASSERT_EQ(set(TEXTRA_PROPERTY_LINE_HEIGHT_IN_PX_EXACT, 24), TEXTRA_STATUS_OK);
  ASSERT_EQ(set(TEXTRA_PROPERTY_LINE_HEIGHT_IN_PERCENT, 1.5f),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(style->spacing.line_rule, TEXTRA_LINE_HEIGHT_RULE_EXACT);
  EXPECT_EQ(style->spacing.line_px, 24);
  EXPECT_EQ(style->spacing.line_percent, 1.5f);
  ASSERT_EQ(set(TEXTRA_PROPERTY_LINE_HEIGHT_IN_PX_AT_LEAST, 12),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(set(TEXTRA_PROPERTY_LINE_HEIGHT_FACTOR, 0),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(style->spacing.line_rule, TEXTRA_LINE_HEIGHT_RULE_AT_LEAST);
  EXPECT_EQ(style->spacing.line_px, 12);
  EXPECT_EQ(style->spacing.line_percent, 1.5f);
  ASSERT_EQ(set(TEXTRA_PROPERTY_LINE_HEIGHT_FACTOR, 1.25f), TEXTRA_STATUS_OK);
  EXPECT_EQ(style->spacing.line_rule, TEXTRA_LINE_HEIGHT_RULE_AUTO);
  EXPECT_EQ(style->spacing.line_px, 0);
  EXPECT_EQ(style->spacing.line_percent, 1.25f);
}
TEST(ParagraphStyleStorage, IndependentSpacingPropertiesMatchCppSemantics) {
  auto style = CreateStyle();
  float px = -1, percent = -1;
  textra_line_height_rule_t rule = UINT8_MAX;
  ASSERT_EQ(textra_paragraph_style_get_line_height_in_px(style.get(), &px),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_paragraph_style_get_line_height_in_percent(style.get(), &percent),
      TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_get_line_height_rule(style.get(), &rule),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(px, 0);
  EXPECT_EQ(percent, 1);
  EXPECT_EQ(rule, TEXTRA_LINE_HEIGHT_RULE_AUTO);
  ASSERT_EQ(textra_paragraph_style_set_spacing_before(style.get(), -2),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_set_spacing_after(style.get(), 4),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_set_line_space_before(style.get(), -1),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_set_line_space_after(style.get(), 3),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_percent(style.get(), 1.5),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_px_exact(style.get(), 24),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_paragraph_style_get_line_height_in_percent(style.get(), &percent),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(percent, 1.5);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_percent(style.get(), 2),
            TEXTRA_STATUS_OK);
  float active = 0;
  textra_bool_t is_factor = TEXTRA_TRUE;
  ASSERT_EQ(textra_paragraph_style_get_line_height(style.get(), &active, &rule,
                                                   &is_factor),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(active, 24);
  EXPECT_EQ(rule, TEXTRA_LINE_HEIGHT_RULE_EXACT);
  EXPECT_FALSE(is_factor);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_px(
                style.get(), 17, TEXTRA_LINE_HEIGHT_RULE_AUTO),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_get_line_height(style.get(), &active, &rule,
                                                   &is_factor),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(active, 2);
  EXPECT_TRUE(is_factor);
  textra_paragraph_style_t* raw = nullptr;
  ASSERT_EQ(textra_paragraph_style_clone(style.get(), &raw), TEXTRA_STATUS_OK);
  Owner clone(raw, textra_paragraph_style_destroy);
  style.reset();
  ASSERT_EQ(textra_paragraph_style_get_line_height_in_px(clone.get(), &px),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(px, 17);
  tt::ParagraphStyle wrapper;
  ASSERT_EQ(wrapper.Assign(*clone), TEXTRA_STATUS_OK);
  EXPECT_EQ(wrapper.GetSpacingBeforeInPx(), -2);
  EXPECT_EQ(wrapper.GetSpacingAfterInPx(), 4);
  EXPECT_EQ(wrapper.GetLineSpaceBeforePx(), -1);
  EXPECT_EQ(wrapper.GetLineSpaceAfterPx(), 3);
  wrapper.SetLineHeightInPxAtLeast(30);
  EXPECT_EQ(wrapper.GetLineHeightInPercent(), 2);
  wrapper.SetLineHeightInPercent(1.25f);
  EXPECT_EQ(wrapper.GetLineHeightInPx(), 30);
  EXPECT_EQ(wrapper.GetLineHeightRule(), tt::RulerType::kAtLeast);
  ASSERT_EQ(
      textra_paragraph_style_set_line_height_in_px_at_least(clone.get(), 30),
      TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_get_line_height_rule(clone.get(), &rule),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(rule, TEXTRA_LINE_HEIGHT_RULE_AT_LEAST);
}
TEST(ParagraphStyleStorage, InvalidSpacingPropertiesPreserveExistingValues) {
  auto style = CreateStyle();
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_px_exact(style.get(), 20),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_paragraph_style_set_line_height_in_percent(style.get(), 1.25),
      TEXTRA_STATUS_OK);
  const auto check_unchanged = [&] {
    float px = 0, percent = 0;
    textra_line_height_rule_t rule = 0;
    EXPECT_EQ(textra_paragraph_style_get_line_height_in_px(style.get(), &px),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(textra_paragraph_style_get_line_height_in_percent(style.get(),
                                                                &percent),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(textra_paragraph_style_get_line_height_rule(style.get(), &rule),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(px, 20);
    EXPECT_EQ(percent, 1.25);
    EXPECT_EQ(rule, TEXTRA_LINE_HEIGHT_RULE_EXACT);
  };
  EXPECT_EQ(textra_paragraph_style_set_line_height_in_px(
                style.get(), -1, TEXTRA_LINE_HEIGHT_RULE_AUTO),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  check_unchanged();
  EXPECT_EQ(
      textra_paragraph_style_set_line_height_in_px(style.get(), 99, UINT8_MAX),
      TEXTRA_STATUS_UNSUPPORTED);
  check_unchanged();
  EXPECT_EQ(textra_paragraph_style_set_line_height_in_percent(
                style.get(), std::numeric_limits<float>::quiet_NaN()),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  check_unchanged();
  EXPECT_EQ(textra_paragraph_style_set_line_height_in_percent(style.get(), -1),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  check_unchanged();
  EXPECT_EQ(textra_paragraph_style_set_line_height_in_px_exact(nullptr, 20),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  float value = 99;
  EXPECT_EQ(textra_paragraph_style_get_line_height_in_px(nullptr, &value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(value, 99);
  EXPECT_EQ(
      textra_paragraph_style_get_line_height_in_percent(style.get(), nullptr),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paragraph_style_get_line_height_rule(style.get(), nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_percent(style.get(), 0),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paragraph_style_set_line_height_in_px(
                style.get(), 10, TEXTRA_LINE_HEIGHT_RULE_AUTO),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_percent(style.get(), 1),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paragraph_style_set_line_height_in_px(
                style.get(), 10, TEXTRA_LINE_HEIGHT_RULE_AUTO),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paragraph_style_set_line_height_in_percent(style.get(), 0),
            TEXTRA_STATUS_INVALID_ARGUMENT);
}
TEST(ParagraphStyleStorage,
     PunctuationQueryCopiesAndPreservesOutputBoundaries) {
  auto style = CreateStyle();
  textra_punctuation_compress_config_t config{
      sizeof(config), 0x3002, TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.5f, 0.6f, 0.7f};
  ASSERT_EQ(
      textra_paragraph_style_update_punctuation_config(style.get(), &config),
      TEXTRA_STATUS_OK);
  textra_punctuation_compress_config_t out{};
  out.struct_size = sizeof(out);
  ASSERT_EQ(
      textra_paragraph_style_get_punctuation_config(style.get(), 0x3002, &out),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(out.codepoint, config.codepoint);
  EXPECT_EQ(out.type, config.type);
  EXPECT_EQ(out.default_ratio, config.default_ratio);
  EXPECT_EQ(out.line_edge_ratio, config.line_edge_ratio);
  EXPECT_EQ(out.adjacent_ratio, config.adjacent_ratio);
  out.default_ratio = 0.25;
  textra_punctuation_compress_config_t second{};
  second.struct_size = sizeof(second);
  ASSERT_EQ(textra_paragraph_style_get_punctuation_config(style.get(), 0x3002,
                                                          &second),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(second.default_ratio, 0.5);
  EXPECT_EQ(
      textra_paragraph_style_get_punctuation_config(style.get(), 0x3001, &out),
      TEXTRA_STATUS_NOT_FOUND);
  EXPECT_EQ(out.default_ratio, 0.25);
  EXPECT_EQ(
      textra_paragraph_style_get_punctuation_config(style.get(), 0xd800, &out),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(out.codepoint, 0x3002u);
  struct Prefix {
    uint32_t struct_size;
    uint32_t canary;
  } prefix{sizeof(uint32_t), 0x12345678};
  EXPECT_EQ(
      textra_paragraph_style_get_punctuation_config(
          style.get(), 0x3002,
          reinterpret_cast<textra_punctuation_compress_config_t*>(&prefix)),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(prefix.canary, 0x12345678u);
  struct Future {
    textra_punctuation_compress_config_t value;
    uint32_t tail;
  } future{};
  future.value.struct_size = sizeof(future);
  future.tail = 0x87654321;
  EXPECT_EQ(textra_paragraph_style_get_punctuation_config(style.get(), 0x3002,
                                                          &future.value),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(future.value.struct_size, sizeof(future));
  EXPECT_EQ(future.value.type, TEXTRA_PUNCTUATION_TYPE_CLOSE);
  EXPECT_EQ(future.tail, 0x87654321u);
}
TEST(ParagraphStyleStorage,
     Utf32BorrowIncludesEmbeddedZeroAndIsCloneIndependent) {
  auto style = CreateStyle();
  const uint32_t* text = nullptr;
  uint32_t count = 99;
  ASSERT_EQ(
      textra_paragraph_style_get_ellipsis_utf32(style.get(), &text, &count),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(text, nullptr);
  EXPECT_EQ(count, 0u);
  const char utf8[] = {'A', 0, '\xf0', '\x9f', '\x98', '\x80'};
  ASSERT_EQ(
      textra_paragraph_style_set_ellipsis(style.get(), utf8, sizeof(utf8)),
      TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_paragraph_style_get_ellipsis_utf32(style.get(), &text, &count),
      TEXTRA_STATUS_OK);
  ASSERT_NE(text, nullptr);
  ASSERT_EQ(count, 3u);
  EXPECT_EQ(text[0], 65u);
  EXPECT_EQ(text[1], 0u);
  EXPECT_EQ(text[2], 0x1f600u);
  const auto* borrowed = text;
  ASSERT_EQ(textra_paragraph_style_set_spacing_before(style.get(), 12),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_paragraph_style_get_ellipsis_utf32(style.get(), &text, &count),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(text, borrowed);
  textra_paragraph_style_t* raw = nullptr;
  ASSERT_EQ(textra_paragraph_style_clone(style.get(), &raw), TEXTRA_STATUS_OK);
  Owner clone(raw, textra_paragraph_style_destroy);
  const uint32_t* copied = nullptr;
  ASSERT_EQ(
      textra_paragraph_style_get_ellipsis_utf32(clone.get(), &copied, &count),
      TEXTRA_STATUS_OK);
  EXPECT_NE(copied, borrowed);
  style.reset();
  EXPECT_EQ(copied[2], 0x1f600u);
  EXPECT_EQ(textra_paragraph_style_get_ellipsis_utf32(nullptr, &text, &count),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(text, nullptr);
  EXPECT_EQ(count, 0u);
  count = 99;
  EXPECT_EQ(
      textra_paragraph_style_get_ellipsis_utf32(clone.get(), nullptr, &count),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(count, 0u);
  ASSERT_EQ(textra_paragraph_style_set_ellipsis(clone.get(), nullptr, 0),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_paragraph_style_get_ellipsis_utf32(clone.get(), &text, &count),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(text, nullptr);
  EXPECT_EQ(count, 0u);
}
}  // namespace
