// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <CoreText/CoreText.h>
#include <gtest/gtest.h>
#include <textra/platform/textra_capi_skity_coretext.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <skity/text/font_manager.hpp>
#include <vector>

#include "demos/capi/skity_capi_utils.hpp"
#include "demos/capi/textra_demo.h"
#include "src/textlayout/backend_resources.h"

extern "C" textra_status_t textra_test_coretext_initialize_from_c(
    textra_typeface_options_t* options);

namespace {
namespace sc = ttoffice::tttext::skity_c;

struct ManagerOptions {
  textra_font_manager_options_t value{};
  ManagerOptions() { value.struct_size = sizeof(value); }
  ~ManagerOptions() {
    if (value.manager_callbacks)
      value.manager_callbacks->destroy(value.userdata, value.font_manager);
  }
};
struct FaceOptions {
  textra_typeface_options_t value{};
  FaceOptions() { value.struct_size = sizeof(value); }
  ~FaceOptions() {
    if (value.callbacks)
      value.callbacks->destroy(value.userdata,
                               const_cast<void*>(value.native_font));
  }
};

TEST(SkityCoreTextCapiTest, DefaultManagerPreservesUserdata) {
  ManagerOptions options;
  int userdata = 0;
  options.value.userdata = &userdata;
  ASSERT_EQ(
      textra_skity_coretext_font_manager_callbacks_initialize(&options.value),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(options.value.userdata, &userdata);
  ASSERT_NE(options.value.font_manager, nullptr);
  int32_t families = 0;
  ASSERT_EQ(options.value.manager_callbacks->count_families(
                &userdata, options.value.font_manager, &families),
            TEXTRA_STATUS_OK);
  EXPECT_GT(families, 0);
}

TEST(SkityCoreTextCapiTest, ImportedFontKeepsShapingAndDrawingTokensAlive) {
  ManagerOptions options;
  ASSERT_EQ(
      textra_skity_coretext_font_manager_callbacks_initialize(&options.value),
      TEXTRA_STATUS_OK);
  auto font = CTFontCreateWithName(CFSTR("Helvetica"), 24, nullptr);
  ASSERT_NE(font, nullptr);
  const UniChar text = 'A';
  CGGlyph expected = 0;
  ASSERT_TRUE(CTFontGetGlyphsForCharacters(font, &text, &expected, 1));
  void* face = nullptr;
  ASSERT_EQ(options.value.manager_callbacks->create_typeface_from_native_font(
                nullptr, options.value.font_manager, font, &face),
            TEXTRA_STATUS_OK);
  CFRelease(font);
  ASSERT_NE(face, nullptr);
  auto destroy = [api = options.value.typeface_callbacks](void* value) {
    api->destroy(nullptr, value);
  };
  std::unique_ptr<void, decltype(destroy)> owner(face, destroy);
  const void* token = nullptr;
  ASSERT_EQ(
      options.value.typeface_callbacks->get_native_font(nullptr, face, &token),
      TEXTRA_STATUS_OK);
  ASSERT_NE(token, nullptr);
  EXPECT_EQ(CFGetTypeID(token), CTFontGetTypeID());
  EXPECT_NE(face, token);
  const void* manager_token = nullptr;
  ASSERT_EQ(options.value.manager_callbacks->get_native_font(
                nullptr, options.value.font_manager, face, &manager_token),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(token, manager_token);
  uint16_t glyph = 0;
  ASSERT_EQ(options.value.typeface_callbacks->unichar_to_glyph(nullptr, face,
                                                               'A', 0, &glyph),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(glyph, expected);
  float advance = 0;
  auto* resource = CreateTypefaceResource(
      options.value.typeface_callbacks, nullptr, owner.release(), 0,
      TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT);
  ASSERT_NE(resource, nullptr);
  ttoffice::tttext::FontRef measurement_font(textra_font_create(resource, 24),
                                             textra_font_unref);
  textra_typeface_unref(resource);
  ASSERT_NE(measurement_font, nullptr);
  ASSERT_EQ(
      measurement_font->callbacks.horizontal_advance(
          measurement_font->userdata, measurement_font.get(), glyph, &advance),
      TEXTRA_STATUS_OK);
  EXPECT_GT(advance, 0);
  options.value.manager_callbacks->destroy(nullptr, options.value.font_manager);
  options.value.manager_callbacks = nullptr;
  EXPECT_GT(CTFontGetSize(static_cast<CTFontRef>(token)), 0);
}

TEST(SkityCoreTextCapiTest, CTranslationUnitImportsRetainedTypeface) {
  auto font = CTFontCreateWithName(CFSTR("Helvetica"), 24, nullptr);
  ASSERT_NE(font, nullptr);
  FaceOptions options;
  options.value.native_font = font;
  int userdata = 0;
  options.value.userdata = &userdata;
  ASSERT_EQ(textra_test_coretext_initialize_from_c(&options.value),
            TEXTRA_STATUS_OK);
  CFRelease(font);
  EXPECT_EQ(options.value.backend, TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT);
  EXPECT_EQ(options.value.userdata, &userdata);
  const void* token = nullptr;
  ASSERT_EQ(
      options.value.callbacks->get_native_font(
          &userdata, const_cast<void*>(options.value.native_font), &token),
      TEXTRA_STATUS_OK);
  ASSERT_NE(token, nullptr);
  EXPECT_EQ(CFGetTypeID(token), CTFontGetTypeID());
  EXPECT_GT(CTFontGetSize(static_cast<CTFontRef>(token)), 0);
}

TEST(SkityCoreTextCapiTest, InvalidInitializationLeavesOptionsUnchanged) {
  auto font = CTFontCreateWithName(CFSTR("Helvetica"), 24, nullptr);
  ASSERT_NE(font, nullptr);
  FaceOptions options;
  options.value.native_font = font;
  options.value.flags = 1;
  const auto before = options.value;
  EXPECT_EQ(textra_skity_coretext_typeface_callbacks_initialize(&options.value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(std::memcmp(&before, &options.value, sizeof(before)), 0);
  CFRelease(font);
  ManagerOptions manager;
  manager.value.struct_size = sizeof(manager.value) - 1;
  const auto manager_before = manager.value;
  EXPECT_EQ(
      textra_skity_coretext_font_manager_callbacks_initialize(&manager.value),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(
      std::memcmp(&manager_before, &manager.value, sizeof(manager_before)), 0);
}

TEST(SkityCoreTextCapiTest, CustomSdkManagerRemainsBorrowed) {
  auto sdk = skity::FontManager::RefDefault();
  ASSERT_NE(sdk, nullptr);
  const auto references = sdk.use_count();
  {
    ManagerOptions manager;
    manager.value.font_manager = sdk.get();
    ASSERT_EQ(
        textra_skity_coretext_font_manager_callbacks_initialize(&manager.value),
        TEXTRA_STATUS_OK);
    EXPECT_EQ(sdk.use_count(), references);
  }
  EXPECT_EQ(sdk.use_count(), references);
  EXPECT_GT(sdk->CountFamilies(), 0);
}

TEST(SkityCoreTextCapiTest,
     AlternatingRunsReuseFontsAcrossShapingAndParagraphs) {
  ManagerOptions manager;
  ASSERT_EQ(
      textra_skity_coretext_font_manager_callbacks_initialize(&manager.value),
      TEXTRA_STATUS_OK);
  struct Imports {
    textra_backend_font_manager_api_t callbacks;
    std::vector<const void*> fonts;
  } imports{*manager.value.manager_callbacks, {}};
  auto callbacks = imports.callbacks;
  callbacks.destroy = textra_demo_borrowed_destroy;
  callbacks.create_typeface_from_native_font =
      [](void* userdata, void* native_manager, const void* font,
         void** out) -> textra_status_t {
    auto& imports = *static_cast<Imports*>(userdata);
    EXPECT_EQ(std::find_if(imports.fonts.begin(), imports.fonts.end(),
                           [font](const void* previous) {
                             return CFEqual(previous, font);
                           }),
              imports.fonts.end());
    imports.fonts.push_back(font);
    return imports.callbacks.create_typeface_from_native_font(
        nullptr, native_manager, font, out);
  };
  auto options = manager.value;
  options.manager_callbacks = &callbacks;
  options.userdata = &imports;
  textra_text_layout_options_t layout_options{};
  layout_options.struct_size = sizeof(layout_options);
  layout_options.backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
  layout_options.default_font_manager = &options;
  textra_text_layout_t* layout = nullptr;
  ASSERT_EQ(textra_text_layout_create(&layout_options, &layout),
            TEXTRA_STATUS_OK);
  std::unique_ptr<textra_text_layout_t, decltype(&textra_text_layout_destroy)>
      layout_owner(layout, textra_text_layout_destroy);
  textra_style_t* style = nullptr;
  ASSERT_EQ(textra_style_create(&style), TEXTRA_STATUS_OK);
  std::unique_ptr<textra_style_t, decltype(&textra_style_destroy)> style_owner(
      style, textra_style_destroy);
  ASSERT_EQ(textra_style_set_text_size(style, 24), TEXTRA_STATUS_OK);
  for (int pass = 0; pass < 3; ++pass) {
    imports.fonts.clear();
    if (pass == 2) {
      ASSERT_EQ(textra_text_layout_clear_font_cache(layout), TEXTRA_STATUS_OK);
    }
    textra_paragraph_t* paragraph = nullptr;
    textra_paragraph_options_t paragraph_options{};
    paragraph_options.struct_size = sizeof(paragraph_options);
    ASSERT_EQ(textra_paragraph_create(&paragraph_options, &paragraph),
              TEXTRA_STATUS_OK);
    std::unique_ptr<textra_paragraph_t, decltype(&textra_paragraph_destroy)>
        paragraph_owner(paragraph, textra_paragraph_destroy);
    constexpr char kText[] =
        "Hello مرحبا world بالعالم Hello مرحبا world بالعالم "
        "Hello مرحبا world بالعالم Hello مرحبا world بالعالم ";
    ASSERT_EQ(textra_paragraph_add_text_run(paragraph, style, kText,
                                            sizeof(kText) - 1),
              TEXTRA_STATUS_OK);
    textra_layout_region_options_t region_options{};
    region_options.struct_size = sizeof(region_options);
    region_options.width = 320;
    region_options.height = 1000;
    region_options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    region_options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    textra_layout_region_t* region = nullptr;
    ASSERT_EQ(textra_layout_region_create(&region_options, &region),
              TEXTRA_STATUS_OK);
    std::unique_ptr<textra_layout_region_t,
                    decltype(&textra_layout_region_destroy)>
        region_owner(region, textra_layout_region_destroy);
    textra_text_context_t* context = nullptr;
    ASSERT_EQ(textra_text_context_create(&context), TEXTRA_STATUS_OK);
    std::unique_ptr<textra_text_context_t,
                    decltype(&textra_text_context_destroy)>
        context_owner(context, textra_text_context_destroy);
    ASSERT_EQ(textra_text_context_set_feature(
                  context, TEXTRA_FEATURE_DISABLE_SHAPE_CACHE, TEXTRA_TRUE),
              TEXTRA_STATUS_OK);
    textra_layout_flow_t flow;
    ASSERT_EQ(
        textra_text_layout_layout(layout, paragraph, region, context, &flow),
        TEXTRA_STATUS_OK);
    if (pass != 1) {
      EXPECT_GT(imports.fonts.size(), 1u);
      EXPECT_LE(imports.fonts.size(), 4u);
    } else {
      EXPECT_TRUE(imports.fonts.empty());
    }
  }
}

TEST(SkityCoreTextCapiTest, LayoutAndRepeatedDrawingWithBothFamilyPolicies) {
  for (bool webkit : {false, true}) {
    ManagerOptions manager;
    ASSERT_EQ(
        webkit ? textra_skity_coretext_webkit_font_manager_callbacks_initialize(
                     &manager.value)
               : textra_skity_coretext_font_manager_callbacks_initialize(
                     &manager.value),
        TEXTRA_STATUS_OK);
    for (uint32_t sample = 0; sample < TEXTRA_DEMO_CASE_COUNT; ++sample) {
      SCOPED_TRACE(::testing::Message()
                   << "webkit=" << webkit << " sample=" << sample);
      std::vector<uint8_t> previous;
      for (int pass = 0; pass < 2; ++pass) {
        auto bitmap = sc::MakeBitmap(320, 200);
        auto canvas = sc::MakeCanvas(bitmap.get());
        ASSERT_TRUE(canvas);
        textra_canvas_options_t options{};
        options.struct_size = sizeof(options);
        options.native_canvas = canvas.get();
        ASSERT_EQ(textra_skity_coretext_canvas_callbacks_initialize(&options),
                  TEXTRA_STATUS_OK);
        textra_demo_metrics_t metrics{};
        ASSERT_EQ(textra_demo_render(TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT,
                                     &manager.value, nullptr, &options, sample,
                                     320, 200, &metrics),
                  TEXTRA_STATUS_OK);
        EXPECT_GT(metrics.lines, 0u);
        const auto* begin =
            static_cast<const uint8_t*>(skity_bitmap_get_pixels(bitmap.get()));
        std::vector<uint8_t> pixels(begin, begin + 320 * 200 * 4);
        EXPECT_TRUE(std::any_of(pixels.begin(), pixels.end(),
                                [](uint8_t value) { return value != 0; }));
        if (pass) EXPECT_EQ(previous, pixels);
        previous = std::move(pixels);
      }
    }
  }
}

TEST(SkityCoreTextCapiTest, CanvasRemainsBorrowed) {
  auto bitmap = sc::MakeBitmap(16, 16);
  auto canvas = sc::MakeCanvas(bitmap.get());
  ASSERT_TRUE(canvas);
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.native_canvas = canvas.get();
  ASSERT_EQ(textra_skity_coretext_canvas_callbacks_initialize(&options),
            TEXTRA_STATUS_OK);
  options.callbacks->destroy(canvas.get());
  skity_canvas_draw_color(canvas.get(), 0xff00ff00, SKITY_BLEND_MODE_SRC);
  const auto* pixels =
      static_cast<const uint8_t*>(skity_bitmap_get_pixels(bitmap.get()));
  EXPECT_EQ(pixels[1], 255);
  EXPECT_EQ(pixels[3], 255);
}
}  // namespace
