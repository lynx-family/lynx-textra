// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_PORTS_NATIVE_LVGL_LVGL_TYPEFACE_H_
#define SRC_PORTS_NATIVE_LVGL_LVGL_TYPEFACE_H_
#include <lvgl/src/font/lv_font.h>

#include <cmath>

#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
namespace lvgl_font {
enum class Kind { Imported, Montserrat, CJK };
struct State {
  Kind kind = Kind::Imported;
  const lv_font_t* font = nullptr;
  float current_font_size_ = 0;
  const lv_font_t* current_font_ = nullptr;
};
inline const lv_font_t* SelectMontserrat(State& state, float font_size) {
  if (state.current_font_ &&
      std::fabs(font_size - state.current_font_size_) < 0.0001f)
    return state.current_font_;

#if LV_FONT_MONTSERRAT_12
  if (font_size - 12 < 0.0001f) {
    state.current_font_size_ = 12;
    state.current_font_ = &lv_font_montserrat_12;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_14
  if (font_size - 14 < 0.0001f) {
    state.current_font_size_ = 14;
    state.current_font_ = &lv_font_montserrat_14;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_16
  if (font_size - 16 < 0.0001f) {
    state.current_font_size_ = 16;
    state.current_font_ = &lv_font_montserrat_16;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_18
  if (font_size - 18 < 0.0001f) {
    state.current_font_size_ = 18;
    state.current_font_ = &lv_font_montserrat_18;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_20
  if (font_size - 20 < 0.0001f) {
    state.current_font_size_ = 20;
    state.current_font_ = &lv_font_montserrat_20;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_22
  if (font_size - 22 < 0.0001f) {
    state.current_font_size_ = 22;
    state.current_font_ = &lv_font_montserrat_22;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_24
  if (font_size - 24 < 0.0001f) {
    state.current_font_size_ = 24;
    state.current_font_ = &lv_font_montserrat_24;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_26
  if (font_size - 26 < 0.0001f) {
    state.current_font_size_ = 26;
    state.current_font_ = &lv_font_montserrat_26;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_28
  if (font_size - 28 < 0.0001f) {
    state.current_font_size_ = 28;
    state.current_font_ = &lv_font_montserrat_28;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_30
  if (font_size - 30 < 0.0001f) {
    state.current_font_size_ = 30;
    state.current_font_ = &lv_font_montserrat_30;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_32
  if (font_size - 32 < 0.0001f) {
    state.current_font_size_ = 32;
    state.current_font_ = &lv_font_montserrat_32;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_34
  if (font_size - 34 < 0.0001f) {
    state.current_font_size_ = 34;
    state.current_font_ = &lv_font_montserrat_34;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_36
  if (font_size - 36 < 0.0001f) {
    state.current_font_size_ = 36;
    state.current_font_ = &lv_font_montserrat_36;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_38
  if (font_size - 38 < 0.0001f) {
    state.current_font_size_ = 38;
    state.current_font_ = &lv_font_montserrat_38;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_40
  if (font_size - 40 < 0.0001f) {
    state.current_font_size_ = 40;
    state.current_font_ = &lv_font_montserrat_40;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_42
  if (font_size - 42 < 0.0001f) {
    state.current_font_size_ = 42;
    state.current_font_ = &lv_font_montserrat_42;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_44
  if (font_size - 44 < 0.0001f) {
    state.current_font_size_ = 44;
    state.current_font_ = &lv_font_montserrat_44;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_46
  if (font_size - 46 < 0.0001f) {
    state.current_font_size_ = 46;
    state.current_font_ = &lv_font_montserrat_46;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_48
  if (font_size - 48 < 0.0001f) {
    state.current_font_size_ = 48;
    state.current_font_ = &lv_font_montserrat_48;
    return state.current_font_;
  }
#endif
#if LV_FONT_MONTSERRAT_48
  return &lv_font_montserrat_48;
#else
  return LV_FONT_DEFAULT;
#endif
}
#undef CHECK_MONTSERRAT_SIZE
inline const lv_font_t* Select(State& state, float size) {
  if (state.kind == Kind::Imported) return state.font;
  if (state.kind == Kind::Montserrat) return SelectMontserrat(state, size);
#if LV_FONT_SOURCE_HAN_SANS_SC_16_CJK
  return &lv_font_source_han_sans_sc_16_cjk;
#else
  return LV_FONT_DEFAULT;
#endif
}
const textra_backend_typeface_api_t& Callbacks();
}  // namespace lvgl_font
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_NATIVE_LVGL_LVGL_TYPEFACE_H_
