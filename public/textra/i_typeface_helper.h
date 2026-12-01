// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_I_TYPEFACE_HELPER_H_
#define PUBLIC_TEXTRA_I_TYPEFACE_HELPER_H_

#include <textra/font_info.h>

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace ttoffice {
namespace tttext {
using GlyphID = uint16_t;
using Unichar = uint32_t;

// An abstraction for platform fonts, allowing Minikin to be used with
// multiple actual implementations of fonts.
class ITypefaceHelper : public std::enable_shared_from_this<ITypefaceHelper> {
 public:
  explicit ITypefaceHelper(uint32_t unique_id) : unique_id_(unique_id) {}

  virtual ~ITypefaceHelper() = default;

  virtual float GetHorizontalAdvance(GlyphID glyph_id,
                                     float font_size) const = 0;
  virtual void GetHorizontalAdvances(GlyphID glyph_ids[], uint32_t count,
                                     float widths[], float font_size) const = 0;
  virtual void GetWidthBound(float* rect_ltwh, GlyphID glyph_id,
                             float font_size) const = 0;
  virtual void GetWidthBounds(float* rect_ltrb, GlyphID glyphs[],
                              uint32_t glyph_count, float font_size) = 0;
  // Override if font can provide access to raw data
  virtual const void* GetFontData() const = 0;

  // Override if font can provide access to raw data
  virtual size_t GetFontDataSize() const = 0;

  // Override if font can provide access to raw data.
  // Returns index within OpenType collection
  virtual int GetFontIndex() const = 0;

  // Optional per-table access for shapers (e.g., HarfBuzz via
  // hb_face_create_for_tables) so shaping does not need to materialize the
  // entire font file via GetFontData().
  //
  // |tag| is a big-endian OpenType 4-byte tag (matching hb_tag_t).
  // When |data| is nullptr, returns the byte size of the table (or 0 if
  // absent). Otherwise copies up to |length| bytes starting at |offset| into
  // |data| and returns the number of bytes copied.
  virtual bool SupportsTableAccess() const { return false; }
  virtual size_t GetTableData(uint32_t tag, size_t offset, size_t length,
                              void* data) const {
    return 0;
  }

  virtual uint16_t UnicharToGlyph(Unichar codepoint,
                                  uint32_t variationSelector = 0) const = 0;

  virtual void UnicharsToGlyphs(const Unichar* unichars, uint32_t count,
                                GlyphID* glyphs) const = 0;

  const FontInfo& GetFontInfo(float font_size) {
    std::lock_guard<std::mutex> guard(font_info_cache_lock_);
    auto [iter, inserted] = font_info_cache_.try_emplace(font_size);
    auto& info = iter->second;
    if (inserted) {
      OnCreateFontInfo(&info, font_size);
    }
    return info;
  }

  const FontEmHeight& GetFontEmHeight(float font_size) {
    std::lock_guard<std::mutex> guard(font_em_height_cache_lock_);
    auto [iter, inserted] = font_em_height_cache_.try_emplace(font_size);
    auto& em_height = iter->second;
    if (inserted) {
      OnCreateFontEmHeight(&em_height, font_size);
    }
    return em_height;
  }

  virtual uint32_t GetUnitsPerEm() const = 0;

  const ttoffice::tttext::FontStyle& FontStyle() const { return font_style_; }

  uint32_t GetUniqueId() const { return unique_id_; }

 protected:
  virtual void OnCreateFontInfo(FontInfo* info, float font_size) const = 0;
  virtual void OnCreateFontEmHeight(FontEmHeight* em_height,
                                    float font_size) const {
    FontInfo info;
    OnCreateFontInfo(&info, font_size);
    em_height->SetAscent(-info.GetAscent());
    em_height->SetDescent(info.GetDescent());
  }

 public:
  // Borrowed drawing token for callback canvases. Native platform faces return
  // their SDK handle (Android returns the registered font id as a pointer-sized
  // token). Custom backend faces return their callback object. Unknown legacy
  // implementations may decline by returning nullptr.
  virtual void* GetNativeDrawFont(float font_size) const { return nullptr; }

 protected:
  uint32_t unique_id_;
  class FontStyle font_style_;
  std::unordered_map<float, FontInfo> font_info_cache_;
  std::unordered_map<float, FontEmHeight> font_em_height_cache_;
  std::string font_name_;
  std::mutex font_info_cache_lock_;
  std::mutex font_em_height_cache_lock_;
};
}  // namespace tttext
}  // namespace ttoffice
using TypefaceRef = std::shared_ptr<tttext::ITypefaceHelper>;
#endif  // PUBLIC_TEXTRA_I_TYPEFACE_HELPER_H_
