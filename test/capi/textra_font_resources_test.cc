// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <textra/textra.h>

#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/capi/font_manager_cache.h"
#include "src/textlayout/backend_resources.h"
namespace {
struct State {
  int face_destroys = 0;
  int manager_destroys = 0;
  std::atomic<int> metrics_calls{0};
  int data_calls = 0;
  int size_calls = 0;
  uint8_t bytes[4]{};
};
textra_backend_typeface_api_t FaceCallbacks() {
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = [](void* userdata, void*) {
    ++static_cast<State*>(userdata)->face_destroys;
  };
  api.font_callbacks.get_metrics =
      [](void* userdata, const textra_font_t* font,
         textra_font_metrics_t* out) -> textra_status_t {
    float size = font->font_size;

    ++static_cast<State*>(userdata)->metrics_calls;
    *out = {sizeof(*out), -size, -size * .8f, size * .2f, size, 0, size};
    return TEXTRA_STATUS_OK;
  };
  api.font_data = [](void* userdata, void*,
                     const void** out) -> textra_status_t {
    auto* state = static_cast<State*>(userdata);
    ++state->data_calls;
    *out = state->bytes;
    return TEXTRA_STATUS_OK;
  };
  api.font_data_size = [](void* userdata, void*,
                          uint64_t* out) -> textra_status_t {
    ++static_cast<State*>(userdata)->size_calls;
    *out = 4;
    return TEXTRA_STATUS_OK;
  };
  return api;
}
textra_backend_font_manager_api_t ManagerCallbacks() {
  textra_backend_font_manager_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = [](void* userdata, void*) {
    ++static_cast<State*>(userdata)->manager_destroys;
  };
  return api;
}
TEST(FontResources, ReferencesReleaseExactlyOnce) {
  State state;
  auto api = FaceCallbacks();
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  textra_typeface_ref(face);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 0);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
}
TEST(FontResources, PropertyAccessorsPreserveRetainedResources) {
  State state;
  auto callbacks = FaceCallbacks();
  auto* face = CreateTypefaceResource(&callbacks, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  auto* font = textra_font_create_with_properties(face, 24, TEXTRA_TRUE, 2);
  ASSERT_NE(font, nullptr);
  textra_typeface_unref(face);
  EXPECT_EQ(textra_font_get_native_font(font), &state);
  EXPECT_EQ(textra_font_get_native_typeface(font), &state);
  EXPECT_EQ(textra_font_get_typeface(font), face);
  EXPECT_FLOAT_EQ(textra_font_get_size(font), 24);
  EXPECT_EQ(textra_font_get_subpixel(font), TEXTRA_TRUE);
  EXPECT_FLOAT_EQ(textra_font_get_scale_x(font), 2);
  auto* copy = textra_font_create_with_properties(
      textra_font_get_typeface(font), 32, textra_font_get_subpixel(font),
      textra_font_get_scale_x(font));
  ASSERT_NE(copy, nullptr);
  EXPECT_FALSE(textra_font_equal(font, copy));
  EXPECT_FLOAT_EQ(textra_font_get_size(font), 24);
  textra_font_unref(font);
  EXPECT_EQ(state.face_destroys, 0);
  EXPECT_FLOAT_EQ(textra_font_get_metrics(copy)->font_size, 32);
  textra_font_unref(copy);
  EXPECT_EQ(state.face_destroys, 1);
  EXPECT_EQ(textra_font_get_typeface(nullptr), nullptr);
  EXPECT_FLOAT_EQ(textra_font_get_size(nullptr), 0);
  EXPECT_FALSE(textra_font_get_subpixel(nullptr));
  EXPECT_FLOAT_EQ(textra_font_get_scale_x(nullptr), 1);
}

TEST(FontResources, PartialCallbackSlotsAreNeverPublished) {
  State state;
  auto manager_api = ManagerCallbacks();
  auto face_api = FaceCallbacks();
  manager_api.struct_size =
      offsetof(textra_backend_font_manager_api_t, destroy) +
      sizeof(manager_api.destroy) - 1;
  face_api.struct_size =
      offsetof(textra_backend_typeface_api_t, font_callbacks) +
      offsetof(textra_backend_font_api_t, get_metrics) +
      sizeof(face_api.font_callbacks.get_metrics) - 1;
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &face_api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(manager, &state, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  EXPECT_EQ(face->callbacks.font_callbacks.get_metrics, nullptr);
  EXPECT_EQ(face->callbacks.font_data, nullptr);
  textra_typeface_unref(face);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 1);
  EXPECT_EQ(state.manager_destroys, 0);
}

TEST(FontResources, MatchedFaceOwnsResourcesIndependentlyOfManager) {
  State state;
  auto api = FaceCallbacks();
  auto manager_api = ManagerCallbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(manager, &state, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.manager_destroys, 1);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
  EXPECT_EQ(state.manager_destroys, 1);
}
TEST(FontResources, FontRemainsUsableAfterNativeManagerIsFreed) {
  int managers_destroyed = 0;
  int faces_destroyed = 0;
  struct NativeFace {
    int* destroyed;
    float ascent;
  };
  auto api = FaceCallbacks();
  api.font_style = nullptr;
  api.destroy = [](void*, void* object) {
    auto* face = static_cast<NativeFace*>(object);
    ++*face->destroyed;
    delete face;
  };
  api.font_callbacks.get_metrics = [](void*, const textra_font_t* font,
                                      textra_font_metrics_t* out) {
    auto* face = static_cast<NativeFace*>(font->typeface->native_font);
    *out = {
        sizeof(*out),   -font->font_size, face->ascent, 4, font->font_size, 0,
        font->font_size};
    return TEXTRA_STATUS_OK;
  };
  auto callbacks = ManagerCallbacks();
  callbacks.destroy = [](void*, void* object) {
    auto* destroyed = static_cast<int**>(object);
    ++**destroyed;
    delete destroyed;
  };
  auto* manager = textra_font_manager_create_callback_resource(
      &callbacks, &api, nullptr, new int*(&managers_destroyed), 0);
  ASSERT_NE(manager, nullptr);
  auto* face = textra_font_manager_adopt_typeface(
      manager, new NativeFace{&faces_destroyed, -16}, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  auto key = MakeFontKey(face, 20);
  auto* warm = GetManagedFont(manager, &key);
  ASSERT_NE(warm, nullptr);
  textra_font_unref(warm);
  auto* font = GetManagedFont(manager, &key);
  ASSERT_NE(font, nullptr);
  textra_typeface_unref(face);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(managers_destroyed, 1);
  EXPECT_EQ(faces_destroyed, 0);
  EXPECT_FLOAT_EQ(textra_font_get_metrics(font)->ascent, -16);
  textra_font_unref(font);
  EXPECT_EQ(faces_destroyed, 1);
}

TEST(FontResources, FailedMatchReleasesReturnedNativeFace) {
  State state;
  auto api = FaceCallbacks();
  auto manager_api = ManagerCallbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  EXPECT_EQ(textra_font_manager_adopt_typeface(manager, &state,
                                               TEXTRA_STATUS_INVALID_STATE),
            nullptr);
  EXPECT_EQ(state.face_destroys, 1);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.manager_destroys, 1);
}
TEST(FontResources, MetricsAndFontDataRemainCached) {
  State state;
  auto api = FaceCallbacks();
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  ttoffice::tttext::FontRef first(textra_font_create(face, 20),
                                  textra_font_unref);
  ttoffice::tttext::FontRef second(textra_font_create(face, 20),
                                   textra_font_unref);
  const auto* metrics = textra_font_get_metrics(first.get());
  EXPECT_FLOAT_EQ(metrics->ascent, -16);
  EXPECT_EQ(textra_font_get_metrics(second.get()), metrics);
  EXPECT_FLOAT_EQ(textra_font_get_em_height(second.get())->ascent, 16);
  EXPECT_EQ(state.metrics_calls, 1);
  EXPECT_EQ(textra_typeface_get_font_data(face), state.bytes);
  EXPECT_EQ(textra_typeface_get_font_data(face), state.bytes);
  EXPECT_EQ(textra_typeface_get_font_data_size(face), 4u);
  EXPECT_EQ(textra_typeface_get_font_data_size(face), 4u);
  EXPECT_EQ(state.data_calls, 1);
  EXPECT_EQ(state.size_calls, 1);
  textra_typeface_unref(face);
}
TEST(FontResources, GenericImportUsesTheProviderNativeObject) {
  State state;
  auto api = FaceCallbacks();
  auto manager_api = ManagerCallbacks();
  manager_api.create_typeface_from_native_font =
      [](void* userdata, void*, const void* token, void** out) {
        EXPECT_EQ(token, userdata);
        *out = const_cast<void*>(token);
        return TEXTRA_STATUS_OK;
      };
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &state, &state, TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(manager, nullptr);
  auto* face = textra_font_manager_get_typeface_from_native(manager, &state);
  ASSERT_NE(face, nullptr);
  EXPECT_EQ(textra_typeface_get_native_font(face), &state);
  EXPECT_EQ(textra_font_manager_get_native_font(manager, face), &state);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
  textra_font_manager_destroy(manager);
}
TEST(FontResources, CallbackTablesAreCopiedAndOptionalSlotsAreBounded) {
  State state;
  auto api = FaceCallbacks();
  api.struct_size = offsetof(textra_backend_typeface_api_t, font_callbacks) +
                    offsetof(textra_backend_font_api_t, em_height);
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  api.font_callbacks.get_metrics = nullptr;
  EXPECT_NE(face->callbacks.font_callbacks.get_metrics, nullptr);
  EXPECT_EQ(face->callbacks.font_callbacks.em_height, nullptr);
  ttoffice::tttext::FontRef font(textra_font_create(face, 10),
                                 textra_font_unref);
  EXPECT_FLOAT_EQ(textra_font_get_em_height(font.get())->ascent, 8);
  textra_typeface_unref(face);
}
TEST(FontResources, ConcurrentMetricsPublishStableEntries) {
  State state;
  auto api = FaceCallbacks();
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  std::vector<std::thread> threads;
  for (int i = 0; i < 4; ++i) {
    threads.emplace_back([face] {
      for (int j = 0; j < 100; ++j) {
        ttoffice::tttext::FontRef font(textra_font_create(face, 20),
                                       textra_font_unref);
        EXPECT_FLOAT_EQ(textra_font_get_metrics(font.get())->ascent, -16);
        EXPECT_FLOAT_EQ(textra_font_get_em_height(font.get())->descent, 4);
      }
    });
  }
  for (auto& thread : threads) thread.join();
  EXPECT_GE(state.metrics_calls, 1);
  textra_typeface_unref(face);
}
}  // namespace

TEST(FontResources, FontsReuseNativeInstancesAndRetainTypeface) {
  auto api = FaceCallbacks();
  int creates = 0;
  int destroys = 0;
  struct NativeFont {
    float size;
    int* destroys;
  };
  struct Provider {
    int* creates;
    int* destroys;
  } provider{&creates, &destroys};
  api.create_font = [](void* userdata, void*, float size,
                       void** out) -> textra_status_t {
    auto* provider = static_cast<Provider*>(userdata);
    ++*provider->creates;
    *out = new NativeFont{size, provider->destroys};
    return TEXTRA_STATUS_OK;
  };
  api.font_callbacks.destroy = [](void*, void* object) {
    auto* font = static_cast<NativeFont*>(object);
    ++*font->destroys;
    delete font;
  };
  api.font_callbacks.horizontal_advance = [](void*, const textra_font_t* font,
                                             uint16_t glyph,
                                             float* out) -> textra_status_t {
    *out = static_cast<NativeFont*>(font->native_font)->size + glyph;
    return TEXTRA_STATUS_OK;
  };
  int face_destroys = 0;
  api.destroy = [](void*, void* object) { ++*static_cast<int*>(object); };
  auto* face = CreateTypefaceResource(&api, &provider, &face_destroys, 0,
                                      TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(face, nullptr);
  auto* small = textra_font_create(face, 12);
  auto* large = textra_font_create(face, 36);
  ASSERT_NE(small, nullptr);
  ASSERT_NE(large, nullptr);
  EXPECT_EQ(creates, 2);
  EXPECT_NE(small->native_font, large->native_font);
  textra_typeface_unref(face);
  EXPECT_EQ(face_destroys, 0);
  for (int i = 0; i < 1000; ++i) {
    float advance = 0;
    EXPECT_EQ(small->callbacks.horizontal_advance(small->userdata, small, 1,
                                                  &advance),
              TEXTRA_STATUS_OK);
    EXPECT_FLOAT_EQ(advance, 13);
    EXPECT_EQ(large->callbacks.horizontal_advance(large->userdata, large, 1,
                                                  &advance),
              TEXTRA_STATUS_OK);
    EXPECT_FLOAT_EQ(advance, 37);
  }
  EXPECT_EQ(creates, 2);
  textra_font_ref(small);
  textra_font_unref(small);
  EXPECT_EQ(destroys, 0);
  textra_font_unref(large);
  EXPECT_EQ(destroys, 1);
  EXPECT_EQ(face_destroys, 0);
  textra_font_unref(small);
  EXPECT_EQ(destroys, 2);
  EXPECT_EQ(face_destroys, 1);
}

TEST(FontResources, EquivalentFontsShareMetrics) {
  State state;
  auto api = FaceCallbacks();
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  auto* regular = textra_font_create(face, 24);
  auto* synthetic = textra_font_create(face, 24);
  ASSERT_NE(regular, nullptr);
  ASSERT_NE(synthetic, nullptr);
  EXPECT_EQ(textra_font_get_metrics(regular),
            textra_font_get_metrics(synthetic));
  EXPECT_EQ(state.metrics_calls, 1);
  EXPECT_TRUE(textra_font_equal(regular, synthetic));
  EXPECT_EQ(textra_font_hash(regular), textra_font_hash(synthetic));
  auto resized =
      ttoffice::tttext::GetFontAtSize({synthetic, [](textra_font_t*) {}}, 36);
  ASSERT_NE(resized, nullptr);
  textra_font_unref(synthetic);
  textra_font_unref(regular);
  textra_typeface_unref(face);
}

TEST(FontResources, EqualFontsHashAllInstanceProperties) {
  State state;
  auto api = FaceCallbacks();
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  auto* first = textra_font_create(face, 24);
  auto* second = textra_font_create(face, 24);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_TRUE(textra_font_equal(first, second));
  EXPECT_EQ(textra_font_hash(first), textra_font_hash(second));
  second->scale_x = 2;
  EXPECT_FALSE(textra_font_equal(first, second));
  EXPECT_NE(textra_font_hash(first), textra_font_hash(second));
  second->scale_x = 1;
  second->subpixel = TEXTRA_TRUE;
  EXPECT_FALSE(textra_font_equal(first, second));
  EXPECT_NE(textra_font_hash(first), textra_font_hash(second));
  textra_font_unref(second);
  textra_font_unref(first);
  textra_typeface_unref(face);
}

TEST(FontResources, MatchingActualStyleDoesNotApplySynthesisAgain) {
  State state;
  auto api = FaceCallbacks();
  api.font_style = [](void*, void*,
                      textra_font_style_t* out) -> textra_status_t {
    *out = {700, 5, TEXTRA_FONT_SLANT_ITALIC};
    return TEXTRA_STATUS_OK;
  };
  auto* face = CreateTypefaceResource(&api, &state, &state, 0, 0);
  ASSERT_NE(face, nullptr);
  auto* font = textra_font_create(face, 24);
  ASSERT_NE(font, nullptr);
  textra_font_unref(font);
  textra_typeface_unref(face);
}

TEST(FontResources, FailedNativeFontCreationReleasesItsTypefaceReference) {
  State state;
  auto api = FaceCallbacks();
  api.create_font = [](void*, void*, float, void** out) -> textra_status_t {
    *out = nullptr;
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  };
  auto* face = CreateTypefaceResource(&api, &state, &state, 0,
                                      TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(face, nullptr);
  EXPECT_EQ(textra_font_create(face, 12), nullptr);
  EXPECT_EQ(textra_font_create(face, 0), nullptr);
  EXPECT_EQ(face->references, 1u);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
}

namespace {
void WarmFontCache(textra_font_manager_t* manager,
                   const textra_font_t& options) {
  auto* font = GetManagedFont(manager, &options);
  EXPECT_NE(font, nullptr);
  textra_font_unref(font);
}

TEST(FontResources, NullManagerDoesNotCreateFont) {
  struct Source : State {
    int creates = 0;
  } state;
  auto api = FaceCallbacks();
  api.create_font = [](void* userdata, void*, float, void** out) {
    ++static_cast<Source*>(userdata)->creates;
    *out = userdata;
    return TEXTRA_STATUS_OK;
  };
  auto* face = CreateTypefaceResource(&api, &state, &state, 0,
                                      TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(face, nullptr);
  const auto key = MakeFontKey(face, 20);
  EXPECT_EQ(GetManagedFont(nullptr, &key), nullptr);
  EXPECT_EQ(state.creates, 0);
  EXPECT_EQ(face->references, 1u);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
}

TEST(FontResources, ManagerSharesMeasurementFontAcrossDrawingProperties) {
  State state;
  auto api = FaceCallbacks();
  auto manager_api = ManagerCallbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(manager, &state, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  auto options = MakeFontKey(face, 24);
  WarmFontCache(manager, options);
  auto* first = GetManagedFont(manager, &options);
  ASSERT_NE(first, nullptr);
  EXPECT_FLOAT_EQ(first->scale_x, 1);
  auto* second = GetManagedFont(manager, &options);
  EXPECT_EQ(first, second);
  textra_font_unref(second);
  // An existing font can query the same cache entry without a separate key.
  auto* from_font = GetManagedFont(manager, first);
  EXPECT_EQ(first, from_font);
  textra_font_unref(from_font);
  for (int property = 0; property < 3; ++property) {
    auto variant = options;
    switch (property) {
      case 0:
        variant.font_size = 25;
        break;
      case 1:
        variant.subpixel = true;
        break;
      case 2:
        variant.scale_x = 2;
        break;
    }
    auto* font = GetManagedFont(manager, &variant);
    ASSERT_NE(font, nullptr);
    if (property == 0 || property == 1)
      EXPECT_NE(first, font);
    else
      EXPECT_EQ(first, font);
    EXPECT_FLOAT_EQ(font->scale_x, 1);
    textra_font_unref(font);
  }
  auto* independent = textra_font_create(face, 24);
  ASSERT_NE(independent, nullptr);
  EXPECT_NE(first, independent);
  textra_font_unref(independent);
  textra_typeface_unref(face);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.manager_destroys, 1);
  EXPECT_FLOAT_EQ(textra_font_get_metrics(first)->font_size, 24);
  textra_font_unref(first);
  EXPECT_EQ(state.face_destroys, 1);
  EXPECT_EQ(state.manager_destroys, 1);
}

TEST(FontResources, ManagerCacheAloneDoesNotKeepProviderAlive) {
  State state;
  auto api = FaceCallbacks();
  auto manager_api = ManagerCallbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(manager, &state, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  auto options = MakeFontKey(face, 20);
  WarmFontCache(manager, options);
  auto* first = GetManagedFont(manager, &options);
  ASSERT_NE(first, nullptr);
  textra_font_unref(first);
  auto* reused = GetManagedFont(manager, &options);
  EXPECT_EQ(first, reused);
  textra_font_unref(reused);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 0);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 1);
  EXPECT_EQ(state.manager_destroys, 1);
}

TEST(FontResources, ManagerCacheEvictionDoesNotInvalidateRetainedFonts) {
  State state;
  auto api = FaceCallbacks();
  auto manager_api = ManagerCallbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(manager, &state, TEXTRA_STATUS_OK);
  auto options = MakeFontKey(face, 1);
  auto* retained = GetManagedFont(manager, &options);
  ASSERT_NE(retained, nullptr);
  for (int i = 2; i <= 100; ++i) {
    options.font_size = i;
    auto* font = GetManagedFont(manager, &options);
    ASSERT_NE(font, nullptr);
    textra_font_unref(font);
  }
  EXPECT_FLOAT_EQ(textra_font_get_metrics(retained)->font_size, 1);
  textra_typeface_unref(face);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.manager_destroys, 1);
  textra_font_unref(retained);
  EXPECT_EQ(state.manager_destroys, 1);
}

TEST(FontResources, ManagerImportCreatesIndependentlyOwnedTypefaces) {
  State state;
  int imports = 0;
  struct ImportState {
    State* state;
    int* imports;
  } source{&state, &imports};
  auto api = FaceCallbacks();
  api.destroy = [](void* userdata, void*) {
    ++static_cast<ImportState*>(userdata)->state->face_destroys;
  };
  auto manager_api = ManagerCallbacks();
  manager_api.destroy = [](void* userdata, void*) {
    ++static_cast<ImportState*>(userdata)->state->manager_destroys;
  };
  manager_api.create_typeface_from_native_font =
      [](void* userdata, void*, const void* token,
         void** out) -> textra_status_t {
    ++*static_cast<ImportState*>(userdata)->imports;
    *out = const_cast<void*>(token);
    return TEXTRA_STATUS_OK;
  };
  manager_api.get_native_font = [](void*, void*, void* face,
                                   const void** out) -> textra_status_t {
    *out = face;
    return TEXTRA_STATUS_OK;
  };
  auto* manager = textra_font_manager_create_callback_resource(
      &manager_api, &api, &source, &source, TEXTRA_RENDERING_BACKEND_IOS);
  ASSERT_NE(manager, nullptr);
  auto* first = textra_font_manager_get_typeface_from_native(manager, &state);
  auto* second = textra_font_manager_get_typeface_from_native(manager, &state);
  ASSERT_NE(first, nullptr);
  EXPECT_NE(first, second);
  EXPECT_EQ(imports, 2);
  textra_typeface_unref(first);
  textra_typeface_unref(second);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 2);
  EXPECT_EQ(state.manager_destroys, 1);
}

TEST(FontResources, ReentrantFontCreationReusesPublishedInstance) {
  struct Source {
    textra_font_manager_t* manager = nullptr;
    textra_typeface_t* face = nullptr;
    textra_font_t* published = nullptr;
    bool reenter = false;
    int creates = 0;
    int destroys = 0;
  } source;
  auto api = FaceCallbacks();
  api.destroy = nullptr;
  api.create_font = [](void* userdata, void*, float size,
                       void** out) -> textra_status_t {
    auto* source = static_cast<Source*>(userdata);
    ++source->creates;
    if (source->reenter) {
      source->reenter = false;
      auto key = MakeFontKey(source->face, size);
      auto* font = GetManagedFont(source->manager, &key);
      source->published = font;
      textra_font_unref(font);
    }
    *out = userdata;
    return TEXTRA_STATUS_OK;
  };
  api.font_callbacks.destroy = [](void* userdata, void*) {
    ++static_cast<Source*>(userdata)->destroys;
  };
  auto callbacks = ManagerCallbacks();
  callbacks.destroy = nullptr;
  source.manager = textra_font_manager_create_callback_resource(
      &callbacks, &api, &source, &source, 0);
  ASSERT_NE(source.manager, nullptr);
  source.face = textra_font_manager_adopt_typeface(source.manager, &source,
                                                   TEXTRA_STATUS_OK);
  ASSERT_NE(source.face, nullptr);
  auto key = MakeFontKey(source.face, 20);
  WarmFontCache(source.manager, key);
  source.reenter = true;
  auto* font = GetManagedFont(source.manager, &key);
  ASSERT_NE(font, nullptr);
  EXPECT_EQ(font, source.published);
  EXPECT_EQ(source.creates, 3);
  EXPECT_EQ(source.destroys, 2);
  textra_font_unref(font);
  textra_typeface_unref(source.face);
  textra_font_manager_destroy(source.manager);
  EXPECT_EQ(source.destroys, source.creates);
}

}  // namespace

namespace {
TEST(FontResources, ManagerCachesAreIsolatedAndFontsOwnTheirResources) {
  State state;
  auto api = FaceCallbacks();
  auto callbacks = ManagerCallbacks();
  auto* first = textra_font_manager_create_callback_resource(&callbacks, &api,
                                                             &state, &state, 0);
  auto* second = textra_font_manager_create_callback_resource(
      &callbacks, &api, &state, &state, 0);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(first, &state, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  auto options = MakeFontKey(face, 20);
  WarmFontCache(first, options);
  WarmFontCache(second, options);
  auto* a = GetManagedFont(first, &options);
  auto* b = GetManagedFont(second, &options);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  EXPECT_NE(a, b);
  auto* again = GetManagedFont(first, &options);
  EXPECT_EQ(a, again);
  textra_font_unref(again);
  textra_font_unref(a);
  textra_font_unref(b);
  textra_typeface_unref(face);
  textra_font_manager_destroy(first);
  EXPECT_EQ(state.manager_destroys, 1);
  textra_font_manager_destroy(second);
  EXPECT_EQ(state.face_destroys, 1);
  EXPECT_EQ(state.manager_destroys, 2);
}

TEST(FontResources, ManagerRetriesFailedFontCreation) {
  struct Source {
    int creates = 0;
    bool fail = true;
  } source;
  auto api = FaceCallbacks();
  api.destroy = nullptr;
  api.create_font = [](void* userdata, void*, float,
                       void** out) -> textra_status_t {
    auto* source = static_cast<Source*>(userdata);
    ++source->creates;
    *out = source->fail ? nullptr : userdata;
    return source->fail ? TEXTRA_STATUS_INVALID_STATE : TEXTRA_STATUS_OK;
  };
  auto callbacks = ManagerCallbacks();
  callbacks.destroy = nullptr;
  auto* manager = textra_font_manager_create_callback_resource(
      &callbacks, &api, &source, &source, 0);
  ASSERT_NE(manager, nullptr);
  auto* face =
      textra_font_manager_adopt_typeface(manager, &source, TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  auto options = MakeFontKey(face, 20);
  EXPECT_EQ(GetManagedFont(manager, &options), nullptr);
  EXPECT_EQ(GetManagedFont(manager, &options), nullptr);
  EXPECT_EQ(source.creates, 2);
  source.fail = false;
  auto* font = GetManagedFont(manager, &options);
  ASSERT_NE(font, nullptr);
  textra_font_unref(font);
  font = GetManagedFont(manager, &options);
  EXPECT_EQ(source.creates, 3);
  textra_font_unref(font);
  textra_typeface_unref(face);
  textra_font_manager_destroy(manager);
}

TEST(FontResources, ProviderDestructorCanReenterWhileManagerCacheIsCleared) {
  struct Source {
    textra_font_manager_t* manager = nullptr;
    textra_typeface_t* face = nullptr;
    int manager_destroys = 0;
    bool reentered = false;
  } source;
  auto api = FaceCallbacks();
  api.destroy = nullptr;
  api.create_font = [](void* userdata, void*, float,
                       void** out) -> textra_status_t {
    *out = userdata;
    return TEXTRA_STATUS_OK;
  };
  api.font_callbacks.destroy = [](void* userdata, void*) {
    auto* source = static_cast<Source*>(userdata);
    if (source->reentered) return;
    source->reentered = true;
    auto options = MakeFontKey(source->face, 42);
    auto* temporary = GetManagedFont(source->manager, &options);
    EXPECT_NE(temporary, nullptr);
    textra_font_unref(temporary);
  };
  auto callbacks = ManagerCallbacks();
  callbacks.destroy = [](void* userdata, void*) {
    ++static_cast<Source*>(userdata)->manager_destroys;
  };
  source.manager = textra_font_manager_create_callback_resource(
      &callbacks, &api, &source, &source, 0);
  ASSERT_NE(source.manager, nullptr);
  source.face = textra_font_manager_adopt_typeface(source.manager, &source,
                                                   TEXTRA_STATUS_OK);
  ASSERT_NE(source.face, nullptr);
  auto options = MakeFontKey(source.face, 20);
  source.reentered = true;
  WarmFontCache(source.manager, options);
  source.reentered = false;
  auto* font = GetManagedFont(source.manager, &options);
  ASSERT_NE(font, nullptr);
  textra_font_unref(font);
  textra_typeface_unref(source.face);
  textra_font_manager_destroy(source.manager);
  EXPECT_TRUE(source.reentered);
  EXPECT_EQ(source.manager_destroys, 1);
}
}  // namespace

namespace {
TEST(FontResources, OneOffTypefacesAreNotPinnedByFontCache) {
  State state;
  auto api = FaceCallbacks();
  auto callbacks = ManagerCallbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      &callbacks, &api, &state, &state, 0);
  ASSERT_NE(manager, nullptr);
  for (int i = 0; i < 100; ++i) {
    auto* face =
        textra_font_manager_adopt_typeface(manager, &state, TEXTRA_STATUS_OK);
    ASSERT_NE(face, nullptr);
    const auto options = MakeFontKey(face, 20);
    auto* font = GetManagedFont(manager, &options);
    ASSERT_NE(font, nullptr);
    textra_font_unref(font);
    textra_typeface_unref(face);
    EXPECT_EQ(state.face_destroys, i + 1);
  }
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.manager_destroys, 1);
}
}  // namespace

namespace {
TEST(FontResources, ImportedTypefaceOutlivesManagerThroughFont) {
  State state;
  int imports = 0;
  int tokens[32]{};
  auto api = FaceCallbacks();
  auto callbacks = ManagerCallbacks();
  callbacks.create_typeface_from_native_font =
      [](void*, void* object, const void* token, void** out) {
        ++*static_cast<int*>(object);
        *out = const_cast<void*>(token);
        return TEXTRA_STATUS_OK;
      };
  callbacks.get_native_font = [](void*, void*, void* face, const void** out) {
    *out = face;
    return TEXTRA_STATUS_OK;
  };
  auto* manager = textra_font_manager_create_callback_resource(
      &callbacks, &api, &state, &imports, TEXTRA_RENDERING_BACKEND_IOS);
  ASSERT_NE(manager, nullptr);
  textra_font_t* retained = nullptr;
  for (auto& token : tokens) {
    auto* face = textra_font_manager_get_typeface_from_native(manager, &token);
    ASSERT_NE(face, nullptr);
    if (!retained) {
      retained = textra_font_create(face, 20);
      ASSERT_NE(retained, nullptr);
    }
    textra_typeface_unref(face);
  }
  EXPECT_EQ(imports, 32);
  EXPECT_GT(state.face_destroys, 0);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.manager_destroys, 1);
  EXPECT_EQ(state.face_destroys, 31);
  EXPECT_FLOAT_EQ(textra_font_get_metrics(retained)->ascent, -16);
  textra_font_unref(retained);
  EXPECT_EQ(state.face_destroys, 32);
}
}  // namespace

namespace {
struct NativeCacheProvider : State {
  int imports = 0;
  int style_calls = 0;
  int equality_calls = 0;
  int hash_calls = 0;
};

textra_font_manager_t* MakeNativeCacheManager(
    NativeCacheProvider* state, bool hash_tokens = false,
    uint32_t callback_size = sizeof(textra_backend_typeface_api_t)) {
  auto typeface = FaceCallbacks();
  typeface.destroy = [](void* userdata, void* font) {
    ++static_cast<NativeCacheProvider*>(userdata)->face_destroys;
    delete static_cast<int*>(font);
  };
  typeface.font_style = [](void* userdata, void*, textra_font_style_t* out) {
    ++static_cast<NativeCacheProvider*>(userdata)->style_calls;
    *out = {400, 5, 0};
    return TEXTRA_STATUS_OK;
  };
  auto manager = ManagerCallbacks();
  manager.create_typeface_from_native_font = [](void* userdata, void*,
                                                const void* token, void** out) {
    ++static_cast<NativeCacheProvider*>(userdata)->imports;
    *out = new int(*static_cast<const int*>(token));
    return TEXTRA_STATUS_OK;
  };
  manager.get_native_font = [](void*, void*, void* font, const void** out) {
    *out = font;
    return TEXTRA_STATUS_OK;
  };
  typeface.equal = [](void* userdata, const void* first,
                      const void* second) -> textra_bool_t {
    ++static_cast<NativeCacheProvider*>(userdata)->equality_calls;
    return *static_cast<const int*>(first) == *static_cast<const int*>(second)
               ? TEXTRA_TRUE
               : TEXTRA_FALSE;
  };
  if (hash_tokens) {
    typeface.hash = [](void* userdata, const void* token) -> uint64_t {
      ++static_cast<NativeCacheProvider*>(userdata)->hash_calls;
      return *static_cast<const int*>(token);
    };
  }
  typeface.struct_size = callback_size;
  return textra_font_manager_create_callback_resource(
      &manager, &typeface, state, state, TEXTRA_RENDERING_BACKEND_IOS);
}

TEST(FontResources, NativeFontHashSkipsUnrelatedCandidates) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state, true);
  ASSERT_NE(manager, nullptr);
  int tokens[] = {1, 2, 3};
  textra_font_t* fonts[3]{};
  for (int i = 0; i < 3; ++i) {
    fonts[i] =
        textra_font_manager_get_font_from_native(manager, &tokens[i], 24);
    ASSERT_NE(fonts[i], nullptr);
  }
  state.equality_calls = 0;
  state.hash_calls = 0;
  const int equivalent = 2;
  auto* hit =
      textra_font_manager_get_font_from_native(manager, &equivalent, 24);
  EXPECT_EQ(hit, fonts[1]);
  EXPECT_EQ(state.equality_calls, 1);
  EXPECT_EQ(state.hash_calls, 1);
  EXPECT_EQ(state.imports, 3);
  textra_font_unref(hit);
  for (auto* font : fonts) textra_font_unref(font);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 3);
}

TEST(FontResources, TypefaceHashIsSharedByFonts) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state, true);
  ASSERT_NE(manager, nullptr);
  const int token = 7;
  auto* face = textra_font_manager_get_typeface_from_native(manager, &token);
  ASSERT_NE(face, nullptr);
  EXPECT_EQ(face->hash, 7u);
  EXPECT_EQ(state.hash_calls, 1);
  auto* regular = textra_font_create(face, 24);
  auto* larger = textra_font_create(face, 32);
  ASSERT_NE(regular, nullptr);
  ASSERT_NE(larger, nullptr);
  EXPECT_EQ(textra_font_get_typeface(regular), face);
  EXPECT_EQ(textra_font_get_typeface(larger), face);
  textra_font_get_metrics(regular);
  textra_font_get_metrics(larger);
  EXPECT_EQ(state.hash_calls, 1);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(face->hash, 7u);
  textra_font_unref(regular);
  textra_font_unref(larger);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
}

TEST(FontResources, DirectTypefaceCreationHashesExportedToken) {
  struct Resource {
    int padding;
    int token;
  };
  NativeCacheProvider state;
  auto callbacks = FaceCallbacks();
  callbacks.get_native_font = [](void*, void* object, const void** out) {
    *out = &static_cast<Resource*>(object)->token;
    return TEXTRA_STATUS_OK;
  };
  callbacks.hash = [](void* userdata, const void* token) -> uint64_t {
    ++static_cast<NativeCacheProvider*>(userdata)->hash_calls;
    return *static_cast<const int*>(token);
  };
  Resource resource{-1, 7};
  auto* face = CreateTypefaceResource(&callbacks, &state, &resource, 0,
                                      TEXTRA_RENDERING_BACKEND_IOS);
  ASSERT_NE(face, nullptr);
  EXPECT_EQ(face->hash, 7u);
  EXPECT_EQ(state.hash_calls, 1);
  textra_typeface_unref(face);
  EXPECT_EQ(state.face_destroys, 1);
}

TEST(FontResources, UnavailableTypefaceTokenDisablesHashFiltering) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state, true);
  ASSERT_NE(manager, nullptr);
  manager->typeface_callbacks.get_native_font = [](void*, void*,
                                                   const void** out) {
    *out = nullptr;
    return TEXTRA_STATUS_UNSUPPORTED;
  };
  const int token = 7;
  auto* first = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(textra_font_get_typeface(first)->callbacks.hash, nullptr);
  const int equivalent = 7;
  auto* hit =
      textra_font_manager_get_font_from_native(manager, &equivalent, 24);
  EXPECT_EQ(hit, first);
  EXPECT_EQ(state.imports, 1);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_manager_destroy(manager);
}

TEST(FontResources, NativeFontHashCollisionsStillCompareTokens) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state, true);
  ASSERT_NE(manager, nullptr);
  manager->typeface_callbacks.hash = [](void*, const void*) -> uint64_t {
    return 0;
  };
  const int first_token = 1;
  const int second_token = 2;
  auto* first =
      textra_font_manager_get_font_from_native(manager, &first_token, 24);
  auto* second =
      textra_font_manager_get_font_from_native(manager, &second_token, 24);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_NE(first, second);
  state.equality_calls = 0;
  const int equivalent = 2;
  auto* hit =
      textra_font_manager_get_font_from_native(manager, &equivalent, 24);
  EXPECT_EQ(hit, second);
  EXPECT_EQ(state.equality_calls, 2);
  EXPECT_EQ(state.imports, 2);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_unref(second);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 2);
}

TEST(FontResources, NativeFontHashDoesNotReplacePointerEquality) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state, true);
  ASSERT_NE(manager, nullptr);
  manager->typeface_callbacks.equal = nullptr;
  const int token = 7;
  auto* first = textra_font_manager_get_font_from_native(manager, &token, 24);
  auto* second = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_NE(first, second);
  const void* retained = textra_font_manager_get_native_font(
      manager, textra_font_get_typeface(second));
  auto* hit = textra_font_manager_get_font_from_native(manager, retained, 24);
  EXPECT_EQ(hit, second);
  EXPECT_EQ(state.imports, 2);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_unref(second);
  textra_font_manager_destroy(manager);
}

TEST(FontResources, NativeFontHashUsesImportedToken) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state, true);
  ASSERT_NE(manager, nullptr);
  manager->callbacks.create_typeface_from_native_font =
      [](void* userdata, void*, const void* token, void** out) {
        ++static_cast<NativeCacheProvider*>(userdata)->imports;
        *out = new int(*static_cast<const int*>(token) + 1);
        return TEXTRA_STATUS_OK;
      };
  const int token = 6;
  auto* first = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(first, nullptr);
  const void* retained = textra_font_manager_get_native_font(
      manager, textra_font_get_typeface(first));
  auto* hit = textra_font_manager_get_font_from_native(manager, retained, 24);
  EXPECT_EQ(hit, first);
  EXPECT_EQ(state.imports, 1);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_manager_destroy(manager);
}

TEST(FontResources, NativeFontCacheAcceptsCallbackTableWithoutHashField) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(
      &state, true, offsetof(textra_backend_typeface_api_t, hash));
  ASSERT_NE(manager, nullptr);
  EXPECT_EQ(manager->typeface_callbacks.hash, nullptr);
  const int token = 7;
  auto* first = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(first, nullptr);
  const int equivalent = 7;
  auto* hit =
      textra_font_manager_get_font_from_native(manager, &equivalent, 24);
  EXPECT_EQ(hit, first);
  EXPECT_EQ(state.hash_calls, 0);
  EXPECT_GT(state.equality_calls, 0);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_manager_destroy(manager);
}

TEST(FontResources, NativeFontCacheAcceptsLegacyTypefaceCallbacks) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(
      &state, true, offsetof(textra_backend_typeface_api_t, equal));
  ASSERT_NE(manager, nullptr);
  EXPECT_EQ(manager->typeface_callbacks.hash, nullptr);
  EXPECT_EQ(manager->typeface_callbacks.equal, nullptr);
  const int token = 7;
  auto* first = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(first, nullptr);
  const void* retained = textra_font_manager_get_native_font(
      manager, textra_font_get_typeface(first));
  auto* hit = textra_font_manager_get_font_from_native(manager, retained, 24);
  EXPECT_EQ(hit, first);
  EXPECT_EQ(state.hash_calls, 0);
  EXPECT_EQ(state.equality_calls, 0);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_manager_destroy(manager);
}

TEST(FontResources, NativeFontCacheAvoidsRepeatedImportAndStyleQueries) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state);
  ASSERT_NE(manager, nullptr);
  const int first_token = 7;
  const int equivalent = 7;
  auto* first =
      textra_font_manager_get_font_from_native(manager, &first_token, 24);
  ASSERT_NE(first, nullptr);
  for (int i = 0; i < 17; ++i) {
    auto* hit =
        textra_font_manager_get_font_from_native(manager, &equivalent, 24);
    EXPECT_EQ(hit, first);
    textra_font_unref(hit);
  }
  EXPECT_EQ(state.imports, 1);
  EXPECT_EQ(state.style_calls, 1);
  textra_font_unref(first);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 1);
}

TEST(FontResources, NativeFontCacheReusesSameSizeAndSeparatesSizes) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state);
  ASSERT_NE(manager, nullptr);
  const int token = 7;
  auto* regular = textra_font_manager_get_font_from_native(manager, &token, 24);
  auto* larger = textra_font_manager_get_font_from_native(manager, &token, 32);
  auto* bold = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(regular, nullptr);
  ASSERT_NE(larger, nullptr);
  ASSERT_NE(bold, nullptr);
  EXPECT_NE(regular, larger);
  EXPECT_EQ(regular, bold);
  auto* hit = textra_font_manager_get_font_from_native(manager, &token, 24);
  EXPECT_EQ(hit, bold);
  EXPECT_EQ(state.imports, 2);
  textra_font_unref(hit);
  textra_font_unref(regular);
  textra_font_unref(larger);
  textra_font_unref(bold);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 2);
}

TEST(FontResources, NativeFontEvictionKeepsActiveResultReferenceAlive) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state);
  ASSERT_NE(manager, nullptr);
  textra_font_t* retained = nullptr;
  for (int i = 0; i < 40; ++i) {
    auto* font = textra_font_manager_get_font_from_native(manager, &i, 24);
    ASSERT_NE(font, nullptr);
    if (i == 0)
      retained = font;
    else
      textra_font_unref(font);
  }
  EXPECT_GT(state.face_destroys, 0);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 39);
  EXPECT_FLOAT_EQ(textra_font_get_size(retained), 24);
  textra_font_unref(retained);
  EXPECT_EQ(state.face_destroys, 40);
}
}  // namespace

namespace {
TEST(FontResources, NativeFontCacheSupportsPointerEqualityWithoutCallback) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state);
  ASSERT_NE(manager, nullptr);
  manager->typeface_callbacks.equal = nullptr;
  const int token = 7;
  auto* first = textra_font_manager_get_font_from_native(manager, &token, 24);
  ASSERT_NE(first, nullptr);
  const void* retained_token = textra_font_manager_get_native_font(
      manager, textra_font_get_typeface(first));
  auto* hit =
      textra_font_manager_get_font_from_native(manager, retained_token, 24);
  EXPECT_EQ(hit, first);
  EXPECT_EQ(state.imports, 1);
  textra_font_unref(hit);
  textra_font_unref(first);
  textra_font_manager_destroy(manager);
  EXPECT_EQ(state.face_destroys, 1);
}

TEST(FontResources, FailedNativeFontsAreNotCached) {
  NativeCacheProvider state;
  auto* manager = MakeNativeCacheManager(&state);
  ASSERT_NE(manager, nullptr);
  manager->typeface_callbacks.create_font = [](void*, void*, float,
                                               void** out) {
    *out = nullptr;
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  };
  const int token = 7;
  EXPECT_EQ(textra_font_manager_get_font_from_native(manager, &token, 24),
            nullptr);
  EXPECT_EQ(textra_font_manager_get_font_from_native(manager, &token, 24),
            nullptr);
  EXPECT_EQ(state.imports, 2);
  EXPECT_EQ(state.face_destroys, 2);
  textra_font_manager_destroy(manager);
}
}  // namespace
