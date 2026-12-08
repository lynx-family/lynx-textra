// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_TYPEFACE_IMPL_HPP_
#define PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_TYPEFACE_IMPL_HPP_

#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkStream.h>
#include <include/core/SkTypeface.h>
#include <textra/textra_platform.h>

#include <mutex>
#include <utility>
#include <vector>

namespace textra_native {
namespace skia_backend {
struct Face {
  sk_sp<SkTypeface> font;
  int index = 0;
  std::vector<uint8_t> bytes;
  std::once_flag data_once;
  explicit Face(sk_sp<SkTypeface> f) : font(std::move(f)) {}
  void LoadData() {
    std::call_once(data_once, [this] {
      auto stream = font->openStream(&index);
      if (stream) {
        bytes.resize(stream->getLength());
        auto n = stream->read(bytes.data(), bytes.size());
        bytes.resize(n);
      }
    });
  }
};
inline textra_status_t Wrap(sk_sp<SkTypeface> f, void** out) {
  *out = nullptr;
  if (f) *out = new Face(std::move(f));
  return 0;
}
inline textra_status_t TEXTRA_CALL Import(void*, const void* p, void** out) {
  *out = nullptr;

  if (!p) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Wrap(sk_ref_sp(static_cast<SkTypeface*>(const_cast<void*>(p))), out);
}
inline void TEXTRA_CALL DestroyFace(void*, void* p) {
  delete static_cast<Face*>(p);
}
inline textra_status_t TEXTRA_CALL Native(void*, void* p, const void** out) {
  *out = static_cast<Face*>(p)->font.get();
  return 0;
}
inline SkFont Font(void* p, float z) {
  return SkFont(static_cast<Face*>(p)->font, z);
}
inline textra_status_t TEXTRA_CALL Advance(void*, const textra_font_t* font,
                                           uint16_t g, float* out) {
  static_cast<SkFont*>(textra_font_get_native_font(font))
      ->getWidths(&g, 1, out, nullptr);
  return 0;
}
inline textra_status_t TEXTRA_CALL Advances(void*, const textra_font_t* font,
                                            const uint16_t* g, uint32_t n,
                                            float* out) {
  static_cast<SkFont*>(textra_font_get_native_font(font))
      ->getWidths(g, static_cast<int>(n), out, nullptr);
  return 0;
}
inline textra_status_t TEXTRA_CALL Bound(void*, const textra_font_t* font,
                                         uint16_t g, textra_rect_t* out) {
  SkRect r;
  static_cast<SkFont*>(textra_font_get_native_font(font))
      ->getWidths(&g, 1, nullptr, &r);
  *out = {r.left(), r.top(), r.right(), r.bottom()};
  return 0;
}
inline textra_status_t TEXTRA_CALL Bounds(void*, const textra_font_t* font,
                                          const uint16_t* g, uint32_t n,
                                          textra_rect_t* out) {
  *out = {};
  if (!n) return TEXTRA_STATUS_OK;
  std::vector<SkRect> r(n);
  static_cast<SkFont*>(textra_font_get_native_font(font))
      ->getWidths(g, static_cast<int>(n), nullptr, r.data());
  auto joined = r[0];
  for (auto& rect : r) joined.join(rect);
  *out = {joined.left(), joined.top(), joined.right(), joined.bottom()};
  return TEXTRA_STATUS_OK;
}
inline textra_status_t TEXTRA_CALL Data(void*, void* p, const void** out) {
  auto* face = static_cast<Face*>(p);
  face->LoadData();
  auto& bytes = face->bytes;
  *out = bytes.data();
  return bytes.empty() ? TEXTRA_STATUS_UNSUPPORTED : TEXTRA_STATUS_OK;
}
inline textra_status_t TEXTRA_CALL DataSize(void*, void* p, uint64_t* out) {
  auto* face = static_cast<Face*>(p);
  face->LoadData();
  auto& bytes = face->bytes;
  *out = bytes.size();
  return bytes.empty() ? TEXTRA_STATUS_UNSUPPORTED : TEXTRA_STATUS_OK;
}

inline textra_status_t TEXTRA_CALL Index(void*, void* p, int32_t* out) {
  auto* face = static_cast<Face*>(p);
  face->LoadData();
  *out = face->index;
  return 0;
}
inline textra_status_t TEXTRA_CALL Glyph(void*, void* p, uint32_t c,
                                         uint32_t selector, uint16_t* out) {
  if (selector) return TEXTRA_STATUS_UNSUPPORTED;
  *out = static_cast<Face*>(p)->font->unicharToGlyph(static_cast<SkUnichar>(c));
  return 0;
}
inline textra_status_t TEXTRA_CALL Glyphs(void*, void* p, const uint32_t* c,
                                          uint32_t n, uint16_t* out) {
  std::vector<SkUnichar> chars;
  if (n) chars.assign(c, c + n);
  static_cast<Face*>(p)->font->unicharsToGlyphs(chars.data(),
                                                static_cast<int>(n), out);
  return TEXTRA_STATUS_OK;
}
inline textra_status_t TEXTRA_CALL Units(void*, void* p, uint32_t* out) {
  *out = static_cast<Face*>(p)->font->getUnitsPerEm();
  return 0;
}
inline textra_status_t TEXTRA_CALL Info(void*, const textra_font_t* font,
                                        textra_font_metrics_t* out) {
  float z = textra_font_get_size(font);

  SkFontMetrics m{};
  static_cast<SkFont*>(textra_font_get_native_font(font))->getMetrics(&m);
  out->top = m.fTop;
  out->ascent = m.fAscent;
  out->descent = m.fDescent;
  out->bottom = m.fBottom;
  out->leading = m.fLeading;
  out->font_size = z;
  return 0;
}
inline textra_status_t TEXTRA_CALL Em(void* u, const textra_font_t* font,
                                      textra_font_em_height_t* out) {
  float z = textra_font_get_size(font);

  textra_font_metrics_t m{sizeof(m), 0, 0, 0, 0, 0, z};
  auto s = Info(u, font, &m);
  if (!s) {
    out->ascent = -m.ascent;
    out->descent = m.descent;
  }
  return s;
}
inline textra_status_t TEXTRA_CALL Style(void*, void* p,
                                         textra_font_style_t* out) {
  auto s = static_cast<Face*>(p)->font->fontStyle();
  *out = {static_cast<uint16_t>(s.weight()), static_cast<uint8_t>(s.width()),
          static_cast<uint8_t>(s.slant())};
  return 0;
}
inline textra_status_t TEXTRA_CALL SupportsTables(void*, void* p,
                                                  textra_bool_t* out) {
  *out = static_cast<Face*>(p)->font != nullptr;
  return TEXTRA_STATUS_OK;
}
inline textra_status_t TEXTRA_CALL TableData(void*, void* p, uint32_t tag,
                                             uint64_t offset, uint64_t length,
                                             void* data, uint64_t* out) {
  const auto& font = static_cast<Face*>(p)->font;
  *out = 0;
  if (!data)
    *out = font->getTableSize(tag);
  else if (offset <= SIZE_MAX && length <= SIZE_MAX)
    *out = font->getTableData(tag, static_cast<size_t>(offset),
                              static_cast<size_t>(length), data);
  return TEXTRA_STATUS_OK;
}
inline textra_status_t TEXTRA_CALL CreateFont(void*, void* p, float size,
                                              void** out) {
  *out = new SkFont(static_cast<Face*>(p)->font, size);
  return TEXTRA_STATUS_OK;
}
inline void TEXTRA_CALL DestroyFont(void*, void* p) {
  delete static_cast<SkFont*>(p);
}
inline const textra_backend_typeface_api_t& FaceApi() {
  static const textra_backend_typeface_api_t kTypefaceApi = {
      sizeof(textra_backend_typeface_api_t),
      TEXTRA_ABI_VERSION,
      DestroyFace,
      CreateFont,
      {DestroyFont, Advance, Advances, Bound, Bounds, Info, Em},
      Data,
      DataSize,
      Index,
      Glyph,
      Glyphs,
      Units,
      Style,
      Native,
      SupportsTables,
      TableData,
      nullptr,
      nullptr};
  return kTypefaceApi;
}
}  // namespace skia_backend
}  // namespace textra_native
#endif  // PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_TYPEFACE_IMPL_HPP_
