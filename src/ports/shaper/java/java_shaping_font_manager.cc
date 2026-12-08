// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/ports/shaper/java/java_shaping_font_manager.h"

#include <algorithm>
#include <utility>

#include "src/ports/native/java/java_font_manager.h"
#include "src/ports/native/java/tttext_jni_proxy.h"

namespace ttoffice {
namespace tttext {
JavaShapingFontManager::JavaShapingFontManager(FontManager* manager)
    : font_manager_(manager), manager_(GetJavaFontManagerState(manager)) {}

jobject JavaShapingFontManager::GetInstance() const {
  return JavaFontManagerGetInstance(manager_.get());
}

JavaShapingFont JavaShapingFontManager::MatchFont(const FontDescriptor& fd,
                                                  float font_size, bool rounded,
                                                  uint32_t mask) {
  auto source_typeface = JavaFontManagermatchTypeface(manager_.get(), fd);
  if (!source_typeface) {
    return {};
  }
  auto* key = source_typeface.get();
  auto [iter, inserted] = entries_.try_emplace(key);
  auto& entry = iter->second;
  if (inserted) entry.base = source_typeface;
  if (!rounded) {
    JavaTypefaceSetStaticLayoutMetricsEnabled(source_typeface.get(), false);
    if (!entry.typeface) entry.typeface = WrapJavaTypeface(source_typeface);
    const auto font_key = MakeFontKey(entry.typeface.get(), font_size);
    if (!textra_font_equal(entry.font.get(), &font_key)) {
      entry.font =
          FontRef(GetManagedFont(font_manager_, &font_key), textra_font_unref);
    }
    return {entry.font, JavaTypefaceGetInstance(source_typeface.get())};
  }
  auto& variant = entry.rounded[mask & 3];
  if (!variant) {
    float ascent = JavaTypefaceGetAscentRatio(source_typeface.get()),
          descent = JavaTypefaceGetDescentRatio(source_typeface.get());
    auto fallback =
        JavaFontManagerGetDefaultChineseTypeface(manager_.get(), false);
    auto fallback_manager = manager_;
    if (!fallback) {
      // Legacy hosts may initialize fallback metrics on TTText's default
      // manager before supplying a separate source_typeface collection.
      fallback_manager = TTTextJNIProxy::GetInstance().GetDefaultFontManager();
      if (fallback_manager)
        fallback = JavaFontManagerGetDefaultChineseTypeface(
            fallback_manager.get(), false);
    }
    auto merge = [&](const std::shared_ptr<JavaTypefaceState>& face) {
      if (face) {
        ascent = std::min(ascent, JavaTypefaceGetAscentRatio(face.get()));
        descent = std::max(descent, JavaTypefaceGetDescentRatio(face.get()));
      }
    };
    if (mask & 1) merge(fallback);
    if ((mask & 2) && fallback_manager)
      merge(JavaFontManagerGetDefaultChineseTypeface(fallback_manager.get(),
                                                     true));
    auto copy = JavaTypefaceCopyWithFallbackMetrics(source_typeface.get(),
                                                    ascent, descent);
    JavaTypefaceSetStaticLayoutMetricsEnabled(copy.get(), true);
    variant = std::move(copy);
  }
  auto& typeface = entry.rounded_typefaces[mask & 3];
  if (!typeface) typeface = WrapJavaTypeface(variant);
  auto& font = entry.rounded_fonts[mask & 3];
  const auto font_key = MakeFontKey(typeface.get(), font_size);
  if (!textra_font_equal(font.get(), &font_key)) {
    font = FontRef(GetManagedFont(font_manager_, &font_key), textra_font_unref);
  }
  return {font, JavaTypefaceGetInstance(variant.get())};
}

std::unique_ptr<JavaShapingFontManager> JavaShapingFontManager::Create(
    const FontmgrCollection& fonts) {
  auto manager = fonts.GetDefaultFontManager();
  if (!manager) {
    return nullptr;
  }
  return std::make_unique<JavaShapingFontManager>(manager);
}
}  // namespace tttext
}  // namespace ttoffice
