// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#pragma once
#include <jni.h>

#include <list>
#include <mutex>
#include <unordered_map>

#include "src/ports/native/java/java_typeface.h"
#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
struct JavaFontManagerState {
  std::unique_ptr<ScopedGlobalRef> java_instance_;
  std::list<std::shared_ptr<JavaTypefaceState>> typeface_list_;
  std::mutex typeface_list_mutex_;
  std::unordered_map<FontDescriptorRef, std::shared_ptr<JavaTypefaceState>,
                     FontDescriptorHasher, FontDescriptorEqual>
      typeface_map_;
  std::mutex typeface_map_mutex_;
  std::shared_ptr<JavaTypefaceState> default_chinese_typeface_,
      default_supplementary_chinese_typeface_;
};
std::shared_ptr<JavaFontManagerState> MakeJavaFontManager();
FontManagerOwner WrapJavaFontManager(
    const std::shared_ptr<JavaFontManagerState>&);
std::shared_ptr<JavaFontManagerState> GetJavaFontManagerState(
    const textra_font_manager_t*);
inline std::shared_ptr<JavaTypefaceState>
JavaFontManagerGetDefaultChineseTypeface(JavaFontManagerState* p,
                                         bool supplementary) {
  return supplementary ? p->default_supplementary_chinese_typeface_
                       : p->default_chinese_typeface_;
}
jobject JavaFontManagerGetInstance(JavaFontManagerState* state);
void JavaFontManagerBindJavaHandler(JavaFontManagerState* state);
void JavaFontManagerBindDefaultFallbackMetrics(
    JavaFontManagerState* state, float ascent_ratio, float descent_ratio,
    float supplementary_ascent_ratio, float supplementary_descent_ratio);
int JavaFontManagercountFamilies(JavaFontManagerState* state);
TypefaceRef JavaFontManagermatchFamilyStyle(
    JavaFontManagerState* state, const char familyName[],
    const textra_font_style_t& font_style);
TypefaceRef JavaFontManagermatchFamilyStyleCharacter(
    JavaFontManagerState* state, const char familyName[],
    const textra_font_style_t&, const char* bcp47[], int bcp47Count,
    uint32_t character);
TypefaceRef JavaFontManagermakeFromFile(JavaFontManagerState* state,
                                        const char path[], int ttcIndex);
TypefaceRef JavaFontManagerlegacyMakeTypeface(JavaFontManagerState* state,
                                              const char familyName[],
                                              textra_font_style_t style);
void* JavaFontManagergetPlatformFontFromTypeface(JavaFontManagerState* state,
                                                 TypefaceRef typeface);
std::shared_ptr<JavaTypefaceState> JavaFontManagerCreateNativeTypeface(
    JavaFontManagerState* state);
std::shared_ptr<JavaTypefaceState> JavaFontManagermatchTypeface(
    JavaFontManagerState* state, const FontDescriptor& fd);
}  // namespace tttext
}  // namespace ttoffice
