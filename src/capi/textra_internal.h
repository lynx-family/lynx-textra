// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_CAPI_TEXTRA_INTERNAL_H_
#define SRC_CAPI_TEXTRA_INTERNAL_H_
#include <textra/textra.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "src/capi/textra_gradient_internal.h"
#include "src/capi/textra_paragraph_style_internal.h"
#include "src/capi/textra_platform_internal.h"
#include "src/capi/textra_run_delegate_internal.h"
#include "src/capi/textra_struct_utils.h"
#include "src/capi/textra_style_internal.h"
#include "src/capi/textra_text_context_internal.h"
#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/style_attributes.h"
#include "src/textlayout/text_layout.h"

namespace textra_capi {
namespace tt = ttoffice::tttext;
struct RefCounted {
  std::atomic<uint32_t> references{1};
  virtual ~RefCounted() = default;
};
inline void Retain(RefCounted* p) {
  if (p) p->references.fetch_add(1, std::memory_order_relaxed);
}
inline void Release(RefCounted* p) {
  if (p && p->references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete p;
}
inline bool ValidStruct(const void* p) {
  return p && StructSize(p) >= sizeof(uint32_t);
}
// Preserve typed defaults while sharing the field bounds checks with C callers.
#define TEXTRA_READ(p, field, fallback)                                 \
  [&]() {                                                               \
    const auto* record = (p);                                           \
    auto value = (fallback);                                            \
    ReadField(record, StructSize(record),                               \
              offsetof(std::remove_pointer_t<decltype(record)>, field), \
              &value, sizeof(value));                                   \
    return value;                                                       \
  }()
#define TEXTRA_WRITE(p, field, expression)                               \
  do {                                                                   \
    auto* record = (p);                                                  \
    const auto value = (expression);                                     \
    WriteField(record,                                                   \
               offsetof(std::remove_pointer_t<decltype(record)>, field), \
               &value, sizeof(value));                                   \
  } while (false)
inline bool Bool(textra_bool_t b) { return b <= 1; }
inline bool Finite(float f) { return std::isfinite(f); }
inline bool Nonnegative(float f) { return Finite(f) && f >= 0; }
textra_status_t CopyString(const std::string& value, char* buffer,
                           uint32_t capacity, uint32_t* size);

struct Operation {
  textra_status_t error = TEXTRA_STATUS_OK;
  textra_canvas_t* delegate_canvas = nullptr;
  std::vector<const textra_layout_region_t*> drawing_regions;
};
extern thread_local Operation* operation;
struct OperationScope {
  Operation local;
  Operation* previous;
  OperationScope() : previous(operation) { operation = &local; }
  ~OperationScope() { operation = previous; }
};
inline void Fail(textra_status_t status) {
  if (operation && operation->error == TEXTRA_STATUS_OK)
    operation->error = status;
}
}  // namespace textra_capi

struct textra_text_layout {
  textra_capi::tt::FontmgrCollection fonts;
  std::unique_ptr<textra_capi::tt::TextLayout> impl;
  uint32_t backend = 0;
};
struct textra_paragraph : textra_capi::RefCounted {
  textra_text_layout* engine = nullptr;
  std::optional<textra_paragraph_indent_t> paragraph_style_indent;
  using TypefaceOwner =
      std::unique_ptr<textra_typeface_t, decltype(&textra_typeface_unref)>;
  TypefaceOwner first_typeface{nullptr, textra_typeface_unref};
  std::vector<TypefaceOwner> typefaces;
  std::vector<textra_capi::tt::RunDelegateRef> delegates;
  // Owned by the concrete handle, which embeds its core paragraph.
  textra_capi::tt::Paragraph* impl = nullptr;
  TextraFeatureFlags features{};
  bool valid_layout = false;
  bool has_text = false;
};
struct textra_layout_position {
  textra_paragraph* paragraph = nullptr;
  textra_text_layout* engine = nullptr;
  TextraFeatureFlags features;
  std::pair<uint32_t, uint32_t> position;
  uint32_t codepoint_offset = 0;
};
namespace textra_capi {
uint64_t NextRegionId();
class PageListener final : public tt::LayoutPageListener {
 public:
  textra_layout_region* owner;
  explicit PageListener(textra_layout_region* o) : owner(o) {}
  void OnLineLayouted(tt::LayoutRegion*, uint32_t, bool, float,
                      tt::LayoutResult*) override;
};
class Region final : public tt::LayoutRegion {
 public:
  textra_layout_region* owner;
  PageListener listener;
  float range_height_floor = 0;
  explicit Region(textra_layout_region* o);
  void Clear();
  std::vector<std::array<float, 2>> GetRangeList(float*, float, float,
                                                 float) override;
};
class DrawerListener final : public tt::LayoutDrawerListener {
 public:
  textra_layout_drawer* owner = nullptr;
  uint32_t FetchThemeColor(tt::ThemeCategory, const textra_color_t&) override;
};
}  // namespace textra_capi
struct textra_layout_region {
  uint64_t identity = textra_capi::NextRegionId();
  textra_layout_page_callbacks_t callbacks{};
  void* userdata = nullptr;
  bool adopted = false;
  float width = 0, height = 0, pitch = 0;
  uint32_t width_mode = 0, height_mode = 0;
  uint32_t max_lines = 0;
  mutable std::optional<textra_capi::Region> impl;
  ~textra_layout_region();
};
struct textra_layout_drawer {
  textra_canvas_t* canvas = nullptr;
  textra_layout_drawer_callbacks_t callbacks{};
  void* userdata = nullptr;
  bool adopted = false;
  textra_capi::DrawerListener listener;
  ~textra_layout_drawer();
};
namespace textra_capi {
textra_paragraph* GetParagraphHandle(tt::Paragraph* paragraph);
}  // namespace textra_capi
#endif  // SRC_CAPI_TEXTRA_INTERNAL_H_
