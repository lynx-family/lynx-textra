// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <jni.h>
#include <textra/textra.h>

#include "tt_text_manager.h"

extern "C" JNIEXPORT void JNICALL
Java_com_lynxtextra_TTText_nativeInitialCache(JNIEnv* env, jclass clazz) {
  textra_android_runtime_initialize(env);
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_lynx_textra_perftest_TTTextView_nativeCreateManager(JNIEnv* env,
                                                             jobject thiz) {
  if (textra_android_runtime_initialize(env)) return 0;
  return reinterpret_cast<jlong>(new TTTextManager);
}
extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_perftest_TTTextView_nativeCreateParagraph(
    JNIEnv* env, jobject thiz, jlong manager_handler) {
  auto* manager = reinterpret_cast<TTTextManager*>(manager_handler);
  manager->CreateParagraph();
}
extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_perftest_TTTextView_nativeAddText(
    JNIEnv* env, jobject thiz, jlong manager_handler, jstring content,
    jfloat font_size, jint color) {
  auto* manager = reinterpret_cast<TTTextManager*>(manager_handler);
  const char* cStr = env->GetStringUTFChars(content, nullptr);
  if (cStr == nullptr) {
    return;  // Memory allocation failed
  }
  manager->AddText(cStr, font_size, color);
  env->ReleaseStringUTFChars(content, cStr);
}

extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_perftest_TTTextView_nativeDestroyManager(
    JNIEnv* env, jobject thiz, jlong manager_handler) {
  auto* manager = reinterpret_cast<TTTextManager*>(manager_handler);
  delete manager;
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_lynx_textra_perftest_TTTextView_nativeLayoutContent(
    JNIEnv* env, jobject thiz, jlong manager_handler, jfloat height) {
  auto* manager = reinterpret_cast<TTTextManager*>(manager_handler);
  auto ret = manager->LayoutContent(height);
  return reinterpret_cast<jlong>(ret);
}

extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_perftest_TTTextView_nativeDrawContent(
    JNIEnv* env, jobject thiz, jobject target, jlong manager_handler,
    jlong region_handler) {
  auto* manager = reinterpret_cast<TTTextManager*>(manager_handler);
  auto* region = manager->GetRetgion();
  if (!region) return;
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = TEXTRA_RENDERING_BACKEND_ANDROID;
  canvas.native_canvas = target;
  if (textra_native_canvas_callbacks_initialize(&canvas)) return;
  textra_layout_drawer_options_t options{};
  options.struct_size = sizeof(options);
  options.canvas = &canvas;
  textra_layout_drawer_t* drawer = nullptr;
  if (!textra_layout_drawer_create(&options, &drawer)) {
    canvas.callbacks->start_paint(canvas.native_canvas);
    textra_layout_drawer_draw_region(drawer, region);
    canvas.callbacks->end_paint(canvas.native_canvas);
    textra_layout_drawer_destroy(drawer);
  }
  canvas.callbacks->destroy(canvas.native_canvas);
}
