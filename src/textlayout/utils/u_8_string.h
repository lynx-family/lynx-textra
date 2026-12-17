// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_UTILS_U_8_STRING_H_
#define SRC_TEXTLAYOUT_UTILS_U_8_STRING_H_

#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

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
static constexpr const char32_t* NeutralPunctuation() {
  return U"-_–+=/*@#·゠・^&|\\";
}
static constexpr std::u32string_view LeftPunctuation() {
  return U"(<[{\u00A1\u00BF\u0F3A\u0F3C\u169B"
         U"\u2018\u201A\u201C\u201E\u2045\u207D\u208D\u2308\u230A"
         U"\u2329\u2768\u276A\u276C\u276E\u2770\u2772\u2774\u27C5"
         U"\u27E6\u27E8\u27EA\u27EC\u27EE\u2983\u2985\u2987\u2989"
         U"\u298B\u298D\u298F\u2991\u2993\u2995\u2997\u29D8\u29DA"
         U"\u29FC\u2E18\u2E22\u2E24\u2E26\u2E28\u2E42\u2E55\u2E57"
         U"\u2E59\u2E5B\u3008\u300A\u300C\u300E\u3010\u3014\u3016"
         U"\u3018\u301A\u301D\uFD3F\uFE17\uFE35\uFE37\uFE39\uFE3B"
         U"\uFE3D\uFE3F\uFE41\uFE43\uFE47\uFE59\uFE5B\uFE5D\uFF08"
         U"\uFF3B\uFF5B\uFF5F\uFF62\U00013258\U00013259\U0001325A"
         U"\U00013286\U00013288\U00013379\U0001342F\U00013437"
         U"\U0001343C\U0001343E\U000145CE\U0001E95E\U0001E95F";
}
static constexpr std::u32string_view RightPunctuation() {
  return U"!\"%'),.:;>?]`}~\u0F3B\u0F3D\u169C"
         U"\u2019\u201D\u2026\u2046\u207E\u208E\u2309\u230B\u232A"
         U"\u2769\u276B\u276D\u276F\u2771\u2773\u2775\u27C6\u27E7"
         U"\u27E9\u27EB\u27ED\u27EF\u2984\u2986\u2988\u298A\u298C"
         U"\u298E\u2990\u2992\u2994\u2996\u2998\u29D9\u29DB\u29FD"
         U"\u2E23\u2E25\u2E27\u2E29\u2E56\u2E58\u2E5A\u2E5C\u3001"
         U"\u3002\u3009\u300B\u300D\u300F\u3011\u3015\u3017\u3019"
         U"\u301B\u301E\u301F\uFD3E\uFE10\uFE11\uFE12\uFE18\uFE36"
         U"\uFE38\uFE3A\uFE3C\uFE3E\uFE40\uFE42\uFE44\uFE48\uFE50"
         U"\uFE52\uFE5A\uFE5C\uFE5E\uFF01\uFF09\uFF0C\uFF0E\uFF1A"
         U"\uFF1B\uFF1F\uFF3D\uFF5D\uFF5E\uFF60\uFF61\uFF63\uFF64"
         U"\U0001325B\U0001325C\U0001325D\U00013282\U00013287"
         U"\U00013289\U0001337A\U0001337B\U00013438\U0001343D"
         U"\U0001343F\U000145CF";
}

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
bool IsCJKUnifiedIdeographBMP(char32_t code);
bool IsCJKCompatibilityIdeographBMP(char32_t code);
bool IsCJKSupplementaryIdeograph(char32_t code);
bool IsCJKSymbolsAndFullwidthForms(char32_t code);
bool IsKana(char32_t code);
bool IsHangul(char32_t code);
bool IsCJK(char32_t code);
bool IsWordSeparator(char32_t code);
bool IsCJKPunctuation(char32_t code);
bool IsSpaceChar(char32_t code);
inline bool IsNoneVisibleASCII(char32_t code) { return code < 32; }
}  // namespace base
}  // namespace ttoffice
// using U8String = ttoffice::U8String;
#endif  // SRC_TEXTLAYOUT_UTILS_U_8_STRING_H_
