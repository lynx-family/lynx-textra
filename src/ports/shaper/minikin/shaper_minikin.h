// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef TEXTLAYOUT_FONT_MANAGER_MINIKIN_H
#define TEXTLAYOUT_FONT_MANAGER_MINIKIN_H

#include "src/textlayout/backend_resources.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "src/ports/shaper/minikin/lib/FamilyVariant.h"
#include "src/ports/shaper/minikin/lib/Font.h"
#include "src/ports/shaper/minikin/lib/FontCollection.h"
#include "src/ports/shaper/minikin/lib/FontFamily.h"
#include "src/ports/shaper/minikin/lib/FontStyle.h"
#include "src/ports/shaper/minikin/lib/LayoutPieces.h"
#include "src/ports/shaper/minikin/lib/LocaleList.h"
#include "src/ports/shaper/minikin/lib/MinikinFont.h"
#include "src/ports/shaper/minikin/lib/MinikinPaint.h"
#include "src/ports/shaper/minikin/lib/Range.h"
#include "src/textlayout/macro.h"
#include "src/textlayout/tt_shaper.h"

using namespace ttoffice;
// TODO: performance issues need to be optimized
class LayoutAppendFunctor {
 public:
  LayoutAppendFunctor() {}
  std::unique_ptr<minikin::LayoutPiece> layout_piece_;
  void operator()(const minikin::LayoutPiece& layoutPiece,
                  const minikin::MinikinPaint& /* paint */) {
    layout_piece_ = std::make_unique<minikin::LayoutPiece>(layoutPiece);
  }
};
class Shaper_Minikin : public TTShaper {
 public:
  Shaper_Minikin();
  ~Shaper_Minikin();

 public:
  const Typeface* GetFontById(uint32_t glyph_id) const override;
  void ProcessBidirection(const TTParagraph* paragraph) override;
  void PreProcessParagraph(const TTParagraph* paragraph) override;

 protected:
  TTFontInfo CreateFontInfo(FontIdType font_idx, float text_size) override;

 private:
  minikin::LayoutPiece LayoutPiece(const char* str, uint32_t length, bool dir,
                                   float size);

 protected:
  std::shared_ptr<TTFontManager> font_manager_;
  std::vector<const std::string> font_name_lst_ = {"serif"};
  //    {"Arial Unicode MS", "苹方-简", "Arial Hebrew", "Tahoma"};
  std::shared_ptr<minikin::FontCollection> font_collections_;
  std::unique_ptr<minikin::MinikinPaint> paint_;
};

#endif  // TEXTLAYOUT_FONT_MANAGER_MINIKIN_H
