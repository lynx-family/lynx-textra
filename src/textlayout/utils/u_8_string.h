// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_UTILS_U_8_STRING_H_
#define SRC_TEXTLAYOUT_UTILS_U_8_STRING_H_

#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>

namespace ttoffice {
namespace base {
#define CHAR char
static constexpr const CHAR* CR_STR() { return "\r"; }
static constexpr const CHAR* LF_STR() { return "\n"; }
static constexpr const CHAR* CRLF_STR() { return "\r\n"; }
static constexpr const CHAR* FF_STR() { return "\f"; }
static constexpr const CHAR* NLF_STR() { return "\u2028"; }
static constexpr const CHAR* TAB_STR() { return "\t"; }
static constexpr const CHAR* EMPTY_STR() { return ""; }
static constexpr const CHAR* SPACE_STR() { return " "; }     // Space
static constexpr const CHAR* ZWS_STR() { return "\u200b"; }  // Zero Width Space
static constexpr const CHAR* NBS_STR() { return "\u00a0"; }  // No Break Space
static constexpr char16_t kReplacementU16() { return u'\xFFFD'; }

inline uint32_t Utf8CharBytes(const char* c) {
  /**
   0x00000000 - 0x0000007F:
       0xxxxxxx

  0x00000080 - 0x000007FF:
      110xxxxx 10xxxxxx

      0x00000800 - 0x0000FFFF:
      1110xxxx 10xxxxxx 10xxxxxx

      0x00010000 - 0x001FFFFF:
          11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
              */
  uint8_t cc = *c;
  if ((cc & 0x80u) == 0u) return 1;
  if ((cc & 0xe0u) == 0xc0u) return 2;
  if ((cc & 0xf0u) == 0xe0u) return 3;
  if ((cc & 0xf8u) == 0xf0u) return 4;
  return 0;
}
inline bool IsUtf8CharStart(const char* s) {
  return ((uint8_t)*s & 0xC0u) != 0x80u;
}
inline bool IsUtf8Char10x(const char* s) {
  uint8_t cc = *s;
  int bit1 = cc >> 7 & 1u;
  int bit2 = cc >> 6 & 1u;
  return (bit1 == 1) && (bit2 == 0);
}
// Strictly validates exactly bytes bytes; no NUL terminator is required.
// Rejects truncated/overlong encodings, surrogate code points and values above
// U+10FFFF. Embedded U+0000 is permitted only when allow_nul is true.
// A null pointer is valid only for an empty input.
// Optional codepoint_count receives the count on success, or zero on failure.
bool CheckValidUTF8String(const char* text, uint32_t bytes,
                          bool allow_nul = true,
                          uint32_t* codepoint_count = nullptr);

inline bool CheckValidUTF8String(const char* str) {
  const auto* p_char = str;
  while (*p_char != '\0') {
    auto count = Utf8CharBytes(p_char);
    if (count == 0) return false;
    for (auto k = 1u; k < count; k++) {
      p_char++;
      if (!IsUtf8Char10x(p_char)) return false;
    }
    p_char++;
  }
  return true;
}
inline bool CheckIsLineBreakChar(const char* s) {
  return *s == '\n' || *s == '\r';
}
inline int CalcCharCount(const char* s, int len) {
  int count = 0;
  int idx = 0;
  while (idx < len) {
    if (IsUtf8CharStart(s + idx++)) count++;
  }
  return count;
}
[[maybe_unused]] static int CharPosToByte(const char* s, int len,
                                          int char_pos) {
  int char_count = 0;
  int offset = 0;
  for (; offset < len && char_count <= char_pos; offset++) {
    if (IsUtf8CharStart(s + offset)) char_count++;
  }
  return offset - 1;
}
[[maybe_unused]] static int ByteToCharPos(const char* s, int len,
                                          int byte_pos) {
  assert(byte_pos <= len && IsUtf8CharStart(s + byte_pos));
  int char_pos = 0;
  for (int idx = 0; idx < byte_pos; idx++) {
    if (IsUtf8CharStart(s + idx)) char_pos++;
  }
  return char_pos;
}
uint32_t U8CharToU32(const char* u8_char, uint32_t* char_len);

/**
 * Converts a single UTF-16 character (including surrogate pairs) to a UTF-32
 * code point.
 * @param u16_char     Pointer to the input UTF-16 buffer.
 * @param u16_char_len Pointer to the maximum number of char16_t units available
 * in the buffer.
 * @param char_code    Pointer to store the resulting UTF-32 Unicode code point.
 * @return             The number of char16_t units consumed (1 or 2). Returns 0
 * on error.
 */
inline uint32_t U16CharToU32(const char16_t* u16_char, uint32_t u16_char_len,
                             char32_t* char_code) {
  // 1. Basic validation: Ensure pointers are valid and buffer is not empty
  if (!u16_char || !u16_char_len || u16_char_len == 0 || !char_code) {
    return 0;
  }

  uint16_t w1 = u16_char[0];
  uint32_t max_buffer = u16_char_len;

  // 2. Check if the code unit is a High Surrogate (0xD800 - 0xDBFF)
  if (w1 >= 0xD800 && w1 <= 0xDBFF) {
    // Surrogate pairs require at least 2 units in the buffer
    if (max_buffer >= 2) {
      uint16_t w2 = u16_char[1];

      // 3. Verify that the second unit is a Low Surrogate (0xDC00 - 0xDFFF)
      if (w2 >= 0xDC00 && w2 <= 0xDFFF) {
        // Calculate the supplementary plane code point
        // Formula: ((High - 0xD800) << 10) + (Low - 0xDC00) + 0x10000
        *char_code =
            (char32_t)(((w1 - 0xD800) << 10) | (w2 - 0xDC00)) + 0x10000;
        return 2;  // Consumed 2 units
      } else {
        // Error: High surrogate not followed by a low surrogate
        *char_code = 0xFFFD;  // Unicode replacement character
        return 1;
      }
    } else {
      // Error: Buffer too small for the required surrogate pair
      *char_code = 0xFFFD;
      return 1;
    }
  } else if (w1 >= 0xDC00 && w1 <= 0xDFFF) {
    // 4. Check for an isolated Low Surrogate (Invalid as a starting unit)
    *char_code = 0xFFFD;
    return 1;
  } else {
    // 5. Normal character in the Basic Multilingual Plane (BMP)
    *char_code = static_cast<char32_t>(w1);
    return 1;  // Consumed 1 unit
  }
}
inline uint32_t U32Strlen(const char32_t* str) {
  const auto* s = str;
  while (*s) ++s;
  return static_cast<uint32_t>(s - str);
}

inline bool IsInUtf16BMP(char16_t c) { return (c & 0xF800U) != 0xD800; }
inline bool IsLeadSurrogate(uint16_t c) { return ((c) & 0xfffffc00) == 0xd800; }
inline bool IsTrailSurrogate(uint16_t c) {
  return ((c) & 0xfffffc00) == 0xdc00;
}
inline bool IsSurrogate(uint16_t c) { return ((c) & 0xfffff800) == 0xd800; }
inline bool StringEqual(const char* str1, uint32_t len1, const char* str2,
                        uint32_t len2) {
  return len1 == len2 && (strncmp(str1, str2, len1) == 0);
}
inline bool StringEqual(const char* str1, const char* str2) {
  return StringEqual(str1, static_cast<uint32_t>(strlen(str1)), str2,
                     static_cast<uint32_t>(strlen(str2)));
}
inline bool StringEqual(const char* str1, uint32_t len1, const char* str2) {
  return StringEqual(str1, len1, str2, static_cast<uint32_t>(strlen(str2)));
}
inline bool U32StringEqual(const char32_t* str1, uint32_t len1,
                           const char32_t* str2, uint32_t len2) {
  return len1 == len2 && (memcmp(str1, str2, len1 * 4) == 0);
}
inline bool U32StringEqual(const char32_t* str1, const char32_t* str2) {
  return U32StringEqual(str1, U32Strlen(str1), str2, U32Strlen(str2));
}
inline bool U32StringEqual(const char32_t* str1, uint32_t len1,
                           const char32_t* str2) {
  return U32StringEqual(str1, len1, str2, U32Strlen(str2));
}
std::u32string U8StringToU32(const char* u8str, uint32_t length);
std::u32string U16StringToU32(const char16_t* u16str, uint32_t length);
std::u16string U32StringToU16(const char32_t* u32str, uint32_t length);
std::string U32StringToU8(const char32_t* u32str, uint32_t length);
inline std::u16string U32StringToU16(const std::u32string& u32str) {
  return U32StringToU16(u32str.data(), static_cast<uint32_t>(u32str.length()));
}
inline std::string U32StringToU8(const std::u32string& u32str) {
  return U32StringToU8(u32str.data(), static_cast<uint32_t>(u32str.length()));
}
inline std::u16string U8StringToU16(const char* u8str, uint32_t length) {
  return U32StringToU16(U8StringToU32(u8str, length));
}
inline std::string U16StringToU8(const char16_t* u16str, uint32_t length) {
  return U32StringToU8(U16StringToU32(u16str, length));
}
inline std::u16string U8StringToU16(const std::string& u8str) {
  return U8StringToU16(u8str.data(), static_cast<uint32_t>(u8str.length()));
}
inline std::u32string U8StringToU32(const std::string& u8str) {
  return U8StringToU32(u8str.data(), static_cast<uint32_t>(u8str.length()));
}
inline std::string U16StringToU8(const std::u16string& u16str) {
  return U16StringToU8(u16str.data(), static_cast<uint32_t>(u16str.length()));
}
inline std::u32string U16StringToU32(const std::u16string& u16str) {
  return U16StringToU32(u16str.data(), static_cast<uint32_t>(u16str.length()));
}
uint32_t U32IndexToU16(const char32_t* content, uint32_t length,
                       uint32_t index);

// Unicode properties and property combinations used by text layout.
struct UnicodeProperties {
  enum Flag : uint32_t {
    kEmoji = 1u << 0,
    kEmojiPresentation = 1u << 1,
    kVariationSelector = 1u << 2,
    kUnifiedIdeograph = 1u << 3,
    kTrimmableSpace = 1u << 4,
    kGeneralCategoryMark = 1u << 5,
    kCJKPunctuation = 1u << 6,
    kCJKCompatibilityIdeograph = 1u << 7,
    kScriptDevanagari = 1u << 8,
    kScriptArabic = 1u << 9,
    kScriptThai = 1u << 10,
    kScriptHangul = 1u << 11,
    kKana = 1u << 12,
    kGraphemeExtender = 1u << 13,
    kDevanagariConsonant = 1u << 14,
    kCJKSymbolsAndFullwidthForms = 1u << 15,
    kBlockBasicLatin = 1u << 16,
    // Word separator used for inter-word justification.
    kWordSeparator = 1u << 17,
    // Punctuation roles used by the simple line breaker.
    kLeftPunctuation = 1u << 18,
    kRightPunctuation = 1u << 19,
    kNeutralPunctuation = 1u << 20,
  };

  uint32_t bits = 0;
  bool Has(uint32_t mask) const;

  bool IsGraphemeExtender() const;
  bool IsCJKCompatibilityIdeograph() const;
  bool IsCJKIdeograph() const;
  bool IsCJKSymbolsAndFullwidthForms() const;
  bool IsKana() const;
  bool IsCJK() const;
  bool IsCJKPunctuation() const;
  // Layout trims breakable whitespace and ZERO WIDTH SPACE.
  bool IsSpaceChar() const;
};

UnicodeProperties GetUnicodeProperties(uint32_t codepoint);
UnicodeProperties GetUnicodePropertiesAt(const UnicodeProperties* cached,
                                         uint32_t index, uint32_t codepoint);

bool IsVariationSelector(uint32_t codepoint);
bool IsGraphemeExtender(uint32_t codepoint);
bool IsCombiningMark(uint32_t codepoint);
bool IsEmojiModifier(uint32_t codepoint);
bool IsEmojiRegionalIndicator(uint32_t codepoint);
bool IsEmojiKeycapBase(uint32_t codepoint);
bool IsCombiningEnclosingKeycap(uint32_t codepoint);
bool IsEmojiTagCharacter(uint32_t codepoint);
bool IsZeroWidthJoiner(uint32_t codepoint);
bool IsZeroWidthNonJoiner(uint32_t codepoint);
bool IsEmojiCodepoint(uint32_t codepoint);
bool HasDefaultEmojiPresentation(uint32_t codepoint);
bool IsDevanagari(uint32_t codepoint);
bool IsDevanagariVirama(uint32_t codepoint);
bool IsDevanagariConsonant(uint32_t codepoint);
bool IsCJKUnifiedIdeographBMP(char32_t code);
bool IsCJKCompatibilityIdeographBMP(char32_t code);
bool IsCJKSupplementaryIdeograph(char32_t code);
bool IsCJKSymbolsAndFullwidthForms(char32_t code);
bool IsKana(char32_t code);
bool IsHangul(char32_t code);
bool IsCJK(char32_t code);
bool IsCJKPunctuation(char32_t code);
bool IsSpaceChar(char32_t code);
inline bool IsNoneVisibleASCII(char32_t code) { return code < 32; }
}  // namespace base
}  // namespace ttoffice
// using U8String = ttoffice::U8String;
#endif  // SRC_TEXTLAYOUT_UTILS_U_8_STRING_H_
