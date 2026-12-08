// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <stdio.h>
#include <string.h>
#include <textra/textra.h>

#include "src/ports/platform_helper.h"
#define CHECK(condition)                                                      \
  do {                                                                        \
    if (!(condition)) {                                                       \
      fprintf(stderr, "check failed at line %d: %s\n", __LINE__, #condition); \
      return 1;                                                               \
    }                                                                         \
  } while (0)
int main(void) {
  CHECK(!IsRenderingBackendAvailable(TEXTRA_RENDERING_BACKEND_INVALID));
  CHECK(!CreatePlatformFontManager(TEXTRA_RENDERING_BACKEND_INVALID, NULL));
  CHECK(!CreatePlatformCanvas(GetDefaultRenderingBackend(), NULL, NULL));
  CHECK(!ImportPlatformTypeface(GetDefaultRenderingBackend(), NULL, NULL));
  DestroyPlatformCanvas(NULL);
  textra_font_manager_t* native_manager =
      CreatePlatformFontManager(GetDefaultRenderingBackend(), NULL);
  if (GetDefaultRenderingBackend() != TEXTRA_RENDERING_BACKEND_INVALID)
    CHECK(native_manager);
  textra_font_manager_destroy(native_manager);
  textra_color_t color = 0;
  char buffer[32];
  CHECK(textra_color_read_hex_string("80ff1020", &color) == TEXTRA_STATUS_OK);
  CHECK(textra_color_get_alpha(color) == 128);
  CHECK(textra_color_get_red(color) == 255);
  CHECK(textra_color_get_green(color) == 16);
  CHECK(textra_color_get_blue(color) == 32);
  CHECK(textra_color_get_red_ratio(color) == 1);
  CHECK(textra_color_to_hex_string(color, buffer, sizeof(buffer)) ==
        TEXTRA_STATUS_OK);
  CHECK(strcmp(buffer, "80ff1020") == 0);
  CHECK(textra_color_read_hex_string("not hex", &color) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(color == 0);
  CHECK(textra_color_to_hex_string(color, buffer, 8) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  const textra_font_style_t normal = TEXTRA_FONT_STYLE_NORMAL_INITIALIZER;
  const textra_font_style_t bold = TEXTRA_FONT_STYLE_BOLD_INITIALIZER;
  CHECK(normal.weight == 400 && normal.width == 5 && normal.slant == 0);
  CHECK(textra_font_style_equal(normal, normal));
  CHECK(!textra_font_style_equal(normal, bold));
  CHECK(textra_font_style_value(normal) != textra_font_style_value(bold));
  const textra_font_metrics_t metrics = textra_font_metrics_make(-10, 3, 14);
  CHECK(metrics.struct_size == sizeof(metrics));
  CHECK(metrics.top == 0 && metrics.ascent == -10 && metrics.descent == 3);
  CHECK(metrics.bottom == 0 && metrics.leading == 0 && metrics.font_size == 14);
  const char* keys[] = {"value_test_key", NULL};
  const char* values[] = {"copied value", "ignored"};
  CHECK(textra_text_context_set_global_options(keys, values, 2) ==
        TEXTRA_STATUS_OK);
  uint32_t size = 0;
  CHECK(textra_text_context_copy_global_option(keys[0], NULL, NULL, 0, &size) ==
        TEXTRA_STATUS_OK);
  CHECK(size == strlen(values[0]) + 1);
  CHECK(textra_text_context_copy_global_option(
            keys[0], NULL, buffer, sizeof(buffer), &size) == TEXTRA_STATUS_OK);
  CHECK(strcmp(buffer, values[0]) == 0);
  CHECK(textra_text_context_copy_global_option("missing", "default", buffer,
                                               sizeof(buffer),
                                               &size) == TEXTRA_STATUS_OK);
  CHECK(strcmp(buffer, "default") == 0);
  textra_text_context_t* context = NULL;
  CHECK(textra_text_context_create(&context) == TEXTRA_STATUS_OK);
  textra_bool_t enabled = 0;
  CHECK(textra_text_context_get_feature(context,
                                        TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW,
                                        &enabled) == TEXTRA_STATUS_OK);
  CHECK(enabled);
  CHECK(textra_text_context_set_layout_bottom(context, 23) == TEXTRA_STATUS_OK);
  CHECK(textra_text_context_reset(context) == TEXTRA_STATUS_OK);
  float bottom = -1;
  CHECK(textra_text_context_get_layout_bottom(context, &bottom) ==
        TEXTRA_STATUS_OK);
  CHECK(bottom == 0);
  textra_text_context_destroy(context);
  textra_paragraph_style_t* paragraph_style = NULL;
  textra_paragraph_style_t* paragraph_copy = NULL;
  CHECK(textra_paragraph_style_create(&paragraph_style) == TEXTRA_STATUS_OK);
  CHECK(textra_paragraph_style_set_start_indent_in_chars(paragraph_style, 3) ==
        TEXTRA_STATUS_OK);
  CHECK(textra_paragraph_style_set_ellipsis(paragraph_style, "...", 3) ==
        TEXTRA_STATUS_OK);
  CHECK(textra_paragraph_style_clone(paragraph_style, &paragraph_copy) ==
        TEXTRA_STATUS_OK);
  textra_paragraph_style_destroy(paragraph_style);
  int32_t indent_chars = 0;
  CHECK(textra_paragraph_style_get_start_indent_in_chars(
            paragraph_copy, &indent_chars) == TEXTRA_STATUS_OK);
  CHECK(indent_chars == 3);
  CHECK(textra_paragraph_style_copy_ellipsis(
            paragraph_copy, buffer, sizeof(buffer), &size) == TEXTRA_STATUS_OK);
  CHECK(size == 3 && memcmp(buffer, "...", size) == 0);
  CHECK(textra_paragraph_style_set_line_height_in_px_exact(
            paragraph_copy, 22) == TEXTRA_STATUS_OK);
  float height = 0;
  CHECK(textra_paragraph_style_get_line_height_in_px(paragraph_copy, &height) ==
        TEXTRA_STATUS_OK);
  CHECK(height == 22);
  const uint32_t* ellipsis = NULL;
  CHECK(textra_paragraph_style_get_ellipsis_utf32(paragraph_copy, &ellipsis,
                                                  &size) == TEXTRA_STATUS_OK);
  CHECK(size == 3 && ellipsis[0] == '.');
  textra_punctuation_compress_config_t punctuation = {0};
  punctuation.struct_size = sizeof(punctuation);
  CHECK(textra_paragraph_style_get_punctuation_config(
            paragraph_copy, '.', &punctuation) == TEXTRA_STATUS_NOT_FOUND);
  textra_paragraph_style_destroy(paragraph_copy);
  puts("PASS: C color, font records, global options and context lifecycle");
  return 0;
}
