// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_TT_SHAPER_H_
#define SRC_TEXTLAYOUT_TT_SHAPER_H_

#include <textra/font_info.h>
#include <textra/fontmgr_collection.h>
#include <textra/i_typeface_helper.h>
#include <textra/layout_definition.h>
#include <textra/macro.h>
#include <textra/text_layout.h>
#include <textra/tttext_context.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ttoffice {
namespace tttext {
class ShapeResult;
class ShapeKey;
class ShapeCache;
class ShapeStyle;
class StyleImpl;
class TTShaper {
 public:
  TTShaper() noexcept = delete;
  explicit TTShaper(FontmgrCollection font_collection) noexcept;
  virtual ~TTShaper();
  TTShaper(const TTShaper& other) = delete;
  void operator=(const TTShaper& other) = delete;

  static std::unique_ptr<TTShaper> CreateShaper(
      FontmgrCollection* font_collection, RenderingBackend backend);
  static bool Preload(RenderingBackend backend);

  const FontmgrCollection& GetFontCollection() const noexcept {
    return font_collection_;
  }
  virtual void SetContext(TTTextContext& context) { context_ = &context; }
  virtual void ProcessShapeStyleTransform(StyleImpl& style) {}
  virtual void ProcessBidirection(const char32_t* text, uint32_t length,
                                  WriteDirection write_direction,
                                  uint32_t* visual_map, uint32_t* logical_map,
                                  uint8_t* dir_vec);
  virtual void OnShapeText(const ShapeKey& key, ShapeResult* result) const = 0;
  std::shared_ptr<ShapeResult> ShapeText(const char32_t* text, uint32_t length,
                                         const ShapeStyle* shape_style,
                                         bool rtl) const;

 protected:
  RenderingBackend backend_ = RenderingBackend::kInvalid;
  FontmgrCollection font_collection_;
  TTTextContext* context_;
};

class ShapeStyle {
  friend std::hash<ShapeStyle>;

 public:
  ShapeStyle() : hash_(UpdateHash()) {}

  ShapeStyle(const FontDescriptor& font_descriptor, float font_size)
      : font_descriptor_(font_descriptor),
        font_size_(font_size),
        hash_(UpdateHash()) {}

 public:
  const FontDescriptor& GetFontDescriptor() const { return font_descriptor_; }
  float GetFontSize() const { return font_size_; }
  void SetFontDescriptor(const FontDescriptor& font_descriptor) {
    font_descriptor_ = font_descriptor;
    hash_ = UpdateHash();
  }

 private:
  std::size_t UpdateHash() const {
    std::size_t seed = 0;
    const auto hash_combine = [&seed](size_t value) {
      seed ^= value + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    };
    for (const auto& font_family : font_descriptor_.font_family_list_) {
      hash_combine(std::hash<std::string>()(font_family));
    }
    for (const auto& [tag, value] : font_descriptor_.font_feature_settings_) {
      hash_combine(std::hash<std::string_view>()(std::string_view(tag, 4)));
      hash_combine(std::hash<int32_t>()(value));
    }
    hash_combine(std::hash<uint64_t>()(font_descriptor_.platform_font_));
    hash_combine(std::hash<int32_t>()(font_descriptor_.font_style_.Value()));
    hash_combine(std::hash<float>()(font_size_));
    return seed;
  }

 public:
  bool operator==(const ShapeStyle& o) const {
    TTASSERT(hash_ == UpdateHash());
    TTASSERT(o.hash_ == o.UpdateHash());
    return hash_ == o.hash_ && font_descriptor_ == o.font_descriptor_ &&
           font_size_ == o.font_size_;
  }
  std::size_t operator()(const ShapeStyle& k) const {
    TTASSERT(hash_ == UpdateHash());
    return hash_;
  }

 private:
  FontDescriptor font_descriptor_{};
  float font_size_ = 0;
  std::size_t hash_ = 0;
};
}  // namespace tttext
}  // namespace ttoffice

namespace std {
template <>
struct hash<tttext::ShapeStyle> {
  size_t operator()(const tttext::ShapeStyle& record) const noexcept {
    return record.hash_;
  }
};
}  // namespace std

namespace ttoffice {
namespace tttext {
class ShapeKey {
  friend std::hash<const ShapeKey>;
  friend std::hash<ShapeKey>;

 public:
  ShapeKey() : text_(), style_(), rtl_(false), hash_(UpdateHash()) {}
  ShapeKey(const char32_t* text, uint32_t length, FontDescriptor&& p_font_list,
           float font_size, bool rtl)
      : text_(text, length),
        style_(std::move(p_font_list), font_size),
        rtl_(rtl),
        hash_(UpdateHash()) {}
  ShapeKey(const char32_t* text, uint32_t length, const ShapeStyle* shape_style,
           bool rtl, RenderingBackend backend = RenderingBackend::kInvalid,
           std::shared_ptr<const void> font_resources = {},
           bool android_metrics_round = false)
      : text_(text, length),
        style_(*shape_style),
        rtl_(rtl),
        backend_(backend),
        font_resources_(std::move(font_resources)),
        android_metrics_round_(android_metrics_round),
        hash_(UpdateHash()) {}

 private:
  std::size_t UpdateHash() const {
    std::size_t seed = std::hash<std::u32string>()(text_);
    const auto hash_combine = [&seed](size_t value) {
      seed ^= value + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    };
    hash_combine(std::hash<ShapeStyle>()(style_));
    hash_combine(std::hash<bool>()(rtl_));
    hash_combine(static_cast<uint32_t>(backend_));
    hash_combine(std::hash<const void*>()(font_resources_.get()));
    hash_combine(std::hash<bool>()(android_metrics_round_));
    return seed;
  }

 public:
  bool operator==(const ShapeKey& o) const {
    return hash_ == o.hash_ && style_ == o.style_ && rtl_ == o.rtl_ &&
           text_ == o.text_ && backend_ == o.backend_ &&
           font_resources_ == o.font_resources_ &&
           android_metrics_round_ == o.android_metrics_round_;
  }
  std::size_t operator()(const ShapeKey& k) const {
    TTASSERT(k.hash_ == k.UpdateHash());
    return k.hash_;
  }

 public:
  std::u32string text_;
  ShapeStyle style_;
  bool rtl_;
  RenderingBackend backend_ = RenderingBackend::kInvalid;
  // Copies of a font collection share a resource generation. Retain its token
  // so a destroyed collection's address cannot alias a later cache entry.
  std::shared_ptr<const void> font_resources_;
  bool android_metrics_round_ = false;
  std::size_t hash_;
};

class PlatformShapingResultReader {
 public:
  virtual ~PlatformShapingResultReader() = default;
  virtual uint32_t GlyphCount() const = 0;
  virtual uint32_t TextCount() const = 0;
  virtual GlyphID ReadGlyphID(uint32_t idx) const = 0;
  virtual float ReadAdvanceX(uint32_t idx) const = 0;
  virtual float ReadAdvanceY(uint32_t idx) const { return 0; }
  virtual float ReadPositionX(uint32_t idx) const { return 0; }
  virtual float ReadPositionY(uint32_t idx) const { return 0; }
  virtual uint32_t ReadIndices(uint32_t idx) const = 0;
  virtual TypefaceRef ReadFontId(uint32_t idx) const = 0;
};

class ShapeResult {
  friend TTShaper;

 public:
  explicit ShapeResult(const uint32_t& char_count, bool is_rtl)
      : is_rtl_(is_rtl) {
    advances_.reserve(char_count);
    c2glyph_indices_.reserve(char_count);
  }
  ShapeResult(const ShapeResult& result) = default;

 public:
  uint32_t CharCount() const {
    return static_cast<uint32_t>(c2glyph_indices_.size());
  }
  uint32_t GlyphCount() const { return static_cast<uint32_t>(glyphs_.size()); }
  const GlyphID& Glyphs(const uint32_t& idx) const { return glyphs_[idx]; }
  const float* Advances(const uint32_t& idx) const {
    return advances_[idx].data();
  }
  const float* Positions(const uint32_t& idx) const {
    return position_[idx].data();
  }
  const TypefaceRef& Font(const uint32_t& glyph_idx) const {
    return font_[glyph_idx];
  }
  const TypefaceRef& FontByCharId(const uint32_t& char_idx) const {
    if (font_.empty()) {
      static const TypefaceRef no_font;
      return no_font;
    }
    auto glyph_pos = CharToGlyph(char_idx);
    if (glyph_pos == GlyphCount() && glyph_pos != 0) glyph_pos--;
    return Font(glyph_pos);
  }
  uint32_t CharToGlyph(const uint32_t& char_idx) const {
    return char_idx < c2glyph_indices_.size()
               ? c2glyph_indices_[char_idx]
               : static_cast<uint32_t>(glyphs_.size());
  }
  uint32_t GlyphToChar(const uint32_t& glyph_idx) const {
    return glyph_idx < indices_.size()
               ? indices_[glyph_idx]
               : static_cast<uint32_t>(c2glyph_indices_.size());
  }
  bool IsRTL() const { return is_rtl_; }
  void AppendPlatformShapingResult(const PlatformShapingResultReader& reader);
  void ReserveGlyphCount(const uint32_t& glyph_count) {
    glyphs_.resize(glyph_count);
    font_.resize(glyph_count);
    indices_.resize(glyph_count);
    advances_.resize(glyph_count);
    position_.resize(glyph_count);
  }
  float MeasureWidth(uint32_t start_char, uint32_t char_count,
                     float letter_spacing) const;

 private:
  bool is_rtl_ = false;
  std::vector<GlyphID> glyphs_;
  std::vector<TypefaceRef> font_;               // size equal to glyph count
  std::vector<std::array<float, 2>> advances_;  // size equal to char count
  std::vector<std::array<float, 2>> position_;  // size equal to char count
  std::vector<uint32_t> c2glyph_indices_;       // size equal to char count
  std::vector<uint32_t> indices_;               // glyph id to char id map
};

using ShapeResultRef = std::shared_ptr<ShapeResult>;

class ShapeResultPiece {
 public:
  ShapeResultPiece() = default;

 public:
  void InitWithShapeResult(const std::shared_ptr<ShapeResult>& result,
                           const uint32_t& start_char_pos,
                           const uint32_t& end_char_pos) {
    result_ = result;
    start_char_pos_ = start_char_pos;
    end_char_pos_ = end_char_pos;
  }

  bool Valid() const { return CharCount() > 0; }
  uint32_t CharCount() const { return end_char_pos_ - start_char_pos_; }
  uint32_t GlyphCount() const {
    if (CharCount() == 0 || result_ == nullptr || result_->GlyphCount() == 0) {
      return 0;
    }
    // Account for non-1:1 char/glyph mappings. The two end-position
    // calculations can each be biased for one-to-many or many-to-one
    // mappings, so use the larger value to cover the full glyph range.
    auto end_glyph_pos = std::max(result_->CharToGlyph(end_char_pos_ - 1) + 1,
                                  result_->CharToGlyph(end_char_pos_));
    return end_glyph_pos - result_->CharToGlyph(start_char_pos_);
  }
  const GlyphID& Glyphs(const uint32_t& glyph_idx) const {
    return result_->Glyphs(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const float* Advances(const uint32_t& glyph_idx) const {
    return result_->Advances(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const float* Positions(const uint32_t& glyph_idx) const {
    return result_->Positions(result_->CharToGlyph(start_char_pos_) +
                              glyph_idx);
  }
  const TypefaceRef& Font(const uint32_t& glyph_idx) const {
    return result_->Font(result_->CharToGlyph(start_char_pos_) + glyph_idx);
  }
  const TypefaceRef& FontByCharId(const uint32_t& char_idx) const {
    return result_->FontByCharId(char_idx + start_char_pos_);
  }
  uint32_t CharToGlyph(const uint32_t& char_idx) const {
    return result_->CharToGlyph(char_idx + start_char_pos_) -
           result_->CharToGlyph(start_char_pos_);
  }
  uint32_t GlyphToChar(const uint32_t& glyph_idx) const {
    auto idx = glyph_idx + result_->CharToGlyph(start_char_pos_);
    return result_->GlyphToChar(idx) - start_char_pos_;
  }
  bool IsRTL() const { return result_->IsRTL(); }

  float MeasureWidth(uint32_t start_char, uint32_t char_count,
                     float letter_spacing) const {
    return result_->MeasureWidth(start_char_pos_ + start_char, char_count,
                                 letter_spacing);
  }

 private:
  std::shared_ptr<const ShapeResult> result_;
  uint32_t start_char_pos_{};
  uint32_t end_char_pos_{};
};

}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_TT_SHAPER_H_
