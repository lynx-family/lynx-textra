// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include "src/textlayout/style/paragraph_style.h"

#include <cstring>
#include <utility>

#include "src/textlayout/utils/u_8_string.h"
namespace ttoffice {
namespace tttext {
namespace {
textra_paragraph_style_t* CreateParagraphStyle() {
  textra_paragraph_style_t* style = nullptr;
  textra_paragraph_style_create(&style);
  return style;
}
void LeaveBorrowedStyle(textra_style_t*) {}
}  // namespace
ParagraphStyle::ParagraphStyle()
    : data_(CreateParagraphStyle(), textra_paragraph_style_destroy),
      default_style_(data_->default_style, LeaveBorrowedStyle) {
  RefreshViews();
}
ParagraphStyle::ParagraphStyle(const ParagraphStyle& other) : ParagraphStyle() {
  Assign(other.GetCStyle());
}
ParagraphStyle& ParagraphStyle::operator=(const ParagraphStyle& other) {
  if (this != &other) Assign(other.GetCStyle());
  return *this;
}
textra_status_t ParagraphStyle::Assign(const textra_paragraph_style_t& style) {
  const auto status = CopyParagraphStyle(data_.get(), &style);
  if (status == TEXTRA_STATUS_OK) {
    default_style_.impl_.reset(data_->default_style);
    default_style_.ClearShapeStyle();
    RefreshViews();
  }
  return status;
}
void ParagraphStyle::RefreshViews() {
  RefreshSpacingView();
  RefreshEllipsisView();
  RefreshPunctuationViews();
}
void ParagraphStyle::RefreshEllipsisView() {
  ellipsis_view_.clear();
  for (uint32_t i = 0; i < data_->ellipsis_count; ++i)
    ellipsis_view_.push_back(static_cast<char32_t>(data_->ellipsis[i]));
  ellipsis_delegate_view_ = data_->ellipsis_delegate
                                ? RetainRunDelegateRef(data_->ellipsis_delegate)
                                : RunDelegateRef{};
}
void ParagraphStyle::RefreshSpacingView() {
  spacing_view_.after_auto_spacing_ =
      static_cast<bool>(data_->spacing.after_auto_spacing);
  spacing_view_.before_auto_spacing_ =
      static_cast<bool>(data_->spacing.before_auto_spacing);
  spacing_view_.after_px_ = static_cast<float>(data_->spacing.after_px);
  spacing_view_.before_px_ = static_cast<float>(data_->spacing.before_px);
  spacing_view_.after_line_percent_ =
      static_cast<float>(data_->spacing.after_line_percent);
  spacing_view_.before_line_percent_ =
      static_cast<float>(data_->spacing.before_line_percent);
  spacing_view_.line_px_ = static_cast<float>(data_->spacing.line_px);
  spacing_view_.line_percent_ = static_cast<float>(data_->spacing.line_percent);
  spacing_view_.line_rule_ = static_cast<RulerType>(data_->spacing.line_rule);
  spacing_view_.line_space_before_px_ =
      static_cast<float>(data_->spacing.line_space_before_px);
  spacing_view_.line_space_after_px_ =
      static_cast<float>(data_->spacing.line_space_after_px);
}
void ParagraphStyle::SetSpacing(const Spacing& value) {
  data_->spacing.after_auto_spacing = value.after_auto_spacing_;
  data_->spacing.before_auto_spacing = value.before_auto_spacing_;
  data_->spacing.after_px = value.after_px_;
  data_->spacing.before_px = value.before_px_;
  data_->spacing.after_line_percent = value.after_line_percent_;
  data_->spacing.before_line_percent = value.before_line_percent_;
  data_->spacing.line_px = value.line_px_;
  data_->spacing.line_percent = value.line_percent_;
  data_->spacing.line_rule =
      static_cast<textra_line_height_rule_t>(value.line_rule_);
  data_->spacing.line_space_before_px = value.line_space_before_px_;
  data_->spacing.line_space_after_px = value.line_space_after_px_;
  RefreshSpacingView();
}
void ParagraphStyle::SetEllipsis(const std::u16string& text) {
  const auto utf32 =
      base::U16StringToU32(text.data(), static_cast<uint32_t>(text.size()));
  const auto utf8 =
      base::U32StringToU8(utf32.data(), static_cast<uint32_t>(utf32.size()));
  if (textra_paragraph_style_set_ellipsis(data_.get(), utf8.data(),
                                          static_cast<uint32_t>(utf8.size())) ==
      TEXTRA_STATUS_OK)
    RefreshEllipsisView();
}
void ParagraphStyle::SetEllipsis(const char* text) {
  if (textra_paragraph_style_set_ellipsis(
          data_.get(), text, text ? static_cast<uint32_t>(strlen(text)) : 0) ==
      TEXTRA_STATUS_OK)
    RefreshEllipsisView();
}
void ParagraphStyle::SetEllipsis(RunDelegateRef delegate) {
  textra_paragraph_style_set_ellipsis_delegate(data_.get(), delegate.get());
  RefreshEllipsisView();
}
void ParagraphStyle::RefreshPunctuationViews() {
  punctuation_views_.clear();
  punctuation_views_.reserve(data_->punctuation_config_count);
  for (uint32_t i = 0; i < data_->punctuation_config_count; ++i) {
    const auto& config = data_->punctuation_configs[i];
    punctuation_views_.push_back({static_cast<char32_t>(config.codepoint),
                                  static_cast<PunctuationType>(config.type),
                                  config.default_ratio, config.line_edge_ratio,
                                  config.adjacent_ratio});
  }
}
void ParagraphStyle::UpdatePunctuationCompressConfig(
    const PunctuationCompressConfig& config) {
  const textra_punctuation_compress_config_t value = {
      sizeof(value),
      static_cast<uint32_t>(config.unicode),
      static_cast<textra_punctuation_type_t>(config.type),
      config.default_compress_ratio,
      config.line_edge_compress_ratio,
      config.adjacent_compress_ratio};
  if (textra_paragraph_style_update_punctuation_config(data_.get(), &value) ==
      TEXTRA_STATUS_OK)
    RefreshPunctuationViews();
}
const PunctuationCompressConfig* ParagraphStyle::FindPunctuationCompressConfig(
    char32_t codepoint) const {
  const auto* value = FindParagraphPunctuationConfig(
      data_.get(), static_cast<uint32_t>(codepoint));
  return value ? &punctuation_views_[value - data_->punctuation_configs]
               : nullptr;
}

}  // namespace tttext
}  // namespace ttoffice
