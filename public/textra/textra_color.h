// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PUBLIC_TEXTRA_TEXTRA_COLOR_H_
#define PUBLIC_TEXTRA_TEXTRA_COLOR_H_
#include <textra/textra_common.h>
/* Straight-alpha ARGB, with alpha in bits 24..31. */
typedef uint32_t textra_color_t;
#define TEXTRA_COLOR_RED ((textra_color_t)0xffff0000)
#define TEXTRA_COLOR_GREEN ((textra_color_t)0xff00ff00)
#define TEXTRA_COLOR_BLUE ((textra_color_t)0xff0000ff)
#define TEXTRA_COLOR_WHITE ((textra_color_t)0xffffffff)
#define TEXTRA_COLOR_BLACK ((textra_color_t)0xff000000)
#define TEXTRA_COLOR_TRANSPARENT ((textra_color_t)0)
static inline uint8_t textra_color_get_alpha(textra_color_t color) {
  return (uint8_t)((color >> 24) & 0xff);
}
static inline float textra_color_get_alpha_ratio(textra_color_t color) {
  return textra_color_get_alpha(color) / 255.0f;
}
static inline uint8_t textra_color_get_red(textra_color_t color) {
  return (uint8_t)((color >> 16) & 0xff);
}
static inline float textra_color_get_red_ratio(textra_color_t color) {
  return textra_color_get_red(color) / 255.0f;
}
static inline uint8_t textra_color_get_green(textra_color_t color) {
  return (uint8_t)((color >> 8) & 0xff);
}
static inline float textra_color_get_green_ratio(textra_color_t color) {
  return textra_color_get_green(color) / 255.0f;
}
static inline uint8_t textra_color_get_blue(textra_color_t color) {
  return (uint8_t)((color >> 0) & 0xff);
}
static inline float textra_color_get_blue_ratio(textra_color_t color) {
  return textra_color_get_blue(color) / 255.0f;
}
TEXTRA_EXTERN_C_BEGIN
/* Writes a lowercase hexadecimal value, space-padded to width eight,
 * and a terminator (matching the original color formatting). */
TEXTRA_API textra_status_t TEXTRA_CALL textra_color_to_hex_string(
    textra_color_t color, char* buffer, uint32_t capacity);
/* Reads up to eight hexadecimal digits, with the same optional whitespace and
 * hexadecimal prefix accepted by the original color parser. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_color_read_hex_string(const char* text, textra_color_t* out_color);
TEXTRA_EXTERN_C_END
#endif  // PUBLIC_TEXTRA_TEXTRA_COLOR_H_
