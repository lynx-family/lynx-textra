// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_PORTS_SHAPER_SKSHAPER_SHAPER_SKSHAPER_H_
#define SRC_PORTS_SHAPER_SKSHAPER_SHAPER_SKSHAPER_H_

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"

#include <map>
#include <memory>
#include <string>

#include "src/ports/shaper/skshaper/one_line_shaper.h"
#include "src/textlayout/tt_shaper.h"
namespace ttoffice {
namespace tttext {

class OneLineShaper;

using TTFont = std::shared_ptr<Typeface>;

class ShaperSkShaper : public TTShaper {
 public:
  explicit ShaperSkShaper(FontmgrCollection& font_collections);
  ~ShaperSkShaper() override;
  static bool Preload();

 public:
  void SetContext(textra_text_context_t& context) override;
  void ProcessShapeStyleTransform(textra_style_t& style) override;
  void ProcessBidirection(const char32_t* text, uint32_t length,
                          WriteDirection write_direction, uint32_t* visual_map,
                          uint32_t* logical_map, uint8_t* dir_vec) override;
  void OnShapeText(const ShapeKey& key, ShapeResult* result) const override;

 protected:
  std::unique_ptr<OneLineShaper> shaper_;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_SHAPER_SKSHAPER_SHAPER_SKSHAPER_H_
