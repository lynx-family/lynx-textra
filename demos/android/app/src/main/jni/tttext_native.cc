// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <jni.h>

#include <limits>

#include "examples/json_parser/json_parser.h"
#include "java_drawer_callback.h"

using ttoffice::tttext::LayoutJsonDocument;
using ttoffice::tttext::ParseJsonStringIntoTTTextObject;

extern "C" JNIEXPORT jlong JNICALL
Java_com_lynx_textra_demo_JavaDrawerCallback_nativeCreateDrawerCallback(
    JNIEnv* env, jobject thiz) {
  return (uint64_t)(new JavaDrawerCallback(env, thiz));
}
extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_demo_JavaDrawerCallback_nativeDestroyDrawerCallback(
    JNIEnv* env, jobject thiz, jlong instance) {
  ((JavaDrawerCallback*)instance)->SetJNIEnv(env);
  delete (JavaDrawerCallback*)instance;
}

extern "C" JNIEXPORT void JNICALL
Java_com_lynxtextra_TTText_nativeInitialCache(JNIEnv* env, jclass clazz) {}

extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_demo_PageView_drawJsonTestCase(JNIEnv* env, jobject thiz,
                                                    jobject native_canvas,
                                                    jbyteArray jsonBytes,
                                                    jfloat width_px) {
  jsize length = env->GetArrayLength(jsonBytes);
  jbyte* bytes = env->GetByteArrayElements(jsonBytes, nullptr);
  std::string jsonString(reinterpret_cast<char*>(bytes), length);
  env->ReleaseByteArrayElements(jsonBytes, bytes, JNI_ABORT);

  auto jsonDoc = ParseJsonStringIntoTTTextObject(jsonString);
  if (jsonDoc->layout_regions_.empty()) {
    textra_layout_region_options_t region{};
    region.struct_size = sizeof(region);
    region.height = 1000000;
    region.width_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
    region.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
    jsonDoc->layout_regions_.push_back(region);
  }
  jsonDoc->layout_regions_[0].width = width_px;
  if (textra_android_runtime_initialize(env) != TEXTRA_STATUS_OK) return;
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_ANDROID;
  auto region = LayoutJsonDocument(jsonDoc.get(), options);
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = options.backend;
  canvas.native_canvas = native_canvas;
  if (textra_native_canvas_callbacks_initialize(&canvas) != TEXTRA_STATUS_OK)
    return;
  textra_layout_drawer_options_t draw{};
  draw.struct_size = sizeof(draw);
  draw.canvas = &canvas;
  textra_layout_drawer_t* drawer = nullptr;
  if (textra_layout_drawer_create(&draw, &drawer) == TEXTRA_STATUS_OK) {
    if (canvas.callbacks->start_paint)
      canvas.callbacks->start_paint(canvas.native_canvas);
    textra_layout_drawer_draw_region(drawer, region.get());
    if (canvas.callbacks->end_paint)
      canvas.callbacks->end_paint(canvas.native_canvas);
    textra_layout_drawer_destroy(drawer);
  }
  canvas.callbacks->destroy(canvas.native_canvas);
}
