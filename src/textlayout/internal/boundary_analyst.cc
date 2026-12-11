// Copyright 2023 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/internal/boundary_analyst.h"

#include "src/textlayout/macro.h"

#include <algorithm>
#include <memory>
#include <string>

#include "src/textlayout/style/style_manager.h"
#ifdef BOUNDARY_ANALYST_ICU
#include "src/textlayout/icu_wrapper.h"
#endif
namespace ttoffice {
namespace tttext {

enum class CharType {
  kNone,
  kWhiteSpace,
  kCJK,
  kLeftPunctuation,
  kNeutralPunctuation,
  kRightPunctuation
};
class SimpleBreak {
 public:
  static std::unique_ptr<CharType[]> ClassifyCharacters(
      const char32_t* u32_content, uint32_t char_count) {
    auto char_type = std::make_unique<CharType[]>(char_count);
    for (auto k = 0u; k < char_count; ++k) {
      char_type[k] = GetCharType(u32_content[k]);
    }
    return char_type;
  }

  static void SimpleBoundaryBreak(const CharType* char_type,
                                  uint32_t char_count, BoundaryType* boundary,
                                  LineBreakStrategy line_break_strategy) {
    for (auto k = 0u; k < char_count; k++) {
      const auto type = char_type[k];
      if (type == CharType::kNone) {
        if (k < char_count - 1 && char_type[k + 1] == CharType::kNone) {
          // avoid break between normal character
          boundary[k] = BoundaryType::kGraphme;
        } else {
          // word
          boundary[k] = BoundaryType::kWord;
        }
      } else if (type == CharType::kCJK) {
        boundary[k] = BoundaryType::kLineBreakable;
        if (k > 0 && char_type[k - 1] == CharType::kNone) {
          boundary[k - 1] = BoundaryType::kLineBreakable;
        }
      } else if (type == CharType::kWhiteSpace) {
        boundary[k] = BoundaryType::kLineBreakable;
        if (k > 0 && boundary[k - 1] == BoundaryType::kLineBreakable &&
            char_type[k - 1] != CharType::kWhiteSpace) {
          boundary[k - 1] = BoundaryType::kWord;
        }
      }
      if (line_break_strategy & kAvoidBreakAroundPunctuation) {
        if (type == CharType::kNeutralPunctuation) {
          boundary[k] = BoundaryType::kLineBreakable;
        } else if (type == CharType::kLeftPunctuation) {
          // avoid break after left punctuation
          boundary[k] = BoundaryType::kWord;
        } else if (type == CharType::kRightPunctuation) {
          if (k > 0 && char_type[k - 1] != CharType::kWhiteSpace) {
            // avoid break before right punctuation
            boundary[k - 1] = BoundaryType::kWord;
          }
          boundary[k] = BoundaryType::kLineBreakable;
        }
      } else {
        boundary[k] = BoundaryType::kLineBreakable;
      }
    }
  }

  static void ApplyWordBreak(const char32_t* u32_content,
                             const CharType* char_type, uint32_t char_count,
                             BoundaryType* boundary,
                             const StyleManager& style_manager) {
    auto type = char_type ? char_type[0] : GetCharType(u32_content[0]);
    for (auto k = 0u; k + 1 < char_count; ++k) {
      const auto next_type =
          char_type ? char_type[k + 1] : GetCharType(u32_content[k + 1]);
      if (boundary[k] == BoundaryType::kLineBreakable &&
          (type == CharType::kNone || type == CharType::kCJK) &&
          (next_type == CharType::kNone || next_type == CharType::kCJK) &&
          style_manager.GetWordBreak(k) == WordBreakType::kKeepAll) {
        boundary[k] = BoundaryType::kWord;
      }
      type = next_type;
    }
  }

 private:
  static CharType GetCharType(char32_t ch32) {
    if (ch32 == 0) {
      return CharType::kWhiteSpace;
    }
    if (base::IsSpaceChar(ch32)) {
      return CharType::kWhiteSpace;
    }
    constexpr auto left_punctuation = base::LeftPunctuation();
    if (std::binary_search(left_punctuation.begin(), left_punctuation.end(),
                           ch32)) {
      return CharType::kLeftPunctuation;
    }
    if (StrFind(base::NeutralPunctuation(), ch32)) {
      return CharType::kNeutralPunctuation;
    }
    constexpr auto right_punctuation = base::RightPunctuation();
    if (std::binary_search(right_punctuation.begin(), right_punctuation.end(),
                           ch32)) {
      return CharType::kRightPunctuation;
    }
    if (base::IsCJK(ch32)) {
      return CharType::kCJK;
    }
    return CharType::kNone;
  }
  static bool StrFind(const char32_t* string, char32_t ch32) {
    while (*string != 0) {
      if (*string == ch32) {
        return true;
      }
      string++;
    }
    return false;
  }
};

BoundaryAnalyst::BoundaryAnalyst(const char32_t* u32_content,
                                 uint32_t char_count,
                                 LineBreakStrategy line_break_strategy,
                                 const StyleManager& style_manager) {
  // runs are left-closed right-open intervals, the last charpos of text is \0
  // character
  if (u32_content == nullptr || char_count == 0) {
    boundary_.resize(char_count, BoundaryType::kLineBreakable);
    return;
  }
#ifdef BOUNDARY_ANALYST_ICU
  boundary_.resize(char_count, BoundaryType::kNone);
  std::unique_ptr<CharType[]> char_type;
  auto& icu_wrapper = ICUWrapper::GetInstance();
  icu_wrapper.icu_boundary_breaker(u32_content, char_count, boundary_);
#else
  boundary_.resize(char_count);
  auto char_type = SimpleBreak::ClassifyCharacters(u32_content, char_count);
  SimpleBreak::SimpleBoundaryBreak(char_type.get(), char_count,
                                   boundary_.data(), line_break_strategy);
#endif
  if (char_count > 1 && style_manager.MayHaveKeepAll()) {
    // Reuse simple breaking's classification. ICU has no such buffer, so
    // classify its characters on demand without an additional allocation.
    SimpleBreak::ApplyWordBreak(u32_content, char_type.get(), char_count,
                                boundary_.data(), style_manager);
  }
}
uint32_t BoundaryAnalyst::FindNextBoundary(uint32_t start,
                                           BoundaryType type) const {
  for (auto k = start; k < boundary_.size(); ++k) {
    if (GetBoundaryType(k) >= type) return k + 1;
  }
  return static_cast<uint32_t>(boundary_.size());
}
uint32_t BoundaryAnalyst::FindPrevBoundary(uint32_t start,
                                           BoundaryType type) const {
  start = std::min(start, static_cast<uint32_t>(boundary_.size()));
  for (auto k = start; k > 0; --k) {
    if (GetBoundaryTypeBefore(k) >= type) return k;
  }
  return 0;
}
void BoundaryAnalyst::UpgradeBoundaryType(const Range& range,
                                          BoundaryType type) {
  TTASSERT(range.GetEnd() <= boundary_.size());
  for (auto k = range.GetStart(); k < range.GetEnd() && k < boundary_.size();
       k++) {
    if (boundary_[k] < type) boundary_[k] = type;
  }
}
}  // namespace tttext
}  // namespace ttoffice
