// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <cstddef>

#include "gtest/gtest.h"
#include "src/capi/textra_platform_internal.h"
#if defined(__APPLE__)
#include "src/ports/native/ios/ios_font_manager.h"
#include "src/ports/native/ios/typeface_coretext.h"
#include "src/ports/shaper/coretext/shaper_core_text.h"
#endif
namespace {
struct State {
  int destroyed = 0;
};
textra_backend_typeface_api_t Callbacks() {
  textra_backend_typeface_api_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.destroy = [](void*, void* native) {
    ++static_cast<State*>(native)->destroyed;
  };
  callbacks.font_style = [](void*, void*,
                            textra_font_style_t* out) -> textra_status_t {
    *out = {400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
    return TEXTRA_STATUS_OK;
  };
  return callbacks;
}
TEST(TypefaceCreate, RejectsNullOutputAndClearsFailedOutput) {
  EXPECT_EQ(textra_typeface_create(nullptr, nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  auto* out = reinterpret_cast<textra_typeface_t*>(1);
  EXPECT_EQ(textra_typeface_create(nullptr, &out),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(out, nullptr);
}
TEST(TypefaceCreate, CallbackPathCreatesTheCRecordDirectly) {
  State state;
  auto callbacks = Callbacks();
  textra_typeface_options_t options{
      sizeof(options), TEXTRA_RENDERING_BACKEND_SKITY, 0, &state, &callbacks,
      &state};
  textra_typeface_t* face = nullptr;
  ASSERT_EQ(textra_typeface_create(&options, &face), TEXTRA_STATUS_OK);
  ASSERT_NE(face, nullptr);
  EXPECT_EQ(face->native_font, &state);
  EXPECT_EQ(face->userdata, &state);
  EXPECT_EQ(face->backend, TEXTRA_RENDERING_BACKEND_SKITY);
  callbacks.destroy = nullptr;
  textra_typeface_unref(face);
  EXPECT_EQ(state.destroyed, 1);
}
TEST(TypefaceCreate, FailureKeepsTheNativeReferenceWithTheCaller) {
  State state;
  auto callbacks = Callbacks();
  textra_typeface_options_t options{
      sizeof(options), TEXTRA_RENDERING_BACKEND_SKITY, 1, &state, &callbacks,
      &state};
  textra_typeface_t* face = nullptr;
  EXPECT_EQ(textra_typeface_create(&options, &face), TEXTRA_STATUS_UNSUPPORTED);
  EXPECT_EQ(face, nullptr);
  EXPECT_EQ(state.destroyed, 0);
  options.flags = 0;
  callbacks.version = TEXTRA_ABI_VERSION + 1;
  EXPECT_EQ(textra_typeface_create(&options, &face), TEXTRA_STATUS_UNSUPPORTED);
  EXPECT_EQ(state.destroyed, 0);
}
TEST(TypefaceCreate, OptionalOptionsAndCallbackFieldsRespectTheirSizes) {
  State state;
  auto callbacks = Callbacks();
  callbacks.struct_size = offsetof(textra_backend_typeface_api_t, native_font);
  textra_typeface_options_t options{
      sizeof(options), TEXTRA_RENDERING_BACKEND_SKITY, 0, &state, &callbacks,
      &state};
  options.struct_size = offsetof(textra_typeface_options_t, userdata);
  textra_typeface_t* face = nullptr;
  ASSERT_EQ(textra_typeface_create(&options, &face), TEXTRA_STATUS_OK);
  EXPECT_EQ(face->userdata, nullptr);
  EXPECT_EQ(face->callbacks.get_native_font, nullptr);
  textra_typeface_unref(face);
  EXPECT_EQ(state.destroyed, 1);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
  EXPECT_EQ(textra_typeface_create(&options, &face),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(face, nullptr);
  EXPECT_EQ(state.destroyed, 1);
}
TEST(TypefaceCreate, RequiredPrefixCannotBeTruncated) {
  State state;
  auto callbacks = Callbacks();
  textra_typeface_options_t options{
      sizeof(options), TEXTRA_RENDERING_BACKEND_SKITY, 0, &state, &callbacks,
      &state};
  options.struct_size = offsetof(textra_typeface_options_t, native_font);
  textra_typeface_t* face = nullptr;
  EXPECT_EQ(textra_typeface_create(&options, &face),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(face, nullptr);
  options.struct_size = sizeof(options);
  callbacks.struct_size = offsetof(textra_backend_typeface_api_t, font_style);
  EXPECT_EQ(textra_typeface_create(&options, &face),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(state.destroyed, 0);
}
#if defined(__APPLE__)
TEST(TypefaceCreate, CoreTextReportsActualBoldItalicWithoutDoubleSynthesis) {
  auto native =
      CTFontCreateWithName(CFSTR("Helvetica-BoldOblique"), 24, nullptr);
  ASSERT_NE(native, nullptr);
  auto* face = CreateTypefaceResource(
      &ttoffice::tttext::coretext_font::Callbacks(), nullptr,
      const_cast<void*>(static_cast<const void*>(native)), 0,
      TEXTRA_RENDERING_BACKEND_MACOS);
  ASSERT_NE(face, nullptr);
  EXPECT_GE(face->font_style.weight, 600);
  EXPECT_EQ(face->font_style.slant, TEXTRA_FONT_SLANT_ITALIC);
  auto* font = textra_font_create(face, 24);
  ASSERT_NE(font, nullptr);
  textra_font_unref(font);
  textra_typeface_unref(face);
}
TEST(TypefaceCreate, CoreTextFontRetainsNativeResources) {
  auto native = CTFontCreateWithName(CFSTR("Helvetica"), 24, nullptr);
  ASSERT_NE(native, nullptr);
  auto* face = ttoffice::tttext::coretext_font::Create(native, 0);
  CFRelease(native);
  ASSERT_NE(face, nullptr);
  auto* font = textra_font_create(face, 36);
  textra_typeface_unref(face);
  ASSERT_NE(font, nullptr);
  EXPECT_DOUBLE_EQ(CTFontGetSize(static_cast<CTFontRef>(font->native_font)),
                   36);
  EXPECT_FLOAT_EQ(textra_font_get_metrics(font)->font_size, 36);
  textra_font_unref(font);
}

TEST(TypefaceCreate, CoreTextReusesRunFontsAcrossResults) {
  ttoffice::tttext::FontmgrCollection collection(
      ttoffice::tttext::AdoptFontManager(
          ttoffice::tttext::coretext_manager::Create(
              static_cast<ttoffice::tttext::RenderingBackend>(
                  GetDefaultRenderingBackend()))));
  ttoffice::tttext::ShaperCoreText shaper(collection);
  ttoffice::tttext::FontDescriptor descriptor =
      TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  const ttoffice::tttext::ShapeStyle style(descriptor, 24);
  const std::u32string text = U"Hello🐻Hello🐻Hello🐻";
  ttoffice::tttext::ShapeKey key(
      text.data(), static_cast<uint32_t>(text.size()), &style, false);
  ttoffice::tttext::ShapeResult first(static_cast<uint32_t>(text.size()),
                                      false);
  shaper.OnShapeText(key, &first);
  ASSERT_GT(first.GlyphCount(), 0u);
  for (uint32_t i = 0; i < first.GlyphCount(); ++i) {
    ASSERT_TRUE(first.Font(i));
    for (uint32_t j = 0; j < i; ++j) {
      if (first.Font(i)->typeface->native_font ==
          first.Font(j)->typeface->native_font) {
        EXPECT_EQ(first.Font(i).get(), first.Font(j).get());
      }
    }
  }
  ttoffice::tttext::ShapeResult second(static_cast<uint32_t>(text.size()),
                                       false);
  shaper.OnShapeText(key, &second);
  ASSERT_EQ(first.GlyphCount(), second.GlyphCount());
  for (uint32_t i = 0; i < first.GlyphCount(); ++i) {
    EXPECT_EQ(first.Glyphs(i), second.Glyphs(i));
    EXPECT_FLOAT_EQ(first.Advances(i)[0], second.Advances(i)[0]);
    // FontManager owns the shared measurement resource across results.
    EXPECT_EQ(first.Font(i).get(), second.Font(i).get());
  }
}
#endif
}  // namespace
