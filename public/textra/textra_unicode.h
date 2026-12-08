// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_UNICODE_H_
#define PUBLIC_TEXTRA_TEXTRA_UNICODE_H_

#include <textra/textra_common.h>

typedef int32_t textra_unicode_property_t;
#define TEXTRA_UNICODE_PROPERTY_EMOJI ((textra_unicode_property_t)0)
#define TEXTRA_UNICODE_PROPERTY_EMOJI_MODIFIER ((textra_unicode_property_t)1)
#define TEXTRA_UNICODE_PROPERTY_EMOJI_MODIFIER_BASE \
  ((textra_unicode_property_t)2)
#define TEXTRA_UNICODE_PROPERTY_VARIATION_SELECTOR \
  ((textra_unicode_property_t)3)
#define TEXTRA_UNICODE_PROPERTY_REGIONAL_INDICATOR \
  ((textra_unicode_property_t)4)

TEXTRA_EXTERN_C_BEGIN

/* These queries use the engine's system ICU on Android, or linked ICU in
 * USE_ICU builds. Other builds return UNSUPPORTED. No ICU types or objects
 * cross the public boundary. Outputs are unchanged on failure. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_unicode_has_binary_property(
    uint32_t codepoint, textra_unicode_property_t property,
    textra_bool_t* out_value);

/* True for the Han, Hiragana or Katakana script, including supplementary Han
 * characters. Invalid Unicode scalar values return INVALID_ARGUMENT. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_unicode_is_cjk(uint32_t codepoint, textra_bool_t* out_value);

/* Match ICU paragraph direction with a default left-to-right base level.
 * Mixed paragraphs return false, just as ICU's UBIDI_MIXED differs from RTL.
 * Length counts UTF-16 code units, not bytes or scalar values. NULL is allowed
 * only for empty input, which returns false. Unpaired surrogates follow ICU's
 * UTF-16 handling. Lengths greater than INT32_MAX return INVALID_ARGUMENT. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_unicode_is_rtl(
    const uint16_t* utf16, uint32_t length, textra_bool_t* out_value);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_UNICODE_H_
