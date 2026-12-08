// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <jni.h>

#include "paragraph_test.h"

extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_lynx_textra_demo_PageView_getCppTestList(JNIEnv* env, jclass clazz) {
  auto test_cases = ParagraphTest::GetTestCaseIdAndName();

  jclass cppTestItemClass =
      env->FindClass("com/lynx/textra/demo/TestCaseListFragment$CppTestItem");
  jmethodID constructor =
      env->GetMethodID(cppTestItemClass, "<init>", "(ILjava/lang/String;)V");

  jobjectArray result =
      env->NewObjectArray(test_cases.size(), cppTestItemClass, nullptr);
  for (size_t i = 0; i < test_cases.size(); ++i) {
    jstring name = env->NewStringUTF(test_cases[i].second.c_str());
    jobject cppTestItem = env->NewObject(cppTestItemClass, constructor,
                                         test_cases[i].first, name);
    env->SetObjectArrayElement(result, i, cppTestItem);
    env->DeleteLocalRef(name);
    env->DeleteLocalRef(cppTestItem);
  }
  return result;
}

extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_demo_PageView_drawCppTestCase(JNIEnv* env, jobject thiz,
                                                   jobject native_canvas,
                                                   jint case_id,
                                                   float width_px) {
  if (textra_android_runtime_initialize(env) != TEXTRA_STATUS_OK) return;
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = TEXTRA_RENDERING_BACKEND_ANDROID;
  canvas.native_canvas = native_canvas;
  if (textra_native_canvas_callbacks_initialize(&canvas) != TEXTRA_STATUS_OK)
    return;
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_ANDROID;
  ParagraphTest paragraph_test(options);
  if (canvas.callbacks->start_paint)
    canvas.callbacks->start_paint(canvas.native_canvas);
  paragraph_test.TestWithId(&canvas, width_px, case_id);
  if (canvas.callbacks->end_paint)
    canvas.callbacks->end_paint(canvas.native_canvas);
  canvas.callbacks->destroy(canvas.native_canvas);
}
