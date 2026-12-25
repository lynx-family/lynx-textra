// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include "src/ports/platform_helper.h"

#include <stdlib.h>

#include "src/capi/textra_canvas_internal.h"
#include "src/ports/native/native_helpers.h"

textra_rendering_backend_t GetDefaultRenderingBackend(void) {
#if defined(TEXTRA_ENABLE_LVGL_BACKEND)
  return TEXTRA_RENDERING_BACKEND_LVGL;
#elif defined(TEXTRA_ENABLE_ANDROID_BACKEND)
  return TEXTRA_RENDERING_BACKEND_ANDROID;
#elif defined(TEXTRA_ENABLE_IOS_BACKEND)
  return TEXTRA_RENDERING_BACKEND_IOS;
#elif defined(TEXTRA_ENABLE_MACOS_BACKEND)
  return TEXTRA_RENDERING_BACKEND_MACOS;
#elif defined(TEXTRA_ENABLE_OHOS_BACKEND)
  return TEXTRA_RENDERING_BACKEND_OHOS;
#else
  return TEXTRA_RENDERING_BACKEND_INVALID;
#endif
}

int IsRenderingBackendAvailable(textra_rendering_backend_t backend) {
  switch (backend) {
#if defined(TEXTRA_ENABLE_ANDROID_BACKEND)
    case TEXTRA_RENDERING_BACKEND_ANDROID:
#endif
#if defined(TEXTRA_ENABLE_IOS_BACKEND) && defined(ENABLE_CTSHAPER)
    case TEXTRA_RENDERING_BACKEND_IOS:
    case TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING:
#endif
#if defined(TEXTRA_ENABLE_MACOS_BACKEND) && defined(ENABLE_CTSHAPER)
    case TEXTRA_RENDERING_BACKEND_MACOS:
    case TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING:
#endif
#if defined(TEXTRA_ENABLE_OHOS_BACKEND)
    case TEXTRA_RENDERING_BACKEND_OHOS:
#endif
#if defined(TEXTRA_ENABLE_LVGL_BACKEND)
    case TEXTRA_RENDERING_BACKEND_LVGL:
#endif
#if defined(ENABLE_SKSHAPER)
    case TEXTRA_RENDERING_BACKEND_SKIA:
    case TEXTRA_RENDERING_BACKEND_SKITY:
#endif
#if defined(ENABLE_CTSHAPER)
    case TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT:
#endif
      return 1;
    default:
      return 0;
  }
}

textra_rendering_backend_t TEXTRA_CALL
textra_get_self_rendering_backend(textra_rendering_backend_t preferred) {
  if (preferred != TEXTRA_RENDERING_BACKEND_SKIA &&
      preferred != TEXTRA_RENDERING_BACKEND_SKITY)
    return TEXTRA_RENDERING_BACKEND_INVALID;
  if (IsRenderingBackendAvailable(preferred)) return preferred;
  return IsRenderingBackendAvailable(TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT)
             ? TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT
             : TEXTRA_RENDERING_BACKEND_INVALID;
}

int IsCallbackBackend(textra_rendering_backend_t backend) {
  return backend == TEXTRA_RENDERING_BACKEND_SKIA ||
         backend == TEXTRA_RENDERING_BACKEND_SKITY ||
         backend == TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT ||
         backend == TEXTRA_RENDERING_BACKEND_LVGL;
}

textra_font_manager_t* CreatePlatformFontManager(
    textra_rendering_backend_t backend,
    const textra_font_manager_options_t* options) {
  if (options && options->manager_callbacks) {
    if (!IsCallbackBackend(backend) || !options->typeface_callbacks)
      return NULL;
    return textra_font_manager_create_callback_resource(
        options->manager_callbacks, options->typeface_callbacks,
        options->userdata, options->font_manager, backend);
  }
  if (options && (options->typeface_callbacks || options->font_manager))
    return NULL;
  switch (backend) {
#ifdef TEXTRA_ENABLE_LVGL_BACKEND
    case TEXTRA_RENDERING_BACKEND_LVGL:
      return NativeLVGLFontManager();
#endif
#ifdef TEXTRA_ENABLE_ANDROID_BACKEND
    case TEXTRA_RENDERING_BACKEND_ANDROID:
      return NativeAndroidFontManager();
#endif
#ifdef TEXTRA_ENABLE_IOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_IOS:
    case TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING:
      return NativeIOSFontManager();
#endif
#ifdef TEXTRA_ENABLE_MACOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_MACOS:
    case TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING:
      return NativeMacOSFontManager();
#endif
#ifdef TEXTRA_ENABLE_OHOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_OHOS:
      return NativeOHOSFontManager();
#endif
    default:
      return NULL;
  }
}

static textra_canvas_t MakeNativeCanvas(textra_rendering_backend_t backend,
                                        void* target,
                                        textra_font_manager_t* manager) {
  textra_canvas_t empty = {0};
  if (!target) return empty;
  switch (backend) {
#ifdef TEXTRA_ENABLE_LVGL_BACKEND
    case TEXTRA_RENDERING_BACKEND_LVGL:
      return NativeLVGLCanvas(target, manager);
#endif
#ifdef TEXTRA_ENABLE_ANDROID_BACKEND
    case TEXTRA_RENDERING_BACKEND_ANDROID:
      return NativeAndroidCanvas(target, manager);
#endif
#ifdef TEXTRA_ENABLE_IOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_IOS:
    case TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING:
      return NativeIOSCanvas(target, manager);
#endif
#ifdef TEXTRA_ENABLE_MACOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_MACOS:
    case TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING:
      return NativeMacOSCanvas(target, manager);
#endif
#ifdef TEXTRA_ENABLE_OHOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_OHOS:
      return NativeOHOSCanvas(target, manager);
#endif
    default:
      return empty;
  }
}

static textra_status_t InitializeCanvas(textra_canvas_t* canvas,
                                        textra_font_manager_t* manager) {
  if (!canvas || canvas->struct_size < sizeof(*canvas))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (canvas->callbacks) return ValidateCanvas(canvas);
  if (canvas->flags) return TEXTRA_STATUS_UNSUPPORTED;
  textra_rendering_backend_t backend =
      canvas->backend ? canvas->backend : GetDefaultRenderingBackend();
  textra_font_manager_t* owned = NULL;
  if (!manager && backend == TEXTRA_RENDERING_BACKEND_ANDROID) {
    owned = CreatePlatformFontManager(backend, NULL);
    manager = owned;
  }
  textra_canvas_t record =
      MakeNativeCanvas(backend, canvas->native_canvas, manager);
  textra_font_manager_destroy(owned);
  if (!record.callbacks) return TEXTRA_STATUS_UNSUPPORTED;
  record.backend = backend;
  record.delegate_userdata = canvas->delegate_userdata;
  *canvas = record;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_native_canvas_callbacks_initialize(textra_canvas_t* canvas) {
  return InitializeCanvas(canvas, NULL);
}

textra_canvas_t* CreatePlatformCanvasFromOptions(
    const textra_canvas_options_t* options, textra_font_manager_t* manager) {
  if (!options || options->struct_size < sizeof(*options) || options->flags)
    return NULL;
  textra_canvas_t record = *options;
  if (!record.backend) record.backend = GetDefaultRenderingBackend();
  if (record.callbacks && !IsCallbackBackend(record.backend) &&
      !IsRenderingBackendAvailable(record.backend))
    return NULL;
  textra_canvas_t* canvas = malloc(sizeof(*canvas));
  if (!canvas) return NULL;
  if (InitializeCanvas(&record, manager) != TEXTRA_STATUS_OK) {
    free(canvas);
    return NULL;
  }
  *canvas = record;
  return canvas;
}

textra_canvas_t* CreatePlatformCanvas(textra_rendering_backend_t backend,
                                      void* target,
                                      textra_font_manager_t* manager) {
  textra_canvas_t options = {0};
  options.struct_size = sizeof(options);
  options.backend = backend;
  options.native_canvas = target;
  return CreatePlatformCanvasFromOptions(&options, manager);
}

void DestroyPlatformCanvas(textra_canvas_t* canvas) {
  if (!canvas) return;
  if (TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    TEXTRA_CANVAS_CALLBACK(canvas, destroy)(canvas->native_canvas);
  free(canvas);
}

textra_typeface_t* ImportPlatformTypeface(textra_rendering_backend_t backend,
                                          const void* font,
                                          textra_font_manager_t* manager) {
  if (!font) return NULL;
  textra_font_manager_t* owned = NULL;
  if (!manager) {
    owned = CreatePlatformFontManager(backend, NULL);
    manager = owned;
  }
  if (!manager) return NULL;
  textra_typeface_t* face = NULL;
  switch (backend) {
#ifdef TEXTRA_ENABLE_LVGL_BACKEND
    case TEXTRA_RENDERING_BACKEND_LVGL:
      face = NativeLVGLTypeface(font, manager);
      break;
#endif
#ifdef TEXTRA_ENABLE_ANDROID_BACKEND
    case TEXTRA_RENDERING_BACKEND_ANDROID:
      face = NativeAndroidTypeface(font, manager);
      break;
#endif
#ifdef TEXTRA_ENABLE_IOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_IOS:
    case TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING:
      face = NativeIOSTypeface(font, manager);
      break;
#endif
#ifdef TEXTRA_ENABLE_MACOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_MACOS:
    case TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING:
      face = NativeMacOSTypeface(font, manager);
      break;
#endif
#ifdef TEXTRA_ENABLE_OHOS_BACKEND
    case TEXTRA_RENDERING_BACKEND_OHOS:
      face = NativeOHOSTypeface(font, manager);
      break;
#endif
    default:
      break;
  }
  textra_font_manager_destroy(owned);
  return face;
}

textra_status_t ImportNativeTypeface(textra_rendering_backend_t backend,
                                     const void* font,
                                     textra_typeface_t** out_typeface) {
  if (!out_typeface) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_typeface = ImportPlatformTypeface(backend, font, NULL);
  if (!*out_typeface) return TEXTRA_STATUS_UNSUPPORTED;
  (*out_typeface)->backend = backend;
  return TEXTRA_STATUS_OK;
}

textra_typeface_t* CreatePlatformTypeface(
    const textra_typeface_options_t* options) {
  textra_typeface_t* face = NULL;
  textra_typeface_create(options, &face);
  return face;
}
