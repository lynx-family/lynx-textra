// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/textlayout/style/style.h"

#include <cmath>
#include <memory>

#include "src/capi/textra_style_internal.h"
#include "src/textlayout/tt_shaper.h"

namespace ttoffice {
namespace tttext {
Style::Style() : impl_(nullptr, textra_style_destroy) {
  textra_style_t* style = nullptr;
  textra_style_create(&style);
  impl_.reset(style);
}
Style::Style(textra_style_t* style, void (*destroy)(textra_style_t*))
    : impl_(style, destroy) {}
Style::Style(const Style& other) : Style(other.GetImpl()) {}
Style::Style(const textra_style_t& other) : Style() {
  CopyStyle(impl_.get(), &other);
}
Style& Style::operator=(const Style& other) { return *this = other.GetImpl(); }
Style& Style::operator=(const textra_style_t& other) {
  CopyStyle(impl_.get(), &other);
  ClearShapeStyle();
  return *this;
}
Style::~Style() = default;
textra_style_t& Style::GetImpl() { return *impl_; }
const textra_style_t& Style::GetImpl() const { return *impl_; }
const Style& Style::DefaultStyle() {
  static const Style kDefaultStyle;
  return kDefaultStyle;
}
void Style::Reset() { impl_->flags = 0; }
void Style::ClearShapeStyle() const {
  shape_style_.Reset(GetDefaultShapeStyle());
}
const ShapeStyle& Style::GetShapeStyle() const {
  shape_style_.Reset(impl_->shape_style);
  return shape_style_;
}
const FontDescriptor& Style::GetFontDescriptor() const {
  return impl_->shape_style->font_descriptor;
}
void Style::SetFontDescriptor(const FontDescriptor& descriptor) {
  ClearShapeStyle();
  textra_style_set_font_descriptor(impl_.get(), &descriptor);
}
float Style::GetTextSize() const {
  return static_cast<float>(impl_->shape_style->text_size);
}
void Style::SetTextSize(const float& value) {
  ClearShapeStyle();
  textra_style_set_text_size(impl_.get(), static_cast<float>(value));
}
float Style::GetTextScale() const {
  return static_cast<float>(impl_->shape_style->text_scale);
}
void Style::SetTextScale(const float& value) {
  ClearShapeStyle();
  textra_style_set_text_scale(impl_.get(), static_cast<float>(value));
}
textra_color_t Style::GetForegroundColor() const {
  return static_cast<textra_color_t>(impl_->foreground_color);
}
void Style::SetForegroundColor(const textra_color_t& value) {
  textra_style_set_foreground_color(impl_.get(), static_cast<uint32_t>(value));
}
textra_color_t Style::GetBackgroundColor() const {
  return static_cast<textra_color_t>(impl_->background_color);
}
void Style::SetBackgroundColor(const textra_color_t& value) {
  textra_style_set_background_color(impl_.get(), static_cast<uint32_t>(value));
}
textra_color_t Style::GetDecorationColor() const {
  return static_cast<textra_color_t>(impl_->decoration_color);
}
void Style::SetDecorationColor(const textra_color_t& value) {
  textra_style_set_decoration_color(impl_.get(), static_cast<uint32_t>(value));
}
DecorationType Style::GetDecorationType() const {
  return static_cast<DecorationType>(impl_->decoration_type);
}
void Style::SetDecorationType(const DecorationType& value) {
  textra_style_set_decoration_type(impl_.get(),
                                   static_cast<textra_decoration_t>(value));
}
LineType Style::GetDecorationStyle() const {
  return static_cast<LineType>(impl_->decoration_style);
}
void Style::SetDecorationStyle(const LineType& value) {
  textra_style_set_decoration_style(impl_.get(),
                                    static_cast<textra_line_style_t>(value));
}
float Style::GetDecorationThicknessMultiplier() const {
  return static_cast<float>(impl_->decoration_thickness_multiplier);
}
void Style::SetDecorationThicknessMultiplier(const float& value) {
  textra_style_set_decoration_thickness_multiplier(impl_.get(),
                                                   static_cast<float>(value));
}
float Style::GetDecorationElementLength() const {
  return static_cast<float>(impl_->decoration_element_length);
}
void Style::SetDecorationElementLength(const float& value) {
  textra_style_set_decoration_element_length(impl_.get(),
                                             static_cast<float>(value));
}
float Style::GetDecorationGapLength() const {
  return static_cast<float>(impl_->decoration_gap_length);
}
void Style::SetDecorationGapLength(const float& value) {
  textra_style_set_decoration_gap_length(impl_.get(),
                                         static_cast<float>(value));
}
float Style::GetDecorationSideMargin() const {
  return static_cast<float>(impl_->decoration_side_margin);
}
void Style::SetDecorationSideMargin(const float& value) {
  textra_style_set_decoration_side_margin(impl_.get(),
                                          static_cast<float>(value));
}
bool Style::GetBold() const { return static_cast<bool>(impl_->bold); }
void Style::SetBold(const bool& value) {
  textra_style_set_bold(impl_.get(), static_cast<textra_bool_t>(value));
}
bool Style::GetItalic() const { return static_cast<bool>(impl_->italic); }
void Style::SetItalic(const bool& value) {
  textra_style_set_italic(impl_.get(), static_cast<textra_bool_t>(value));
}
CharacterVerticalAlignment Style::GetVerticalAlignment() const {
  return static_cast<CharacterVerticalAlignment>(impl_->vertical_alignment);
}
void Style::SetVerticalAlignment(const CharacterVerticalAlignment& value) {
  textra_style_set_vertical_alignment(
      impl_.get(), static_cast<textra_character_alignment_t>(value));
  ClearShapeStyle();
}
float Style::GetWordSpacing() const {
  return static_cast<float>(impl_->word_spacing);
}
void Style::SetWordSpacing(const float& value) {
  textra_style_set_word_spacing(impl_.get(), static_cast<float>(value));
}
float Style::GetLetterSpacing() const {
  return static_cast<float>(impl_->letter_spacing);
}
void Style::SetLetterSpacing(const float& value) {
  textra_style_set_letter_spacing(impl_.get(), static_cast<float>(value));
  ClearShapeStyle();
}
WordBreakType Style::GetWordBreak() const {
  return static_cast<WordBreakType>(impl_->word_break);
}
void Style::SetWordBreak(const WordBreakType& value) {
  textra_style_set_word_break(impl_.get(),
                              static_cast<textra_word_break_t>(value));
}
float Style::GetBaselineOffset() const {
  return static_cast<float>(impl_->baseline_offset);
}
void Style::SetBaselineOffset(const float& value) {
  textra_style_set_baseline_offset(impl_.get(), static_cast<float>(value));
}
float Style::GetTextSkew() const {
  return static_cast<float>(impl_->text_skew);
}
void Style::SetTextSkew(const float& value) {
  textra_style_set_text_skew(impl_.get(), static_cast<float>(value));
}
float Style::GetScaledTextSize() const {
  return impl_->shape_style->text_size * impl_->shape_style->text_scale;
}
bool Style::HasAttribute(AttributeType type) const {
  return impl_->flags & (1u << type);
}
bool Style::HasStyleAttribute(AttrType flags) const {
  return impl_->flags & flags;
}
void Style::SetTextStrokeStyle(const textra_color_t& color, float width) {
  if (std::isinf(width)) width = 0;
  width = std::fmin(std::fmax(width, 0.0f), UINT16_MAX / 10.f);
  textra_style_set_text_stroke(impl_.get(), color, width);
}
textra_color_t Style::GetTextStrokeColor() const {
  return static_cast<uint32_t>(impl_->text_stroke);
}
float Style::GetTextStrokeWidth() const {
  return static_cast<uint16_t>(impl_->text_stroke >> 32) / 10.f;
}
uint64_t Style::GetTextStrokeValue() const { return impl_->text_stroke; }
void Style::SetTextStrokeValue(uint64_t value) {
  impl_->text_stroke = value;
  impl_->flags |= TextStrokeStyleFlag;
}
textra_paint_t* Style::GetForegroundPainter() const {
  return impl_->foreground_painter;
}
void Style::SetForegroundPainter(textra_paint_t* value) {
  impl_->foreground_painter = value;
  impl_->flags |= ForegroundPainterFlag;
}
textra_paint_t* Style::GetBackgroundPainter() const {
  return impl_->background_painter;
}
void Style::SetBackgroundPainter(textra_paint_t* value) {
  impl_->background_painter = value;
  impl_->flags |= BackgroundPainterFlag;
}
std::shared_ptr<const textra_resolved_gradient_t> Style::GetForegroundGradient()
    const {
  textra_resolved_gradient_t* gradient = nullptr;
  if (textra_style_get_foreground_gradient(impl_.get(), &gradient) !=
      TEXTRA_STATUS_OK)
    return nullptr;
  return {gradient, textra_resolved_gradient_destroy};
}
void Style::SetForegroundGradient(
    std::shared_ptr<const textra_resolved_gradient_t> gradient) {
  textra_style_set_foreground_gradient(
      impl_.get(), const_cast<textra_resolved_gradient_t*>(gradient.get()));
}
Style::TextShadowList Style::GetTextShadowList() const {
  if (!impl_->shadow_count) return {};
  return {impl_->shadows, impl_->shadows + impl_->shadow_count};
}
void Style::SetTextShadowList(const TextShadowList& shadows) {
  textra_style_set_text_shadows(impl_.get(), shadows.data(),
                                static_cast<uint32_t>(shadows.size()));
}
const textra_host_paint_t* Style::GetHostForegroundPaint() const {
  return impl_->foreground_paint;
}
void Style::SetHostForegroundPaint(const textra_host_paint_t* paint) {
  textra_style_set_foreground_paint(impl_.get(), paint);
}

}  // namespace tttext
}  // namespace ttoffice
