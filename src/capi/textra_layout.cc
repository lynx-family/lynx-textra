// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <algorithm>
#include <memory>
#include <string>

#include "src/capi/textra_internal.h"
#include "src/textlayout/layout_position.h"
#include "src/textlayout/paragraph_impl.h"
#include "src/textlayout/text_line_impl.h"
#include "src/textlayout/utils/u_8_string.h"

using namespace textra_capi;

namespace textra_capi {
Region::Region(textra_layout_region* o)
    : tt::LayoutRegion(o->width, o->height,
                       static_cast<tt::LayoutMode>(o->width_mode),
                       static_cast<tt::LayoutMode>(o->height_mode), &listener),
      owner(o),
      listener(o) {
  SetLinePitch(o->pitch);
}

void Region::Clear() {
  line_lst_.clear();
  paragraph_list_.clear();
  full_filled_ = false;
  exceeded_max_lines_ = false;
  layouted_width_ = 0;
  layouted_bottom_ = 0;
  range_height_floor = 0;
}
}  // namespace textra_capi

namespace {
textra_status_t CheckFonts(const textra_paragraph* p,
                           const textra_text_layout* e) {
  const auto backend = e->backend;
  if (p->first_typeface && p->first_typeface->backend != backend)
    return TEXTRA_STATUS_BACKEND_MISMATCH;
  for (const auto& face : p->typefaces)
    if (face->backend != backend) return TEXTRA_STATUS_BACKEND_MISMATCH;
  if (p->paragraph_style_indent) {
    const auto& style = static_cast<const tt::ParagraphImpl*>(p->impl)
                            ->GetDefaultStyleImpl()
                            .GetImpl();
    const auto* face = style.shape_style->font_descriptor.typeface;
    if (face && face->backend != backend) return TEXTRA_STATUS_BACKEND_MISMATCH;
  }
  return TEXTRA_STATUS_OK;
}
}  // namespace

textra_status_t TEXTRA_CALL
textra_text_context_reset(textra_text_context_t* context) {
  if (!context) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  ResetTextContext(context);
  context->previous_region_id = 0;
  context->bottom_explicit = false;
  context->paragraph = nullptr;
  context->engine = nullptr;
  context->position = 0;
  context->used = false;
  context->failed = false;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_text_context_save_position(const textra_text_context_t* context,
                                  textra_layout_position_t** out_position) {
  if (!out_position) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_position = nullptr;
  if (!context) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  if (!context->used || context->failed || !context->paragraph ||
      !context->engine || !context->paragraph->valid_layout ||
      context->engine != context->paragraph->engine ||
      !TextraFeatureFlagsEqual(context->features, context->paragraph->features))
    return TEXTRA_STATUS_INVALID_STATE;
  auto position = std::make_unique<textra_layout_position>();
  position->paragraph = context->paragraph;
  position->engine = context->engine;
  position->features = context->features;
  position->position =
      std::make_pair(context->run_index, context->character_index);
  position->codepoint_offset = context->position;
  *out_position = position.release();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_context_restore_position(
    textra_text_context_t* context, const textra_layout_position_t* position) {
  if (!context || !position) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  if (!position->paragraph->valid_layout ||
      position->engine != position->paragraph->engine ||
      !TextraFeatureFlagsEqual(position->features,
                               position->paragraph->features) ||
      !TextraFeatureFlagsEqual(position->features, context->features))
    return TEXTRA_STATUS_INVALID_STATE;
  ResetTextContext(context);
  context->run_index = position->position.first;
  context->character_index = position->position.second;
  context->paragraph = position->paragraph;
  context->engine = position->engine;
  context->position = position->codepoint_offset;
  context->previous_region_id = 0;
  context->bottom_explicit = false;
  context->used = true;
  context->failed = false;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_context_set_feature(
    textra_text_context_t* context, textra_feature_t feature,
    textra_bool_t enabled) {
  if (!context || !Bool(enabled)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (feature > TEXTRA_FEATURE_ANDROID_METRICS_ROUND)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (operation || context->used) return TEXTRA_STATUS_BUSY;
#if !defined(TEXTRA_ENABLE_ANDROID_BACKEND)
  if (feature == TEXTRA_FEATURE_ANDROID_METRICS_ROUND)
    return TEXTRA_STATUS_UNSUPPORTED;
#endif
#if !defined(TEXTRA_ENABLE_OHOS_BACKEND)
  if (feature == TEXTRA_FEATURE_HARMONY_SHAPER_FORCE_LOW_API)
    return TEXTRA_STATUS_UNSUPPORTED;
#endif
  context->features.values[feature] = enabled != 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_context_get_feature(
    const textra_text_context_t* context, textra_feature_t feature,
    textra_bool_t* out_enabled) {
  if (!context || !out_enabled) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (feature > TEXTRA_FEATURE_ANDROID_METRICS_ROUND)
    return TEXTRA_STATUS_UNSUPPORTED;
#if !defined(TEXTRA_ENABLE_ANDROID_BACKEND)
  if (feature == TEXTRA_FEATURE_ANDROID_METRICS_ROUND)
    return TEXTRA_STATUS_UNSUPPORTED;
#endif
#if !defined(TEXTRA_ENABLE_OHOS_BACKEND)
  if (feature == TEXTRA_FEATURE_HARMONY_SHAPER_FORCE_LOW_API)
    return TEXTRA_STATUS_UNSUPPORTED;
#endif
  *out_enabled = context->features.values[feature];
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_context_get_position(
    const textra_text_context_t* context, uint32_t* out_codepoint_offset) {
  if (!context || !out_codepoint_offset) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_codepoint_offset = context->position;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_context_get_layout_bottom(
    const textra_text_context_t* context, float* out_bottom) {
  if (!context || !out_bottom) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_bottom = context->layout_bottom;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_context_set_layout_bottom(
    textra_text_context_t* context, float bottom) {
  if (!context || !Finite(bottom)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  context->layout_bottom = bottom;
  context->bottom_explicit = true;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_text_layout_create(const textra_text_layout_options_t* options,
                          textra_text_layout_t** out_layout) {
  if (!out_layout) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_layout = nullptr;
  if (!ValidStruct(options)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto backend = TEXTRA_READ(options, backend, uint32_t{0});
  if (!backend) backend = GetDefaultRenderingBackend();
  auto rendering_backend = static_cast<tt::RenderingBackend>(backend);
  if (TEXTRA_READ(options, flags, uint32_t{0}) ||
      !IsRenderingBackendAvailable(
          static_cast<textra_rendering_backend_t>(rendering_backend)))
    return TEXTRA_STATUS_UNSUPPORTED;
  auto result = std::make_unique<textra_text_layout>();
  result->backend = backend;
  const textra_font_manager_options_t* inputs[] = {
      TEXTRA_READ(options, default_font_manager,
                  static_cast<const textra_font_manager_options_t*>(nullptr)),
      TEXTRA_READ(options, asset_font_manager,
                  static_cast<const textra_font_manager_options_t*>(nullptr)),
      TEXTRA_READ(options, dynamic_font_manager,
                  static_cast<const textra_font_manager_options_t*>(nullptr)),
      TEXTRA_READ(options, test_font_manager,
                  static_cast<const textra_font_manager_options_t*>(nullptr))};
  const char* family = TEXTRA_READ(options, default_font_family,
                                   static_cast<const char*>(nullptr));
  const auto family_length =
      TEXTRA_READ(options, default_font_family_length, 0u);
  const auto disable_fallback =
      TEXTRA_READ(options, disable_font_fallback, TEXTRA_FALSE);
  if (!Bool(disable_fallback) ||
      (family && (!family_length || !::ttoffice::base::CheckValidUTF8String(
                                        family, family_length, false))) ||
      (!family && family_length))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  // Callback resources stay borrowed until the whole layout is constructed.
  // This makes a failure in any slot leave every host reference untouched.
  std::array<ttoffice::tttext::FontManager*, 4> callbacks{};
  for (uint32_t slot = 0; slot < 4; ++slot) {
    if (!inputs[slot] && slot != TEXTRA_FONT_MANAGER_SLOT_DEFAULT) continue;
    textra_font_manager_options_t config{};
    config.struct_size = sizeof(config);
    if (auto input = inputs[slot]) {
      if (!ValidStruct(input)) return TEXTRA_STATUS_INVALID_ARGUMENT;
      config.font_manager =
          TEXTRA_READ(input, font_manager, decltype(config.font_manager){});
      config.manager_callbacks = TEXTRA_READ(
          input, manager_callbacks, decltype(config.manager_callbacks){});
      config.typeface_callbacks = TEXTRA_READ(
          input, typeface_callbacks, decltype(config.typeface_callbacks){});
      config.userdata =
          TEXTRA_READ(input, userdata, decltype(config.userdata){});
    }
    auto manager = ttoffice::tttext::AdoptFontManager(nullptr);
    if (config.manager_callbacks || config.typeface_callbacks) {
      if (!IsCallbackBackend(backend)) return TEXTRA_STATUS_BACKEND_MISMATCH;
      auto status = ValidateCallbackTable(config.manager_callbacks);
      if (status != TEXTRA_STATUS_OK) return status;
      status = ValidateCallbackTable(config.typeface_callbacks);
      if (status != TEXTRA_STATUS_OK) return status;
      manager = ttoffice::tttext::AdoptFontManager(
          textra_font_manager_create_callback_resource(
              (config).manager_callbacks, (config).typeface_callbacks,
              (config).userdata, (config).font_manager,
              static_cast<uint32_t>(rendering_backend)));
      if (!manager) return TEXTRA_STATUS_UNSUPPORTED;
      callbacks[slot] = manager.get();
      manager->owns_manager = TEXTRA_FALSE;
    } else {
      manager = ttoffice::tttext::AdoptFontManager(CreatePlatformFontManager(
          static_cast<textra_rendering_backend_t>(rendering_backend), &config));
    }
    if (!manager) return TEXTRA_STATUS_UNSUPPORTED;
    switch (slot) {
      case TEXTRA_FONT_MANAGER_SLOT_DEFAULT:
        result->fonts.SetDefaultFontManager(std::move(manager));
        break;
      case TEXTRA_FONT_MANAGER_SLOT_ASSET:
        result->fonts.SetAssetFontManager(std::move(manager));
        break;
      case TEXTRA_FONT_MANAGER_SLOT_DYNAMIC:
        result->fonts.SetDynamicFontManager(std::move(manager));
        break;
      case TEXTRA_FONT_MANAGER_SLOT_TEST:
        result->fonts.SetTestFontManager(std::move(manager));
        break;
    }
  }
  if (family)
    result->fonts.SetDefaultSystemFontFamily(
        std::string(family, family_length));
  if (disable_fallback) result->fonts.disableFontFallback();
  result->impl =
      ttoffice::tttext::TextLayout::Create(rendering_backend, &result->fonts);
  if (!result->impl) return TEXTRA_STATUS_UNSUPPORTED;
  for (auto& callback : callbacks)
    if (callback) (callback->owns_manager = true);
  *out_layout = result.release();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_text_layout_clear_font_cache(textra_text_layout_t* layout) {
  if (!layout) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  layout->fonts.clearCaches();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_text_layout_preload(textra_rendering_backend_t backend) {
  auto rendering_backend = static_cast<tt::RenderingBackend>(backend);
  return tt::TextLayout::Preload(rendering_backend) ? TEXTRA_STATUS_OK
                                                    : TEXTRA_STATUS_UNSUPPORTED;
}

void TEXTRA_CALL textra_text_layout_clear_shape_cache(void) {
  tt::TextLayout::ClearShapeCache();
}

textra_status_t TEXTRA_CALL
textra_layout_region_create(const textra_layout_region_options_t* options,
                            textra_layout_region_t** out_region) {
  if (!out_region) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_region = nullptr;
  if (!ValidStruct(options)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto result = std::make_unique<textra_layout_region>();
  result->width = TEXTRA_READ(options, width, 0.0f);
  result->height = TEXTRA_READ(options, height, 0.0f);
  result->pitch = TEXTRA_READ(options, line_pitch, 0.0f);
  result->max_lines = TEXTRA_READ(options, max_lines, 0u);
  result->width_mode =
      TEXTRA_READ(options, width_mode, textra_layout_mode_t{0});
  result->height_mode =
      TEXTRA_READ(options, height_mode, textra_layout_mode_t{0});
  if (!Nonnegative(result->width) || !Nonnegative(result->height) ||
      !Nonnegative(result->pitch) || result->width > tt::LAYOUT_MAX_UNITS ||
      result->height > tt::LAYOUT_MAX_UNITS)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (result->width_mode > 2 || result->height_mode > 2)
    return TEXTRA_STATUS_UNSUPPORTED;
  auto table =
      TEXTRA_READ(options, callbacks,
                  static_cast<const textra_layout_page_callbacks_t*>(nullptr));
  if (table) {
    const auto status = ValidateCallbackTable(table);
    if (status != TEXTRA_STATUS_OK) return status;
    result->callbacks.struct_size = sizeof(result->callbacks);
    result->callbacks.version = TEXTRA_ABI_VERSION;
    result->callbacks.on_line =
        TEXTRA_READ(table, on_line, decltype(table->on_line){nullptr});
    result->callbacks.get_ranges =
        TEXTRA_READ(table, get_ranges, decltype(table->get_ranges){nullptr});
    result->callbacks.destroy =
        TEXTRA_READ(table, destroy, decltype(table->destroy){nullptr});
  }
  result->userdata =
      TEXTRA_READ(options, userdata, static_cast<void*>(nullptr));
  result->impl.emplace(result.get());
  result->adopted = true;
  *out_region = result.release();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_layout_region_clear(textra_layout_region_t* region) {
  if (!region) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  const auto identity = NextRegionId();
  region->impl->Clear();
  region->identity = identity;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_layout_region_get_metrics(const textra_layout_region_t* region,
                                 textra_layout_region_metrics_t* out_metrics) {
  if (!region || !ValidStruct(out_metrics))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  TEXTRA_WRITE(out_metrics, width, region->impl->GetLayoutedWidth());
  TEXTRA_WRITE(out_metrics, height, region->impl->GetLayoutedHeight());
  TEXTRA_WRITE(out_metrics, line_count, region->impl->GetLineCount());
  TEXTRA_WRITE(out_metrics, full,
               static_cast<textra_bool_t>(region->impl->IsFullFilled()));
  TEXTRA_WRITE(out_metrics, exceeded_max_lines,
               static_cast<textra_bool_t>(region->impl->DidExceedMaxLines()));
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_layout_layout(
    textra_text_layout_t* layout, textra_paragraph_t* paragraph,
    textra_layout_region_t* region, textra_text_context_t* context,
    textra_layout_flow_t* out_flow) {
  if (!layout || !paragraph || !region || !context || !out_flow)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  if (paragraph->impl->GetType() != tt::ParagraphType::kGeneral)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (context->failed ||
      (context->used && context->paragraph &&
       (context->engine != context->paragraph->engine ||
        !TextraFeatureFlagsEqual(context->features,
                                 context->paragraph->features) ||
        !context->paragraph->valid_layout)))
    return TEXTRA_STATUS_INVALID_STATE;
  const bool resume = context->used && context->paragraph == paragraph &&
                      context->engine == layout;
  if (context->used && !resume) return TEXTRA_STATUS_INVALID_STATE;
  auto check = CheckFonts(paragraph, layout);
  if (check) return check;
  if (!context->used) {
    context->paragraph = paragraph;
    context->engine = layout;
    context->used = true;
  }
  if (resume && context->previous_region_id != region->identity &&
      !context->bottom_explicit)
    context->layout_bottom = 0;
  context->previous_region_id = region->identity;
  context->bottom_explicit = false;
  OperationScope scope;
  struct FailureGuard {
    textra_text_context* c;
    bool success = false;
    ~FailureGuard() {
      if (!success) c->failed = true;
    }
  } guard{context};
  paragraph->valid_layout = false;
  paragraph->engine = layout;
  paragraph->features = context->features;
  // Placeholder sizes are host-measured after paragraph construction. Refresh
  // callback metrics for every layout, before the core updates run metrics.
  for (const auto& delegate : paragraph->delegates) {
    auto status = RefreshRunDelegate(delegate.get());
    if (status) return status;
  }
  // A host page may have fewer lines available than this paragraph. Keep
  // this layout-only cap out of its persisted style and paint validity.
  struct LineCapGuard {
    tt::ParagraphStyle& style;
    uint32_t original;
    ~LineCapGuard() { style.SetMaxLines(original); }
  } cap{paragraph->impl->GetParagraphStyle(),
        paragraph->impl->GetParagraphStyle().GetMaxLines()};
  if (region->max_lines)
    cap.style.SetMaxLines(std::min(cap.original, region->max_lines));
  const auto result =
      layout->impl->LayoutEx(paragraph->impl, &*region->impl, (*context));
  auto* impl = static_cast<tt::ParagraphImpl*>(paragraph->impl);
  auto pos = std::make_pair(context->run_index, context->character_index);
  context->position =
      impl->LayoutPositionToCharPos(tt::LayoutPosition(pos.first, pos.second));
  if (scope.local.error) return scope.local.error;
  if (result == tt::LayoutResult::kUnsupported)
    return TEXTRA_STATUS_UNSUPPORTED;
  const auto flow = static_cast<textra_layout_flow_t>(result);
  paragraph->valid_layout = true;
  *out_flow = flow;
  guard.success = true;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_layout_layout_single_line(
    textra_text_layout_t* layout, textra_paragraph_t* paragraph,
    textra_text_context_t* context) {
  if (!layout || !paragraph || !context) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  if (context->used || context->failed) return TEXTRA_STATUS_INVALID_STATE;
  if (paragraph->impl->GetType() != tt::ParagraphType::kSingleLine)
    return TEXTRA_STATUS_UNSUPPORTED;
  auto check = CheckFonts(paragraph, layout);
  if (check) return check;
  OperationScope scope;
  paragraph->valid_layout = false;
  paragraph->engine = layout;
  const bool laid_out =
      layout->impl->LayoutSingleLine(paragraph->impl, (*context));
  if (!laid_out) return TEXTRA_STATUS_UNSUPPORTED;
  if (scope.local.error) return scope.local.error;
  paragraph->valid_layout = true;
  context->position = paragraph->impl->GetCharCount();
  context->used = true;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_get_metrics(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_text_line_metrics_t* out_metrics) {
  if (!region || !out_metrics) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out_metrics = {{line->GetLineLeft(), line->GetLineTop(),
                   line->GetLineRight(), line->GetLineBottom()},
                  line->GetLineBaseLine()};
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_get_content_metrics(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_text_line_metrics_t* out_metrics) {
  if (!region || !out_metrics) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out_metrics = {
      {line->GetLineLeft(), line->GetLineTop() + line->GetContentTop(),
       line->GetLineRight(), line->GetLineTop() + line->GetContentBottom()},
      line->GetLineBaseLine()};
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_get_char_range(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_text_range_t* out_range) {
  if (!region || !out_range) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out_range = {line->GetStartCharPos(), line->GetEndCharPos()};
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_get_indents(
    const textra_layout_region_t* region, uint32_t line_index, float* out_start,
    float* out_end) {
  if (!region || !out_start || !out_end) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out_start = line->GetStartIndent();
  *out_end = line->GetEndIndent();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_is_last_line_in_paragraph(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_bool_t* out_last_line) {
  if (!region || !out_last_line) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out_last_line = static_cast<textra_bool_t>(line->IsLastLineOfParagraph());
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_get_paragraph(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_paragraph_t** out_paragraph) {
  if (!out_paragraph) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_paragraph = nullptr;
  if (!region) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out_paragraph = GetParagraphHandle(line->GetParagraph());
  Retain(*out_paragraph);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_get_bounds(
    const textra_layout_region_t* region, uint32_t line_index,
    const textra_text_range_t* range, textra_bool_t tight,
    textra_rect_t* out_bounds) {
  if (!region || !out_bounds || !Bool(tight))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  auto start = range ? range->start : line->GetStartCharPos();
  auto end = range ? range->end : line->GetEndCharPos();
  if (start > end || start < line->GetStartCharPos() ||
      end > line->GetEndCharPos())
    return TEXTRA_STATUS_OUT_OF_RANGE;
  float bounds[4];
  if (tight) {
    line->GetTightBoundingRectByCharRange(bounds, start, end);
    *out_bounds = {bounds[0], bounds[1] + line->GetLineBaseLine(), bounds[2],
                   bounds[3] + line->GetLineBaseLine()};
  } else {
    line->GetBoundingRectByCharRange(bounds, start, end);
    *out_bounds = {bounds[0], bounds[1], bounds[0] + bounds[2],
                   bounds[1] + bounds[3]};
  }
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_hit_test(
    const textra_layout_region_t* region, uint32_t line_index, float x,
    uint32_t* out_char_index) {
  if (!region || !out_char_index || !Finite(x))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  auto index = line->GetCharPosByCoordinateX(x) + line->GetStartCharPos();
  *out_char_index =
      std::max(line->GetStartCharPos(), std::min(index, line->GetEndCharPos()));
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_layout_region_align_lines(textra_layout_region_t* region, float width) {
  if (!region || !Nonnegative(width) || width > tt::LAYOUT_MAX_UNITS)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  for (uint32_t i = 0; i < region->impl->GetLineCount(); ++i) {
    auto* line = region->impl->GetLine(i);
    line->UpdateXMax(width);
    line->ApplyAlignment();
  }
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_layout_region_get_delegate_position(
    const textra_layout_region_t* region, const textra_run_delegate_t* delegate,
    textra_point_t* out_position) {
  if (!out_position) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_position = {};
  if (!region || !delegate) return TEXTRA_STATUS_INVALID_ARGUMENT;
  for (uint32_t i = 0; i < region->impl->GetLineCount(); ++i) {
    auto* line = static_cast<tt::TextLineImpl*>(region->impl->GetLine(i));
    if (line->GetDelegatePosition(delegate, &out_position->x, &out_position->y))
      return TEXTRA_STATUS_OK;
  }
  return TEXTRA_STATUS_NOT_FOUND;
}

textra_status_t TEXTRA_CALL textra_layout_region_apply_ellipsis(
    textra_layout_region_t* region, uint32_t line_index) {
  if (!region) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  auto* paragraph = GetParagraphHandle(line->GetParagraph());
  if (!paragraph || !paragraph->valid_layout)
    return TEXTRA_STATUS_INVALID_STATE;
  OperationScope scope;
  line->StripByEllipsis(nullptr);
  if (scope.local.error) return scope.local.error;
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  region->impl->UpdateLayoutedSize(line, context);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_text_line_set_horizontal_alignment(
    textra_layout_region_t* region, uint32_t line_index,
    textra_horizontal_alignment_t alignment) {
  if (!region || alignment > TEXTRA_HORIZONTAL_ALIGNMENT_END)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  auto* line = region->impl->GetLine(line_index);
  if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
  auto* paragraph = GetParagraphHandle(line->GetParagraph());
  if (!paragraph || !paragraph->valid_layout)
    return TEXTRA_STATUS_INVALID_STATE;
  OperationScope scope;
  line->ModifyHorizontalAlignment(
      static_cast<tt::ParagraphHorizontalAlignment>(alignment));
  return scope.local.error;
}
