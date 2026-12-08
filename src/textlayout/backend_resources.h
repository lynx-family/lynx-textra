// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_TEXTLAYOUT_BACKEND_RESOURCES_H_
#define SRC_TEXTLAYOUT_BACKEND_RESOURCES_H_
#include <textra/textra_font.h>
#include <textra/textra_font_manager.h>
#include <textra/textra_paint.h>
#include <textra/textra_platform.h>

#include <memory>
#include <string>

#include "src/capi/textra_font_manager_internal.h"
#include "src/capi/textra_run_delegate_internal.h"
#include "src/ports/platform_helper.h"
#include "src/ports/rendering_backend_internal.h"
#include "src/textlayout/font_descriptor_internal.h"
namespace ttoffice {
namespace tttext {
using PaintOwner =
    std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)>;
using GlyphID = uint16_t;
using Unichar = uint32_t;

// Retained provider state. Backend operations use the C callback tables.
using Typeface = textra_typeface_t;
using FontManager = textra_font_manager_t;
using TypefaceRef = std::shared_ptr<Typeface>;
using FontRef = std::shared_ptr<textra_font_t>;
// Layout may request unscaled metrics from a font shaped at the scaled size.
inline FontRef GetFontAtSize(const FontRef& source_font, float size,
                             FontManager* manager = nullptr) {
  if (!source_font || source_font->font_size == size) return source_font;
  auto key = *source_font;
  key.font_size = size;
  auto* font =
      manager ? GetManagedFont(manager, &key) : CreateFontFromKey(&key);
  return FontRef(font, textra_font_unref);
}
using FontManagerOwner =
    std::unique_ptr<FontManager, decltype(&textra_font_manager_destroy)>;
using RunDelegateRef = std::shared_ptr<textra_run_delegate_t>;
inline RunDelegateRef AdoptRunDelegateRef(textra_run_delegate_t* delegate) {
  return {delegate, textra_run_delegate_destroy};
}
inline RunDelegateRef RetainRunDelegateRef(textra_run_delegate_t* delegate) {
  textra_run_delegate_ref(delegate);
  return AdoptRunDelegateRef(delegate);
}

// Standard C++ ownership conveniences. These do not wrap callback dispatch.
inline TypefaceRef AdoptTypefaceRef(Typeface* face) {
  return TypefaceRef(face, textra_typeface_unref);
}
inline TypefaceRef RetainTypefaceRef(Typeface* face) {
  textra_typeface_ref(face);
  return AdoptTypefaceRef(face);
}
inline FontManagerOwner AdoptFontManager(FontManager* manager) {
  return {manager, textra_font_manager_destroy};
}
using Canvas = textra_canvas_t;

// Platform convenience ownership for callers that allocate a callback record.
// Layout and draw code only borrows Canvas*. No engine canvas handle exists.
using CanvasOwner = std::unique_ptr<Canvas, decltype(&DestroyPlatformCanvas)>;

}  // namespace tttext
}  // namespace ttoffice
using TypefaceRef = ttoffice::tttext::TypefaceRef;
using FontManagerOwner = ttoffice::tttext::FontManagerOwner;
#endif  // SRC_TEXTLAYOUT_BACKEND_RESOURCES_H_
