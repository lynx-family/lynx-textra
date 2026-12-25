// Copyright 2023 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_PORTS_NATIVE_JAVA_JAVA_CANVAS_HELPER_H_
#define SRC_PORTS_NATIVE_JAVA_JAVA_CANVAS_HELPER_H_

#include <jni.h>
#include <textra/textra_color.h>

#include <memory>

#include "src/capi/textra_paint_internal.h"
#include "src/ports/native/java/buffer_output_stream.h"
#include "src/ports/native/java/canvas_op.h"
#include "src/ports/native/java/java_font_manager.h"
#include "src/ports/native/java/scoped_global_ref.h"
#include "src/ports/native/java/tttext_jni_proxy.h"
#include "src/ports/shaper/java/java_utils.h"
#include "src/textlayout/backend_resources.h"
/**
 * @brief A canvas helper implementation that writes serialized drawing commands
 * to a BufferOutputStream.
 */
namespace ttoffice {
namespace tttext {
namespace java_canvas {
struct State {
  BufferOutputStream stream_;
  std::unique_ptr<ScopedGlobalRef> target_, decoder_;
  jmethodID replay_ = nullptr;
  std::shared_ptr<JavaFontManagerState> manager_;
};
inline void StartPaint(State& state);
inline void EndPaint(State& state);
inline void Save(State& state);
inline void Restore(State& state);
inline void Translate(State& state, float dx, float dy);
inline void Scale(State& state, float sx, float sy);
inline void Rotate(State& state, float degrees);
inline void Skew(State& state, float sx, float sy);
inline void ClipRect(State& state, float left, float top, float right,
                     float bottom, bool doAntiAlias);
inline void Clear(State& state);
inline void ClearRect(State& state, float left, float top, float right,
                      float bottom);
inline void FillRect(State& state, float left, float top, float right,
                     float bottom, uint32_t color);
inline void DrawColor(State& state, uint32_t color);
inline void DrawLine(State& state, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter);
inline void DrawRect(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter);
inline void DrawOval(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter);
inline void DrawCircle(State& state, float x, float y, float radius,
                       const textra_paint_t* painter);
inline void DrawArc(State& state, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter);
inline void DrawPath(State& state, const textra_path_t* path,
                     const textra_paint_t* painter);
inline void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
                      float mid_y, float end_x, float end_y, float radius,
                      const textra_paint_t* painter);
inline void DrawText(State& state, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter);
inline void DrawGlyphs(State& state, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float ox, float oy,
                       const float* x, const float* y,
                       const textra_paint_t* painter);

inline void DrawImage(State& state, const char* src, float left, float top,
                      float right, float bottom, const textra_paint_t* painter);
inline void DrawImageRect(State& state, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent);
inline void DrawRoundRect(State& state, float left, float top, float right,
                          float bottom, float radius,
                          const textra_paint_t* painter);
inline void ClearBuffer(State& state);
inline BufferOutputStream& GetBuffer(State& state);
inline jbyteArray CopyBufferToJava(State& state, JNIEnv* env,
                                   jbyteArray reusable_buffer);
inline void WritePaint(State& state, const textra_paint_t* painter,
                       const textra_font_t* font = nullptr);
inline void StartPaint(State& state) { state.stream_.Clear(); }
inline void EndPaint(State& state) {
  auto* env = TTTextJNIProxy::GetCurrentJNIEnv();
  if (!env) return;
  auto bytes = CopyBufferToJava(state, env, nullptr);
  if (bytes && !env->ExceptionCheck())
    env->CallVoidMethod(state.decoder_->get(), state.replay_,
                        state.target_->get(), bytes);
  if (bytes) env->DeleteLocalRef(bytes);
  ClearException(env);
  state.stream_.Clear();
}
inline void Save(State& state) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kSave));
}
inline void Restore(State& state) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kRestore));
}
inline void Translate(State& state, float dx, float dy) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kTranslate));
  state.stream_.Write(dx);
  state.stream_.Write(dy);
}
inline void Scale(State& state, float sx, float sy) {}
inline void Rotate(State& state, float degrees) {}
inline void Skew(State& state, float sx, float sy) {}
inline void ClipRect(State& state, float left, float top, float right,
                     float bottom, bool doAntiAlias) {
  state.stream_.Write(static_cast<uint8_t>(tttext::CanvasOp::kClipRect));
  state.stream_.Write(left);
  state.stream_.Write(top);
  state.stream_.Write(right);
  state.stream_.Write(bottom);
}
inline void Clear(State& state) {}
inline void ClearRect(State& state, float left, float top, float right,
                      float bottom) {}
inline void FillRect(State& state, float left, float top, float right,
                     float bottom, uint32_t color) {}
inline void DrawColor(State& state, uint32_t color) {}
inline void DrawLine(State& state, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kDrawLine));
  state.stream_.Write(x1);
  state.stream_.Write(y1);
  state.stream_.Write(x2);
  state.stream_.Write(y2);
  WritePaint(state, painter);
}
inline void DrawRect(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kDrawRect));
  state.stream_.Write(left);
  state.stream_.Write(top);
  state.stream_.Write(right);
  state.stream_.Write(bottom);
  WritePaint(state, painter);
}
inline void DrawOval(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {}
inline void DrawCircle(State& state, float x, float y, float radius,
                       const textra_paint_t* painter) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kDrawCircle));
  state.stream_.Write(x);
  state.stream_.Write(y);
  state.stream_.Write(radius);
  WritePaint(state, painter);
}
inline void DrawArc(State& state, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter) {}
inline void DrawPath(State& state, const textra_path_t* path,
                     const textra_paint_t* painter) {}
inline void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
                      float mid_y, float end_x, float end_y, float radius,
                      const textra_paint_t* painter) {}
inline void DrawText(State& state, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kDrawText));
  state.stream_.WriteInt64(JavaTypefaceGetUniqueId(
      static_cast<const std::shared_ptr<JavaTypefaceState>*>(
          font->typeface->native_font)
          ->get()));
  state.stream_.Write(x);
  state.stream_.Write(y);
  WritePaint(state, painter, font);
  state.stream_.WriteInt32(0);  // DRAW_TEXT always includes a shadow count.
}
inline void DrawGlyphs(State& state, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float ox, float oy,
                       const float* x, const float* y,
                       const textra_paint_t* painter) {
  if (glyph_count == 0) return;
  state.stream_.Write((uint8_t)tttext::CanvasOp::kDrawText);
  state.stream_.Write(JavaTypefaceGetUniqueId(
      static_cast<const std::shared_ptr<JavaTypefaceState>*>(
          font->typeface->native_font)
          ->get()));
  state.stream_.WriteInt32(glyph_count);
  bool rtl = direction == TEXTRA_WRITE_DIRECTION_RTL;
  for (uint32_t k = 0; k < glyph_count; k++) {
    auto rk = rtl ? glyph_count - 1 - k : k;
    state.stream_.Write(glyphs[rk]);
  }
  state.stream_.Write(x[0] + ox);
  state.stream_.Write(oy);
  WritePaint(state, painter, font);
  state.stream_.WriteInt32(painter->shadow_count);
  for (uint32_t i = 0; i < painter->shadow_count; ++i) {
    const auto& shadow = painter->shadows[i];
    state.stream_.WriteInt32(shadow.argb);
    state.stream_.WriteFloat(shadow.offset_x);
    state.stream_.WriteFloat(shadow.offset_y);
    state.stream_.WriteFloat(static_cast<float>(shadow.blur_radius));
  }
}

inline void DrawImage(State& state, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) {}
inline void DrawImageRect(State& state, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent) {}
inline void DrawRoundRect(State& state, float left, float top, float right,
                          float bottom, float radius,
                          const textra_paint_t* painter) {
  state.stream_.Write(static_cast<uint8_t>(CanvasOp::kDrawRoundRect));
  state.stream_.Write(left);
  state.stream_.Write(top);
  state.stream_.Write(right);
  state.stream_.Write(bottom);
  state.stream_.Write(radius);
  WritePaint(state, painter);
}
inline void ClearBuffer(State& state) { state.stream_.Clear(); }
inline BufferOutputStream& GetBuffer(State& state) { return state.stream_; }
inline jbyteArray CopyBufferToJava(State& state, JNIEnv* env,
                                   jbyteArray reusable_buffer) {
  const auto size = static_cast<jsize>(state.stream_.GetSize());
  auto buffer = reusable_buffer;
  if (!buffer || env->GetArrayLength(buffer) != size) {
    buffer = env->NewByteArray(size);
    if (!buffer) return nullptr;
  }
  env->SetByteArrayRegion(
      buffer, 0, size,
      reinterpret_cast<const jbyte*>(state.stream_.GetBuffer()));
  return buffer;
}
inline void WritePaint(State& state, const textra_paint_t* painter,
                       const textra_font_t* font) {
  state.stream_.WriteFloat(painter->stroke_width);
  state.stream_.WriteInt32(textra_color_t(painter->fill_color));
  state.stream_.WriteInt32(textra_color_t(painter->stroke_color));
  state.stream_.WriteFloat(font ? font->font_size : painter->text_size);
  state.stream_.WriteFloat(painter->text_skew);
  int8_t flag = 0;
  if (painter->has_fill_color) flag |= (1 << 6);
  if (painter->has_stroke_color) flag |= (1 << 7);
  if (painter->fake_bold) {
    flag = flag | (1 << 2);
  }
  if (painter->fake_italic) {
    flag = flag | (1 << 3);
  }
  if (painter->underline) {
    flag = flag | (1 << 4);
  }
  flag =
      flag |
      (static_cast<int8_t>(static_cast<textra_paint_cap_t>(painter->cap)) &
       0x3);
  if (painter->gradient) flag |= (1 << 5);
  state.stream_.WriteInt8(flag);
  if (const auto& gradient = painter->gradient) {
    state.stream_.WriteInt8(static_cast<int8_t>(gradient->type));
    switch (gradient->type) {
      case TEXTRA_GRADIENT_TYPE_LINEAR:
        state.stream_.WriteFloat(gradient->start.x);
        state.stream_.WriteFloat(gradient->start.y);
        state.stream_.WriteFloat(gradient->end.x);
        state.stream_.WriteFloat(gradient->end.y);
        break;
      case TEXTRA_GRADIENT_TYPE_RADIAL:
        state.stream_.WriteFloat(gradient->center.x);
        state.stream_.WriteFloat(gradient->center.y);
        state.stream_.WriteFloat(gradient->radius_x);
        state.stream_.WriteFloat(gradient->radius_y);
        break;
      case TEXTRA_GRADIENT_TYPE_CONIC:
        state.stream_.WriteFloat(gradient->center.x);
        state.stream_.WriteFloat(gradient->center.y);
        state.stream_.WriteFloat(gradient->start_angle);
        break;
    }
    state.stream_.WriteInt32(static_cast<int32_t>(gradient->stop_count));
    for (uint32_t i = 0; i < gradient->stop_count; ++i)
      state.stream_.WriteInt32(static_cast<int32_t>(gradient->colors[i]));
    for (uint32_t i = 0; i < gradient->stop_count; ++i)
      state.stream_.WriteFloat(gradient->positions[i]);
  }
}
inline const textra_backend_canvas_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_canvas_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;

    a.destroy = [](void* p) { delete static_cast<State*>(p); };
    a.start_paint = [](void* p) -> textra_status_t {
      StartPaint(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.end_paint = [](void* p) -> textra_status_t {
      EndPaint(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.save = [](void* p) -> textra_status_t {
      Save(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.restore = [](void* p) -> textra_status_t {
      Restore(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.translate = [](void* p, float dx, float dy) -> textra_status_t {
      Translate(*static_cast<State*>(p), dx, dy);
      return TEXTRA_STATUS_OK;
    };
    a.scale = [](void* p, float sx, float sy) -> textra_status_t {
      Scale(*static_cast<State*>(p), sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.rotate = [](void* p, float degrees) -> textra_status_t {
      Rotate(*static_cast<State*>(p), degrees);
      return TEXTRA_STATUS_OK;
    };
    a.skew = [](void* p, float sx, float sy) -> textra_status_t {
      Skew(*static_cast<State*>(p), sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.clip_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t doAntiAlias) -> textra_status_t {
      ClipRect(*static_cast<State*>(p), left, top, right, bottom,
               doAntiAlias != 0);
      return TEXTRA_STATUS_OK;
    };
    a.clear = [](void* p) -> textra_status_t {
      Clear(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.clear_rect = [](void* p, float left, float top, float right,
                      float bottom) -> textra_status_t {
      ClearRect(*static_cast<State*>(p), left, top, right, bottom);
      return TEXTRA_STATUS_OK;
    };
    a.fill_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t color) -> textra_status_t {
      FillRect(*static_cast<State*>(p), left, top, right, bottom, color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_color = [](void* p, uint32_t color) -> textra_status_t {
      DrawColor(*static_cast<State*>(p), color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_line = [](void* p, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawLine(*static_cast<State*>(p), x1, y1, x2, y2, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_rect = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawRect(*static_cast<State*>(p), left, top, right, bottom, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_oval = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawOval(*static_cast<State*>(p), left, top, right, bottom, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_circle = [](void* p, float x, float y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawCircle(*static_cast<State*>(p), x, y, radius, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc = [](void* p, float left, float top, float right, float bottom,
                    float startAngle, float sweepAngle, uint32_t useCenter,
                    const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawArc(*static_cast<State*>(p), left, top, right, bottom, startAngle,
              sweepAngle, useCenter != 0, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_path = [](void* p, const textra_path_t* path,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawPath(*static_cast<State*>(p), path, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc_to = [](void* p, float start_x, float start_y, float mid_x,
                       float mid_y, float end_x, float end_y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawArcTo(*static_cast<State*>(p), start_x, start_y, mid_x, mid_y, end_x,
                end_y, radius, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_text = [](void* p, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawText(*static_cast<State*>(p), font, text, text_bytes, x, y, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_glyphs = [](void* p, const textra_font_t* font, uint32_t glyph_count,
                       const uint16_t* glyphs,
                       textra_write_direction_t direction, float origin_x,
                       float origin_y, const float* x, const float* y,
                       const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawGlyphs(*static_cast<State*>(p), font, glyph_count, glyphs, direction,
                 origin_x, origin_y, x, y, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_image = [](void* p, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawImage(*static_cast<State*>(p), src, left, top, right, bottom,
                painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_image_rect = [](void* p, const char* src, float src_left,
                           float src_top, float src_right, float src_bottom,
                           float dst_left, float dst_top, float dst_right,
                           float dst_bottom, const textra_paint_t* painter,
                           uint32_t srcRectPercent) -> textra_status_t {
      DrawImageRect(*static_cast<State*>(p), src, src_left, src_top, src_right,
                    src_bottom, dst_left, dst_top, dst_right, dst_bottom,
                    painter, srcRectPercent != 0);
      return TEXTRA_STATUS_OK;
    };
    a.draw_round_rect = [](void* p, float left, float top, float right,
                           float bottom, float radius,
                           const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawRoundRect(*static_cast<State*>(p), left, top, right, bottom, radius,
                    painter);
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
inline tttext::Canvas MakeCanvas(
    JNIEnv* env, jobject target, jobject decoder, jmethodID replay,
    std::shared_ptr<JavaFontManagerState> manager) {
  auto state = std::make_unique<State>();
  state->target_ = std::make_unique<ScopedGlobalRef>(env, target);
  state->decoder_ = std::make_unique<ScopedGlobalRef>(env, decoder);
  state->replay_ = replay;
  state->manager_ = std::move(manager);
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.callbacks = &Callbacks();
  options.native_canvas = state.get();
  state.release();
  return options;
}
}  // namespace java_canvas

}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_NATIVE_JAVA_JAVA_CANVAS_HELPER_H_
