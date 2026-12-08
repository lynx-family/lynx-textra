// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/ports/native/java/tttext_jni_proxy.h"

#include <jni.h>
#include <sys/prctl.h>
#include <sys/system_properties.h>
#include "src/textlayout/icu_wrapper.h"
#include "src/textlayout/text_layout.h"

#include <climits>

#include "src/ports/native/java/java_typeface.h"
#include "src/ports/shaper/java/java_utils.h"
#include "src/textlayout/utils/u_8_string.h"

namespace ttoffice {
namespace tttext {

constexpr char CLASS_JAVA_TYPEFACE[] = "com/lynx/textra/JavaTypeface";
constexpr char CLASS_JAVA_SHAPERESULT[] = "com/lynx/textra/JavaShapeResult";
constexpr char CLASS_JAVA_SHAPER[] = "com/lynx/textra/JavaShaper";
constexpr char CLASS_JAVA_FONTMANAGER[] = "com/lynx/textra/JavaFontManager";
constexpr char CLASS_JAVA_TTTEXTUTILS[] = "com/lynx/textra/TTTextUtils";
JavaVM* TTTextJNIProxy::java_vm_ = nullptr;
jfieldID TTTextJNIProxy::JavaShapeResult_field_glyph_count_ = nullptr;
jfieldID TTTextJNIProxy::JavaShapeResult_field_glyphs_ = nullptr;
jfieldID TTTextJNIProxy::JavaShapeResult_field_advances_ = nullptr;
jfieldID TTTextJNIProxy::JavaShapeResult_field_position_x_ = nullptr;
jfieldID TTTextJNIProxy::JavaShapeResult_field_position_y_ = nullptr;
jfieldID TTTextJNIProxy::JavaShapeResult_field_typeface_instance_ = nullptr;
std::unique_ptr<ScopedGlobalRef> TTTextJNIProxy::JavaShaper_class_ = nullptr;
jmethodID TTTextJNIProxy::JavaShaper_method_init_ = nullptr;
jmethodID TTTextJNIProxy::JavaShaper_method_OnShapeText_ = nullptr;
jmethodID TTTextJNIProxy::JavaShaper_method_OnShapeTextNew_ = nullptr;
std::unique_ptr<ScopedGlobalRef> TTTextJNIProxy::JavaFontManager_class_ =
    nullptr;
jmethodID TTTextJNIProxy::JavaFontManager_method_init_ = nullptr;
jmethodID TTTextJNIProxy::JavaFontManager_method_onMatchTypeface_ = nullptr;
jmethodID TTTextJNIProxy::JavaTypeface_method_GetTextBounds = nullptr;

std::unique_ptr<ScopedGlobalRef> TTTextJNIProxy::tttext_utils_class_ = nullptr;
jmethodID TTTextJNIProxy::TTTextUtils_method_SystemFontStyleAdjust_ = nullptr;
jmethodID TTTextJNIProxy::TTTextUtils_method_SystemDefaultFamilyName_ = nullptr;

namespace {
void DetachFromVM() {
  if (TTTextJNIProxy::java_vm_ != nullptr) {
    TTTextJNIProxy::java_vm_->DetachCurrentThread();
  }
}

struct JNIDetach {
  ~JNIDetach() { DetachFromVM(); }
};

thread_local std::unique_ptr<JNIDetach> tls_jni_detach;

JNIEnv* AttachCurrentThread() {
  auto* java_vm = TTTextJNIProxy::java_vm_;
  if (java_vm == nullptr) {
    return nullptr;
  }

  JNIEnv* env = nullptr;
  jint ret = java_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
  if (ret == JNI_OK && env != nullptr) {
    return env;
  }

  if (ret == JNI_EDETACHED || env == nullptr) {
    JavaVMAttachArgs args;
    args.version = JNI_VERSION_1_6;
    args.group = nullptr;

    char thread_name[16];
    args.name = prctl(PR_GET_NAME, thread_name) < 0 ? nullptr : thread_name;

    ret = java_vm->AttachCurrentThread(&env, &args);
  }

  if (ret != JNI_OK || env == nullptr) {
    return nullptr;
  }

  if (tls_jni_detach == nullptr) {
    tls_jni_detach = std::make_unique<JNIDetach>();
  }
  return env;
}
}  // namespace

TTTextJNIProxy::TTTextJNIProxy() = default;
TTTextJNIProxy::~TTTextJNIProxy() = default;
void TTTextJNIProxy::Initial() { font_manager_ = MakeJavaFontManager(); }
std::shared_ptr<JavaFontManagerState> TTTextJNIProxy::GetDefaultFontManager() {
  return font_manager_;
}
TTTextJNIProxy& TTTextJNIProxy::GetInstance() {
  static TTTextJNIProxy instance;
  return instance;
}
JavaVM* TTTextJNIProxy::GetJavaVm() { return java_vm_; }
JNIEnv* TTTextJNIProxy::GetCurrentJNIEnv() { return AttachCurrentThread(); }
void TTTextJNIProxy::InitialJNI(JNIEnv* env) {
  env->GetJavaVM(&java_vm_);
  auto clzz_java_shape_result = GetClass(env, CLASS_JAVA_SHAPERESULT);
  JavaShapeResult_field_glyph_count_ =
      GetField(env, clzz_java_shape_result, "glyph_count_", "I");
  JavaShapeResult_field_glyphs_ =
      GetField(env, clzz_java_shape_result, "glyphs_", "[S");
  JavaShapeResult_field_advances_ =
      GetField(env, clzz_java_shape_result, "advance_", "[F");
  JavaShapeResult_field_position_x_ =
      GetField(env, clzz_java_shape_result, "position_x_", "[F");
  JavaShapeResult_field_position_y_ =
      GetField(env, clzz_java_shape_result, "position_y_", "[F");
  JavaShapeResult_field_typeface_instance_ =
      GetField(env, clzz_java_shape_result, "typeface_instance_", "[J");
  env->DeleteLocalRef(clzz_java_shape_result);
  auto clzz_java_shaper = GetClass(env, CLASS_JAVA_SHAPER);
  JavaShaper_class_ = std::make_unique<ScopedGlobalRef>(env, clzz_java_shaper);
  JavaShaper_method_init_ =
      GetMethod(env, clzz_java_shaper, MethodType::INSTANCE_METHOD, "<init>",
                "(Lcom/lynx/textra/JavaFontManager;)V");
  JavaShaper_method_OnShapeText_ = GetMethod(
      env, clzz_java_shaper, MethodType::INSTANCE_METHOD, "OnShapeText",
      "(Ljava/lang/String;Lcom/lynx/textra/JavaTypeface;FZZ)[F");
  JavaShaper_method_OnShapeTextNew_ = GetMethod(
      env, clzz_java_shaper, MethodType::INSTANCE_METHOD, "OnShapeTextNew",
      "(Ljava/lang/String;Lcom/lynx/textra/JavaTypeface;FZZ)Lcom/"
      "lynx/textra/JavaShapeResult;");
  env->DeleteLocalRef(clzz_java_shaper);
  auto clzz_font_manager = GetClass(env, CLASS_JAVA_FONTMANAGER);
  JavaFontManager_class_ =
      std::make_unique<ScopedGlobalRef>(env, clzz_font_manager);
  JavaFontManager_method_init_ =
      GetMethod(env, clzz_font_manager, INSTANCE_METHOD, "<init>", "(J)V");
  JavaFontManager_method_onMatchTypeface_ =
      GetMethod(env, clzz_font_manager, INSTANCE_METHOD, "onMatchTypeface",
                "(Ljava/lang/String;IZJLjava/lang/String;J)J");
  env->DeleteLocalRef(clzz_font_manager);
  auto clzz_JavaTypeface = GetClass(env, CLASS_JAVA_TYPEFACE);
  JavaTypeface_method_GetTextBounds = GetMethod(
      env, clzz_JavaTypeface, INSTANCE_METHOD, "GetTextBounds", "([CF)[F");
  env->DeleteLocalRef(clzz_JavaTypeface);
  auto clzz_TTTextUtils = GetClass(env, CLASS_JAVA_TTTEXTUTILS);
  tttext_utils_class_ =
      std::make_unique<ScopedGlobalRef>(env, clzz_TTTextUtils);
  TTTextUtils_method_SystemFontStyleAdjust_ =
      GetMethod(env, clzz_TTTextUtils, MethodType::STATIC_METHOD,
                "SystemFontStyleAdjust", "(FS)[B");
  TTTextUtils_method_SystemDefaultFamilyName_ =
      GetMethod(env, clzz_TTTextUtils, MethodType::STATIC_METHOD,
                "SystemDefaultFamilyName", "()Ljava/lang/String;");
  env->DeleteLocalRef(clzz_TTTextUtils);
}
jstring TTTextJNIProxy::CreateJavaStringFromU32(JNIEnv* env,
                                                const char32_t* str,
                                                uint32_t len) {
  auto u16string = base::U32StringToU16(str, len);
  if (u16string.size() > INT_MAX) return nullptr;
  return env->NewString(reinterpret_cast<const jchar*>(u16string.c_str()),
                        static_cast<jsize>(u16string.length()));
}
jstring TTTextJNIProxy::CreateJavaStringFromU16(JNIEnv* env,
                                                const char16_t* str,
                                                uint32_t len) {
  if (len > INT_MAX) return nullptr;
  return env->NewString(reinterpret_cast<const jchar*>(str),
                        static_cast<jsize>(len));
}
jstring TTTextJNIProxy::CreateJavaStringFromU8(JNIEnv* env, const char* str,
                                               uint32_t len) {
  auto u16string = base::U8StringToU16(str, len);
  if (u16string.size() > INT_MAX) return nullptr;
  return env->NewString(reinterpret_cast<const jchar*>(u16string.c_str()),
                        static_cast<jsize>(u16string.length()));
}
void TTTextJNIProxy::SystemFontStyleAdjust(float* font_size,
                                           uint16_t* font_weight) {
  auto* env = TTTextJNIProxy::GetCurrentJNIEnv();
  jfloat jfont_size = *font_size;
  jshort jfont_weight = *font_weight;
  auto byte_array = (jbyteArray)env->CallStaticObjectMethod(
      static_cast<jclass>(TTTextJNIProxy::tttext_utils_class_->get()),
      TTTextJNIProxy::TTTextUtils_method_SystemFontStyleAdjust_, jfont_size,
      jfont_weight);
  auto byte_length = env->GetArrayLength(byte_array);
  TTASSERT(byte_length == 6);
  if (byte_length == 6) {
    auto byte = env->GetByteArrayElements(byte_array, nullptr);
    memcpy(font_size, byte, 4);
    memcpy(font_weight, byte + 4, 2);
  }
}

std::string TTTextJNIProxy::SystemDefaultFamilyName() {
  auto* env = TTTextJNIProxy::GetCurrentJNIEnv();
  jstring jstr = (jstring)env->CallStaticObjectMethod(
      static_cast<jclass>(TTTextJNIProxy::tttext_utils_class_->get()),
      TTTextJNIProxy::TTTextUtils_method_SystemDefaultFamilyName_);
  const char* cstr = env->GetStringUTFChars(jstr, nullptr);
  std::string result(cstr);
  env->ReleaseStringUTFChars(jstr, cstr);
  env->DeleteLocalRef(jstr);

  return result;
}

}  // namespace tttext
}  // namespace ttoffice

void ScopedGlobalRef::reset() {
  if (mGlobalRef != NULL) {
    auto& proxy = ttoffice::tttext::TTTextJNIProxy::GetInstance();
    auto* env = proxy.GetCurrentJNIEnv();
    if (env == nullptr) {
      return;
    }
    env->DeleteGlobalRef(mGlobalRef);
    mGlobalRef = NULL;
  }
}

void WarmICU() {
  // warm bidi functions
  char32_t character[] = {1, 0};
  uint32_t char_count = 1;
  uint32_t out_buffer_32;
  uint8_t out_buffer_8;
  tttext::ICUWrapper::GetInstance().BidiInit(
      character, char_count, tttext::WriteDirection::kAuto, &out_buffer_8,
      &out_buffer_32, &out_buffer_32);
}

extern "C" JNIEXPORT void JNICALL JavaTypefaceBindNativeInstance(
    JNIEnv* env, jobject thiz, jlong native_handler, jobject java_instance,
    jint index, jfloat font_ascent_ratio, jfloat font_descent_ratio,
    jint weight, jboolean italic) {
  auto typeface = reinterpret_cast<tttext::JavaTypefaceState*>(native_handler);
  typeface->font_style_ = {
      weight, 5, italic ? TEXTRA_FONT_SLANT_ITALIC : TEXTRA_FONT_SLANT_UPRIGHT};
  JavaTypefaceBindJavaHandler(typeface, env, java_instance, index,
                              font_ascent_ratio, font_descent_ratio);
}

extern "C" JNIEXPORT void JNICALL JavaFontManagerBindNativeInstance(
    JNIEnv* env, jobject thiz, jlong native_handler, jobject java_instance) {
  auto font_manager =
      reinterpret_cast<tttext::JavaFontManagerState*>(native_handler);
  JavaFontManagerBindJavaHandler(font_manager);
}

extern "C" JNIEXPORT void JNICALL JavaFontManagerBindDefaultFallbackMetrics(
    JNIEnv* env, jobject thiz, jlong native_handler, jfloat ascent_ratio,
    jfloat descent_ratio, jfloat supplementary_ascent_ratio,
    jfloat supplementary_descent_ratio) {
  auto font_manager =
      reinterpret_cast<tttext::JavaFontManagerState*>(native_handler);
  JavaFontManagerBindDefaultFallbackMetrics(
      font_manager, ascent_ratio, descent_ratio, supplementary_ascent_ratio,
      supplementary_descent_ratio);
}

extern "C" JNIEXPORT jlong JNICALL JavaFontManagerCreateNativeTypeface(
    JNIEnv* env, jobject thiz, jlong native_handler) {
  auto font_manager =
      reinterpret_cast<tttext::JavaFontManagerState*>(native_handler);
  return (jlong)JavaFontManagerCreateNativeTypeface(font_manager).get();
}

// define the methods to be registered
static JNINativeMethod java_typeface_methods[] = {
    {"BindNativeHandler", "(JLcom/lynx/textra/JavaTypeface;IFFIZ)V",
     reinterpret_cast<void*>(JavaTypefaceBindNativeInstance)},
};

static JNINativeMethod java_font_manager_methods[] = {
    {"BindNativeInstance", "(JLcom/lynx/textra/JavaFontManager;)V",
     reinterpret_cast<void*>(JavaFontManagerBindNativeInstance)},
    {"CreateNativeTypeface", "(J)J",
     reinterpret_cast<void*>(JavaFontManagerCreateNativeTypeface)},
    {"BindDefaultFallbackMetrics", "(JFFFF)V",
     reinterpret_cast<void*>(JavaFontManagerBindDefaultFallbackMetrics)},
};

extern "C" JNIEXPORT jobject JNICALL
TTTextNativeGetDefaultFontManager(JNIEnv* env, jclass clazz) {
  auto font_manager =
      tttext::TTTextJNIProxy::GetInstance().GetDefaultFontManager();
  return JavaFontManagerGetInstance(font_manager.get());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_lynx_textra_TTText_nativePreloadSelfRendering(JNIEnv* env,
                                                       jclass clazz) {
  return tttext::TextLayout::Preload(tttext::RenderingBackend::kSkity);
}

static JNINativeMethod tttext_methods[] = {
    {"nativeGetDefaultFontManager", "()Lcom/lynx/textra/JavaFontManager;",
     reinterpret_cast<void*>(TTTextNativeGetDefaultFontManager)},
};

extern "C" JNIEXPORT jint JNICALL TTTextUtilsNativeGetSystemProp(JNIEnv* env,
                                                                 jclass clazz,
                                                                 jstring key) {
  if (key == nullptr) {
    return 0;
  }

  const char* keyStr = env->GetStringUTFChars(key, nullptr);
  char value[PROP_VALUE_MAX] = {0};
  int len = __system_property_get(keyStr, value);
  env->ReleaseStringUTFChars(key, keyStr);

  if (len <= 0) {
    return 0;
  }

  // cast to int
  int intValue = atoi(value);
  return intValue;
}

static JNINativeMethod tttext_utils_methods[] = {
    {"nativeGetSystemPropInt", "(Ljava/lang/String;)I",
     reinterpret_cast<void*>(TTTextUtilsNativeGetSystemProp)},
};

int RegisterJNIMethods(JNIEnv* env, const char* class_name,
                       JNINativeMethod* methods, jint num_methods) {
  jclass clazz = env->FindClass(class_name);
  if (clazz == NULL) {
    return -1;
  }

  // register native methods
  auto result = env->RegisterNatives(clazz, methods, num_methods);
  env->DeleteLocalRef(clazz);
  return result ? -1 : 0;
}
jint JNI_OnLoad(JavaVM* vm, void* reserved) {
  // this function maybe call multi times by System.loadlibrary()
  // ignore subsequent calls.
  if (tttext::TTTextJNIProxy::java_vm_ != nullptr) {
    return JNI_VERSION_1_6;
  }
  tttext::TTTextJNIProxy::java_vm_ = vm;
  JNIEnv* env = NULL;

  if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
    return -1;
  }

  // return the used JNI version
  return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL
Java_com_lynx_textra_TTText_nativeInitialCache(JNIEnv* env, jclass clzz) {
  RegisterJNIMethods(env, "com/lynx/textra/JavaTypeface", java_typeface_methods,
                     std::size(java_typeface_methods));

  RegisterJNIMethods(env, "com/lynx/textra/JavaFontManager",
                     java_font_manager_methods,
                     std::size(java_font_manager_methods));

  RegisterJNIMethods(env, "com/lynx/textra/TTText", tttext_methods,
                     std::size(tttext_methods));

  RegisterJNIMethods(env, "com/lynx/textra/TTTextUtils", tttext_utils_methods,
                     std::size(tttext_utils_methods));

  tttext::TTTextJNIProxy::InitialJNI(env);
  tttext::TTTextJNIProxy::GetInstance().Initial();
  WarmICU();
}
