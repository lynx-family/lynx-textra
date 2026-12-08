// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_LAYOUT_DRAWER_H_
#define SRC_TEXTLAYOUT_LAYOUT_DRAWER_H_
#include <textra/textra_color.h>
#include <textra/textra_paint.h>
#include <textra/textra_style.h>

#include <memory>

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_drawer_listener.h"
#include "src/textlayout/layout_page_listener.h"
#include "src/textlayout/macro.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/text_line.h"

namespace ttoffice {
namespace tttext {
using Canvas = textra_canvas_t;

class LayoutRegion;
class RunRange;
class BlockRegion;
class Border;
class TextAttachment;
class BaseRun;
class PointF;
using DrawerPiece = RunRange;
enum class RadiusDirection : uint8_t;
enum class ParagraphVerticalAlignment : uint8_t;
enum class BorderStyle : uint8_t;

/**
 * @brief Renders text layout results onto a canvas.
 *
 * Takes in a LayoutRegion containing layout results and converts them into
 * Canvas API calls. The LayoutDrawer logic is platform-independent,
 * while actual rendering is handled by platform C callbacks.
 *
 * It can render various content types, including:
 * - Glyphs positioned and styled correctly (font, color, etc.)
 * - Backgrounds and decorations (e.g. underline)
 */
class LayoutDrawer {
 public:
  LayoutDrawer() = delete;
  /**
   * @brief Constructs a LayoutDrawer with a backing canvas.
   *
   * Subsequent drawing commands will render to this canvas.
   *
   * @param canvas Borrowed callback state, kept alive through this drawer.
   */
  explicit LayoutDrawer(Canvas* canvas);
  ~LayoutDrawer();

 public:
  /**
   * @brief Renders an entire LayoutRegion to the backing canvas.
   *
   * @param layout_page The layout region to render.
   */
  void DrawLayoutPage(LayoutRegion* layout_page);

  // Draws an immutable single-line result with its layout-box top at (x, y).
  // Repeated calls, including at different origins, preserve the result.
  // Returns false without a successful, unmodified LayoutSingleLine result,
  // or if no canvas or painter is available.
  bool DrawSingleLine(const Paragraph& paragraph, float x, float y);

  /**
   * @brief Renders a specific character range within a text line to the backing
   * canvas.
   *
   * @param i_line The text line to render.
   * @param char_start_in_line The starting character index (inclusive).
   * @param char_end_in_line The ending character index (exclusive).
   */
  void DrawTextLine(TextLine* i_line, uint32_t char_start_in_line,
                    uint32_t char_end_in_line);

  void SetListener(LayoutDrawerListener* listener);

 private:
  void DrawLineBackground(TextLine* i_line, uint32_t char_start_in_para,
                          uint32_t char_end_in_para);
  void DrawLineDecoration(TextLine* i_line, uint32_t char_start_in_para,
                          uint32_t char_end_in_para) const;
  void DrawDrawerPiece(const TextLine* i_line, const DrawerPiece* run_range,
                       uint32_t char_start_in_piece,
                       uint32_t char_end_in_piece) const;
  float DrawTextRun(const BaseRun* run, uint32_t start_char_in_run,
                    uint32_t end_char_in_run, float x, float y, float* pos_x,
                    float* pos_y, float* background_rect) const;
  void DrawGlyphsOrText(const BaseRun* run, uint16_t* glyphs,
                        uint32_t glyph_count, const FontRef& font, float ox,
                        float oy, float* pos_x, float* pos_y, textra_paint_t* p,
                        const textra_style_t& style) const;
  uint32_t TTColorToPlainColor(ThemeCategory theme,
                               const textra_color_t& tt_color) {
    return listener_->FetchThemeColor(theme, tt_color);
  }

 private:
  // Borrowed only for inline delegates. Drawing invokes the C table directly.
  Canvas* canvas_;
  LayoutDrawerListener* listener_;
};
}  // namespace tttext
}  // namespace ttoffice

#endif  // SRC_TEXTLAYOUT_LAYOUT_DRAWER_H_
