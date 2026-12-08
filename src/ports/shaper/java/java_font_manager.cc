// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/ports/native/java/java_font_manager.h"

#include <climits>
#include <memory>

#include "src/textlayout/backend_resources.h"
#include "src/ports/native/java/tttext_jni_proxy.h"
#include "src/ports/shaper/java/java_utils.h"
namespace ttoffice {
namespace tttext {
void JavaFontManagerInitialize(JavaFontManagerState* state) {
  auto& proxy = TTTextJNIProxy::GetInstance();
  auto* env = proxy.GetCurrentJNIEnv();
  auto inst = env->NewObject(
      static_cast<jclass>(proxy.JavaFontManager_class_->get()),
      proxy.JavaFontManager_method_init_, reinterpret_cast<jlong>(state));
  if (ClearException(env)) {
    return;
  }
  state->java_instance_ = std::make_unique<ScopedGlobalRef>(env, inst);
  JavaFontManagerBindJavaHandler(state);
  env->DeleteLocalRef(inst);
}

jobject JavaFontManagerGetInstance(JavaFontManagerState* state) {
  return state->java_instance_->get();
}
void JavaFontManagerBindJavaHandler(JavaFontManagerState* state) {
  auto ret = JavaFontManagermatchFamilyStyle(state, nullptr,
                                             textra_font_style_t{400, 5, 0});
  TTASSERT(ret != nullptr);
  ret = JavaFontManagermatchFamilyStyle(state, nullptr,
                                        textra_font_style_t{700, 5, 0});
  TTASSERT(ret != nullptr);
  ret = JavaFontManagermatchFamilyStyle(state, nullptr,
                                        textra_font_style_t{400, 5, 1});
  TTASSERT(ret != nullptr);
  ret = JavaFontManagermatchFamilyStyle(state, nullptr,
                                        textra_font_style_t{700, 5, 1});
  TTASSERT(ret != nullptr);
}
void JavaFontManagerBindDefaultFallbackMetrics(
    JavaFontManagerState* state, float ascent_ratio, float descent_ratio,
    float supplementary_ascent_ratio, float supplementary_descent_ratio) {
  FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  auto font = JavaFontManagermatchTypeface(state, descriptor);
  auto* env = TTTextJNIProxy::GetCurrentJNIEnv();
  state->default_chinese_typeface_ =
      MakeJavaTypeface(JavaTypefaceGetUniqueId(font.get()));
  JavaTypefaceBindJavaHandler(state->default_chinese_typeface_.get(), env,
                              JavaTypefaceGetInstance(font.get()),
                              JavaTypefaceGetUniqueId(font.get()), ascent_ratio,
                              descent_ratio);
  JavaTypefaceSetStaticLayoutMetricsEnabled(
      state->default_chinese_typeface_.get(), true, true);
  state->default_supplementary_chinese_typeface_ =
      MakeJavaTypeface(JavaTypefaceGetUniqueId(font.get()));
  JavaTypefaceBindJavaHandler(
      state->default_supplementary_chinese_typeface_.get(), env,
      JavaTypefaceGetInstance(font.get()), JavaTypefaceGetUniqueId(font.get()),
      supplementary_ascent_ratio, supplementary_descent_ratio);
  JavaTypefaceSetStaticLayoutMetricsEnabled(
      state->default_supplementary_chinese_typeface_.get(), true, true);
}
int JavaFontManagercountFamilies(JavaFontManagerState* state) { return 0; }
TypefaceRef JavaFontManagermatchFamilyStyle(
    JavaFontManagerState* state, const char familyName[],
    const textra_font_style_t& font_style) {
  FontDescriptor fd = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  textra_font_family_t family{
      const_cast<char*>(familyName),
      familyName ? static_cast<uint32_t>(strlen(familyName)) : 0, TEXTRA_FALSE};
  fd.families = familyName && *familyName ? &family : nullptr;
  fd.family_count = familyName && *familyName ? 1 : 0;
  fd.font_style = {font_style.weight, font_style.width, font_style.slant};
  fd.platform_font = 0;
  return WrapJavaTypeface(JavaFontManagermatchTypeface(state, fd));
}
TypefaceRef JavaFontManagermatchFamilyStyleCharacter(
    JavaFontManagerState* state, const char familyName[],
    const textra_font_style_t&, const char* bcp47[], int bcp47Count,
    uint32_t character) {
  TTASSERT(false);
  return nullptr;
}
TypefaceRef JavaFontManagermakeFromFile(JavaFontManagerState* state,
                                        const char path[], int ttcIndex) {
  TTASSERT(false);
  return nullptr;
}
TypefaceRef JavaFontManagerlegacyMakeTypeface(JavaFontManagerState* state,
                                              const char familyName[],
                                              textra_font_style_t style) {
  TTASSERT(false);
  return nullptr;
}
void* JavaFontManagergetPlatformFontFromTypeface(JavaFontManagerState* state,
                                                 TypefaceRef typeface) {
  return reinterpret_cast<void*>(([&] {
    auto* callback_face = typeface.get();
    int32_t value = 0;
    if (callback_face->callbacks.font_index)
      callback_face->callbacks.font_index(callback_face->userdata,
                                          callback_face->native_font, &value);
    return value;
  }()));
}
std::shared_ptr<JavaTypefaceState> JavaFontManagerCreateNativeTypeface(
    JavaFontManagerState* state) {
  auto typeface = MakeJavaTypeface(0);
  std::lock_guard<std::mutex> lock(state->typeface_list_mutex_);
  state->typeface_list_.push_back(typeface);
  return typeface;
}
std::shared_ptr<JavaTypefaceState> JavaFontManagermatchTypeface(
    JavaFontManagerState* state, const FontDescriptor& fd) {
  {
    std::lock_guard<std::mutex> lock(state->typeface_map_mutex_);
    auto iter = state->typeface_map_.find(BorrowFontDescriptor(fd));
    if (iter != state->typeface_map_.end()) {
      return iter->second;
    }
  }
  auto& proxy = TTTextJNIProxy::GetInstance();
  auto env = proxy.GetCurrentJNIEnv();
  jstring j_settings = nullptr;
  if (!(fd.feature_count == 0)) {
    std::string settings;
    for (uint32_t feature_index = 0; feature_index < fd.feature_count;
         ++feature_index) {
      const auto& [tag, value] = fd.features[feature_index];
      if (!settings.empty()) {
        settings += ",";
      }
      settings += "'";
      settings.append(tag, 4);
      settings += "' " + std::to_string(value);
    }
    if (settings.size() > INT_MAX) {
      return nullptr;
    }
    j_settings = TTTextJNIProxy::CreateJavaStringFromU8(
        env, settings.data(), static_cast<uint32_t>(settings.size()));
  }
  std::shared_ptr<JavaTypefaceState> obj = nullptr;
  jlong raw_pointer = 0;
  if (fd.platform_font != 0) {
    raw_pointer = env->CallLongMethod(
        state->java_instance_->get(),
        proxy.JavaFontManager_method_onMatchTypeface_, nullptr,
        static_cast<jint>(0), static_cast<jboolean>(false),
        static_cast<jlong>(fd.platform_font), j_settings,
        static_cast<jlong>(0));
  } else {
    jstring j_fontfamily = nullptr;
    if (!(fd.family_count == 0)) {
      const char* familyName = fd.families[0].name;
      if (strlen(familyName) > 0) {
        j_fontfamily = TTTextJNIProxy::CreateJavaStringFromU8(
            env, familyName, static_cast<uint32_t>(fd.families[0].length));
      }
    }
    obj = MakeJavaTypeface(0);
    raw_pointer = env->CallLongMethod(
        state->java_instance_->get(),
        proxy.JavaFontManager_method_onMatchTypeface_, j_fontfamily,
        static_cast<jint>(fd.font_style.weight),
        static_cast<jboolean>(fd.font_style.slant != 0), static_cast<jlong>(0),
        j_settings, reinterpret_cast<jlong>(obj.get()));
    if (j_fontfamily != nullptr) {
      env->DeleteLocalRef(j_fontfamily);
    }
  }
  if (j_settings != nullptr) {
    env->DeleteLocalRef(j_settings);
  }
  if (ClearException(env) || raw_pointer == 0) {
    return nullptr;
  }
  if (raw_pointer != reinterpret_cast<jlong>(obj.get())) {
    obj = reinterpret_cast<JavaTypefaceState*>(raw_pointer)->self.lock();
  }
  {
    std::lock_guard<std::mutex> lock(state->typeface_map_mutex_);
    auto [iter, inserted] =
        state->typeface_map_.emplace(CloneFontDescriptor(fd), obj);
    if (!inserted) {
      return iter->second;
    }
  }
  return obj;
}
std::shared_ptr<JavaFontManagerState> MakeJavaFontManager() {
  auto p = std::make_shared<JavaFontManagerState>();
  JavaFontManagerInitialize(p.get());
  return p;
}
const textra_backend_font_manager_api_t& JavaManagerCallbacks() {
  static const auto table = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      delete static_cast<std::shared_ptr<JavaFontManagerState>*>(p);
    };
    a.count_families = [](void*, void* p, int32_t* out) -> textra_status_t {
      *out = JavaFontManagercountFamilies(
          static_cast<std::shared_ptr<JavaFontManagerState>*>(p)->get());
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char* n,
                              const textra_font_style_t* style,
                              void** out) -> textra_status_t {
      FontDescriptor fd = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
      textra_font_family_t family{const_cast<char*>(n),
                                  n ? static_cast<uint32_t>(strlen(n)) : 0,
                                  TEXTRA_FALSE};
      fd.families = n && *n ? &family : nullptr;
      fd.family_count = n && *n ? 1 : 0;
      fd.font_style = *style;
      auto face = JavaFontManagermatchTypeface(
          static_cast<std::shared_ptr<JavaFontManagerState>*>(p)->get(), fd);
      *out = face ? new std::shared_ptr<JavaTypefaceState>(std::move(face))
                  : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_generic_family = [](void*, void*, const char*,
                                const textra_font_style_t*,
                                void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface = a.match_generic_family;
    a.legacy_make_typeface_literal = a.match_generic_family;
    a.match_family_style_character = [](void*, void*, const char*,
                                        const textra_font_style_t*,
                                        const char* const*, uint32_t, uint32_t,
                                        void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.make_from_file = [](void*, void*, const char*, int32_t,
                          void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.create_typeface_from_native_font = [](void*, void* p, const void* token,
                                            void** out) -> textra_status_t {
      FontDescriptor fd = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
      fd.platform_font = reinterpret_cast<uintptr_t>(token);
      auto face = JavaFontManagermatchTypeface(
          static_cast<std::shared_ptr<JavaFontManagerState>*>(p)->get(), fd);
      *out = face ? new std::shared_ptr<JavaTypefaceState>(std::move(face))
                  : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void*, void* p,
                           const void** out) -> textra_status_t {
      auto& face = *static_cast<std::shared_ptr<JavaTypefaceState>*>(p);
      *out = reinterpret_cast<void*>(static_cast<uintptr_t>(face->unique_id_));
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
FontManagerOwner WrapJavaFontManager(
    const std::shared_ptr<JavaFontManagerState>& state) {
  if (!state) return AdoptFontManager(nullptr);
  auto owner = std::make_unique<std::shared_ptr<JavaFontManagerState>>(state);
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = owner.get();
  options.manager_callbacks = &JavaManagerCallbacks();
  options.typeface_callbacks = &JavaTypefaceCallbacks();
  auto manager = ttoffice::tttext::AdoptFontManager(
      textra_font_manager_create_callback_resource(
          (options).manager_callbacks, (options).typeface_callbacks,
          (options).userdata, (options).font_manager,
          static_cast<uint32_t>(RenderingBackend::kAndroid)));
  if (manager) owner.release();
  return manager;
}
std::shared_ptr<JavaFontManagerState> GetJavaFontManagerState(
    const textra_font_manager_t* manager) {
  if (!manager || manager->callbacks.create_typeface_from_native_font !=
                      JavaManagerCallbacks().create_typeface_from_native_font)
    return nullptr;
  return *static_cast<std::shared_ptr<JavaFontManagerState>*>(
      manager->native_manager);
}
}  // namespace tttext
}  // namespace ttoffice
