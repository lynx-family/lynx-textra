// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_TEXTLAYOUT_SHAPE_STYLE_H_
#define SRC_TEXTLAYOUT_SHAPE_STYLE_H_
#include <functional>
#include <utility>

#include "src/capi/textra_shape_style_internal.h"
#include "src/textlayout/font_descriptor_internal.h"

namespace ttoffice {
namespace tttext {
// Ownership only; shaping storage and copy-on-write are implemented in C.
class ShapeStyle {
 public:
  ShapeStyle() : data_(GetDefaultShapeStyle()) {}
  ShapeStyle(const FontDescriptor& descriptor, float size) : ShapeStyle() {
    if (SetShapeStyleFontDescriptor(&data_, &descriptor) == TEXTRA_STATUS_OK) {
      data_->text_size = size;
      data_->text_scale = 1;
      UpdateShapeStyleHash(data_);
    }
  }
  ShapeStyle(const ShapeStyle& other) : data_(other.data_) {
    RefShapeStyle(data_);
  }
  ShapeStyle(ShapeStyle&& other) noexcept : data_(other.data_) {
    other.data_ = GetDefaultShapeStyle();
  }
  ~ShapeStyle() { UnrefShapeStyle(data_); }
  ShapeStyle& operator=(const ShapeStyle& other) {
    Reset(other.data_);
    return *this;
  }
  ShapeStyle& operator=(ShapeStyle&& other) noexcept {
    if (this != &other) {
      UnrefShapeStyle(data_);
      data_ = other.data_;
      other.data_ = GetDefaultShapeStyle();
    }
    return *this;
  }
  void Reset(TextraShapeStyle* data) {
    if (data_ == data) return;
    RefShapeStyle(data);
    UnrefShapeStyle(data_);
    data_ = data;
  }
  const FontDescriptor& GetFontDescriptor() const {
    return data_->font_descriptor;
  }
  float GetFontSize() const { return data_->text_size * data_->text_scale; }
  void SetFontDescriptor(const FontDescriptor& descriptor) {
    SetShapeStyleFontDescriptor(&data_, &descriptor);
  }
  size_t GetHash() const { return static_cast<size_t>(data_->hash); }
  bool operator==(const ShapeStyle& other) const {
    return ShapeStylesEqual(data_, other.data_);
  }
  size_t operator()(const ShapeStyle& value) const { return value.GetHash(); }

 private:
  TextraShapeStyle* data_;
};
}  // namespace tttext
}  // namespace ttoffice
namespace std {
template <>
struct hash<ttoffice::tttext::ShapeStyle> {
  size_t operator()(const ttoffice::tttext::ShapeStyle& value) const noexcept {
    return value.GetHash();
  }
};
}  // namespace std
#endif  // SRC_TEXTLAYOUT_SHAPE_STYLE_H_
