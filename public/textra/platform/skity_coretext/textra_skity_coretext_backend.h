// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_PLATFORM_SKITY_CORETEXT_TEXTRA_SKITY_CORETEXT_BACKEND_H_
#define PUBLIC_TEXTRA_PLATFORM_SKITY_CORETEXT_TEXTRA_SKITY_CORETEXT_BACKEND_H_

#include <textra/platform/skity_common/textra_skity_canvas_impl.h>

/* C API adapter. Drawing uses the shared Skity callbacks. Font callbacks are
 * implemented with the Skity C++ SDK in textra_capi_skity_coretext; link that
 * adapter library when using the font initializers below.
 *
 * Manager input: NULL creates an owned default manager. A non-NULL input is a
 * borrowed skity::FontManager* which must outlive its dependent resources.
 * Typeface input: a borrowed CTFontRef, retained by the resulting SDK typeface.
 * Initializers publish owned callback objects only on success, preserve
 * userdata, and otherwise leave options unchanged. Release an initialized
 * object using its destroy callback unless ownership is transferred to Textra.
 */
TEXTRA_EXTERN_C_BEGIN
static inline textra_status_t TEXTRA_CALL
textra_skity_coretext_canvas_callbacks_initialize(
    textra_canvas_options_t* options) {
  if (!options || options->struct_size < sizeof(*options) || options->flags ||
      !options->native_canvas)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  options->backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
  options->callbacks = &textra_skity_impl_canvas_api;
  return TEXTRA_STATUS_OK;
}
TEXTRA_API textra_status_t TEXTRA_CALL
textra_skity_coretext_font_manager_callbacks_initialize(
    textra_font_manager_options_t* options);
/* Preserves the former WebKit MatchFamily()->MatchStyle() policy for legacy
 * family matching. Literal and character fallback callbacks remain distinct. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_skity_coretext_webkit_font_manager_callbacks_initialize(
    textra_font_manager_options_t* options);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_skity_coretext_typeface_callbacks_initialize(
    textra_typeface_options_t* options);
TEXTRA_EXTERN_C_END
#endif  // PUBLIC_TEXTRA_PLATFORM_SKITY_CORETEXT_TEXTRA_SKITY_CORETEXT_BACKEND_H_
