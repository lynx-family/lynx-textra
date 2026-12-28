/*
 * Copyright 2016 Google Inc.
 *
 * Use of this source code is governed by a BSD-style license that can be
 * found in the LICENSE file.
 */

#include <hb-ot.h>
#include <hb.h>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <locale>
#include <mutex>
#include <vector>

#include "src/ports/shaper/skshaper/harfbuzz_lib.h"
#include "src/ports/shaper/skshaper/sk_shaper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/utils/lru_cache.h"
#include "src/textlayout/utils/mutex.h"
#include "src/textlayout/utils/tt_rectf.h"

namespace ttoffice {
namespace tttext {
namespace {

#define HB_FUNC(func_name)                                  \
  template <typename... Args>                               \
  auto tt_##func_name(Args&&... args)                       \
      -> decltype(func_name(std::forward<Args>(args)...)) { \
    return HarfbuzzLib::GetHarfbuzzLib()->f_##func_name(    \
        std::forward<Args>(args)...);                       \
  }

void tt_hb_blob_destroy(hb_blob_t* blob) {
  HarfbuzzLib::GetHarfbuzzLib()->f_hb_blob_destroy(blob);
}

void tt_hb_face_destroy(hb_face_t* face) {
  HarfbuzzLib::GetHarfbuzzLib()->f_hb_face_destroy(face);
}

void tt_hb_font_destroy(hb_font_t* font) {
  HarfbuzzLib::GetHarfbuzzLib()->f_hb_font_destroy(font);
}

void tt_hb_buffer_destroy(hb_buffer_t* buffer) {
  HarfbuzzLib::GetHarfbuzzLib()->f_hb_buffer_destroy(buffer);
}

void tt_hb_buffer_clear_contents(hb_buffer_t* buffer) {
  HarfbuzzLib::GetHarfbuzzLib()->f_hb_buffer_clear_contents(buffer);
}

HB_EMIT_FUNCS_TYPE1
#undef HB_FUNC

template <typename T, T* P>
struct SkFunctionWrapper {
  template <typename... Args>
  auto operator()(Args&&... args) const
      -> decltype(P(std::forward<Args>(args)...)) {
    return P(std::forward<Args>(args)...);
  }
};

/** \class SkAutoTCallVProc

Call a function when this goes out of scope. The template uses two
    parameters, the object, and a function that is to be called in the
destructor. If release() is called, the object reference is set to null. If the
object reference is null when the destructor is called, we do not call the
        function.
        */
template <typename T, void (*P)(T*)>
class SkAutoTCallVProc
    : public std::unique_ptr<
          T, SkFunctionWrapper<std::remove_pointer_t<decltype(P)>, P>> {
  using inherited =
      std::unique_ptr<T,
                      SkFunctionWrapper<std::remove_pointer_t<decltype(P)>, P>>;

 public:
  using inherited::inherited;
  SkAutoTCallVProc(const SkAutoTCallVProc&) = delete;
  SkAutoTCallVProc(SkAutoTCallVProc&& that) : inherited(std::move(that)) {}

  operator T*() const { return this->get(); }
};

template <typename T, typename P, P* p>
using resource = std::unique_ptr<T, SkFunctionWrapper<P, p>>;
using HBBlob =
    resource<hb_blob_t, decltype(tt_hb_blob_destroy), tt_hb_blob_destroy>;
using HBFace =
    resource<hb_face_t, decltype(tt_hb_face_destroy), tt_hb_face_destroy>;
using HBFont =
    resource<hb_font_t, decltype(tt_hb_font_destroy), tt_hb_font_destroy>;
using HBBuffer =
    resource<hb_buffer_t, decltype(tt_hb_buffer_destroy), tt_hb_buffer_destroy>;
using SkScalar = float;

// using SkUnicodeBidi = std::unique_ptr<SkBidiIterator>;
// using SkUnicodeBreak = std::unique_ptr<SkBreakIterator>;
// using SkUnicodeScript = std::unique_ptr<SkScriptIterator>;

#define SK_MaxS32FitsInFloat 2147483520
#define SK_MinS32FitsInFloat -SK_MaxS32FitsInFloat

/**
 *  Return the closest int for the given float. Returns SK_MaxS32FitsInFloat for
 * NaN.
 */
inline int sk_float_saturate2int(float x) {
  x = x < SK_MaxS32FitsInFloat ? x : SK_MaxS32FitsInFloat;
  x = x > SK_MinS32FitsInFloat ? x : SK_MinS32FitsInFloat;
  return static_cast<int>(x);
}
#define sk_float_floor(x) floorf(x)
#define sk_float_ceil(x) ceilf(x)
#define sk_float_floor2int(x) sk_float_saturate2int(sk_float_floor(x))
#define sk_float_round2int(x) sk_float_saturate2int(sk_float_floor((x) + 0.5f))
#define sk_float_ceil2int(x) sk_float_saturate2int(sk_float_ceil(x))
#define SkScalarRoundToInt(x) sk_float_round2int(x)
#define SkScalarFloorToInt(x) sk_float_floor2int(x)
#define SkScalarCeilToInt(x) sk_float_ceil2int(x)

#define SkIntToScalar(x) static_cast<float>(x)

hb_position_t skhb_position(SkScalar value) {
  // Treat HarfBuzz hb_position_t as 16.16 fixed-point.
  constexpr int kHbPosition1 = 1 << 16;
  return SkScalarRoundToInt(value * kHbPosition1);
}

hb_bool_t skhb_glyph(hb_font_t* hb_font, void* font_data,
                     hb_codepoint_t unicode, hb_codepoint_t variation_selector,
                     hb_codepoint_t* glyph, void* user_data) {
  FontRef& font = *reinterpret_cast<FontRef*>(font_data);
  *glyph = ([&] {
    auto* callback_face = font->typeface;
    uint16_t value = 0;
    if (callback_face->callbacks.unichar_to_glyph)
      callback_face->callbacks.unichar_to_glyph(callback_face->userdata,
                                                callback_face->native_font,
                                                unicode, 0, &value);
    return value;
  }());
  return *glyph != 0;
}

hb_bool_t skhb_nominal_glyph(hb_font_t* hb_font, void* font_data,
                             hb_codepoint_t unicode, hb_codepoint_t* glyph,
                             void* user_data) {
  return skhb_glyph(hb_font, font_data, unicode, 0, glyph, user_data);
}

unsigned skhb_nominal_glyphs(hb_font_t* hb_font, void* font_data,
                             unsigned int count, const hb_codepoint_t* unicodes,
                             unsigned int unicode_stride,
                             hb_codepoint_t* glyphs, unsigned int glyph_stride,
                             void* user_data) {
  FontRef& font = *reinterpret_cast<FontRef*>(font_data);

  // Batch call textToGlyphs since entry cost is not cheap.
  // Copy requred because textToGlyphs is dense and hb is strided.
  std::vector<Unichar> unicode(count);
  for (unsigned i = 0; i < count; i++) {
    unicode[i] = *unicodes;
    unicodes = reinterpret_cast<const hb_codepoint_t*>(
        reinterpret_cast<const char*>(unicodes) + unicode_stride);
  }
  std::vector<GlyphID> glyph(count);
  {
    auto* callback_face = font->typeface;
    auto* callback_output = glyph.data();
    const auto callback_count = count;
    if (callback_count)
      std::fill(callback_output, callback_output + callback_count, 0);
    if (callback_face->callbacks.unichars_to_glyphs)
      callback_face->callbacks.unichars_to_glyphs(
          callback_face->userdata, callback_face->native_font, unicode.data(),
          callback_count, callback_output);
  }

  // Copy the results back to the sparse array.
  unsigned int done;
  for (done = 0; done < count && glyph[done] != 0; done++) {
    *glyphs = glyph[done];
    glyphs = reinterpret_cast<hb_codepoint_t*>(reinterpret_cast<char*>(glyphs) +
                                               glyph_stride);
  }
  // return 'done' to allow HarfBuzz to synthesize with NFC and spaces, return
  // 'count' to avoid
  return done;
}

hb_position_t skhb_glyph_h_advance(hb_font_t* hb_font, void* font_data,
                                   hb_codepoint_t hbGlyph, void* user_data) {
  FontRef& font = *reinterpret_cast<FontRef*>(font_data);

  SkScalar advance;
  GlyphID skGlyph = static_cast<GlyphID>(hbGlyph);

  advance = ([&] {
    auto* callback_font = font.get();
    float value = 0;
    if (callback_font->callbacks.horizontal_advance)
      callback_font->callbacks.horizontal_advance(
          callback_font->userdata, callback_font, skGlyph, &value);
    return std::isfinite(value) ? value : 0;
  }());
  if (!font->subpixel) {
    advance = SkScalarRoundToInt(advance);
  }
  return skhb_position(advance);
}

void skhb_glyph_h_advances(hb_font_t* hb_font, void* font_data, unsigned count,
                           const hb_codepoint_t* glyphs,
                           unsigned int glyph_stride, hb_position_t* advances,
                           unsigned int advance_stride, void* user_data) {
  FontRef& font = *reinterpret_cast<FontRef*>(font_data);
  if (!count) return;

  // Batch call getWidths since entry cost is not cheap.
  // Copy requred because getWidths is dense and hb is strided.
  std::vector<GlyphID> glyph(count);
  std::vector<float> advance(count);
  for (unsigned i = 0; i < count; i++) {
    glyph[i] = static_cast<GlyphID>(*glyphs);
    glyphs = reinterpret_cast<const hb_codepoint_t*>(
        reinterpret_cast<const char*>(glyphs) + glyph_stride);
  }
  if (font->callbacks.horizontal_advances) {
    font->callbacks.horizontal_advances(font->userdata, font.get(),
                                        glyph.data(), count, advance.data());
  } else if (font->callbacks.horizontal_advance) {
    for (unsigned i = 0; i < count; ++i)
      font->callbacks.horizontal_advance(font->userdata, font.get(), glyph[i],
                                         &advance[i]);
  }
  for (auto& value : advance)
    if (!std::isfinite(value)) value = 0;

  if (!font->subpixel) {
    for (unsigned i = 0; i < count; i++) {
      advance[i] = SkScalarRoundToInt(advance[i]);
    }
  }

  // Copy the results back to the sparse array.
  for (unsigned i = 0; i < count; i++) {
    *advances = skhb_position(advance[i]);
    advances = reinterpret_cast<hb_position_t*>(
        reinterpret_cast<char*>(advances) + advance_stride);
  }
}

// HarfBuzz callback to retrieve glyph extents, mainly used by HarfBuzz for
// fallback mark positioning, i.e. the situation when the font does not have
// mark anchors or other mark positioning rules, but instead HarfBuzz is
// supposed to heuristically place combining marks around base glyphs. HarfBuzz
// does this by measuring "ink boxes" of glyphs, and placing them according to
// Unicode mark classes. Above, below, centered or left or right, etc.
hb_bool_t skhb_glyph_extents(hb_font_t* hb_font, void* font_data,
                             hb_codepoint_t hbGlyph,
                             hb_glyph_extents_t* extents, void* user_data) {
  FontRef& font = *reinterpret_cast<FontRef*>(font_data);
  TTASSERT(extents);

  RectF sk_bounds;
  GlyphID skGlyph = static_cast<GlyphID>(hbGlyph);

  float rect_ltwh[4];
  {
    auto* callback_font = font.get();
    textra_rect_t bounds{};
    if (callback_font->callbacks.width_bound)
      callback_font->callbacks.width_bound(callback_font->userdata,
                                           callback_font, skGlyph, &bounds);
    if (!std::isfinite(bounds.left) || !std::isfinite(bounds.top) ||
        !std::isfinite(bounds.right) || !std::isfinite(bounds.bottom))
      bounds = {};
    auto* callback_output = rect_ltwh;
    callback_output[0] = bounds.left;
    callback_output[1] = bounds.top;
    callback_output[2] = bounds.right - bounds.left;
    callback_output[3] = bounds.bottom - bounds.top;
  }
  if (!font->subpixel) {
    sk_bounds = RectF::MakeLTWH(SkIntToScalar(SkScalarFloorToInt(rect_ltwh[0])),
                                SkIntToScalar(SkScalarFloorToInt(rect_ltwh[1])),
                                SkIntToScalar(SkScalarCeilToInt(rect_ltwh[2])),
                                SkIntToScalar(SkScalarCeilToInt(rect_ltwh[3])));
  } else {
    sk_bounds =
        RectF::MakeLTWH(rect_ltwh[0], rect_ltwh[1], rect_ltwh[2], rect_ltwh[3]);
  }

  // Skia is y-down but HarfBuzz is y-up.
  extents->x_bearing = skhb_position(sk_bounds.GetLeft());
  extents->y_bearing = skhb_position(-sk_bounds.GetTop());
  extents->width = skhb_position(sk_bounds.GetWidth());
  extents->height = skhb_position(-sk_bounds.GetHeight());
  return true;
}

#define SK_HB_VERSION_CHECK(x, y, z)                         \
  (HB_VERSION_MAJOR > (x)) ||                                \
      (HB_VERSION_MAJOR == (x) && HB_VERSION_MINOR > (y)) || \
      (HB_VERSION_MAJOR == (x) && HB_VERSION_MINOR == (y) && \
       HB_VERSION_MICRO >= (z))

hb_font_funcs_t* skhb_get_font_funcs() {
  static hb_font_funcs_t* const funcs = [] {
    // HarfBuzz will use the default (parent) implementation if they aren't set.
    hb_font_funcs_t* const funcs = tt_hb_font_funcs_create();
    tt_hb_font_funcs_set_variation_glyph_func(funcs, skhb_glyph, nullptr,
                                              nullptr);
    tt_hb_font_funcs_set_nominal_glyph_func(funcs, skhb_nominal_glyph, nullptr,
                                            nullptr);
#if SK_HB_VERSION_CHECK(2, 0, 0)
    tt_hb_font_funcs_set_nominal_glyphs_func(funcs, skhb_nominal_glyphs,
                                             nullptr, nullptr);
#else
    sk_ignore_unused_variable(skhb_nominal_glyphs);
#endif
    tt_hb_font_funcs_set_glyph_h_advance_func(funcs, skhb_glyph_h_advance,
                                              nullptr, nullptr);
#if SK_HB_VERSION_CHECK(1, 8, 6)
    tt_hb_font_funcs_set_glyph_h_advances_func(funcs, skhb_glyph_h_advances,
                                               nullptr, nullptr);
#else
    sk_ignore_unused_variable(skhb_glyph_h_advances);
#endif
    tt_hb_font_funcs_set_glyph_extents_func(funcs, skhb_glyph_extents, nullptr,
                                            nullptr);
    tt_hb_font_funcs_make_immutable(funcs);
    return funcs;
  }();
  TTASSERT(funcs);
  return funcs;
}

hb_blob_t* skhb_get_table(hb_face_t* /*face*/, hb_tag_t tag, void* user_data) {
  if (tag == HB_TAG_NONE || user_data == nullptr) {
    return nullptr;
  }
  const auto& typeface = *static_cast<const TypefaceRef*>(user_data);
  if (!typeface) {
    return nullptr;
  }

  const size_t size = textra_typeface_get_table_data(
      typeface.get(), static_cast<uint32_t>(tag), 0,
      std::numeric_limits<size_t>::max(), nullptr);
  if (size == 0 || size > std::numeric_limits<unsigned int>::max()) {
    return nullptr;
  }

  void* buffer = std::malloc(size);
  if (buffer == nullptr) {
    return nullptr;
  }

  const size_t copied = textra_typeface_get_table_data(
      typeface.get(), static_cast<uint32_t>(tag), 0, size, buffer);
  if (copied == 0) {
    std::free(buffer);
    return nullptr;
  }

  hb_blob_t* blob = tt_hb_blob_create(
      static_cast<const char*>(buffer), static_cast<unsigned int>(copied),
      HB_MEMORY_MODE_WRITABLE, buffer, std::free);
  if (!blob) {
    std::free(buffer);
    return nullptr;
  }
  tt_hb_blob_make_immutable(blob);
  return blob;
}

HBBlob stream_to_blob(const TypefaceRef typeface) {
  size_t size = textra_typeface_get_font_data_size(typeface.get());
  HBBlob blob;
  if (const void* base = textra_typeface_get_font_data(typeface.get())) {
    // Cached HB fonts can outlive the caller that supplied this backing data.
    blob.reset(tt_hb_blob_create(
        (const char*)base, static_cast<uint32_t>(size), HB_MEMORY_MODE_READONLY,
        new TypefaceRef(typeface),
        [](void* owner) { delete static_cast<TypefaceRef*>(owner); }));
  } else {
    TTASSERT(false);
    // SkDebugf("Extra SkStreamAsset copy\n");
    //    void* ptr = size ? sk_malloc_throw(size) : nullptr;
    //    asset->read(ptr, size);
    //    blob.reset(hb_blob_create((char*)ptr, SkToUInt(size),
    //                              HB_MEMORY_MODE_READONLY, ptr, sk_free));
  }
  TTASSERT(blob);
  tt_hb_blob_make_immutable(blob.get());
  return blob;
}

// SkDEBUGCODE(static hb_user_data_key_t gDataIdKey;)

HBFace create_hb_face(const TypefaceRef typeface) {
  int index = 0;
  HBFace face;
  const auto* hb_lib = HarfbuzzLib::GetHarfbuzzLib();
  if (hb_lib->f_hb_face_create_for_tables &&
      textra_typeface_supports_table_access(typeface.get())) {
    // Cached HB fonts can outlive the caller that supplied this typeface.
    face.reset(hb_lib->f_hb_face_create_for_tables(
        skhb_get_table, new TypefaceRef(typeface),
        [](void* owner) { delete static_cast<TypefaceRef*>(owner); }));
  } else if (textra_typeface_get_font_data(typeface.get()) != nullptr) {
    HBBlob blob(stream_to_blob(typeface));
    face.reset(tt_hb_face_create(blob.get(), (unsigned)index));
  }
  TTASSERT(face);
  if (!face) {
    return nullptr;
  }
  tt_hb_face_set_index(face.get(), (unsigned)index);
  tt_hb_face_set_upem(face.get(), ([&] {
                        auto* callback_face = typeface.get();
                        uint32_t value = 0;
                        if (callback_face->callbacks.units_per_em)
                          callback_face->callbacks.units_per_em(
                              callback_face->userdata,
                              callback_face->native_font, &value);
                        return value;
                      }()));

  //  SkDEBUGCODE(hb_face_set_user_data(face.get(), &gDataIdKey,
  //                                    const_cast<SkTypeface*>(&typeface),
  //                                    nullptr, false);)

  return face;
}

HBFont create_typeface_hb_font(const TypefaceRef& typeface) {
  HBFace face(create_hb_face(typeface));
  if (!face) return nullptr;
  HBFont font(tt_hb_font_create(face.get()));
  if (!font) return nullptr;
  tt_hb_ot_font_set_funcs(font.get());
  return font;
}

HBFont create_sub_hb_font(const FontRef& font, const HBFont& typefaceFont) {
  // Creating a sub font means that non-available functions
  // are found from the parent.
  HBFont skFont(tt_hb_font_create_sub_font(typefaceFont.get()));
  tt_hb_font_set_funcs(
      skFont.get(), skhb_get_font_funcs(),
      reinterpret_cast<void*>(new FontRef(font)),
      [](void* user_data) { delete reinterpret_cast<FontRef*>(user_data); });
  int scale = skhb_position(font->font_size);
  tt_hb_font_set_scale(skFont.get(), scale, scale);

  return skFont;
}

using SkVector = PointF;

struct ShapedGlyph {
  GlyphID fID;
  uint32_t fCluster;
  PointF fOffset;
  SkVector fAdvance;
  bool fHasVisual;
  bool fGraphemeBreakBefore;
  bool fUnsafeToBreak;
};
struct ShapedRun {
  ShapedRun(SkShaper::RunHandler::Range utf8Range, const FontRef& font,
            bool level, std::unique_ptr<ShapedGlyph[]> glyphs, size_t numGlyphs,
            SkVector advance = {0, 0})
      : fUtf8Range(utf8Range),
        fFont(font),
        fLevel(level),
        fGlyphs(std::move(glyphs)),
        fNumGlyphs(numGlyphs),
        fAdvance(advance) {}

  SkShaper::RunHandler::Range fUtf8Range;
  FontRef fFont;
  bool fLevel;
  std::unique_ptr<ShapedGlyph[]> fGlyphs;
  size_t fNumGlyphs;
  SkVector fAdvance;
};

constexpr bool is_LTR(bool level) { return (level & 1) == 0; }

void append(SkShaper::RunHandler* handler,
            const SkShaper::RunHandler::RunInfo& runInfo, const ShapedRun& run,
            size_t startGlyphIndex, size_t endGlyphIndex) {
  TTASSERT(startGlyphIndex <= endGlyphIndex);
  const size_t glyphLen = endGlyphIndex - startGlyphIndex;

  const auto buffer = handler->runBuffer(runInfo);
  TTASSERT(glyphLen == 0 || buffer.glyphs);
  TTASSERT(glyphLen == 0 || buffer.advances);

  SkVector advance = {0, 0};
  for (size_t i = 0; i < glyphLen; i++) {
    // Glyphs are in logical order, but output ltr since PDF readers seem to
    // expect that.
    const ShapedGlyph& glyph =
        run.fGlyphs[is_LTR(run.fLevel) ? startGlyphIndex + i
                                       : endGlyphIndex - 1 - i];
    buffer.glyphs[i] = glyph.fID;
    buffer.advances[i] = glyph.fAdvance.GetX();
    //    if (buffer.offsets) {
    //      buffer.positions[i] = advance + buffer.point;
    //      buffer.offsets[i] = glyph.fOffset;
    //    } else {
    //      buffer.positions[i] = advance + buffer.point + glyph.fOffset;
    //    }
    if (buffer.clusters) {
      buffer.clusters[i] = glyph.fCluster;
    }
    advance += glyph.fAdvance;
  }
  handler->commitRunBuffer(runInfo);
}

class ShaperHarfBuzz : public SkShaper {
 public:
  ShaperHarfBuzz(
      //                   std::unique_ptr<SkUnicode>,
      //                   SkUnicodeBreak line,
      //                   SkUnicodeBreak grapheme,
      HBBuffer);

 protected:
  //    std::unique_ptr<SkUnicode> fUnicode;
  //    SkUnicodeBreak fLineBreakIterator;
  //    SkUnicodeBreak fGraphemeBreakIterator;

  ShapedRun shape(const char32_t* const utf8, const size_t utf8Bytes,
                  const char32_t* const utf8Start,
                  const char32_t* const utf8End, bool bidi,
                  const char* language, const SkFourByteTag& script,
                  const FontRunIterator& font, const Feature* const features,
                  const size_t featuresSize) const;

 private:
  //  const sk_sp<SkFontMgr> fFontMgr;
  HBBuffer fBuffer;
  hb_language_t fUndefinedLanguage;

  void shape(const char32_t* utf8, size_t utf8Bytes, FontRunIterator*,
             ScriptRunIterator*, bool leftToRight, SkScalar width,
             RunHandler*) const override;

  virtual void wrap(const char32_t* const utf8, size_t utf8Bytes, bool,
                    const char*, ScriptRunIterator*, FontRunIterator*,
                    const Feature*, size_t featuresSize, SkScalar width,
                    RunHandler*) const = 0;
};

class ShapeDontWrapOrReorder : public ShaperHarfBuzz {
 public:
  using ShaperHarfBuzz::ShaperHarfBuzz;

 private:
  void wrap(const char32_t* const utf8, size_t utf8Bytes, bool, const char*,
            ScriptRunIterator*, FontRunIterator*, const Feature*,
            size_t featuresSize, float width, RunHandler*) const override;
};

ShaperHarfBuzz::ShaperHarfBuzz(
    //    std::unique_ptr<SkUnicode> unicode,
    //    SkUnicodeBreak lineIter, SkUnicodeBreak graphIter,
    HBBuffer buffer)
    :  //      fUnicode(std::move(unicode))
       //    , fLineBreakIterator(std::move(lineIter))
       //    , fGraphemeBreakIterator(std::move(graphIter))
       //    ,
       //      fFontMgr(std::move(fontmgr)),
      fBuffer(std::move(buffer)),
      fUndefinedLanguage(tt_hb_language_from_string("und", -1)) {}

void ShaperHarfBuzz::shape(const char32_t* utf8, size_t utf8Bytes,
                           FontRunIterator* font, ScriptRunIterator* script,
                           bool leftToRight, SkScalar width,
                           RunHandler* handler) const {
  //  SkBidiIterator::Level defaultLevel =
  //      leftToRight ? SkBidiIterator::kLTR : SkBidiIterator::kRTL;
  //  std::unique_ptr<BiDiRunIterator> bidi(MakeSkUnicodeBidiRunIterator(
  //      fUnicode.get(), utf8, utf8Bytes, defaultLevel));

  // ltr 0, rtl 1
  auto bidi = !leftToRight;
  //  auto bidi = MakeBiDiRunIterator(utf8, utf8Bytes, !leftToRight);
  //  if (!bidi) {
  //    return;
  //  }

  auto language = std::locale().name();
  //  std::unique_ptr<LanguageRunIterator> language(
  //      MakeStdLanguageRunIterator(utf8, utf8Bytes));
  //  if (!language) {
  //    return;
  //  }

  this->wrap(utf8, utf8Bytes, bidi, language.c_str(), script, font, nullptr, 0,
             width, handler);
}

void ShapeDontWrapOrReorder::wrap(const char32_t* const utf8, size_t utf8Bytes,
                                  bool bidi, const char* language,
                                  ScriptRunIterator* script,
                                  FontRunIterator* font,
                                  const Feature* features, size_t featuresSize,
                                  SkScalar width, RunHandler* handler) const {
  //  sk_ignore_unused_variable(width);
  std::vector<ShapedRun> runs;

  size_t offset = 0;
  while (offset < utf8Bytes) {
    if (font->endOfCurrentRun() == offset) font->consume();
    if (script->endOfCurrentRun() == offset) script->consume();
    const size_t end =
        std::min(font->endOfCurrentRun(), script->endOfCurrentRun());
    TTASSERT(end > offset && end <= utf8Bytes);
    runs.emplace_back(shape(utf8, utf8Bytes, utf8 + offset, utf8 + end, bidi,
                            language, script->currentScript(), *font, features,
                            featuresSize));
    offset = end;
  }

  handler->beginLine();
  for (const auto& run : runs) {
    const RunHandler::RunInfo info = {run.fFont, run.fLevel, run.fAdvance,
                                      run.fNumGlyphs, run.fUtf8Range};
    handler->runInfo(info);
  }
  handler->commitRunInfo();
  for (const auto& run : runs) {
    const RunHandler::RunInfo info = {run.fFont, run.fLevel, run.fAdvance,
                                      run.fNumGlyphs, run.fUtf8Range};
    append(handler, info, run, 0, run.fNumGlyphs);
  }
  handler->commitLine();
}

using SkFontID = uint32_t;
using Mutex = std::mutex;
class HBLockedFontCache {
 public:
  HBLockedFontCache(android::LruCache<SkFontID, HBFont>* lruCache, Mutex* mutex)
      : fLRUCache(lruCache), fMutex(mutex) {
    fMutex->lock();
  }
  HBLockedFontCache(const HBLockedFontCache&) = delete;
  HBLockedFontCache& operator=(const HBLockedFontCache&) = delete;
  HBLockedFontCache(HBLockedFontCache&&) = delete;
  HBLockedFontCache& operator=(HBLockedFontCache&&) = delete;

  ~HBLockedFontCache() { fMutex->unlock(); }

  HBFont* find(SkFontID fontId) { return fLRUCache->get(fontId); }
  HBFont* insert(SkFontID fontId, HBFont hbFont) {
    return fLRUCache->put(fontId, std::move(hbFont));
  }
  void reset() { fLRUCache->clear(); }

 private:
  android::LruCache<SkFontID, HBFont>* fLRUCache;
  Mutex* fMutex;
};
static HBLockedFontCache get_hb_font_cache() {
  static Mutex gHBFontCacheMutex;
  static android::LruCache<SkFontID, HBFont> gHBFontCache(100);
  return HBLockedFontCache(&gHBFontCache, &gHBFontCacheMutex);
}

ShapedRun ShaperHarfBuzz::shape(
    const char32_t* const utf8, const size_t utf8Bytes,
    const char32_t* const utf8Start, const char32_t* const utf8End, bool bidi,
    const char* language, const SkFourByteTag& script,
    const FontRunIterator& font, const Feature* const features,
    const size_t featuresSize) const {
  size_t utf8runLength = utf8End - utf8Start;
  ShapedRun run(RunHandler::Range(utf8Start - utf8, utf8runLength),
                font.currentFont(), bidi, nullptr, 0);
  if (!font.currentFont()) return run;

  hb_buffer_t* buffer = fBuffer.get();
  SkAutoTCallVProc<hb_buffer_t, tt_hb_buffer_clear_contents> autoClearBuffer(
      buffer);
  tt_hb_buffer_set_content_type(buffer, HB_BUFFER_CONTENT_TYPE_UNICODE);
  tt_hb_buffer_set_cluster_level(buffer,
                                 HB_BUFFER_CLUSTER_LEVEL_MONOTONE_CHARACTERS);

  // Documentation for HB_BUFFER_FLAG_BOT/EOT at
  // 763e5466c0a03a7c27020e1e2598e488612529a7. Currently BOT forces a dotted
  // circle when first codepoint is a mark; EOT has no effect. Avoid adding
  // dotted circle, re-evaluate if BOT/EOT change. See https://skbug.com/9618.
  // hb_buffer_set_flags(buffer, HB_BUFFER_FLAG_BOT | HB_BUFFER_FLAG_EOT);

  // Add precontext.
  tt_hb_buffer_add_utf32(
      buffer, reinterpret_cast<uint32_t*>(const_cast<char32_t*>(utf8)),
      static_cast<uint32_t>(utf8Start - utf8),
      static_cast<uint32_t>(utf8Start - utf8), 0);

  // Populate the hb_buffer directly with utf8 cluster indexes.
  const char32_t* utf8Current = utf8Start;
  while (utf8Current < utf8End) {
    unsigned int cluster = static_cast<unsigned int>(utf8Current - utf8);
    hb_codepoint_t u = *utf8Current++;  // utf8_next(&utf8Current, utf8End);
    tt_hb_buffer_add(buffer, u, cluster);
  }

  // Add postcontext.
  tt_hb_buffer_add_utf32(
      buffer, reinterpret_cast<uint32_t*>(const_cast<char32_t*>(utf8Current)),
      static_cast<uint32_t>(utf8 + utf8Bytes - utf8Current), 0, 0);

  hb_direction_t direction = is_LTR(bidi) ? HB_DIRECTION_LTR : HB_DIRECTION_RTL;
  tt_hb_buffer_set_direction(buffer, direction);
  tt_hb_buffer_set_script(buffer,
                          tt_hb_script_from_iso15924_tag((hb_tag_t)script));
  // Buffers with HB_LANGUAGE_INVALID race since hb_language_get_default is not
  // thread safe. The user must provide a language, but may provide data
  // hb_language_from_string cannot use. Use "und" for the undefined language in
  // this case (RFC5646 4.1 5).
  hb_language_t hbLanguage = tt_hb_language_from_string(language, -1);
  if (hbLanguage == HB_LANGUAGE_INVALID) {
    hbLanguage = fUndefinedLanguage;
  }
  tt_hb_buffer_set_language(buffer, hbLanguage);
  tt_hb_buffer_guess_segment_properties(buffer);

  HBFont hbFont;
  {
    // Cache the typeface-level OT font; only its callback subfont is
    // per run. The subfont retains its parent if the cache evicts or purges it.
    HBLockedFontCache cache = get_hb_font_cache();
    auto* typeface = font.currentFont()->typeface;
    SkFontID dataId = typeface->unique_id;
    HBFont* typefaceFont = cache.find(dataId);
    if (!typefaceFont) {
      auto created = create_typeface_hb_font(RetainTypefaceRef(typeface));
      if (!created) return run;
      typefaceFont = cache.insert(dataId, std::move(created));
    }
    hbFont = create_sub_hb_font(font.currentFont(), *typefaceFont);
  }
  if (!hbFont) return run;

  // This entry point supplies no OpenType features. Do not manufacture 32
  // zero-valued entries from what was an inline capacity in upstream SkShaper.
  tt_hb_shape(hbFont.get(), buffer, nullptr, 0);
  unsigned len = tt_hb_buffer_get_length(buffer);
  if (len == 0) {
    return run;
  }

  if (direction == HB_DIRECTION_RTL) {
    // Put the clusters back in logical order.
    // Note that the advances remain ltr.
    tt_hb_buffer_reverse(buffer);
  }
  hb_glyph_info_t* info = tt_hb_buffer_get_glyph_infos(buffer, nullptr);
  hb_glyph_position_t* pos = tt_hb_buffer_get_glyph_positions(buffer, nullptr);

  run = ShapedRun(RunHandler::Range(utf8Start - utf8, utf8runLength),
                  font.currentFont(), bidi,
                  std::unique_ptr<ShapedGlyph[]>(new ShapedGlyph[len]), len);

  // Undo skhb_position with (1.0/(1<<16)) and scale as needed.
  double SkScalarFromHBPosX = +(1.52587890625e-5) * run.fFont->scale_x;
  double SkScalarFromHBPosY =
      -(1.52587890625e-5);  // HarfBuzz y-up, Skia y-down
  SkVector runAdvance = {0, 0};
  for (unsigned i = 0; i < len; i++) {
    ShapedGlyph& glyph = run.fGlyphs[i];
    glyph.fID = info[i].codepoint;
    glyph.fCluster = info[i].cluster;
    glyph.fOffset.SetX(pos[i].x_offset * SkScalarFromHBPosX);
    glyph.fOffset.SetY(pos[i].y_offset * SkScalarFromHBPosY);
    glyph.fAdvance.SetX(pos[i].x_advance * SkScalarFromHBPosX);
    glyph.fAdvance.SetY(pos[i].y_advance * SkScalarFromHBPosY);

#if 0
        SkRect bounds;
        SkScalar advance;
        SkPaint p;
        run.fFont.getWidthsBounds(&glyph.fID, 1, &advance, &bounds, &p);
        glyph.fHasVisual = !bounds.isEmpty();
        // !font->currentTypeface()->glyphBoundsAreZero(glyph.fID);
#else
    // yulitao: It takes no effect whether true or false, but performance
    // improves.
    glyph.fHasVisual = true;
#endif

#if SK_HB_VERSION_CHECK(1, 5, 0)
    glyph.fUnsafeToBreak = info[i].mask & HB_GLYPH_FLAG_UNSAFE_TO_BREAK;
#else
    glyph.fUnsafeToBreak = false;
#endif
    //    glyph.fMustLineBreakBefore = false;

    runAdvance += glyph.fAdvance;
  }
  run.fAdvance = runAdvance;

  return run;
}
}  // namespace
std::unique_ptr<SkShaper> SkShaper::MakeShapeDontWrapOrReorderForHB() {
  HBBuffer buffer(tt_hb_buffer_create());
  if (!buffer) {
    //    SkDEBUGF("Could not create hb_buffer");
    return nullptr;
  }

  //    auto unicode = SkUnicode::Make();
  //    if (!unicode) {
  //        return nullptr;
  //    }

  return std::make_unique<ShapeDontWrapOrReorder>(
      /*std::move(unicode), nullptr, nullptr, */ std::move(buffer));
}

void SkShaper::PurgeHarfBuzzCache() {
  HBLockedFontCache cache = get_hb_font_cache();
  cache.reset();
}
}  // namespace tttext
}  // namespace ttoffice
