// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <algorithm>
#include <memory>

#include "src/capi/textra_canvas_proxy.h"
#include "src/capi/textra_internal.h"

using namespace textra_capi;

namespace {
textra_status_t Draw(textra_layout_drawer* drawer,
                     const textra_layout_region* region,
                     const textra_paragraph* p, const uint32_t* index,
                     const textra_text_range_t* range, float x, float y,
                     bool translate_region = false) {
  if (!drawer || (!region && !p) || !Finite(x) || !Finite(y))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) return TEXTRA_STATUS_BUSY;
  tt::TextLine* line = nullptr;
  if (p) {
    if (p->impl->GetType() != tt::ParagraphType::kSingleLine)
      return TEXTRA_STATUS_UNSUPPORTED;
    if (!p->valid_layout) return TEXTRA_STATUS_INVALID_STATE;
  } else if (index) {
    line = region->impl->GetLine(*index);
    if (!line) return TEXTRA_STATUS_OUT_OF_RANGE;
    if (range &&
        (range->start > range->end || range->end > line->GetCharCount()))
      return TEXTRA_STATUS_OUT_OF_RANGE;
  }
  OperationScope scope(drawer->canvas.get());
  if (region) scope.local.drawing_regions.push_back(region);
  CanvasProxy canvas(drawer->canvas->impl.get());
  tt::LayoutDrawer impl(&canvas);
  impl.SetListener(&drawer->listener);
  canvas.StartPaint();
  if (p) {
    if (!impl.DrawSingleLine(*p->impl, x, y)) {
      canvas.EndPaint();
      return TEXTRA_STATUS_INVALID_STATE;
    }
  } else if (line) {
    impl.DrawTextLine(line, range ? range->start : 0,
                      range ? range->end : line->GetCharCount());
  } else {
    if (translate_region) {
      canvas.Save();
      canvas.Translate(x, y);
    }
    impl.DrawLayoutPage(&*region->impl);
    if (translate_region) canvas.Restore();
  }
  canvas.EndPaint();
  return scope.local.error;
}
}  // namespace

textra_status_t TEXTRA_CALL
textra_layout_drawer_create(const textra_layout_drawer_options_t* options,
                            textra_layout_drawer_t** out_drawer) {
  if (!out_drawer) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_drawer = nullptr;
  if (!ValidStruct(options)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto canvas_options = TEXTRA_READ(
      options, canvas, static_cast<const textra_canvas_options_t*>(nullptr));
  if (!canvas_options) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto value = std::make_unique<textra_layout_drawer>();
  value->listener.owner = value.get();
  auto table = TEXTRA_READ(
      options, callbacks,
      static_cast<const textra_layout_drawer_callbacks_t*>(nullptr));
  if (table) {
    if (!ValidStruct(table)) return TEXTRA_STATUS_INVALID_ARGUMENT;
    if (TEXTRA_READ(table, version, uint32_t{0}) != 1)
      return TEXTRA_STATUS_UNSUPPORTED;
    value->callbacks.struct_size = sizeof(value->callbacks);
    value->callbacks.version = 1;
    value->callbacks.resolve_color = TEXTRA_READ(
        table, resolve_color, decltype(table->resolve_color){nullptr});
    value->callbacks.destroy =
        TEXTRA_READ(table, destroy, decltype(table->destroy){nullptr});
  }
  value->userdata = TEXTRA_READ(options, userdata, static_cast<void*>(nullptr));
  textra_canvas_t* canvas = nullptr;
  auto status = textra_canvas_create(canvas_options, &canvas);
  if (status) return status;
  value->canvas = Ref<textra_canvas>::Adopt(canvas);
  value->adopted = true;
  *out_drawer = value.release();
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_layout_drawer_draw_region(
    textra_layout_drawer_t* drawer, const textra_layout_region_t* region) {
  return Draw(drawer, region, nullptr, nullptr, nullptr, 0, 0);
}

textra_status_t TEXTRA_CALL textra_layout_drawer_draw_region_at(
    textra_layout_drawer_t* drawer, const textra_layout_region_t* region,
    float x, float y) {
  return Draw(drawer, region, nullptr, nullptr, nullptr, x, y, true);
}

textra_status_t TEXTRA_CALL textra_layout_drawer_draw_line(
    textra_layout_drawer_t* drawer, const textra_layout_region_t* region,
    uint32_t line_index, const textra_text_range_t* range) {
  return Draw(drawer, region, nullptr, &line_index, range, 0, 0);
}

textra_status_t TEXTRA_CALL textra_layout_drawer_draw_single_line(
    textra_layout_drawer_t* drawer, const textra_paragraph_t* paragraph,
    float x, float y) {
  return Draw(drawer, nullptr, paragraph, nullptr, nullptr, x, y);
}

textra_status_t TEXTRA_CALL textra_canvas_get_native_context(
    const textra_canvas_t* canvas, textra_rendering_backend_t* out_backend,
    void** out_native_canvas, void** out_userdata) {
  if (!out_backend || !out_native_canvas || !out_userdata)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_backend = 0;
  *out_native_canvas = nullptr;
  *out_userdata = nullptr;
  if (!canvas) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!operation || operation->delegate_canvas != canvas)
    return TEXTRA_STATUS_INVALID_STATE;
  *out_backend = canvas->backend;
  *out_native_canvas = canvas->native_canvas;
  *out_userdata = canvas->userdata;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_canvas_draw_region(
    textra_canvas_t* canvas, const textra_layout_region_t* region, float x,
    float y) {
  if (!canvas || !region || !Finite(x) || !Finite(y))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!operation || operation->delegate_canvas != canvas)
    return TEXTRA_STATUS_INVALID_STATE;
  if (operation->error) return operation->error;
  auto& regions = operation->drawing_regions;
  if (regions.size() >= 64 ||
      std::find(regions.begin(), regions.end(), region) != regions.end()) {
    Fail(TEXTRA_STATUS_BUSY);
    return TEXTRA_STATUS_BUSY;
  }
  regions.push_back(region);
  // The explicit nested operation shares the outer error and canvas. It never
  // clears the ordinary operation guard or starts/ends host painting twice.
  auto* previous_delegate = operation->delegate_canvas;
  operation->delegate_canvas = nullptr;
  CanvasProxy proxy(canvas->impl.get());
  tt::LayoutDrawer drawer(&proxy);
  proxy.Save();
  proxy.Translate(x, y);
  drawer.DrawLayoutPage(&*region->impl);
  proxy.Restore();
  regions.pop_back();
  operation->delegate_canvas = previous_delegate;
  return operation->error;
}

textra_status_t TEXTRA_CALL textra_canvas_get_delegate_userdata(
    const textra_canvas_t* canvas, void** out_userdata) {
  if (!out_userdata) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_userdata = nullptr;
  if (!canvas) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!operation || operation->delegate_canvas != canvas)
    return TEXTRA_STATUS_INVALID_STATE;
  *out_userdata = canvas->delegate_userdata;
  return TEXTRA_STATUS_OK;
}
