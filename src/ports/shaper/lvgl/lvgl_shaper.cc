// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/ports/shaper/lvgl/lvgl_shaper.h"

#include <utility>
#include <vector>

#include "src/textlayout/backend_resources.h"

namespace ttoffice {
namespace tttext {
class LVGLShapingResult final : public PlatformShapingResultReader {
 public:
  ~LVGLShapingResult() override = default;
  uint32_t GlyphCount() const override {
    return static_cast<uint32_t>(glyphs_.size());
  }
  uint32_t TextCount() const override { return text_count_; }
  GlyphID ReadGlyphID(uint32_t idx) const override { return glyphs_[idx]; }
  float ReadAdvanceX(uint32_t idx) const override { return advances_[idx]; }
  uint32_t ReadIndices(uint32_t idx) const override { return indexes_[idx]; }
  TypefaceRef ReadFontId(uint32_t idx) const override { return font_lst_[idx]; }
  FontRef ReadFont(uint32_t idx) const override {
    for (const auto& font : fonts_)
      if (font->typeface == font_lst_[idx].get()) return font;
    return nullptr;
  }
  std::vector<FontRef> fonts_;
  float ReadPositionX(uint32_t idx) const override {
    return advances_[idx] / 2;
  }
  std::vector<float> advances_;
  std::vector<GlyphID> glyphs_;
  std::vector<uint32_t> indexes_;
  uint32_t text_count_;
  std::vector<TypefaceRef> font_lst_;
};

LVGLShaper::LVGLShaper(FontmgrCollection& font_collection) noexcept
    : TTShaper(font_collection) {}

void LVGLShaper::OnShapeText(const ShapeKey& key, ShapeResult* result) const {
  LVGLShapingResult reader;
  auto manager = font_collection_.GetDefaultFontManager();
  if (!manager) {
    return;
  }
  const auto& descriptor = key.style_.GetFontDescriptor();
  std::vector<TypefaceRef> faces;
  if (descriptor.platform_font) {
    const auto* platform_font =
        reinterpret_cast<const void*>(descriptor.platform_font);
    TypefaceRef face(
        textra_font_manager_get_typeface_from_native(manager, platform_font),
        textra_typeface_unref);
    if (!face) {
      return;
    }
    faces.push_back(std::move(face));
  } else {
    faces = font_collection_.findTypefaces(descriptor);
  }
  uint32_t index = 0;
  for (auto ch : key.text_) {
    if (ch > 0xffff) {
      return;
    }
    TypefaceRef face;
    GlyphID glyph = 0;
    if (ch < 32) {
      face = faces.empty() ? ([&] {
        auto* source = manager;
        const auto font_style = textra_font_style_t(descriptor.font_style);
        const textra_font_style_t style{font_style.weight,
                                        font_style.width,
                                        font_style.slant};
        void* face = nullptr;
        auto status = source->callbacks.match_family_style(
            source->userdata, source->native_manager, nullptr, &style, &face);
        return ttoffice::tttext::AdoptTypefaceRef(
            textra_font_manager_adopt_typeface(source, face, status));
      }())
                           : faces.front();
      if (!face) {
        return;
      }
      reader.glyphs_.push_back(0);
      reader.indexes_.push_back(index++);
      reader.advances_.push_back(0);
      reader.font_lst_.push_back(std::move(face));
      continue;
    }
    for (auto& candidate : faces) {
      if (candidate && (glyph = ([&] {
                          auto* callback_face = candidate.get();
                          uint16_t value = 0;
                          if (callback_face->callbacks.unichar_to_glyph)
                            callback_face->callbacks.unichar_to_glyph(
                                callback_face->userdata,
                                callback_face->native_font, ch, 0, &value);
                          return value;
                        }())) != 0) {
        face = candidate;
        break;
      }
    }
    if (!face && font_collection_.fontFallbackEnabled()) {
      face = ([&] {
        auto* source = manager;
        const auto font_style = textra_font_style_t(descriptor.font_style);
        const textra_font_style_t style{font_style.weight,
                                        font_style.width,
                                        font_style.slant};
        void* face = nullptr;
        auto status = source->callbacks.match_family_style_character(
            source->userdata, source->native_manager,
            (descriptor.family_count == 0) ? nullptr
                                           : descriptor.families[0].name,
            &style, nullptr, static_cast<uint32_t>(0), ch, &face);
        return ttoffice::tttext::AdoptTypefaceRef(
            textra_font_manager_adopt_typeface(source, face, status));
      }());
      if (face) {
        glyph = ([&] {
          auto* callback_face = face.get();
          uint16_t value = 0;
          if (callback_face->callbacks.unichar_to_glyph)
            callback_face->callbacks.unichar_to_glyph(
                callback_face->userdata, callback_face->native_font, ch, 0,
                &value);
          return value;
        }());
        faces.push_back(face);
      }
    }
    if (!face || !glyph) {
      return;
    }
    reader.glyphs_.push_back(glyph);
    reader.indexes_.push_back(index++);
    GlyphID pair[2]{glyph, 0};
    auto next = index < key.text_.length() ? key.text_[index] : 0;
    if (next <= 0xffff) pair[1] = static_cast<GlyphID>(next);
    float widths[2]{};
    {
      FontRef font;
      for (const auto& candidate : reader.fonts_)
        if (candidate->typeface == face.get()) {
          font = candidate;
          break;
        }
      if (!font) {
        const auto font_key = MakeFontKey(face.get(), key.style_.GetFontSize());
        font = FontRef(GetManagedFont(manager, &font_key), textra_font_unref);
        if (font) reader.fonts_.push_back(font);
      }
      auto* callback_font = font.get();
      auto* callback_output = widths;
      const uint32_t callback_count = next ? 2u : 1u;
      if (callback_count)
        std::fill(callback_output, callback_output + callback_count, 0);
      if (callback_font && callback_font->callbacks.horizontal_advances)
        callback_font->callbacks.horizontal_advances(
            callback_font->userdata, callback_font, pair, next ? 2 : 1,
            callback_output);
      for (uint32_t i = 0; i < callback_count; ++i)
        if (!std::isfinite(callback_output[i])) callback_output[i] = 0;
    }
    reader.advances_.push_back(widths[0]);
    reader.font_lst_.push_back(std::move(face));
  }
  reader.text_count_ = index;
  result->AppendPlatformShapingResult(reader, key.style_.GetFontSize());
}
}  // namespace tttext
}  // namespace ttoffice
