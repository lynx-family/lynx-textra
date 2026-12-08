// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/utils/u_8_string.h"

#include "src/textlayout/macro.h"

#include <algorithm>

#include "src/textlayout/utils/log_util.h"

namespace ttoffice {
namespace base {

bool CheckValidUTF8String(const char* text, uint32_t bytes, bool allow_nul,
                          uint32_t* codepoint_count) {
  if (codepoint_count) *codepoint_count = 0;
  if (!text) return bytes == 0;
  uint32_t characters = 0;
  const auto* p = reinterpret_cast<const unsigned char*>(text);
  for (uint32_t i = 0; i < bytes;) {
    uint32_t cp = p[i++], count = 0, minimum = 0;
    ++characters;
    if (!cp && !allow_nul) return false;
    if (cp < 0x80) continue;
    if (cp >= 0xc2 && cp <= 0xdf) {
      cp &= 0x1f;
      count = 1;
      minimum = 0x80;
    } else if (cp >= 0xe0 && cp <= 0xef) {
      cp &= 0xf;
      count = 2;
      minimum = 0x800;
    } else if (cp >= 0xf0 && cp <= 0xf4) {
      cp &= 7;
      count = 3;
      minimum = 0x10000;
    } else {
      return false;
    }
    if (count > bytes - i) return false;
    while (count--) {
      auto c = p[i++];
      if ((c & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (c & 0x3f);
    }
    if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
      return false;
  }
  if (codepoint_count) *codepoint_count = characters;
  return true;
}
uint32_t U8CharToU32(const char* u8_char, uint32_t* char_len) {
  *char_len = 0;
  uint32_t cp = 0;
  uint8_t nxt = u8_char[(*char_len)++];
  if ((nxt & 0x80u) == 0) {
    cp = nxt & 0x7Fu;
    *char_len = 1;
  } else if ((nxt & 0xE0u) == 0xC0) {
    cp = (nxt & 0x1Fu);
    *char_len = 2;
  } else if ((nxt & 0xF0u) == 0xE0) {
    cp = nxt & 0x0Fu;
    *char_len = 3;
  } else if ((nxt & 0xF8u) == 0xF0) {
    cp = nxt & 0x07u;
    *char_len = 4;
  } else {
    cp = 0;
    return -1;
  }
  for (uint32_t j = 1; j < *char_len; ++j) {
    nxt = u8_char[j];
    if ((nxt & 0xC0u) != 0x80) {
      return -1;
    }
    cp <<= 6u;
    cp |= nxt & 0x3fu;
  }
  return cp;
}
bool IsValidUtf8Bytes(const unsigned char* p, int count) {
  for (int i = 0; i < count; ++i) {
    uint8_t c = p[++i];
    if ((c & 0xC0) != 0x80) {
      return false;
    }
  }
  return true;
}

std::u32string U8StringToU32(const char* u8str, uint32_t length) {
  std::u32string u32str;
  u32str.reserve((uint32_t)(length * 0.75f));
  uint32_t i = 0;

  while (i < length) {
    uint32_t utf32 = static_cast<unsigned char>(u8str[i]);
    int additionalBytes = 0;

    if ((utf32 & 0x80u) == 0) {
      // Single-byte UTF-8 character
      additionalBytes = 0;
    } else if ((utf32 & 0xE0u) == 0xC0) {
      // Two-byte UTF-8 character
      utf32 &= 0x1Fu;
      additionalBytes = 1;
    } else if ((utf32 & 0xF0u) == 0xE0) {
      // Three-byte UTF-8 character
      utf32 &= 0x0Fu;
      additionalBytes = 2;
    } else if ((utf32 & 0xF8u) == 0xF0) {
      // Four-byte UTF-8 character
      utf32 &= 0x07u;
      additionalBytes = 3;
    } else {
      LogUtil::E("Invalid UTF-8 encoding");
    }

    for (int j = 0; j < additionalBytes; ++j) {
      if (++i >= length) {
        LogUtil::E("Invalid UTF-8 encoding");
      }

      auto byte = static_cast<unsigned char>(u8str[i]);
      if ((byte & 0xC0u) != 0x80) {
        LogUtil::E("Invalid UTF-8 encoding");
      }

      utf32 = (utf32 << 6u) | (byte & 0x3Fu);
    }

    u32str.push_back(utf32);
    ++i;
  }

  return u32str;
}
std::u32string U16StringToU32(const char16_t* u16str, uint32_t length) {
  std::u32string u32str;
  u32str.reserve((uint32_t)(length * 0.75f));
  char32_t char32 = 0;

  uint32_t i = 0;
  while (i < length) {
    i += U16CharToU32(u16str + i, length - i, &char32);
    u32str.push_back(char32);
  }
  return u32str;
}
std::u16string U32StringToU16(const char32_t* u32str, uint32_t length) {
  std::u16string u16str;
  u16str.reserve(length * 2);

  for (uint32_t i = 0; i < length; ++i) {
    uint32_t utf32 = u32str[i];

    if (utf32 <= 0xD7FF || (utf32 >= 0xE000 && utf32 <= 0xFFFF)) {
      u16str.push_back(static_cast<char16_t>(utf32));
    } else if (utf32 >= 0x10000 && utf32 <= 0x10FFFF) {
      utf32 -= 0x10000;
      u16str.push_back(static_cast<char16_t>(0xD800 | ((utf32 >> 10) & 0x3FF)));
      u16str.push_back(static_cast<char16_t>(0xDC00 | (utf32 & 0x3FF)));
    } else {
      LogUtil::E("U32StringToU16 Invalid UTF-32 encoding");
    }
  }

  return u16str;
}
std::string U32StringToU8(const char32_t* u32str, uint32_t length) {
  std::string utf8;
  utf8.reserve(length * 3);

  for (uint32_t i = 0; i < length; ++i) {
    auto utf32 = u32str[i];

    if (utf32 <= 0x7F) {
      utf8.push_back(utf32);
    } else if (utf32 <= 0x7FF) {
      utf8.push_back(0xC0 | ((utf32 >> 6u) & 0x1Fu));
      utf8.push_back(0x80 | (utf32 & 0x3Fu));
    } else if (utf32 <= 0xFFFF) {
      utf8.push_back(0xE0 | ((utf32 >> 12u) & 0x0Fu));
      utf8.push_back(0x80 | ((utf32 >> 6u) & 0x3Fu));
      utf8.push_back(0x80 | (utf32 & 0x3Fu));
    } else if (utf32 <= 0x10FFFF) {
      utf8.push_back(0xF0 | ((utf32 >> 18u) & 0x07u));
      utf8.push_back(0x80 | ((utf32 >> 12u) & 0x3Fu));
      utf8.push_back(0x80 | ((utf32 >> 6u) & 0x3Fu));
      utf8.push_back(0x80 | (utf32 & 0x3Fu));
    } else {
      LogUtil::E("U32StringToU8 convert error");
    }
  }
  return utf8;
}
uint32_t U32IndexToU16(const char32_t* u32str, uint32_t length,
                       uint32_t index) {
  uint32_t ret = 0;
  for (uint32_t i = 0; i < std::min(length, index); ++i) {
    uint32_t utf32 = u32str[i];

    if (utf32 <= 0xD7FF || (utf32 >= 0xE000 && utf32 <= 0xFFFF)) {
      ret += 1;
    } else if (utf32 >= 0x10000 && utf32 <= 0x10FFFF) {
      ret += 2;
    } else {
      LogUtil::E("U32StringToU16 Invalid UTF-32 encoding");
    }
  }
  return ret;
}

bool IsCJKUnifiedIdeographBMP(char32_t code) {
  return (code >= 0x3400 && code <= 0x4DBF) ||
         (code >= 0x4E00 && code <= 0x9FFF);
}

bool IsCJKCompatibilityIdeographBMP(char32_t code) {
  return code >= 0xF900 && code <= 0xFAFF;
}

bool IsCJKSupplementaryIdeograph(char32_t code) {
  return (code >= 0x20000 && code <= 0x2A6DF) ||
         (code >= 0x2A700 && code <= 0x2EE5F) ||
         (code >= 0x2F800 && code <= 0x2FA1F) ||
         (code >= 0x30000 && code <= 0x3347F);
}

bool IsCJKSymbolsAndFullwidthForms(char32_t code) {
  return (code >= 0x3000 && code <= 0x303F) ||
         (code >= 0xFF01 && code <= 0xFF60) ||
         (code >= 0xFFE0 && code <= 0xFFE6);
}

bool IsKana(char32_t code) { return code >= 0x3040 && code <= 0x30FF; }

bool IsHangul(char32_t code) {
  return (code >= 0x1100 && code <= 0x11FF) ||
         (code >= 0x3130 && code <= 0x318F) ||
         (code >= 0xA960 && code <= 0xA97F) ||
         (code >= 0xAC00 && code <= 0xD7FF);
}

bool IsCJK(char32_t code) {
  return IsCJKUnifiedIdeographBMP(code) ||
         IsCJKCompatibilityIdeographBMP(code) ||
         IsCJKSupplementaryIdeograph(code) || IsKana(code) || IsHangul(code);
}

bool IsWordSeparator(char32_t code) {
  return code == 0x0020 || code == 0x00a0 || code == 0x1361 || code == 0x3000 ||
         code == 0x10100 || code == 0x10101 || code == 0x1039f ||
         code == 0x1091f;
}

bool IsCJKPunctuation(char32_t code) {
  if ((code >= 0x3001 && code <= 0x303f) ||
      (code >= 0xfe10 && code <= 0xfe1f) ||
      (code >= 0xfe30 && code <= 0xfe6f) ||
      (code >= 0xff01 && code <= 0xff0f) ||
      (code >= 0xff1a && code <= 0xff20) ||
      (code >= 0xff3b && code <= 0xff40) ||
      (code >= 0xff5b && code <= 0xff65)) {
    return true;
  }
  return false;
}

bool IsSpaceChar(char32_t code) {
  return code == ' ' || code == '\r' || code == '\n' || code == '\t' ||
         code == 0x2003 || code == 0x200b || code == 0x3000;
}
}  // namespace base
}  // namespace ttoffice
