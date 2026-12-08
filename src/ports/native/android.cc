// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <atomic>
#include <string>

#include "src/ports/native/java/java_canvas_helper.h"
#include "src/ports/native/java/java_font_manager.h"
#include "src/ports/native/java/tttext_jni_proxy.h"
#include "src/ports/native/native_helpers.h"
#include "src/ports/shaper/java/java_utils.h"

using namespace ttoffice::tttext;
namespace {
// Only target binding and replay are added. Every drawing operation uses the
// original C++ command writer and original Java decoder unchanged.

// Resolve through the original manager's class loader, including attached
// native threads where FindClass cannot see application classes directly.
jclass CanvasClass(JNIEnv* env, jobject manager) {
  auto object_class = env->GetObjectClass(manager);
  auto class_class = env->FindClass("java/lang/Class");
  if (!object_class || !class_class) {
    if (object_class) env->DeleteLocalRef(object_class);
    if (class_class) env->DeleteLocalRef(class_class);
    ClearException(env);
    return nullptr;
  }
  auto get_loader = env->GetMethodID(class_class, "getClassLoader",
                                     "()Ljava/lang/ClassLoader;");
  auto loader =
      get_loader ? env->CallObjectMethod(object_class, get_loader) : nullptr;
  env->DeleteLocalRef(object_class);
  env->DeleteLocalRef(class_class);
  bool failed = ClearException(env);
  if (!loader || failed) {
    if (loader) env->DeleteLocalRef(loader);
    return nullptr;
  }
  auto loader_class = env->GetObjectClass(loader);
  auto load = env->GetMethodID(loader_class, "loadClass",
                               "(Ljava/lang/String;)Ljava/lang/Class;");
  auto name = env->NewStringUTF("com.lynx.textra.JavaCanvasHelper");
  auto result =
      load && name
          ? static_cast<jclass>(env->CallObjectMethod(loader, load, name))
          : nullptr;
  if (name) env->DeleteLocalRef(name);
  env->DeleteLocalRef(loader_class);
  env->DeleteLocalRef(loader);
  if (ClearException(env)) {
    if (result) env->DeleteLocalRef(result);
    return nullptr;
  }
  return result;
}
}  // namespace

textra_font_manager_t* NativeAndroidFontManager(void) {
  auto resource = WrapJavaFontManager(
      TTTextJNIProxy::GetInstance().GetDefaultFontManager());
  return resource.release();
}
textra_canvas_t NativeAndroidCanvas(void* target,
                                    textra_font_manager_t* fonts) {
  auto manager = GetJavaFontManagerState(fonts);
  auto* env = TTTextJNIProxy::GetCurrentJNIEnv();
  if (!manager || !env || !target) return {};
  auto cls = CanvasClass(env, JavaFontManagerGetInstance(manager.get()));
  if (!cls) return {};
  auto init =
      env->GetMethodID(cls, "<init>", "(Lcom/lynx/textra/JavaFontManager;)V");
  auto replay =
      env->GetMethodID(cls, "drawBuffer", "(Landroid/graphics/Canvas;[B)V");
  auto decoder =
      init && replay && !env->ExceptionCheck()
          ? env->NewObject(cls, init, JavaFontManagerGetInstance(manager.get()))
          : nullptr;
  env->DeleteLocalRef(cls);
  if (ClearException(env) || !decoder) {
    if (decoder) env->DeleteLocalRef(decoder);
    return {};
  }
  auto result = java_canvas::MakeCanvas(env, static_cast<jobject>(target),
                                        decoder, replay, manager);
  env->DeleteLocalRef(decoder);
  if (ClearException(env)) {
    if (auto destroy = TEXTRA_CANVAS_CALLBACK(&result, destroy))
      destroy(result.native_canvas);
    return {};
  }
  return result;
}
textra_typeface_t* NativeAndroidTypeface(const void* font,
                                         textra_font_manager_t* fonts) {
  auto manager = GetJavaFontManagerState(fonts);
  auto* env = TTTextJNIProxy::GetCurrentJNIEnv();
  if (!env || !manager || !font) return nullptr;
  auto cls = env->GetObjectClass(JavaFontManagerGetInstance(manager.get()));
  auto register_font =
      env->GetMethodID(cls, "CreateOrRegisterTypeface",
                       "(Landroid/graphics/Typeface;Ljava/lang/String;IZ)Lcom/"
                       "lynx/textra/JavaTypeface;");
  static std::atomic<uint64_t> next_font{0};
  auto family =
      std::string("__textra_native_") + std::to_string(next_font.fetch_add(1));
  auto name = env->NewStringUTF(family.c_str());
  auto instance =
      register_font && name && !env->ExceptionCheck()
          ? env->CallObjectMethod(
                JavaFontManagerGetInstance(manager.get()), register_font,
                static_cast<jobject>(const_cast<void*>(font)), name,
                textra_font_style_t{400, 5, 0}.weight, JNI_FALSE)
          : nullptr;
  if (name) env->DeleteLocalRef(name);
  env->DeleteLocalRef(cls);
  if (ClearException(env) || !instance) {
    if (instance) env->DeleteLocalRef(instance);
    return nullptr;
  }
  auto face_class = env->GetObjectClass(instance);
  auto index = env->GetFieldID(face_class, "mIndex", "I");
  auto value = index ? env->GetIntField(instance, index) : 0;
  env->DeleteLocalRef(face_class);
  env->DeleteLocalRef(instance);
  if (ClearException(env) || !value) return nullptr;
  FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  descriptor.platform_font = static_cast<uint64_t>(value);
  auto resource =
      WrapJavaTypeface(JavaFontManagermatchTypeface(manager.get(), descriptor));
  textra_typeface_ref(resource.get());
  return resource.get();
}
