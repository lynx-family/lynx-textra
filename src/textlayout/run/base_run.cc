// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/run/base_run.h"

#include "src/textlayout/layout_definition.h"
#include "src/textlayout/paragraph.h"

#include <cmath>
#include <memory>
#include <utility>

#include "src/capi/textra_internal.h"
#include "src/capi/textra_run_delegate_internal.h"
#include "src/capi/textra_style_internal.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/paragraph_impl.h"
#include "src/textlayout/shape_cache.h"
#include "src/textlayout/style/style_manager.h"
#include "src/textlayout/tt_shaper.h"
#include "src/textlayout/utils/float_comparison.h"
#include "src/textlayout/utils/tt_rectf.h"
#include "src/textlayout/utils/u_8_string.h"

namespace ttoffice {
namespace tttext {
std::pair<RunType, const char*>* BaseRun::ControlRunList() {
  static std::pair<RunType, const char*> list[] = {
      {RunType::kNLFRun, base::NLF_STR()},
      {RunType::kCRLFRun, base::CRLF_STR()},
      {RunType::kCRRun, base::CR_STR()},
      {RunType::kLFRun, base::LF_STR()},
      {RunType::kTabRun, base::TAB_STR()},
      {RunType::kFFRun, base::FF_STR()}};
  return list;
}

const char** BaseRun::SpaceList() {
  static const char* list[] = {base::SPACE_STR(), base::ZWS_STR(),
                               base::NBS_STR()};
  return list;
}

float BaseRun::GetWidth(uint32_t char_start_in_run, uint32_t char_count) const {
  return GetRawWidth(char_start_in_run, char_count) -
         (char_start_in_run == 0 && char_count == GetCharCount()
              ? GetPunctuationCompression()
              : 0) +
         std::abs(GetSkewExtraWidth());
}

float BaseRun::GetRawWidth(uint32_t char_start_in_run,
                           uint32_t char_count) const {
  if (GetType() == RunType::kInlineObject ||
      GetType() == RunType::kFloatObject) {
    TTASSERT(delegate_ != nullptr);
    return delegate_->metrics.advance;
  }
  if (GetCharCount() == 0 || char_count == 0) return 0;
  TTASSERT(char_count <= GetEndCharPos() - char_start_in_run);
  TTASSERT(shape_result_.Valid());
  TTASSERT(char_start_in_run < GetCharCount() && char_count <= GetCharCount());
  auto letter_spacing = layout_style_.GetImpl().letter_spacing;
  return shape_result_.MeasureWidth(char_start_in_run, char_count,
                                    letter_spacing);
}
float BaseRun::MeasureRunByWidth(uint32_t& break_pos_in_run,
                                 float max_width) const {
  return MeasureRunByWidth(break_pos_in_run, 0.f, max_width);
}
float BaseRun::MeasureRunByWidth(uint32_t& break_pos_in_run,
                                 float current_line_width,
                                 float line_max_width) const {
  TTASSERT(break_pos_in_run < GetCharCount());
  TTASSERT(shape_result_.Valid());
  if (shape_result_.GlyphCount() == 0) {
    break_pos_in_run = GetCharCount();
    return 0;
  }
  const LineBreakerWithLittleRounding line_breaker(line_max_width);
  auto advance_width = 0.f;
  auto width = 0.f;
  auto& idx = break_pos_in_run;
  uint32_t prev_glyph_id = -1;
  auto letter_spacing = layout_style_.GetImpl().letter_spacing;
  const auto width_adjustment =
      std::abs(GetSkewExtraWidth()) - GetPunctuationCompression();
  while (idx < GetCharCount()) {
    TTASSERT(idx < shape_result_.CharCount());
    auto glyph_id = shape_result_.CharToGlyph(idx);
    TTASSERT(glyph_id < shape_result_.GlyphCount());
    if (glyph_id != prev_glyph_id) {
      const auto ww = shape_result_.Advances(glyph_id)[0] + letter_spacing;
      const auto next_advance_width = advance_width + ww;
      if (line_breaker.BreakLine(current_line_width + next_advance_width +
                                 width_adjustment)) {
        break;
      }
      advance_width = next_advance_width;
      width = advance_width + width_adjustment;
    }
    idx++;
    prev_glyph_id = glyph_id;
  }
  return width;
}
float BaseRun::GetSkewExtraWidth() const {
  if (GetCharCount() == 0 || (!IsTextRun() && GetType() != RunType::kGhostRun))
    return 0;

  const auto& source_font = shape_result_.FontByCharId(0);
  if (source_font == nullptr) return 0;

  const auto& shape_style = layout_style_.GetShapeStyle();
  auto skew = layout_style_.GetImpl().text_skew;
  if (TypefaceNeedsFakeItalic(source_font->typeface,
                              &shape_style.GetFontDescriptor().font_style) ||
      layout_style_.GetItalic())
    skew += FAKE_ITALIC_SKEW;
  if (FloatsEqual(skew, 0)) return 0;

  auto* manager = paragraph_ ? paragraph_->GetFontManager() : nullptr;
  const auto font =
      GetFontAtSize(source_font, shape_style.GetFontSize(), manager);
  const auto* font_info = textra_font_get_metrics(font.get());
  return skew * std::abs(font_info->ascent);
}
LayoutMetrics BaseRun::CalculateLayoutMetrics(uint32_t start_char,
                                              uint32_t char_count,
                                              float font_size,
                                              bool align_with_bbox) const {
  LayoutMetrics layout_metrics;
  auto source_font = shape_result_.FontByCharId(start_char);
  if (source_font == nullptr) {
    // Keep a nominal em of line height when no source_font is available. Ink
    // bounds remain empty; the logical text still participates in line
    // breaking.
    return align_with_bbox ? LayoutMetrics{} : LayoutMetrics{-font_size, 0};
  }

  auto* manager = paragraph_ ? paragraph_->GetFontManager() : nullptr;
  const auto font = GetFontAtSize(source_font, font_size, manager);
  if (align_with_bbox) {
    auto glyph_start = shape_result_.CharToGlyph(start_char);
    auto glyph_end = shape_result_.CharToGlyph(start_char + char_count);
    auto glyph_count = glyph_end - glyph_start;
    std::vector<GlyphID> glyph_data(glyph_count, 0);
    for (auto k = glyph_start; k < glyph_count; k++) {
      glyph_data[k - glyph_start] = shape_result_.Glyphs(k);
    }
    float rect_ltrb[4] = {0, 0, 0, 0};
    {
      auto* callback_font = font.get();
      textra_rect_t bounds{};
      if (callback_font && callback_font->callbacks.width_bounds)
        callback_font->callbacks.width_bounds(
            callback_font->userdata, callback_font, glyph_data.data(),
            static_cast<uint32_t>(glyph_data.size()), &bounds);
      if (!std::isfinite(bounds.left) || !std::isfinite(bounds.top) ||
          !std::isfinite(bounds.right) || !std::isfinite(bounds.bottom))
        bounds = {};
      auto* callback_output = rect_ltrb;
      callback_output[0] = bounds.left;
      callback_output[1] = bounds.top;
      callback_output[2] = bounds.right;
      callback_output[3] = bounds.bottom;
    }
    layout_metrics.UpdateMaxAscent(rect_ltrb[1]);
    layout_metrics.UpdateMaxDescent(rect_ltrb[3]);
  } else {
    const auto* font_info = textra_font_get_metrics(font.get());
    layout_metrics.UpdateMaxAscent(font_info->ascent);
    layout_metrics.UpdateMaxDescent(font_info->descent);

    if (paragraph_->GetParagraphStyle().LineHeightOverride()) {
      if (paragraph_->GetParagraphStyle().HalfLeading()) {
        auto diff = (layout_metrics.GetHeight() - font_size) / 2;
        layout_metrics.max_ascent_ += diff;
        layout_metrics.max_descent_ -= diff;
      } else {
        auto ratio = font_size / layout_metrics.GetHeight();
        layout_metrics.max_ascent_ *= ratio;
        layout_metrics.max_descent_ *= ratio;
      }
    }
  }
  return layout_metrics;
}
void BaseRun::SetRunDelegate(RunDelegateRef delegate) {
  TTASSERT(GetType() == RunType::kInlineObject ||
           GetType() == RunType::kFloatObject);
  if (!delegate) return;
  delegate_ = std::move(delegate);
  textra_capi::Fail(RefreshRunDelegate(delegate_.get()));
}
void BaseRun::Layout() {
  if (run_type_ == RunType::kFloatObject ||
      run_type_ == RunType::kInlineObject) {
    metrics_ =
        LayoutMetrics{delegate_->metrics.ascent, delegate_->metrics.descent};
    scaled_metrics_ = metrics_;
  } else {
    auto align_with_bbox =
        paragraph_->GetParagraphStyle().EnableTextBounds();
    uint32_t start_char = 0u;
    auto current_char = start_char;
    auto end_char = GetCharCount();
    while (current_char <= end_char) {
      if (current_char == end_char ||
          shape_result_.FontByCharId(current_char) !=
              shape_result_.FontByCharId(start_char)) {
        auto metrics = CalculateLayoutMetrics(
            start_char, current_char - start_char,
            layout_style_.GetImpl().shape_style->text_size, false);
        metrics_.UpdateMax(metrics);
        start_char = current_char;
      }
      current_char++;
    }
    if (FloatsEqual(layout_style_.GetImpl().shape_style->text_scale, 1.0f)) {
      if (align_with_bbox) {
        scaled_metrics_ = CalculateLayoutMetrics(
            0, GetCharCount(), layout_style_.GetImpl().shape_style->text_size,
            true);
      } else {
        scaled_metrics_ = metrics_;
      }
    } else {
      scaled_metrics_ = CalculateLayoutMetrics(
          GetStartCharPos(), GetCharCount(), layout_style_.GetScaledTextSize(),
          align_with_bbox);
    }
  }
}
void BaseRun::UpdateRunContent() {
#ifdef TTTEXT_DEBUG
  if (!IsGhostRun() && GetCharCount() > 0) {
    run_content_ =
        paragraph_->GetContent(GetStartCharPos(), GetCharCount()).ToUTF32();
  }
#endif
}
}  // namespace tttext
}  // namespace ttoffice
