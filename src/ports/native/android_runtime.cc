// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <textra/textra_platform.h>

#ifdef TEXTRA_ENABLE_ANDROID_BACKEND
#include <jni.h>

#include "src/ports/platform_helper.h"
#include "src/ports/shaper/java/java_utils.h"
// Reuse the original Java/C++ SDK initialization, including native peers and
// fallback metrics. No separate C font manager or Java bridge is initialized.
extern "C" textra_status_t TEXTRA_CALL
textra_android_runtime_initialize(void* pointer) {
  if (!pointer) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* env = static_cast<JNIEnv*>(pointer);
  auto cls = env->FindClass("com/lynx/textra/TTText");
  auto init = cls ? env->GetStaticMethodID(cls, "Initial", "(Z)V") : nullptr;
  if (init && !env->ExceptionCheck())
    env->CallStaticVoidMethod(cls, init, JNI_FALSE);
  if (cls) env->DeleteLocalRef(cls);
  if (ttoffice::tttext::ClearException(env))
    return TEXTRA_STATUS_INTERNAL_ERROR;
  auto* manager =
      CreatePlatformFontManager(TEXTRA_RENDERING_BACKEND_ANDROID, nullptr);
  const auto status = manager ? TEXTRA_STATUS_OK : TEXTRA_STATUS_INVALID_STATE;
  textra_font_manager_destroy(manager);
  return status;
}
#else
textra_status_t TEXTRA_CALL textra_android_runtime_initialize(void*) {
  return TEXTRA_STATUS_UNSUPPORTED;
}
#endif  // TEXTRA_ENABLE_ANDROID_BACKEND
