// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_PORTS_NATIVE_JAVA_JAVA_TYPEFACE_H_
#define SRC_PORTS_NATIVE_JAVA_JAVA_TYPEFACE_H_
#include <jni.h>
#include <textra/i_typeface_helper.h>

#include <memory>

#include "src/ports/native/java/scoped_global_ref.h"
namespace ttoffice {
namespace tttext {
using tttext::GlyphID;
using tttext::Unichar;
class JavaTypeface final : public ITypefaceHelper {
 public:
  explicit JavaTypeface(uint32_t unique_id);
  ~JavaTypeface() override;

 public:
  void BindJavaHandler(JNIEnv* env, jobject handler, uint32_t unique_id,
                       float font_ascent_ratio, float font_descent_ratio);

 public:
  jobject GetInstance() const;
  float GetAscentRatio() const { return font_ascent_ratio_; }
  float GetDescentRatio() const { return font_descent_ratio_; }
  std::shared_ptr<JavaTypeface> CopyWithFallbackMetrics(
      float ascent_ratio, float descent_ratio) const;
  void SetStaticLayoutMetricsEnabled(bool enabled,
                                     bool floor_font_size = false) {
    round_font_metrics_ = enabled;
    floor_font_size_ = enabled && floor_font_size;
  }
  float GetHorizontalAdvance(GlyphID glyph_id, float font_size) const override;
  void GetHorizontalAdvances(GlyphID* glyph_ids, uint32_t count, float* widths,
                             float font_size) const override;
  void GetWidthBound(float* rect_f, GlyphID glyph_id,
                     float font_size) const override;
  void GetWidthBounds(float* rect_ltrb, GlyphID glyphs[], uint32_t glyph_count,
                      float font_size) override;
  const void* GetFontData() const override;
  size_t GetFontDataSize() const override;
  int GetFontIndex() const override;
  uint32_t GetUnitsPerEm() const override;
  void* GetNativeDrawFont(float) const override {
    return reinterpret_cast<void*>(static_cast<uintptr_t>(GetUniqueId()));
  }
  uint16_t UnicharToGlyph(Unichar codepoint,
                          uint32_t variationSelector = 0) const override;
  void UnicharsToGlyphs(const Unichar* unichars, uint32_t count,
                        GlyphID* glyphs) const override;

 protected:
  void OnCreateFontInfo(FontInfo* info, float font_size) const override;

 private:
  std::shared_ptr<ScopedGlobalRef> java_instance_;
  float font_ascent_ratio_ = 0;
  float font_descent_ratio_ = 0;
  bool round_font_metrics_ = false;
  bool floor_font_size_ = false;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_NATIVE_JAVA_JAVA_TYPEFACE_H_
