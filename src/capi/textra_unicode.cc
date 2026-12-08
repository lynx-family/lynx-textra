// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <textra/textra_unicode.h>

#include <limits>

#if defined(__ANDROID__)
#include "src/textlayout/icu_wrapper.h"
#elif defined(USE_ICU)
#include <unicode/ubidi.h>
#include <unicode/uchar.h>
#include <unicode/uscript.h>
#endif

namespace {
bool IsScalar(uint32_t codepoint) {
  return codepoint <= 0x10ffff && (codepoint < 0xd800 || codepoint > 0xdfff);
}
}  // namespace

textra_status_t TEXTRA_CALL textra_unicode_has_binary_property(
    uint32_t codepoint, textra_unicode_property_t property,
    textra_bool_t* out_value) {
  if (!out_value || !IsScalar(codepoint)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (property < TEXTRA_UNICODE_PROPERTY_EMOJI ||
      property > TEXTRA_UNICODE_PROPERTY_REGIONAL_INDICATOR)
    return TEXTRA_STATUS_UNSUPPORTED;
#if defined(__ANDROID__) || defined(USE_ICU)
  static const UProperty properties[] = {
      UCHAR_EMOJI, UCHAR_EMOJI_MODIFIER, UCHAR_EMOJI_MODIFIER_BASE,
      UCHAR_VARIATION_SELECTOR, UCHAR_REGIONAL_INDICATOR};
#if defined(__ANDROID__)
  const bool value =
      ttoffice::tttext::ICUWrapper::GetInstance().icu_hasBinaryProperty(
          static_cast<UChar32>(codepoint), properties[property]);
#else
  const bool value = u_hasBinaryProperty(static_cast<UChar32>(codepoint),
                                         properties[property]);
#endif
  *out_value = value ? TEXTRA_TRUE : TEXTRA_FALSE;
  return TEXTRA_STATUS_OK;
#else
  return TEXTRA_STATUS_UNSUPPORTED;
#endif
}

textra_status_t TEXTRA_CALL textra_unicode_is_cjk(uint32_t codepoint,
                                                  textra_bool_t* out_value) {
  if (!out_value || !IsScalar(codepoint)) return TEXTRA_STATUS_INVALID_ARGUMENT;
#if defined(__ANDROID__) || defined(USE_ICU)
  UErrorCode error = U_ZERO_ERROR;
#if defined(__ANDROID__)
  const auto script =
      ttoffice::tttext::ICUWrapper::uscriptGetScript(codepoint, &error);
#else
  const auto script =
      uscript_getScript(static_cast<UChar32>(codepoint), &error);
#endif
  if (U_FAILURE(error)) return TEXTRA_STATUS_INTERNAL_ERROR;
  *out_value = script == USCRIPT_HAN || script == USCRIPT_HIRAGANA ||
                       script == USCRIPT_KATAKANA
                   ? TEXTRA_TRUE
                   : TEXTRA_FALSE;
  return TEXTRA_STATUS_OK;
#else
  return TEXTRA_STATUS_UNSUPPORTED;
#endif
}

textra_status_t TEXTRA_CALL textra_unicode_is_rtl(const uint16_t* utf16,
                                                  uint32_t length,
                                                  textra_bool_t* out_value) {
  if (!out_value || (!utf16 && length) ||
      length > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!length) {
    *out_value = TEXTRA_FALSE;
    return TEXTRA_STATUS_OK;
  }
#if defined(__ANDROID__) || defined(USE_ICU)
  UErrorCode error = U_ZERO_ERROR;
#if defined(__ANDROID__)
  using Icu = ttoffice::tttext::ICUWrapper;
  UBiDi* bidi = Icu::ubidiOpenSized(static_cast<int32_t>(length), 0, &error);
#else
  UBiDi* bidi = ubidi_openSized(static_cast<int32_t>(length), 0, &error);
#endif
  if (!bidi || U_FAILURE(error)) {
#if defined(__ANDROID__)
    if (bidi) Icu::ubidiClose(bidi);
#else
    if (bidi) ubidi_close(bidi);
#endif
    return error == U_MEMORY_ALLOCATION_ERROR ? TEXTRA_STATUS_OUT_OF_MEMORY
                                              : TEXTRA_STATUS_INTERNAL_ERROR;
  }
  const auto* text = reinterpret_cast<const UChar*>(utf16);
#if defined(__ANDROID__)
  Icu::ubidiSetPara(bidi, text, static_cast<int32_t>(length), UBIDI_DEFAULT_LTR,
                    nullptr, &error);
  const auto direction =
      U_FAILURE(error) ? UBIDI_LTR : Icu::ubidiGetDirection(bidi);
  Icu::ubidiClose(bidi);
#else
  ubidi_setPara(bidi, text, static_cast<int32_t>(length), UBIDI_DEFAULT_LTR,
                nullptr, &error);
  const auto direction =
      U_FAILURE(error) ? UBIDI_LTR : ubidi_getDirection(bidi);
  ubidi_close(bidi);
#endif
  if (U_FAILURE(error)) return TEXTRA_STATUS_INTERNAL_ERROR;
  *out_value = direction == UBIDI_RTL ? TEXTRA_TRUE : TEXTRA_FALSE;
  return TEXTRA_STATUS_OK;
#else
  return TEXTRA_STATUS_UNSUPPORTED;
#endif
}
