// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

//

#ifndef SRC_TEXTLAYOUT_UTILS_FLOAT_COMPARISON_H_
#define SRC_TEXTLAYOUT_UTILS_FLOAT_COMPARISON_H_

#include <cmath>

namespace ttoffice {
constexpr float Epsilon() { return 0.0001f; }

inline bool FloatsEqual(const float first, const float second) {
  // can not be a nan, but a inf.
  if (first == second) {
    return true;
  }
  return fabs(first - second) < Epsilon();
}

inline bool FloatsNotEqual(const float first, const float second) {
  return !FloatsEqual(first, second);
}

inline bool FloatsLarger(const float first, const float second) {
  if (first == second) {
    return false;
  }
  return first - second >= Epsilon();
}

inline bool FloatsLargerOrEqual(const float first, const float second) {
  return FloatsEqual(first, second) || FloatsLarger(first, second);
}

struct LineBreakerWithLittleRounding {
  explicit LineBreakerWithLittleRounding(float max_width)
      : lower_(max_width - 0.25f),
        max_width_(max_width),
        upper_(max_width + 0.25f) {}

  bool BreakLine(float width) const {
    if (width < lower_) {
      return false;
    }
    if (width > upper_) {
      return true;
    }
    if (!FloatsLarger(width, max_width_)) {
      return false;
    }
    const auto abs_width = std::fabs(width);
    float rounded_width = width;
    if (abs_width < 10000.f) {
      rounded_width = std::floor(width * 100.f + 0.5f) / 100.f;
    } else if (abs_width < 100000.f) {
      rounded_width = std::floor(width * 10.f + 0.5f) / 10.f;
    } else {
      rounded_width = std::floor(width + 0.5f);
    }
    return rounded_width > max_width_;
  }

  const float lower_;
  const float max_width_;
  const float upper_;
};
}  // namespace ttoffice

#endif  // SRC_TEXTLAYOUT_UTILS_FLOAT_COMPARISON_H_
