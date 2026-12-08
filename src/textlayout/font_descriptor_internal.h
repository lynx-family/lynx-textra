// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_TEXTLAYOUT_FONT_DESCRIPTOR_INTERNAL_H_
#define SRC_TEXTLAYOUT_FONT_DESCRIPTOR_INTERNAL_H_
#include <memory>

#include "src/capi/textra_font_descriptor_internal.h"
#include "src/textlayout/macro.h"
namespace ttoffice {
namespace tttext {
using FontDescriptor = textra_font_descriptor_t;
using FontDescriptorRef = std::shared_ptr<const FontDescriptor>;
inline const FontDescriptor& DefaultFontDescriptor() {
  static const FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  return descriptor;
}
// Standard ownership for immutable C cache snapshots. Borrowing uses an
// aliasing shared_ptr with no control-block allocation and never changes the C
// lifetime.
inline FontDescriptorRef BorrowFontDescriptor(
    const FontDescriptor& descriptor) {
  return FontDescriptorRef(std::shared_ptr<void>{}, &descriptor);
}
inline FontDescriptorRef CloneFontDescriptor(const FontDescriptor& descriptor) {
  FontDescriptor* copy = nullptr;
  textra_font_descriptor_clone(&descriptor, &copy);
  return FontDescriptorRef(copy, [](const FontDescriptor* value) {
    textra_font_descriptor_destroy(const_cast<FontDescriptor*>(value));
  });
}
struct FontDescriptorHasher {
  size_t operator()(const FontDescriptorRef& descriptor) const {
    return static_cast<size_t>(textra_font_descriptor_hash(descriptor.get()));
  }
};
struct FontDescriptorEqual {
  bool operator()(const FontDescriptorRef& left,
                  const FontDescriptorRef& right) const {
    return textra_font_descriptor_equal(left.get(), right.get());
  }
};

}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_FONT_DESCRIPTOR_INTERNAL_H_
