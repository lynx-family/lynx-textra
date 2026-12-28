// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_TEXTLAYOUT_STYLE_PARAGRAPH_STYLE_H_
#define SRC_TEXTLAYOUT_STYLE_PARAGRAPH_STYLE_H_
#include <memory>
#include <string>
#include <vector>

#include "src/capi/textra_paragraph_style_internal.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_definition.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/style_attributes.h"
namespace ttoffice {
namespace tttext {
// Compatibility facade. All owned paragraph attributes live in the C record.
class ParagraphStyle {
 public:
  ParagraphStyle();
  ParagraphStyle(const ParagraphStyle& other);
  ParagraphStyle& operator=(const ParagraphStyle& other);
  ~ParagraphStyle() = default;
  textra_paragraph_style_t& GetCStyle() { return *data_; }
  const textra_paragraph_style_t& GetCStyle() const { return *data_; }
  textra_status_t Assign(const textra_paragraph_style_t& style);
  const Style& GetDefaultStyle() const { return default_style_; }
  const Style& GetDefaultStyleImpl() const { return default_style_; }
  void SetDefaultStyle(const Style& style) {
    textra_paragraph_style_set_default_style(data_.get(), &style.GetImpl());
    default_style_.ClearShapeStyle();
  }
  ParagraphHorizontalAlignment GetHorizontalAlign() const {
    return static_cast<ParagraphHorizontalAlignment>(
        data_->horizontal_alignment);
  }
  void SetHorizontalAlign(ParagraphHorizontalAlignment value) {
    textra_paragraph_style_set_horizontal_alignment(
        data_.get(), static_cast<textra_horizontal_alignment_t>(value));
  }
  float GetMaxJustifyRatio() const { return data_->max_justify_ratio; }
  void SetMaxJustifyRatio(float value) {
    textra_paragraph_style_set_float_property(
        data_.get(), TEXTRA_PROPERTY_MAX_JUSTIFY_RATIO, value);
  }
  ParagraphVerticalAlignment GetVerticalAlign() const {
    return static_cast<ParagraphVerticalAlignment>(data_->vertical_alignment);
  }
  void SetVerticalAlign(ParagraphVerticalAlignment value) {
    textra_paragraph_style_set_vertical_alignment(
        data_.get(), static_cast<textra_vertical_alignment_t>(value));
  }
  DominantBaseline GetDominantBaseline() const {
    return static_cast<DominantBaseline>(data_->dominant_baseline);
  }
  void SetDominantBaseline(DominantBaseline value) {
    textra_paragraph_style_set_dominant_baseline(
        data_.get(), static_cast<textra_dominant_baseline_t>(value));
  }
  WriteDirection GetWriteDirection() const {
    return static_cast<WriteDirection>(data_->write_direction);
  }
  void SetWriteDirection(WriteDirection value) {
    textra_paragraph_style_set_write_direction(
        data_.get(), static_cast<textra_write_direction_t>(value));
  }
  LineHeightTrim GetLineHeightTrim() const {
    return static_cast<LineHeightTrim>(data_->line_height_trim);
  }
  void SetLineHeightTrim(LineHeightTrim value) {
    textra_paragraph_style_set_line_height_trim(
        data_.get(), static_cast<textra_line_height_trim_t>(value));
  }
  InlineVerticalAlignmentMode GetInlineVerticalAlignmentMode() const {
    return static_cast<InlineVerticalAlignmentMode>(
        data_->inline_alignment_mode);
  }
  void SetInlineVerticalAlignmentMode(InlineVerticalAlignmentMode value) {
    textra_paragraph_style_set_inline_alignment_mode(
        data_.get(), static_cast<textra_inline_alignment_mode_t>(value));
  }
  OverflowWrap GetOverflowWrap() const {
    return static_cast<OverflowWrap>(data_->overflow_wrap);
  }
  void SetOverflowWrap(OverflowWrap value) {
    textra_paragraph_style_set_overflow_wrap(
        data_.get(), static_cast<textra_overflow_wrap_t>(value));
  }
  PunctuationCompressOption GetPunctuationCompressOptions() const {
    return static_cast<PunctuationCompressOption>(data_->punctuation_compress);
  }
  void SetPunctuationCompressOptions(PunctuationCompressOption value) {
    textra_paragraph_style_set_punctuation_compress(
        data_.get(), static_cast<textra_punctuation_compress_t>(value));
  }
  float GetSpacingBeforeInPx() const { return data_->spacing.before_px; }
  void SetSpacingBeforeInPx(float value) {
    textra_paragraph_style_set_spacing_before(data_.get(), value);
    RefreshSpacingView();
  }
  float GetSpacingAfterInPx() const { return data_->spacing.after_px; }
  void SetSpacingAfterInPx(float value) {
    textra_paragraph_style_set_spacing_after(data_.get(), value);
    RefreshSpacingView();
  }
  float GetLineSpaceBeforePx() const {
    return data_->spacing.line_space_before_px;
  }
  void SetLineSpaceBeforePx(float value) {
    textra_paragraph_style_set_line_space_before(data_.get(), value);
    RefreshSpacingView();
  }
  float GetLineSpaceAfterPx() const {
    return data_->spacing.line_space_after_px;
  }
  void SetLineSpaceAfterPx(float value) {
    textra_paragraph_style_set_line_space_after(data_.get(), value);
    RefreshSpacingView();
  }
  float GetStartIndentInPx() const { return data_->indent.start; }
  void SetStartIndentInPx(float value) {
    textra_paragraph_style_set_start_indent(data_.get(), value);
  }
  int32_t GetStartIndentInCharCnt() const { return data_->indent.start_chars; }
  void SetStartIndentInCharCnt(int32_t value) {
    textra_paragraph_style_set_start_indent_in_chars(data_.get(), value);
  }
  float GetEndIndentInPx() const { return data_->indent.end; }
  void SetEndIndentInPx(float value) {
    textra_paragraph_style_set_end_indent(data_.get(), value);
  }
  int32_t GetEndIndentInCharCnt() const { return data_->indent.end_chars; }
  void SetEndIndentInCharCnt(int32_t value) {
    textra_paragraph_style_set_end_indent_in_chars(data_.get(), value);
  }
  float GetFirstLineIndentInPx() const { return data_->indent.first_line; }
  void SetFirstLineIndentInPx(float value) {
    textra_paragraph_style_set_first_line_indent(data_.get(), value);
  }
  int32_t GetFirstLineIndentInCharCnt() const {
    return data_->indent.first_line_chars;
  }
  void SetFirstLineIndentInCharCnt(int32_t value) {
    textra_paragraph_style_set_first_line_indent_in_chars(data_.get(), value);
  }
  float GetHangingIndentInPx() const { return data_->indent.hanging; }
  void SetHangingIndentInPx(float value) {
    textra_paragraph_style_set_hanging_indent(data_.get(), value);
  }
  int32_t GetHangingIndentInCharCnt() const {
    return data_->indent.hanging_chars;
  }
  void SetHangingIndentInCharCnt(int32_t value) {
    textra_paragraph_style_set_hanging_indent_in_chars(data_.get(), value);
  }
  bool LineHeightOverride() const { return data_->line_height_override != 0; }
  void SetLineHeightOverride(bool value) {
    textra_paragraph_style_set_line_height_override(data_.get(), value);
  }
  bool HalfLeading() const { return data_->half_leading != 0; }
  void SetHalfLeading(bool value) {
    textra_paragraph_style_set_half_leading(data_.get(), value);
  }
  bool EnableTextBounds() const { return data_->text_bounds_enabled != 0; }
  void EnableTextBounds(bool value) {
    textra_paragraph_style_set_text_bounds_enabled(data_.get(), value);
  }
  bool EllipsisUsesDefaultForeground() const {
    return data_->ellipsis_uses_default_foreground != 0;
  }
  void SetEllipsisUsesDefaultForeground(bool value) {
    textra_paragraph_style_set_ellipsis_uses_default_foreground(data_.get(),
                                                                value);
  }
  uint32_t GetMaxLines() const { return data_->max_lines; }
  void SetMaxLines(uint32_t value) {
    textra_paragraph_style_set_max_lines(data_.get(), value);
  }
  float GetLineHeightInPx() const { return data_->spacing.line_px; }
  float GetLineHeightInPercent() const { return data_->spacing.line_percent; }
  RulerType GetLineHeightRule() const {
    return static_cast<RulerType>(data_->spacing.line_rule);
  }
  void SetLineHeightInPx(float value, RulerType rule) {
    textra_paragraph_style_set_line_height_in_px(
        data_.get(), value, static_cast<textra_line_height_rule_t>(rule));
    RefreshSpacingView();
  }
  void SetLineHeightInPxExact(float value) {
    SetLineHeightInPx(value, RulerType::kExact);
  }
  void SetLineHeightInPxAtLeast(float value) {
    SetLineHeightInPx(value, RulerType::kAtLeast);
  }
  void SetLineHeightInPercent(float value) {
    textra_paragraph_style_set_line_height_in_percent(data_.get(), value);
    RefreshSpacingView();
  }
  const Spacing& GetSpacing() const { return spacing_view_; }
  void SetSpacing(const Spacing& spacing);
  void SetEllipsis(const std::u16string& text);
  void SetEllipsis(const char* text);
  void SetEllipsis(RunDelegateRef delegate);
  const std::u32string& GetEllipsis() const { return ellipsis_view_; }
  const RunDelegateRef& GetEllipsisDelegate() const {
    return ellipsis_delegate_view_;
  }
  void AllowBreakAroundPunctuation(bool allowed) {
    textra_paragraph_style_set_break_around_punctuation_allowed(data_.get(),
                                                                allowed);
  }
  LineBreakStrategy GetLineBreakStrategy() const {
    return static_cast<LineBreakStrategy>(data_->line_break_strategy);
  }
  bool HasPunctuationCompressOption(PunctuationCompressOption option) const {
    return (data_->punctuation_compress & static_cast<uint8_t>(option)) != 0;
  }
  bool IsPunctuationCompressionEnabled() const {
    return data_->punctuation_compress != 0 &&
           data_->punctuation_config_count != 0;
  }
  void UpdatePunctuationCompressConfig(const PunctuationCompressConfig& config);
  const PunctuationCompressConfig* FindPunctuationCompressConfig(
      char32_t codepoint) const;

 private:
  void RefreshViews();
  void RefreshSpacingView();
  void RefreshEllipsisView();
  void RefreshPunctuationViews();
  std::unique_ptr<textra_paragraph_style_t,
                  decltype(&textra_paragraph_style_destroy)>
      data_;
  // Typed views required by the original reference-returning interface.
  Style default_style_;
  Spacing spacing_view_;
  std::u32string ellipsis_view_;
  RunDelegateRef ellipsis_delegate_view_;
  std::vector<PunctuationCompressConfig> punctuation_views_;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_STYLE_PARAGRAPH_STYLE_H_
