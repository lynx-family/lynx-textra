// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <textra/textra_unicode.h>

#include <limits>

#include "gtest/gtest.h"

namespace {

TEST(UnicodeCapi, RejectsInvalidArgumentsWithoutChangingOutput) {
  textra_bool_t value = 17;
  for (uint32_t scalar : {0xd800u, 0xdfffu, 0x110000u, 0xffffffffu}) {
    EXPECT_EQ(textra_unicode_is_cjk(scalar, &value),
              TEXTRA_STATUS_INVALID_ARGUMENT);
    EXPECT_EQ(textra_unicode_has_binary_property(
                  scalar, TEXTRA_UNICODE_PROPERTY_EMOJI, &value),
              TEXTRA_STATUS_INVALID_ARGUMENT);
    EXPECT_EQ(value, 17u);
  }
  EXPECT_EQ(textra_unicode_is_cjk('A', nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_unicode_has_binary_property(
                'A', TEXTRA_UNICODE_PROPERTY_EMOJI, nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_unicode_has_binary_property('A', -1, &value),
            TEXTRA_STATUS_UNSUPPORTED);
  EXPECT_EQ(textra_unicode_has_binary_property('A', 5, &value),
            TEXTRA_STATUS_UNSUPPORTED);
  EXPECT_EQ(textra_unicode_is_rtl(nullptr, 1, &value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  const uint16_t text[] = {'A'};
  EXPECT_EQ(
      textra_unicode_is_rtl(text, std::numeric_limits<uint32_t>::max(), &value),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_unicode_is_rtl(nullptr, 0, nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(value, 17u);
  EXPECT_EQ(textra_unicode_is_rtl(nullptr, 0, &value), TEXTRA_STATUS_OK);
  EXPECT_EQ(value, TEXTRA_FALSE);
}

TEST(UnicodeCapi, BinaryPropertiesCoverHostEmojiQueries) {
  const struct {
    uint32_t codepoint;
    textra_unicode_property_t property;
  } cases[] = {
      {0x1f600, TEXTRA_UNICODE_PROPERTY_EMOJI},
      {0x1f3fb, TEXTRA_UNICODE_PROPERTY_EMOJI_MODIFIER},
      {0x1f44d, TEXTRA_UNICODE_PROPERTY_EMOJI_MODIFIER_BASE},
      {0xfe0f, TEXTRA_UNICODE_PROPERTY_VARIATION_SELECTOR},
      {0x1f1e6, TEXTRA_UNICODE_PROPERTY_REGIONAL_INDICATOR},
  };
  for (const auto& item : cases) {
    SCOPED_TRACE(item.codepoint);
    textra_bool_t value = 17;
    auto status = textra_unicode_has_binary_property(item.codepoint,
                                                     item.property, &value);
#if defined(__ANDROID__) || defined(USE_ICU)
    ASSERT_EQ(status, TEXTRA_STATUS_OK);
    EXPECT_EQ(value, TEXTRA_TRUE);
    ASSERT_EQ(textra_unicode_has_binary_property('A', item.property, &value),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(value, TEXTRA_FALSE);
#else
    EXPECT_EQ(status, TEXTRA_STATUS_UNSUPPORTED);
    EXPECT_EQ(value, 17u);
#endif
  }
}

TEST(UnicodeCapi, CjkUsesScriptIncludingSupplementaryHan) {
  for (uint32_t codepoint : {0x4e00u, 0x3042u, 0x30a2u, 0x20000u, 0x41u}) {
    SCOPED_TRACE(codepoint);
    textra_bool_t value = 17;
    auto status = textra_unicode_is_cjk(codepoint, &value);
#if defined(__ANDROID__) || defined(USE_ICU)
    ASSERT_EQ(status, TEXTRA_STATUS_OK);
    EXPECT_EQ(value, codepoint == 0x41 ? TEXTRA_FALSE : TEXTRA_TRUE);
#else
    EXPECT_EQ(status, TEXTRA_STATUS_UNSUPPORTED);
    EXPECT_EQ(value, 17u);
#endif
  }
}

TEST(UnicodeCapi, ParagraphDirectionDistinguishesMixedFromRtl) {
  const uint16_t rtl[] = {0x05d0, 0x05d1};
  const uint16_t ltr[] = {'A', 'B'};
  const uint16_t mixed[] = {'A', 0x05d0};
  const uint16_t emoji[] = {0xd83d, 0xde00};
  for (const auto* text : {rtl, ltr, mixed, emoji}) {
    textra_bool_t value = 17;
    auto status = textra_unicode_is_rtl(text, 2, &value);
#if defined(__ANDROID__) || defined(USE_ICU)
    ASSERT_EQ(status, TEXTRA_STATUS_OK);
    EXPECT_EQ(value, text == rtl ? TEXTRA_TRUE : TEXTRA_FALSE);
#else
    EXPECT_EQ(status, TEXTRA_STATUS_UNSUPPORTED);
    EXPECT_EQ(value, 17u);
#endif
  }
}

}  // namespace
