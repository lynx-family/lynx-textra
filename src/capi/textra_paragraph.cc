// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <algorithm>
#include <memory>

#include "src/capi/textra_internal.h"
#include "src/textlayout/paragraph_impl.h"
#include "src/textlayout/single_line_paragraph_impl.h"
#include "src/textlayout/utils/u_8_string.h"

using namespace textra_capi;

namespace {
// Core runs are destroyed before the handle's retained style/font resources.
class GeneralParagraphHandle final : public textra_paragraph,
                                     public tt::ParagraphImpl {
 public:
  GeneralParagraphHandle() { impl = static_cast<tt::ParagraphImpl*>(this); }

  void AddValidatedTextRun(const tt::Style* style, const char* content,
                           uint32_t length) {
    AppendValidatedTextRun(style ? *style : GetDefaultStyleImpl(), content,
                           length);
  }
};

class SingleLineParagraphHandle final : public textra_paragraph {
 public:
  SingleLineParagraphHandle() { impl = &paragraph_; }

 private:
  tt::SingleLineParagraphImpl paragraph_;
};

void RetainRunTypeface(textra_paragraph* paragraph, const textra_style* style) {
  const textra_style_t* effective_style = style;
  if (!effective_style && paragraph->paragraph_style_indent) {
    effective_style = &static_cast<const tt::ParagraphImpl*>(paragraph->impl)
                           ->GetDefaultStyleImpl()
                           .GetImpl();
  }
  auto* typeface = effective_style
                       ? effective_style->shape_style->font_descriptor.typeface
                       : nullptr;
  if (!typeface) return;
  if (!paragraph->first_typeface) {
    textra_typeface_ref(typeface);
    paragraph->first_typeface.reset(typeface);
    return;
  }
  if (paragraph->first_typeface.get() == typeface) return;
  for (const auto& retained : paragraph->typefaces)
    if (retained.get() == typeface) return;
  paragraph->typefaces.emplace_back(typeface, textra_typeface_unref);
  textra_typeface_ref(typeface);
}
}  // namespace

namespace textra_capi {
textra_paragraph* GetParagraphHandle(tt::Paragraph* paragraph) {
  return static_cast<GeneralParagraphHandle*>(
      static_cast<tt::ParagraphImpl*>(paragraph));
}
}  // namespace textra_capi

textra_status_t TEXTRA_CALL
textra_paragraph_create(const textra_paragraph_options_t* options,
                        textra_paragraph_t** out_paragraph) {
  if (!out_paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_paragraph = nullptr;
  if (!ValidStruct(options)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto type = TEXTRA_READ(options, type, textra_paragraph_type_t{0});
  if (type > TEXTRA_PARAGRAPH_TYPE_SINGLE_LINE)
    return TEXTRA_STATUS_UNSUPPORTED;
  std::unique_ptr<textra_paragraph> result;
  if (type == TEXTRA_PARAGRAPH_TYPE_GENERAL)
    result = std::make_unique<GeneralParagraphHandle>();
  else
    result = std::make_unique<SingleLineParagraphHandle>();
  *out_paragraph = result.release();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_type(
    const textra_paragraph_t* paragraph, textra_paragraph_type_t* out_type) {
  if (!paragraph || !out_type) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_type = paragraph->impl->GetType() == tt::ParagraphType::kGeneral
                  ? TEXTRA_PARAGRAPH_TYPE_GENERAL
                  : TEXTRA_PARAGRAPH_TYPE_SINGLE_LINE;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_set_paragraph_style(
    textra_paragraph_t* paragraph, const textra_paragraph_style_t* style) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  const auto status = static_cast<tt::ParagraphImpl*>(paragraph->impl)
                          ->SetCParagraphStyle(*style);
  if (status) return status;
  paragraph->paragraph_style_indent = style->indent;
  paragraph->valid_layout = false;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_paragraph_style(
    const textra_paragraph_t* paragraph, textra_paragraph_style_t** out_style) {
  if (!out_style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_style = nullptr;
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!paragraph->paragraph_style_indent)
    return textra_paragraph_style_create(out_style);
  const auto status = textra_paragraph_style_clone(
      &paragraph->impl->GetParagraphStyle().GetCStyle(), out_style);
  if (status) return status;
  // Layout normalizes character-relative indents in the core style.
  (*out_style)->indent = *paragraph->paragraph_style_indent;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_add_text_run(
    textra_paragraph_t* paragraph, const textra_style_t* style,
    const char* utf8, uint32_t byte_count) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  uint32_t extra = 0;
  if (!::ttoffice::base::CheckValidUTF8String(utf8, byte_count, true, &extra))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!byte_count) return TEXTRA_STATUS_OK;
  const bool single_line =
      paragraph->impl->GetType() == tt::ParagraphType::kSingleLine;
  if (single_line && paragraph->has_text) return TEXTRA_STATUS_UNSUPPORTED;
  if (extra > UINT32_MAX - paragraph->impl->GetCharCount())
    return TEXTRA_STATUS_OUT_OF_RANGE;
  RetainRunTypeface(paragraph, style);
  tt::Style input_style = style ? tt::Style(*style) : tt::Style();
  if (single_line)
    paragraph->impl->AddTextRun(style ? &input_style : nullptr, utf8,
                                byte_count);
  else
    static_cast<GeneralParagraphHandle*>(
        static_cast<tt::ParagraphImpl*>(paragraph->impl))
        ->AddValidatedTextRun(style ? &input_style : nullptr, utf8, byte_count);
  paragraph->has_text = true;
  paragraph->valid_layout = false;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_add_shape_run(
    textra_paragraph_t* paragraph, const textra_style_t* style,
    textra_run_delegate_t* delegate, textra_bool_t is_float) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!delegate) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!Bool(is_float)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto status = RefreshRunDelegate(delegate);
  if (status) return status;
  auto resource = tt::RetainRunDelegateRef(delegate);
  RetainRunTypeface(paragraph, style);
  tt::Style input_style = style ? tt::Style(*style) : tt::Style();
  paragraph->impl->AddShapeRun(style ? &input_style : nullptr, resource,
                               is_float != 0);
  if (std::find(paragraph->delegates.begin(), paragraph->delegates.end(),
                resource) == paragraph->delegates.end())
    paragraph->delegates.push_back(resource);
  paragraph->valid_layout = false;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_add_ghost_shape_run(
    textra_paragraph_t* paragraph, const textra_style_t* style,
    textra_run_delegate_t* delegate) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!delegate) return TEXTRA_STATUS_INVALID_ARGUMENT;

  auto status = RefreshRunDelegate(delegate);
  if (status) return status;
  auto resource = tt::RetainRunDelegateRef(delegate);
  RetainRunTypeface(paragraph, style);
  tt::Style input_style = style ? tt::Style(*style) : tt::Style();
  paragraph->impl->AddGhostShapeRun(style ? &input_style : nullptr, resource);
  if (std::find(paragraph->delegates.begin(), paragraph->delegates.end(),
                resource) == paragraph->delegates.end())
    paragraph->delegates.push_back(resource);
  paragraph->valid_layout = false;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_apply_style(
    textra_paragraph_t* paragraph, const textra_style_t* style,
    const textra_text_range_t* range) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!style || !range) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (range->start > range->end || range->end > paragraph->impl->GetCharCount())
    return TEXTRA_STATUS_OUT_OF_RANGE;
  // The C++ range editor only applies StyleManager (paint) attributes.
  // Reject shape-affecting attributes rather than reporting an ignored edit.
  for (uint32_t id = tt::kLayoutAttrStart; id < tt::kLayoutAttrEnd; ++id)
    if (style->flags & (1u << id)) return TEXTRA_STATUS_UNSUPPORTED;
  if (range->start == range->end) return TEXTRA_STATUS_OK;
  paragraph->impl->ApplyStyleInRange(tt::Style(*style), range->start,
                                     range->end - range->start);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_save_style(textra_paragraph_t* paragraph) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;

  paragraph->impl->SaveStyle();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_restore_style(textra_paragraph_t* paragraph) {
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!static_cast<tt::ParagraphImpl*>(paragraph->impl)->HasSavedStyle())
    return TEXTRA_STATUS_OK;
  paragraph->impl->RestoreStyle();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_char_count(
    const textra_paragraph_t* paragraph, uint32_t* out_count) {
  if (!paragraph || !out_count) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_count = paragraph->impl->GetCharCount();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_run_count(
    const textra_paragraph_t* paragraph, uint32_t* out_count) {
  if (!paragraph || !out_count) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_count = paragraph->impl->GetRunCount();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_copy_text(
    const textra_paragraph_t* paragraph, const textra_text_range_t* range,
    char* buffer, uint32_t capacity, uint32_t* out_size) {
  if (!paragraph || !range || !out_size) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (range->start > range->end || range->end > paragraph->impl->GetCharCount())
    return TEXTRA_STATUS_OUT_OF_RANGE;
  return CopyString(paragraph->impl->GetContentString(
                        range->start, range->end - range->start),
                    buffer, capacity, out_size);
}

textra_status_t TEXTRA_CALL
textra_paragraph_query_style(const textra_paragraph_t* paragraph,
                             uint32_t char_index, textra_style_t** out_style) {
  if (!out_style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_style = nullptr;
  if (!paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (char_index >= paragraph->impl->GetCharCount())
    return TEXTRA_STATUS_OUT_OF_RANGE;
  tt::Style queried;
  paragraph->impl->QueryStyle(char_index, &queried);
  return textra_style_clone(&queried.GetImpl(), out_style);
}

textra_status_t TEXTRA_CALL
textra_paragraph_get_metrics(const textra_paragraph_t* paragraph,
                             textra_paragraph_metrics_t* out_metrics) {
  if (!paragraph || !ValidStruct(out_metrics))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!paragraph->valid_layout) return TEXTRA_STATUS_INVALID_STATE;
  TEXTRA_WRITE(out_metrics, width, paragraph->impl->GetWidth());
  TEXTRA_WRITE(out_metrics, height, paragraph->impl->GetHeight());
  TEXTRA_WRITE(out_metrics, baseline, paragraph->impl->GetBaseline());
  TEXTRA_WRITE(out_metrics, ascent, paragraph->impl->GetAscent());
  TEXTRA_WRITE(out_metrics, descent, paragraph->impl->GetDescent());
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_intrinsic_widths(
    const textra_paragraph_t* paragraph, float* out_min, float* out_max) {
  if (!paragraph || !out_min || !out_max) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!paragraph->valid_layout) return TEXTRA_STATUS_INVALID_STATE;
  auto min = paragraph->impl->GetMinIntrinsicWidth();
  auto max = paragraph->impl->GetMaxIntrinsicWidth();
  *out_min = min;
  *out_max = max;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_word_boundary(
    const textra_paragraph_t* paragraph, uint32_t char_index,
    textra_text_range_t* out_range) {
  if (!paragraph || !out_range) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (char_index >= paragraph->impl->GetCharCount())
    return TEXTRA_STATUS_OUT_OF_RANGE;
  if (!paragraph->valid_layout) return TEXTRA_STATUS_INVALID_STATE;
  auto bounds = paragraph->impl->GetWordBoundary(char_index);
  *out_range = {bounds.first, bounds.second};
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_grapheme_boundary(
    const textra_paragraph_t* paragraph, uint32_t char_index,
    textra_text_range_t* out_range) {
  if (!paragraph || !out_range) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (char_index >= paragraph->impl->GetCharCount())
    return TEXTRA_STATUS_OUT_OF_RANGE;

  auto bounds = paragraph->impl->GetGraphemeBoundary(char_index);
  *out_range = {bounds.first, bounds.second};
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_get_resolved_direction(
    const textra_paragraph_t* paragraph,
    textra_write_direction_t* out_direction) {
  if (!paragraph || !out_direction) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!paragraph->valid_layout) return TEXTRA_STATUS_INVALID_STATE;
  *out_direction = static_cast<textra_write_direction_t>(
      paragraph->impl->GetResolvedWriteDirection());
  return TEXTRA_STATUS_OK;
}
