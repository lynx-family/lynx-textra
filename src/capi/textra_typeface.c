// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <stddef.h>
#include <string.h>

#include "src/capi/textra_platform_internal.h"
#include "src/capi/textra_struct_utils.h"
#include "src/ports/platform_helper.h"

textra_status_t TEXTRA_CALL textra_typeface_create(
    const textra_typeface_options_t* options, textra_typeface_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  uint32_t size = StructSize(options);
  if (!options || size < offsetof(textra_typeface_options_t, native_font) +
                             sizeof(options->native_font))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_typeface_options_t resolved = {0};
  resolved.struct_size = sizeof(resolved);
#define READ_OPTION(field)                                             \
  ReadField(options, size, offsetof(textra_typeface_options_t, field), \
            &resolved.field, sizeof(resolved.field))
  READ_OPTION(backend);
  READ_OPTION(flags);
  READ_OPTION(native_font);
  READ_OPTION(callbacks);
  READ_OPTION(userdata);
#undef READ_OPTION
  if (!resolved.backend) resolved.backend = GetDefaultRenderingBackend();
  if (resolved.callbacks) {
    textra_status_t status = ValidateCallbackTable(resolved.callbacks);
    if (status != TEXTRA_STATUS_OK) return status;
    uint32_t callback_size = StructSize(resolved.callbacks);
    if (callback_size < offsetof(textra_backend_typeface_api_t, font_style) +
                            sizeof(resolved.callbacks->font_style))
      return TEXTRA_STATUS_INVALID_ARGUMENT;
    textra_backend_typeface_api_t callbacks = {0};
#define READ_CALLBACK(field)                                                  \
  ReadField(resolved.callbacks, callback_size,                                \
            offsetof(textra_backend_typeface_api_t, field), &callbacks.field, \
            sizeof(callbacks.field))
    READ_CALLBACK(destroy);
    READ_CALLBACK(font_style);
    READ_CALLBACK(get_native_font);
#undef READ_CALLBACK
    if (!callbacks.destroy || !callbacks.font_style ||
        (UsesNativeFontTokens(resolved.backend) && !callbacks.get_native_font))
      return TEXTRA_STATUS_INVALID_ARGUMENT;
  }
  if (resolved.flags) return TEXTRA_STATUS_UNSUPPORTED;
  if (!resolved.callbacks)
    return ImportNativeTypeface(resolved.backend, resolved.native_font, out);
  if (!IsCallbackBackend(resolved.backend) || !resolved.native_font)
    return TEXTRA_STATUS_UNSUPPORTED;
  *out =
      CreateTypefaceResource(resolved.callbacks, resolved.userdata,
                             (void*)resolved.native_font, 0, resolved.backend);
  if (!*out) return TEXTRA_STATUS_UNSUPPORTED;
  return TEXTRA_STATUS_OK;
}
