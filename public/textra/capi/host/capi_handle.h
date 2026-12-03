// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_CAPI_HOST_CAPI_HANDLE_H_
#define PUBLIC_TEXTRA_CAPI_HOST_CAPI_HANDLE_H_

#include <textra/capi/textra.h>

#include <memory>
#include <utility>

namespace textra_host {

// The host owns C handles explicitly. This helper never exposes or converts a
// Textra C++ object, and does not extend the lifetime of borrowed layout input.
template <typename T, void(TEXTRA_CALL* Destroy)(T*)>
struct HandleDeleter {
  void operator()(T* value) const { Destroy(value); }
};

template <typename T, void(TEXTRA_CALL* Destroy)(T*)>
using Handle = std::unique_ptr<T, HandleDeleter<T, Destroy>>;

using Canvas = Handle<textra_canvas_t, textra_canvas_destroy>;

using FontDescriptor =
    Handle<textra_font_descriptor_t, textra_font_descriptor_destroy>;
using Style = Handle<textra_style_t, textra_style_destroy>;
using HostPaint = Handle<textra_host_paint_t, textra_host_paint_destroy>;
using ParagraphStyle =
    Handle<textra_paragraph_style_t, textra_paragraph_style_destroy>;
using Paragraph = Handle<textra_paragraph_t, textra_paragraph_destroy>;
using Context = Handle<textra_text_context_t, textra_text_context_destroy>;
using Position =
    Handle<textra_layout_position_t, textra_layout_position_destroy>;
using Layout = Handle<textra_text_layout_t, textra_text_layout_destroy>;
using Region = Handle<textra_layout_region_t, textra_layout_region_destroy>;
using Drawer = Handle<textra_layout_drawer_t, textra_layout_drawer_destroy>;
using RunDelegate = Handle<textra_run_delegate_t, textra_run_delegate_destroy>;
using Gradient =
    Handle<textra_resolved_gradient_t, textra_resolved_gradient_destroy>;

// C creation functions publish an owned handle only on success. The caller
// checks the returned status and keeps error handling at the operation
// boundary.
template <typename Owner, typename Create, typename... Args>
textra_status_t CreateHandle(Owner& owner, Create create, Args&&... args) {
  typename Owner::pointer result = nullptr;
  auto status = create(std::forward<Args>(args)..., &result);
  if (status == TEXTRA_STATUS_OK) {
    owner.reset(result);
  }
  return status;
}

}  // namespace textra_host

#endif  // PUBLIC_TEXTRA_CAPI_HOST_CAPI_HANDLE_H_
