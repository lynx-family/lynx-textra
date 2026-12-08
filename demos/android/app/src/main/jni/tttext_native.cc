// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <jni.h>

#include <limits>

#include "examples/json_parser/json_parser.h"
#include "java_drawer_callback.h"
#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/icu_wrapper.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/text_layout.h"

using namespace ttoffice::tttext;

namespace {
constexpr float kDefaultHeight = std::numeric_limits<float>::max();
constexpr LayoutMode kDefaultWidthMode = LayoutMode::kAtMost;
constexpr LayoutMode kDefaultHeightMode = LayoutMode::kAtMost;
}  // namespace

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
  auto& regions_from_json = jsonDoc->layout_regions_;
  if (regions_from_json.empty()) {
    regions_from_json.emplace_back(std::make_unique<LayoutRegion>(
        width_px, kDefaultHeight, kDefaultWidthMode, kDefaultHeightMode));
  } else {
    auto& old_region = regions_from_json[0];
    auto new_region = std::make_unique<LayoutRegion>(
        width_px, old_region->GetPageHeight(), old_region->GetWidthMode(),
        old_region->GetHeightMode());
    old_region = std::move(new_region);
  }

  auto manager = ttoffice::tttext::AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
  tttext::FontmgrCollection font_collection(std::move(manager));
  auto region = LayoutJsonDocument(jsonDoc.get(), &font_collection,
                                   tttext::RenderingBackend::kAndroid);
  auto canvas = ttoffice::tttext::CanvasOwner(
      CreatePlatformCanvas(GetDefaultRenderingBackend(), native_canvas,
                           manager.get()),
      DestroyPlatformCanvas);
  if (!canvas) return;
  ttoffice::tttext::CanvasStartPaint(canvas.get());
  tttext::LayoutDrawer drawer(canvas.get());
  drawer.DrawLayoutPage(region.get());
  ttoffice::tttext::CanvasEndPaint(canvas.get());
}
