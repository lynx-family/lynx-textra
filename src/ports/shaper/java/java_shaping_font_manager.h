// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_PORTS_SHAPER_JAVA_JAVA_SHAPING_FONT_MANAGER_H_
#define SRC_PORTS_SHAPER_JAVA_JAVA_SHAPING_FONT_MANAGER_H_
#include <jni.h>

#include <array>
#include <memory>
#include <unordered_map>

#include "src/textlayout/fontmgr_collection.h"

namespace ttoffice {
namespace tttext {
struct JavaFontManagerState;
struct JavaTypefaceState;
struct JavaShapingFont {
  FontRef font;
  jobject instance = nullptr;  // Borrowed; retained by font/manager.
};
// Internal font-manager boundary shared by the original C++ and C adapters.
// Matching, immutable metrics variants and fallback policy belong here, not in
// the shaping loop. A JavaShaper and its manager require external
// serialization.
class JavaShapingFontManager final {
 public:
  explicit JavaShapingFontManager(FontManager* manager);
  static std::unique_ptr<JavaShapingFontManager> Create(
      const FontmgrCollection&);
  jobject GetInstance() const;
  // Chinese mask: bit 0 BMP, bit 1 supplementary; only used with metrics_round.
  JavaShapingFont MatchFont(const FontDescriptor&, float font_size,
                            bool metrics_round, uint32_t chinese_mask);

 private:
  struct Entry {
    std::shared_ptr<JavaTypefaceState> base;
    TypefaceRef typeface;
    // Reuse the control block as well as the C font for consecutive runs.
    FontRef font;
    std::array<std::shared_ptr<JavaTypefaceState>, 4> rounded{};
    std::array<TypefaceRef, 4> rounded_typefaces{};
    std::array<FontRef, 4> rounded_fonts{};
  };
  FontManager* font_manager_;  // Borrowed from the shaper's font collection.
  std::shared_ptr<JavaFontManagerState> manager_;
  // Each entry retains its key through base, including after manager updates.
  std::unordered_map<JavaTypefaceState*, Entry> entries_;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_SHAPER_JAVA_JAVA_SHAPING_FONT_MANAGER_H_
