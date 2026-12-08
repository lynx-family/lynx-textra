// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <textra/textra.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/style/style.h"

#define CHECK(condition)                                                   \
  do {                                                                     \
    if (!(condition)) {                                                    \
      std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      std::abort();                                                        \
    }                                                                      \
  } while (0)
#define OK(expression) CHECK((expression) == TEXTRA_STATUS_OK)

namespace {
namespace tt = ttoffice::tttext;

void TestTruncatedRegionRecords() {
  textra_layout_region_options_t options;
  std::memset(&options, 0xa5, sizeof(options));
  options.struct_size = offsetof(textra_layout_region_options_t, width) + 1;
  options.width = std::numeric_limits<float>::quiet_NaN();
  textra_layout_region_t* region = nullptr;
  // Neither a partial width nor the poisoned optional fields may be read.
  OK(textra_layout_region_create(&options, &region));

  textra_layout_region_metrics_t metrics;
  std::memset(&metrics, 0xa5, sizeof(metrics));
  metrics.struct_size = offsetof(textra_layout_region_metrics_t, height) + 1;
  unsigned char before[sizeof(metrics)];
  std::memcpy(before, &metrics, sizeof(metrics));
  OK(textra_layout_region_get_metrics(region, &metrics));
  CHECK(metrics.width == 0);
  const size_t tail = offsetof(textra_layout_region_metrics_t, height);
  CHECK(std::memcmp(reinterpret_cast<const unsigned char*>(&metrics) + tail,
                    before + tail, sizeof(metrics) - tail) == 0);
  textra_layout_region_destroy(region);
}

void TestZeroTextSizePreservesPresence() {
  tt::Style cpp;
  cpp.SetTextSize(0);
  textra_style_t* style = nullptr;
  OK(textra_style_create(&style));
  OK(textra_style_set_text_size(style, 0));
  float size = -1;
  OK(textra_style_get_text_size(style, &size));
  CHECK(size == cpp.GetTextSize());
  textra_bool_t present = TEXTRA_FALSE;
  OK(textra_style_has_attribute(style, TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE,
                                &present));
  CHECK(present);
  const float invalid[] = {-1, std::numeric_limits<float>::infinity(),
                           std::numeric_limits<float>::quiet_NaN()};
  for (float value : invalid) {
    CHECK(textra_style_set_text_size(style, value) ==
          TEXTRA_STATUS_INVALID_ARGUMENT);
    OK(textra_style_get_text_size(style, &size));
    CHECK(size == 0);
  }
  textra_style_t* copy = nullptr;
  OK(textra_style_clone(style, &copy));
  OK(textra_style_get_text_size(copy, &size));
  CHECK(size == 0);
  OK(textra_style_has_attribute(copy, TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE,
                                &present));
  CHECK(present);
  OK(textra_style_unset_attribute(copy, TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE));
  OK(textra_style_has_attribute(copy, TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE,
                                &present));
  CHECK(!present);
  OK(textra_style_get_text_size(copy, &size));
  CHECK(size == tt::Style().GetTextSize());
  textra_style_destroy(copy);
  textra_style_destroy(style);
}

void TestDefaultRegionPreservesTop() {
  tt::LayoutRegion region(100, 100);
  float top = 12;
  auto ranges = region.GetRangeList(&top, 20, 3, 4);
  CHECK(top == 12);
  CHECK(ranges.size() == 1 && ranges[0][0] == 3 && ranges[0][1] == 96);
}

textra_paragraph_t* CreateParagraph() {
  textra_paragraph_options_t options{};
  options.struct_size = sizeof(options);
  textra_paragraph_t* paragraph = nullptr;
  OK(textra_paragraph_create(&options, &paragraph));
  return paragraph;
}

void CheckStyle(textra_paragraph_t* paragraph, uint32_t index,
                float expected_size, uint32_t expected_color,
                bool expected_bold) {
  textra_style_t* style = nullptr;
  OK(textra_paragraph_query_style(paragraph, index, &style));
  float size = 0;
  uint32_t color = 0;
  textra_bool_t bold = TEXTRA_FALSE;
  OK(textra_style_get_text_size(style, &size));
  OK(textra_style_get_foreground_color(style, &color));
  OK(textra_style_get_bold(style, &bold));
  CHECK(size == expected_size);
  CHECK(color == expected_color);
  CHECK((bold != 0) == expected_bold);
  textra_style_destroy(style);
}

void CheckCppStyleParity(textra_paragraph_t* paragraph, tt::Paragraph& cpp,
                         uint32_t index) {
  tt::Style style;
  cpp.QueryStyle(index, &style);
  CheckStyle(paragraph, index, style.GetTextSize(), style.GetForegroundColor(),
             style.GetBold());
}

void CheckAllCppStyleParity(textra_paragraph_t* paragraph, tt::Paragraph& cpp) {
  uint32_t count = 0;
  OK(textra_paragraph_get_char_count(paragraph, &count));
  CHECK(count == cpp.GetCharCount());
  for (uint32_t i = 0; i < count; ++i) CheckCppStyleParity(paragraph, cpp, i);
}

void CheckStartIndent(const textra_paragraph_style_t* style, float expected) {
  float value = -1;
  OK(textra_paragraph_style_get_start_indent(style, &value));
  CHECK(value == expected);
}

void TestParagraphStyleCopies() {
  auto* paragraph = CreateParagraph();
  textra_paragraph_style_t *first = nullptr, *second = nullptr;
  OK(textra_paragraph_get_paragraph_style(paragraph, &first));
  OK(textra_paragraph_get_paragraph_style(paragraph, &second));
  OK(textra_paragraph_style_set_start_indent(first, 17));
  CheckStartIndent(second, 0);
  textra_paragraph_style_destroy(second);
  OK(textra_paragraph_get_paragraph_style(paragraph, &second));
  CheckStartIndent(second, 0);

  textra_paragraph_style_t* input = nullptr;
  OK(textra_paragraph_style_create(&input));
  OK(textra_paragraph_style_set_start_indent(input, 7));
  OK(textra_paragraph_set_paragraph_style(paragraph, input));
  OK(textra_paragraph_style_set_start_indent(input, 23));
  textra_paragraph_style_destroy(second);
  OK(textra_paragraph_get_paragraph_style(paragraph, &second));
  CheckStartIndent(second, 7);
  OK(textra_paragraph_set_paragraph_style(paragraph, input));
  textra_paragraph_style_destroy(input);
  textra_paragraph_style_t* current = nullptr;
  OK(textra_paragraph_get_paragraph_style(paragraph, &current));
  CheckStartIndent(current, 23);
  CheckStartIndent(second, 7);
  OK(textra_paragraph_style_set_start_indent(current, 31));
  textra_paragraph_style_destroy(first);
  OK(textra_paragraph_get_paragraph_style(paragraph, &first));
  CheckStartIndent(first, 23);
  textra_paragraph_destroy(paragraph);
  CheckStartIndent(current, 31);
  CheckStartIndent(second, 7);
  textra_paragraph_style_destroy(first);
  textra_paragraph_style_destroy(second);
  textra_paragraph_style_destroy(current);
}

void TestEffectiveStyleQuery() {
  auto* paragraph = CreateParagraph();
  auto cpp = tt::Paragraph::Create();
  textra_style_t* defaults = nullptr;
  textra_paragraph_style_t* paragraph_style = nullptr;
  OK(textra_style_create(&defaults));
  OK(textra_style_set_text_size(defaults, 20));
  OK(textra_style_set_foreground_color(defaults, 0xff112233));
  OK(textra_paragraph_style_create(&paragraph_style));
  OK(textra_paragraph_style_set_default_style(paragraph_style, defaults));
  OK(textra_paragraph_set_paragraph_style(paragraph, paragraph_style));
  tt::Style cpp_default;
  cpp_default.SetTextSize(20);
  cpp_default.SetForegroundColor(textra_color_t{0xff112233});
  tt::ParagraphStyle cpp_paragraph_style;
  cpp_paragraph_style.SetDefaultStyle(cpp_default);
  cpp->SetParagraphStyle(&cpp_paragraph_style);
  OK(textra_paragraph_add_text_run(paragraph, nullptr, "ab", 2));
  cpp->AddTextRun(nullptr, "ab");
  CheckAllCppStyleParity(paragraph, *cpp);

  // Updating the default must not rewrite an already appended run's layout.
  OK(textra_style_set_text_size(defaults, 40));
  OK(textra_paragraph_style_set_default_style(paragraph_style, defaults));
  OK(textra_paragraph_set_paragraph_style(paragraph, paragraph_style));
  cpp_default.SetTextSize(40);
  cpp_paragraph_style.SetDefaultStyle(cpp_default);
  cpp->SetParagraphStyle(&cpp_paragraph_style);
  CheckStyle(paragraph, 0, 20, 0xff112233, false);
  CheckAllCppStyleParity(paragraph, *cpp);

  textra_style_t* explicit_style = nullptr;
  OK(textra_style_create(&explicit_style));
  OK(textra_style_set_text_size(explicit_style, 30));
  OK(textra_style_set_foreground_color(explicit_style, 0xff445566));
  OK(textra_style_set_bold(explicit_style, TEXTRA_TRUE));
  tt::Style cpp_explicit;
  cpp_explicit.SetTextSize(30);
  cpp_explicit.SetForegroundColor(textra_color_t{0xff445566});
  cpp_explicit.SetBold(true);
  OK(textra_paragraph_add_text_run(paragraph, explicit_style, "cd", 2));
  cpp->AddTextRun(&cpp_explicit, "cd");
  CheckStyle(paragraph, 1, 20, 0xff112233, false);
  CheckStyle(paragraph, 2, 30, 0xff445566, true);
  CheckAllCppStyleParity(paragraph, *cpp);

  OK(textra_paragraph_restore_style(paragraph));
  cpp->RestoreStyle();
  CheckAllCppStyleParity(paragraph, *cpp);
  CheckStyle(paragraph, 0, 20, 0xff112233, false);
  CheckStyle(paragraph, 2, 30, 0xff445566, true);
  OK(textra_paragraph_save_style(paragraph));
  cpp->SaveStyle();
  textra_style_t* paint = nullptr;
  OK(textra_style_create(&paint));
  OK(textra_style_set_foreground_color(paint, 0xff778899));
  tt::Style cpp_paint;
  cpp_paint.SetForegroundColor(textra_color_t{0xff778899});
  textra_text_range_t range{1, 3};
  OK(textra_paragraph_apply_style(paragraph, paint, &range));
  cpp->ApplyStyleInRange(cpp_paint, 1, 2);
  CheckStyle(paragraph, 0, 20, 0xff112233, false);
  CheckStyle(paragraph, 1, 20, 0xff778899, false);
  CheckStyle(paragraph, 2, 30, 0xff778899, true);
  CheckStyle(paragraph, 3, 30, 0xff445566, true);
  CheckAllCppStyleParity(paragraph, *cpp);

  // A partially specified explicit style uses its own layout defaults.
  // Restoring paint ranges preserves the appended run and its layout snapshot.
  OK(textra_paragraph_add_text_run(paragraph, paint, "e", 1));
  cpp->AddTextRun(&cpp_paint, "e");
  OK(textra_paragraph_restore_style(paragraph));
  cpp->RestoreStyle();
  CheckStyle(paragraph, 1, 20, 0xff112233, false);
  CheckStyle(paragraph, 2, 30, 0xff445566, true);
  CheckStyle(paragraph, 4, tt::Style().GetTextSize(), 0xff112233, false);
  CheckAllCppStyleParity(paragraph, *cpp);
  textra_style_t* partial = nullptr;
  OK(textra_paragraph_query_style(paragraph, 4, &partial));
  textra_bool_t size_is_set = TEXTRA_TRUE;
  OK(textra_style_has_attribute(partial, TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE,
                                &size_is_set));
  CHECK(!size_is_set);
  textra_style_destroy(partial);
  OK(textra_paragraph_restore_style(paragraph));
  cpp->RestoreStyle();
  CheckAllCppStyleParity(paragraph, *cpp);
  CheckStyle(paragraph, 1, 20, 0xff112233, false);
  CheckStyle(paragraph, 2, 30, 0xff445566, true);
  CheckStyle(paragraph, 4, tt::Style().GetTextSize(), 0xff112233, false);
  textra_style_destroy(paint);
  textra_style_destroy(explicit_style);
  textra_style_destroy(defaults);
  textra_paragraph_style_destroy(paragraph_style);
  textra_paragraph_destroy(paragraph);
}

void DestroyTypeface(void* userdata, void*) { ++*static_cast<int*>(userdata); }
textra_status_t TypefaceStyle(void*, void*, textra_font_style_t* out_style) {
  *out_style = {TEXTRA_FONT_WEIGHT_NORMAL, TEXTRA_FONT_WIDTH_NORMAL,
                TEXTRA_FONT_SLANT_UPRIGHT};
  return TEXTRA_STATUS_OK;
}
textra_status_t Measure(void*, textra_run_metrics_t* metrics) {
  metrics->ascent = -10;
  metrics->descent = 2;
  metrics->advance = 12;
  return TEXTRA_STATUS_OK;
}

void TestDefaultTypefaceLifetime() {
  for (uint32_t run_kind = 0; run_kind < 3; ++run_kind) {
    int destroys = 0;
    textra_backend_typeface_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.destroy = DestroyTypeface;
    api.font_style = TypefaceStyle;
    textra_typeface_options_t face{};
    face.struct_size = sizeof(face);
    face.backend = TEXTRA_RENDERING_BACKEND_SKITY;
    face.native_font = &destroys;
    face.callbacks = &api;
    face.userdata = &destroys;
    textra_font_descriptor_t* descriptor = nullptr;
    textra_style_t* defaults = nullptr;
    textra_paragraph_style_t* paragraph_style = nullptr;
    OK(textra_font_descriptor_create(&descriptor));
    OK(textra_font_descriptor_set_typeface(descriptor, &face));
    OK(textra_style_create(&defaults));
    OK(textra_style_set_font_descriptor(defaults, descriptor));
    OK(textra_paragraph_style_create(&paragraph_style));
    OK(textra_paragraph_style_set_default_style(paragraph_style, defaults));
    auto* paragraph = CreateParagraph();
    OK(textra_paragraph_set_paragraph_style(paragraph, paragraph_style));
    if (run_kind == 0) {
      for (int i = 0; i < 4; ++i)
        OK(textra_paragraph_add_text_run(paragraph, i % 2 ? defaults : nullptr,
                                         "abc", 3));
    } else {
      textra_run_callbacks_t callbacks{};
      callbacks.struct_size = sizeof(callbacks);
      callbacks.version = TEXTRA_ABI_VERSION;
      callbacks.measure = Measure;
      textra_run_delegate_t* delegate = nullptr;
      OK(textra_run_delegate_create(&callbacks, nullptr, &delegate));
      if (run_kind == 1)
        OK(textra_paragraph_add_shape_run(paragraph, nullptr, delegate,
                                          TEXTRA_FALSE));
      else
        OK(textra_paragraph_add_ghost_shape_run(paragraph, nullptr, delegate));
      textra_run_delegate_destroy(delegate);
    }
    textra_font_descriptor_destroy(descriptor);
    textra_style_destroy(defaults);
    textra_paragraph_style_destroy(paragraph_style);
    OK(textra_paragraph_style_create(&paragraph_style));
    OK(textra_paragraph_set_paragraph_style(paragraph, paragraph_style));
    textra_paragraph_style_destroy(paragraph_style);
    CHECK(destroys == 0);
    textra_style_t* queried = nullptr;
    if (run_kind != 2)
      OK(textra_paragraph_query_style(paragraph, run_kind == 0 ? 11 : 0,
                                      &queried));
    textra_paragraph_destroy(paragraph);
    CHECK(destroys == (run_kind == 2 ? 1 : 0));
    textra_style_destroy(queried);
    CHECK(destroys == 1);
  }
}

textra_status_t textra_typeface_get_native_font(void*, void* object,
                                                const void** out_native) {
  *out_native = object;
  return TEXTRA_STATUS_OK;
}

void TestDistinctTypefaceHandles() {
  int native = 0;
  int destroys[3]{};
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = DestroyTypeface;
  api.font_style = TypefaceStyle;
  api.get_native_font = textra_typeface_get_native_font;
  textra_style_t* styles[3]{};
  auto* paragraph = CreateParagraph();
  for (int i = 0; i < 3; ++i) {
    textra_typeface_options_t face{};
    face.struct_size = sizeof(face);
    face.backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
    face.native_font = &native;
    face.callbacks = &api;
    face.userdata = &destroys[i];
    textra_font_descriptor_t* descriptor = nullptr;
    OK(textra_font_descriptor_create(&descriptor));
    OK(textra_font_descriptor_set_typeface(descriptor, &face));
    OK(textra_style_create(&styles[i]));
    OK(textra_style_set_font_descriptor(styles[i], descriptor));
    OK(textra_paragraph_add_text_run(paragraph, styles[i], "a", 1));
    textra_font_descriptor_destroy(descriptor);
  }
  // A repeated first handle must not replace the later independent owners.
  OK(textra_paragraph_add_text_run(paragraph, styles[0], "b", 1));
  for (auto* style : styles) textra_style_destroy(style);
  for (int count : destroys) CHECK(count == 0);

  // Query retains the run snapshot's handle, even when other handles expose
  // the same native font.
  textra_style_t* queried = nullptr;
  OK(textra_paragraph_query_style(paragraph, 0, &queried));
  textra_paragraph_destroy(paragraph);
  CHECK(destroys[0] == 0 && destroys[1] == 1 && destroys[2] == 1);
  textra_style_destroy(queried);
  for (int count : destroys) CHECK(count == 1);
}

void DestroyDelegate(void* userdata) { ++*static_cast<int*>(userdata); }

void TestParagraphStyleSnapshotResources() {
  int font_destroys = 0, delegate_destroys = 0;
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = DestroyTypeface;
  api.font_style = TypefaceStyle;
  textra_typeface_options_t face{};
  face.struct_size = sizeof(face);
  face.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  face.native_font = &font_destroys;
  face.callbacks = &api;
  face.userdata = &font_destroys;
  textra_font_descriptor_t* descriptor = nullptr;
  textra_style_t* defaults = nullptr;
  textra_paragraph_style_t *input = nullptr, *text_snapshot = nullptr,
                           *snapshot = nullptr;
  OK(textra_font_descriptor_create(&descriptor));
  OK(textra_font_descriptor_set_typeface(descriptor, &face));
  OK(textra_style_create(&defaults));
  OK(textra_style_set_font_descriptor(defaults, descriptor));
  OK(textra_style_set_text_size(defaults, 19));
  const textra_text_shadow_t shadow{0xff123456, 1, 2, 3};
  OK(textra_style_set_text_shadows(defaults, &shadow, 1));
  OK(textra_paragraph_style_create(&input));
  OK(textra_paragraph_style_set_default_style(input, defaults));
  OK(textra_paragraph_style_set_break_around_punctuation_allowed(input,
                                                                 TEXTRA_TRUE));
  OK(textra_paragraph_style_set_ellipsis(input, "...", 3));
  auto* paragraph = CreateParagraph();
  OK(textra_paragraph_set_paragraph_style(paragraph, input));
  OK(textra_paragraph_get_paragraph_style(paragraph, &text_snapshot));
  textra_run_callbacks_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = Measure;
  callbacks.destroy = DestroyDelegate;
  textra_run_delegate_t* delegate = nullptr;
  OK(textra_run_delegate_create(&callbacks, &delegate_destroys, &delegate));
  OK(textra_paragraph_style_set_ellipsis_delegate(input, delegate));
  OK(textra_paragraph_set_paragraph_style(paragraph, input));
  OK(textra_paragraph_get_paragraph_style(paragraph, &snapshot));
  // Subsequent input changes must not alter either returned snapshot.
  OK(textra_style_set_text_size(defaults, 31));
  OK(textra_style_set_text_shadows(defaults, nullptr, 0));
  OK(textra_paragraph_style_set_default_style(input, defaults));
  OK(textra_paragraph_style_set_ellipsis(input, "changed", 7));
  OK(textra_paragraph_style_set_break_around_punctuation_allowed(input,
                                                                 TEXTRA_FALSE));
  textra_paragraph_style_destroy(input);
  textra_style_destroy(defaults);
  textra_font_descriptor_destroy(descriptor);
  textra_run_delegate_destroy(delegate);
  textra_paragraph_destroy(paragraph);
  char ellipsis[3]{};
  uint32_t count = 0;
  OK(textra_paragraph_style_copy_ellipsis(text_snapshot, ellipsis, 3, &count));
  CHECK(count == 3 && ellipsis[0] == '.' && ellipsis[1] == '.' &&
        ellipsis[2] == '.');
  textra_paragraph_style_destroy(text_snapshot);
  CHECK(font_destroys == 0 && delegate_destroys == 0);
  textra_bool_t allowed = TEXTRA_FALSE;
  OK(textra_paragraph_style_get_break_around_punctuation_allowed(snapshot,
                                                                 &allowed));
  CHECK(allowed);
  textra_style_t* copied_defaults = nullptr;
  OK(textra_paragraph_style_get_default_style(snapshot, &copied_defaults));
  float size = 0;
  OK(textra_style_get_text_size(copied_defaults, &size));
  CHECK(size == 19);
  textra_text_shadow_t copied_shadow{};
  OK(textra_style_copy_text_shadows(copied_defaults, &copied_shadow, 1,
                                    &count));
  CHECK(count == 1 && copied_shadow.argb == shadow.argb &&
        copied_shadow.offset_x == shadow.offset_x &&
        copied_shadow.offset_y == shadow.offset_y &&
        copied_shadow.blur_radius == shadow.blur_radius);
  textra_style_destroy(copied_defaults);
  textra_run_delegate_t* copied_delegate = nullptr;
  OK(textra_paragraph_style_get_ellipsis_delegate(snapshot, &copied_delegate));
  textra_paragraph_style_destroy(snapshot);
  CHECK(font_destroys == 1 && delegate_destroys == 0);
  textra_run_delegate_destroy(copied_delegate);
  CHECK(delegate_destroys == 1);
}

void TestFontWeightAndShadowReset() {
  textra_font_descriptor_t* descriptor = nullptr;
  OK(textra_font_descriptor_create(&descriptor));
  textra_font_style_t font_style{TEXTRA_FONT_WEIGHT_INVISIBLE,
                                 TEXTRA_FONT_WIDTH_NORMAL,
                                 TEXTRA_FONT_SLANT_UPRIGHT};
  OK(textra_font_descriptor_set_font_style(descriptor, &font_style));
  textra_font_style_t queried{};
  OK(textra_font_descriptor_get_font_style(descriptor, &queried));
  CHECK(queried.weight == 0);
  font_style.weight = -1;
  CHECK(textra_font_descriptor_set_font_style(descriptor, &font_style) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  textra_font_descriptor_destroy(descriptor);

  textra_style_t* style = nullptr;
  OK(textra_style_create(&style));
  textra_text_shadow_t shadow{0xff123456, 1, 2, 3};
  OK(textra_style_set_text_shadows(style, &shadow, 1));
  tt::Style cpp_style;
  cpp_style.SetTextShadowList({{shadow.argb, 1, 2, 3}});
  OK(textra_style_set_text_shadows(style, nullptr, 0));
  cpp_style.SetTextShadowList({});
  uint32_t count = 1;
  OK(textra_style_copy_text_shadows(style, nullptr, 0, &count));
  CHECK(count == 0);
  CHECK(cpp_style.GetTextShadowList().empty());
  textra_bool_t present = TEXTRA_FALSE;
  OK(textra_style_has_attribute(style, TEXTRA_STYLE_ATTRIBUTE_TEXT_SHADOWS,
                                &present));
  CHECK(present);
  CHECK(cpp_style.HasAttribute(tt::kTextShadowList));
  OK(textra_style_set_text_shadows(style, &shadow, 1));
  OK(textra_style_unset_attribute(style, TEXTRA_STYLE_ATTRIBUTE_TEXT_SHADOWS));
  OK(textra_style_copy_text_shadows(style, nullptr, 0, &count));
  CHECK(count == 0);
  OK(textra_style_has_attribute(style, TEXTRA_STYLE_ATTRIBUTE_TEXT_SHADOWS,
                                &present));
  CHECK(!present);
  textra_style_destroy(style);
}

void TestEmptyShadowRange() {
  auto* paragraph = CreateParagraph();
  auto cpp = tt::Paragraph::Create();
  textra_style_t* style = nullptr;
  OK(textra_style_create(&style));
  textra_text_shadow_t shadow{0xff123456, 1, 2, 3};
  OK(textra_style_set_text_shadows(style, &shadow, 1));
  tt::Style cpp_style;
  cpp_style.SetTextShadowList({{shadow.argb, 1, 2, 3}});
  textra_paragraph_style_t* defaults = nullptr;
  OK(textra_paragraph_style_create(&defaults));
  OK(textra_paragraph_style_set_default_style(defaults, style));
  OK(textra_paragraph_set_paragraph_style(paragraph, defaults));
  tt::ParagraphStyle cpp_defaults;
  cpp_defaults.SetDefaultStyle(cpp_style);
  cpp->SetParagraphStyle(&cpp_defaults);
  textra_paragraph_style_destroy(defaults);
  OK(textra_paragraph_add_text_run(paragraph, style, "abc", 3));
  cpp->AddTextRun(&cpp_style, "abc");
  OK(textra_style_set_text_shadows(style, nullptr, 0));
  cpp_style.SetTextShadowList({});
  textra_text_range_t range{1, 2};
  OK(textra_paragraph_apply_style(paragraph, style, &range));
  cpp->ApplyStyleInRange(cpp_style, 1, 1);
  CheckAllCppStyleParity(paragraph, *cpp);
  for (uint32_t index = 0; index < 3; ++index) {
    textra_style_t* queried = nullptr;
    OK(textra_paragraph_query_style(paragraph, index, &queried));
    uint32_t count = 0;
    OK(textra_style_copy_text_shadows(queried, nullptr, 0, &count));
    CHECK(count == (index == 1 ? 0u : 1u));
    textra_bool_t present = TEXTRA_FALSE;
    OK(textra_style_has_attribute(queried, TEXTRA_STYLE_ATTRIBUTE_TEXT_SHADOWS,
                                  &present));
    CHECK(present);
    tt::Style cpp_queried;
    cpp->QueryStyle(index, &cpp_queried);
    const auto& shadows = cpp_queried.GetTextShadowList();
    CHECK(count == shadows.size());
    CHECK(cpp_queried.HasAttribute(tt::kTextShadowList));
    if (count) {
      textra_text_shadow_t copied{};
      OK(textra_style_copy_text_shadows(queried, &copied, 1, &count));
      CHECK(copied.argb == static_cast<uint32_t>(shadows[0].argb));
      CHECK(copied.offset_x == shadows[0].offset_x &&
            copied.offset_y == shadows[0].offset_y);
      CHECK(copied.blur_radius == shadows[0].blur_radius);
    }
    textra_style_destroy(queried);
  }
  textra_style_destroy(style);
  textra_paragraph_destroy(paragraph);
}

#if defined(__APPLE__)
void CheckSnapshotIndents(const textra_paragraph_style_t* snapshot,
                          bool hanging) {
  const int32_t expected_chars[2][4]{{2, 1, 3, 0}, {0, 0, 0, 4}};
  const float expected_pixels[2][4]{{0, 0, 0, -5}, {-3, 7, -2, 0}};
  int32_t characters[4]{};
  float pixels[4]{};
  OK(textra_paragraph_style_get_start_indent_in_chars(snapshot,
                                                      &characters[0]));
  OK(textra_paragraph_style_get_end_indent_in_chars(snapshot, &characters[1]));
  OK(textra_paragraph_style_get_first_line_indent_in_chars(snapshot,
                                                           &characters[2]));
  OK(textra_paragraph_style_get_hanging_indent_in_chars(snapshot,
                                                        &characters[3]));
  OK(textra_paragraph_style_get_start_indent(snapshot, &pixels[0]));
  OK(textra_paragraph_style_get_end_indent(snapshot, &pixels[1]));
  OK(textra_paragraph_style_get_first_line_indent(snapshot, &pixels[2]));
  OK(textra_paragraph_style_get_hanging_indent(snapshot, &pixels[3]));
  for (int i = 0; i < 4; ++i) {
    CHECK(characters[i] == expected_chars[hanging][i]);
    CHECK(pixels[i] == expected_pixels[hanging][i]);
  }
}

void TestSavePreservesLayoutMetrics(bool hanging) {
  auto* paragraph = CreateParagraph();
  textra_paragraph_style_t* input = nullptr;
  OK(textra_paragraph_style_create(&input));
  OK(textra_paragraph_style_set_start_indent_in_chars(input, 9));
  OK(textra_paragraph_set_paragraph_style(paragraph, input));
  // Repeated setters must replace the whole input-indent snapshot.
  if (hanging) {
    OK(textra_paragraph_style_set_start_indent(input, -3));
    OK(textra_paragraph_style_set_end_indent(input, 7));
    OK(textra_paragraph_style_set_first_line_indent(input, -2));
    OK(textra_paragraph_style_set_hanging_indent_in_chars(input, 4));
  } else {
    OK(textra_paragraph_style_set_start_indent_in_chars(input, 2));
    OK(textra_paragraph_style_set_end_indent_in_chars(input, 1));
    OK(textra_paragraph_style_set_first_line_indent_in_chars(input, 3));
    OK(textra_paragraph_style_set_hanging_indent(input, -5));
  }
  OK(textra_paragraph_set_paragraph_style(paragraph, input));
  textra_paragraph_style_destroy(input);
  textra_paragraph_style_t* snapshot = nullptr;
  OK(textra_paragraph_get_paragraph_style(paragraph, &snapshot));
  CheckSnapshotIndents(snapshot, hanging);
  textra_paragraph_style_destroy(snapshot);
  OK(textra_paragraph_add_text_run(paragraph, nullptr, "save style", 10));
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  textra_text_layout_t* engine = nullptr;
  OK(textra_text_layout_create(&options, &engine));
  textra_text_context_t* context = nullptr;
  OK(textra_text_context_create(&context));
  textra_layout_region_options_t region_options{};
  region_options.struct_size = sizeof(region_options);
  region_options.width = 200;
  region_options.height = 100;
  region_options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  region_options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  textra_layout_region_t* region = nullptr;
  OK(textra_layout_region_create(&region_options, &region));
  textra_layout_flow_t flow;
  OK(textra_text_layout_layout(engine, paragraph, region, context, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  textra_layout_region_destroy(region);
  OK(textra_paragraph_get_paragraph_style(paragraph, &snapshot));
  CheckSnapshotIndents(snapshot, hanging);
  textra_paragraph_metrics_t before{};
  before.struct_size = sizeof(before);
  OK(textra_paragraph_get_metrics(paragraph, &before));
  // Empty restore is a no-op, including the validity of the existing layout.
  OK(textra_paragraph_restore_style(paragraph));
  OK(textra_paragraph_save_style(paragraph));
  textra_paragraph_metrics_t after{};
  after.struct_size = sizeof(after);
  OK(textra_paragraph_get_metrics(paragraph, &after));
  CHECK(before.width == after.width && before.height == after.height);
  CHECK(before.baseline == after.baseline && before.ascent == after.ascent &&
        before.descent == after.descent);
  textra_text_context_destroy(context);
  textra_paragraph_destroy(paragraph);
  textra_text_layout_destroy(engine);
  CheckSnapshotIndents(snapshot, hanging);
  textra_paragraph_style_destroy(snapshot);
}
#endif
}  // namespace

extern "C" void test_style_regressions(void) {
  TestTruncatedRegionRecords();
  TestZeroTextSizePreservesPresence();
  TestDefaultRegionPreservesTop();
  TestParagraphStyleCopies();
  TestEffectiveStyleQuery();
  TestDefaultTypefaceLifetime();
  TestDistinctTypefaceHandles();
  TestParagraphStyleSnapshotResources();
  TestFontWeightAndShadowReset();
  TestEmptyShadowRange();
#if defined(__APPLE__)
  TestSavePreservesLayoutMetrics(false);
  TestSavePreservesLayoutMetrics(true);
#endif
  std::puts(
      "PASS: style queries, default typeface lifetime and font properties");
}
