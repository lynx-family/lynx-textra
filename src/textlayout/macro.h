// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_MACRO_H_
#define SRC_TEXTLAYOUT_MACRO_H_

namespace ttoffice {
namespace tttext {}
}  // namespace ttoffice
namespace tttext = ttoffice::tttext;

#define TTDYNAMIC_CAST static_cast

#ifdef TTTEXT_DEBUG
#include <cassert>
#define TTASSERT(x) assert(x)
#else
#define TTASSERT(x)
#endif  // TTTEXT_DEBUG

#endif  // SRC_TEXTLAYOUT_MACRO_H_
