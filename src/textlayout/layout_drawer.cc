// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/layout_drawer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "src/capi/textra_internal.h"
#include "src/capi/textra_paint_internal.h"

// #include "block_region.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/style/style.h"

#include "src/capi/textra_style_internal.h"
#include "src/textlayout/internal/line_range.h"
#include "src/textlayout/internal/run_range.h"
#include "src/textlayout/layout_measurer.h"
#include "src/textlayout/run/ghost_run.h"
#include "src/textlayout/run/object_run.h"
#include "src/textlayout/single_line_paragraph_impl.h"
#include "src/textlayout/style/style_manager.h"
#include "src/textlayout/text_line_impl.h"
#include "src/textlayout/utils/grapheme_utils.h"
#include "src/textlayout/utils/tt_rectf.h"

#if defined(TTTEXT_DEBUG)
// #define DRAW_AUXILIARY_LINE
#endif
namespace ttoffice {
namespace tttext {
namespace {
constexpr float kUnderlineDefaultStrokeWidth = 1.f;

void PrepareDrawingPaint(textra_paint_t* paint, const textra_font_t& font,
                         const textra_font_style_t& requested_style,
                         const textra_style_t& style) {
  paint->fake_bold |=
      TypefaceNeedsFakeBold(font.typeface, &requested_style) || style.bold;
  paint->fake_italic |=
      TypefaceNeedsFakeItalic(font.typeface, &requested_style) || style.italic;
}

template <typename ShapedText, typename GetCodepoint>
void GetGlyphPositions(const ShapedText& shaped, uint32_t glyph_start,
                       uint32_t glyph_count, bool rtl, float letter_spacing,
                       float pen_x, uint32_t char_count,
                       const GetCodepoint& get_codepoint, float* pos_x,
                       float* pos_y) {
  const bool apply_letter_spacing = !FloatsEqual(letter_spacing, 0.f);
  bool pending_letter_spacing = false;
  uint32_t spaced_cluster = 0;
  uint32_t spaced_char = 0;
  GraphemeRange cached_cluster{0, 0};
  bool has_cached_cluster = false;
  std::vector<uint32_t> rtl_cluster_starts;
  uint32_t rtl_char_base = 0;
  if (apply_letter_spacing && rtl && char_count > 0 && glyph_count > 0) {
    uint32_t min_char = char_count;
    uint32_t max_char = 0;
    for (uint32_t index = 0; index < glyph_count; ++index) {
      const auto char_pos = shaped.GlyphToChar(glyph_start + index);
      if (char_pos < char_count) {
        min_char = std::min(min_char, char_pos);
        max_char = std::max(max_char, char_pos);
      }
    }
    if (min_char <= max_char) {
      rtl_char_base = min_char;
      rtl_cluster_starts.resize(max_char - min_char + 1);
      auto cluster = FindGraphemeCluster(min_char, char_count, get_codepoint);
      while (cluster.start <= max_char) {
        const auto fill_end = std::min(cluster.end, max_char + 1);
        for (uint32_t pos = std::max(cluster.start, min_char); pos < fill_end;
             ++pos) {
          rtl_cluster_starts[pos - min_char] = cluster.start;
        }
        if (cluster.end >= char_count) {
          break;
        }
        cluster = {
            cluster.end,
            FindGraphemeClusterEnd(cluster.end, char_count, get_codepoint)};
      }
    }
  }
  for (uint32_t index = 0; index < glyph_count; ++index) {
    const auto glyph = glyph_start + (rtl ? glyph_count - index - 1 : index);
    const auto advance = shaped.Advances(glyph)[0];
    uint32_t char_pos = 0;
    uint32_t glyph_cluster = 0;
    if (apply_letter_spacing) {
      char_pos = shaped.GlyphToChar(glyph);
      if (char_count > 0 && char_pos < char_count) {
        if (rtl && char_pos >= rtl_char_base &&
            char_pos - rtl_char_base < rtl_cluster_starts.size()) {
          glyph_cluster = rtl_cluster_starts[char_pos - rtl_char_base];
        } else {
          if (!has_cached_cluster || char_pos < cached_cluster.start) {
            cached_cluster =
                FindGraphemeCluster(char_pos, char_count, get_codepoint);
            has_cached_cluster = true;
          } else {
            while (char_pos >= cached_cluster.end) {
              cached_cluster = {
                  cached_cluster.end,
                  FindGraphemeClusterEnd(cached_cluster.end, char_count,
                                         get_codepoint)};
            }
          }
          glyph_cluster = cached_cluster.start;
        }
      } else {
        glyph_cluster = char_pos;
      }
      if (pending_letter_spacing &&
          (glyph_cluster != spaced_cluster ||
           (FloatsLarger(advance, 0.f) && char_pos != spaced_char))) {
        pen_x += letter_spacing;
        pending_letter_spacing = false;
      }
    }
    pos_x[index] = pen_x + shaped.OffsetX(glyph) - std::min(advance, 0.f);
    pos_y[index] = shaped.Positions(glyph)[1];
    pen_x += std::max(advance, 0.f);
    if (apply_letter_spacing && FloatsLarger(advance, 0.f)) {
      pending_letter_spacing = true;
      spaced_cluster = glyph_cluster;
      spaced_char = char_pos;
    }
  }
}
}  // namespace

LayoutDrawer::LayoutDrawer(Canvas* canvas)
    : canvas_(canvas), listener_(LayoutDrawerListener::GetInstance()) {}
LayoutDrawer::~LayoutDrawer() = default;
void LayoutDrawer::DrawLayoutPage(LayoutRegion* layout_page) {
  if (!canvas_) return;
  for (auto& line : layout_page->line_lst_) {
    DrawTextLine(line.get(), 0, line->GetCharCount());
  }
#if defined(DRAW_AUXILIARY_LINE)
  auto width = layout_page->GetLayoutedWidth();
  auto height = layout_page->GetLayoutedHeight();
  textra_paint_t* raw_painter = nullptr;
  if (textra_canvas_create_paint(canvas_, &raw_painter) != TEXTRA_STATUS_OK)
    return;
  PaintOwner painter(raw_painter, textra_paint_destroy);
  textra_paint_set_stroke_color(painter.get(), TEXTRA_COLOR_BLACK);
  textra_paint_set_stroke_width(painter.get(), 3);
  if ((!textra_capi::operation || !textra_capi::operation->error) &&
      TEXTRA_CANVAS_CALLBACK(canvas_, draw_rect)) {
    textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_rect)(
        canvas_->native_canvas, 0, 0, width, height, painter.get()));
  }
#endif
}
bool LayoutDrawer::DrawSingleLine(const Paragraph& paragraph, float x,
                                  float y) {
  if (!canvas_) return false;
  if (paragraph.GetType() != ParagraphType::kSingleLine) return false;
  const auto& result = static_cast<const SingleLineParagraphImpl&>(paragraph);
  if (!result.shaped) return false;
  const auto& shaped = *result.shaped;
  const auto& style = result.style.GetImpl();
  const auto count = shaped.GlyphCount();
  // Scratch coordinates are never shared with the immutable result: Android
  // canvas helpers are allowed to modify them. Short lines allocate no arrays.
  constexpr uint32_t kInlineGlyphs = 64;
  std::array<uint16_t, kInlineGlyphs> short_glyphs;
  std::array<float, kInlineGlyphs * 2> short_positions;
  std::vector<uint16_t> long_glyphs;
  std::vector<float> long_positions;
  uint16_t* glyphs = short_glyphs.data();
  float* pos_x = short_positions.data();
  float* pos_y = pos_x + kInlineGlyphs;
  if (count > kInlineGlyphs) {
    long_glyphs.resize(count);
    long_positions.resize(static_cast<size_t>(count) * 2);
    glyphs = long_glyphs.data();
    pos_x = long_positions.data();
    pos_y = pos_x + count;
  }
  const float advance_x =
      FloatsLarger(result.skew_extra, 0.f) ? result.skew_extra : 0.f;
  for (uint32_t i = 0; i < count; ++i) {
    glyphs[i] = shaped.Glyphs(i);
  }
  GetGlyphPositions(
      shaped, 0, count, false, style.letter_spacing, advance_x,
      static_cast<uint32_t>(result.text.size()),
      [&result](uint32_t idx) { return static_cast<uint32_t>(result.text[idx]); },
      pos_x, pos_y);
  textra_status_t paint_status = TEXTRA_STATUS_OK;
  textra_paint_t* raw_painter = nullptr;
  paint_status = textra_canvas_create_paint(canvas_, &raw_painter);
  PaintOwner painter(raw_painter, textra_paint_destroy);
  if (paint_status != TEXTRA_STATUS_OK) return false;
  const auto& descriptor = style.shape_style->font_descriptor;
  if (!(descriptor.family_count == 0))
    textra_paint_set_font_family(
        painter.get(), descriptor.families[0].name,
        static_cast<uint32_t>(descriptor.families[0].length));
  textra_paint_set_fill_color(
      painter.get(), static_cast<textra_color_t>(style.foreground_color));
  if (style.foreground_gradient) {
    textra_paint_set_fill_gradient(painter.get(), style.foreground_gradient);
    textra_paint_set_fill_color(painter.get(), TEXTRA_COLOR_WHITE);
  }
  if (style.flags & Style::TextStrokeStyleFlag)
    textra_paint_set_stroke_color(
        painter.get(), static_cast<textra_color_t>(style.text_stroke));
  textra_paint_set_stroke_width(
      painter.get(), static_cast<uint16_t>(style.text_stroke >> 32) / 10.f);
  textra_paint_set_shadows(painter.get(), style.shadows, style.shadow_count);
  textra_paint_set_text_skew(painter.get(), style.text_skew);
  for (uint32_t start = 0; start < count;) {
    auto end = start + 1;
    const auto& font = shaped.Font(start);
    while (end < count &&
           (shaped.Font(end).get() == font.get() ||
            textra_font_equal(shaped.Font(end).get(), font.get())))
      ++end;
    const auto next = end;
    while (end > start && glyphs[end - 1] == 0) --end;
    if (end > start) {
      if ((!textra_capi::operation || !textra_capi::operation->error) &&
          TEXTRA_CANVAS_CALLBACK(canvas_, draw_glyphs)) {
        auto drawing_paint = *painter;
        if (style.foreground_paint) drawing_paint.host = style.foreground_paint;

        if (!font) {
          textra_capi::Fail(TEXTRA_STATUS_UNSUPPORTED);
        } else {
          PrepareDrawingPaint(&drawing_paint, *font,
                              style.shape_style->font_descriptor.font_style,
                              style);
          textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_glyphs)(
              canvas_->native_canvas, font.get(), end - start, glyphs + start,
              TEXTRA_WRITE_DIRECTION_LTR, x,
              y + result.baseline + style.baseline_offset, pos_x + start,
              pos_y + start, &drawing_paint));
        }
      }
    }
    start = next;
  }
  return true;
}

void LayoutDrawer::SetListener(LayoutDrawerListener* listener) {
  listener_ = listener;
}

void LayoutDrawer::DrawTextLine(TextLine* i_line, uint32_t char_start_in_line,
                                uint32_t char_end_in_line) {
  auto* line = TTDYNAMIC_CAST<TextLineImpl*>(i_line);

  auto line_start_in_para = line->GetStartCharPos();
  auto char_start_in_para = char_start_in_line + line_start_in_para;
  auto char_end_in_para = char_end_in_line + line_start_in_para;
  DrawLineBackground(line, char_start_in_para, char_end_in_para);
  bool not_ghost_content_drawed = false;
  for (auto& drawer_piece : line->drawer_list_) {
    TTASSERT(!drawer_piece->GetRun()->IsControlRun());
    if (drawer_piece->GetRun()->IsGhostRun()) {
      if (not_ghost_content_drawed || char_start_in_line == 0) {
        DrawDrawerPiece(line, drawer_piece.get(), 0,
                        drawer_piece->GetCharCount());
      }
    } else {
      auto piece_start = drawer_piece->GetStartCharPosInParagraph();
      auto piece_end = drawer_piece->GetEndCharPosInParagraph();
      auto draw_start = std::max(piece_start, char_start_in_para);
      auto draw_end = std::min(piece_end, char_end_in_para);
      if (draw_start >= draw_end) break;
      DrawDrawerPiece(line, drawer_piece.get(), draw_start - piece_start,
                      draw_end - piece_start);
      not_ghost_content_drawed = true;
      if (draw_end < piece_end) {
        break;
      }
    }
  }
  DrawLineDecoration(line, char_start_in_para, char_end_in_para);
#ifdef DRAW_AUXILIARY_LINE
  textra_paint_t* raw_painter = nullptr;
  if (textra_canvas_create_paint(canvas_, &raw_painter) != TEXTRA_STATUS_OK)
    return;
  PaintOwner painter(raw_painter, textra_paint_destroy);
  textra_paint_set_stroke_width(painter.get(), 2);
  textra_paint_set_stroke_color(painter.get(), TEXTRA_COLOR_BLUE);
  auto oy = line->GetLineTop();
  if ((!textra_capi::operation || !textra_capi::operation->error) &&
      TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)) {
    textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)(
        canvas_->native_canvas, 0, oy + line->GetContentTop(), 100,
        oy + line->GetContentTop(), painter.get()));
  }
  if ((!textra_capi::operation || !textra_capi::operation->error) &&
      TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)) {
    textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)(
        canvas_->native_canvas, 0, oy + line->GetContentBottom(), 100,
        oy + line->GetContentBottom(), painter.get()));
  }
#endif
}
/**
 * TODO
 * It should implement a special process if there are multiple line ranges in a
 * line.
 * @param line
 */
void LayoutDrawer::DrawLineBackground(TextLine* i_line,
                                      uint32_t char_start_in_para,
                                      uint32_t char_end_in_para) {
  auto* line = TTDYNAMIC_CAST<TextLineImpl*>(i_line);
  auto& paragraph = *line->GetParagraph();
  auto& style_manager = paragraph.style_manager_;
  auto start_char = char_start_in_para;
  StyleRange range;
  while (start_char < char_end_in_para) {
    style_manager->GetStyleRange(
        &range, start_char,
        Style::BackgroundColorFlag | Style::BackgroundPainterFlag);
    const auto& style = range.GetStyle().GetImpl();
    if ((style.background_color & 0xFF000000) != 0 ||
        style.background_painter != nullptr) {
      auto end_char = std::min(range.GetRange().GetEnd(), char_end_in_para);
      auto rects = line->GetCharRangeBounds(start_char, end_char, false);
      textra_paint_t* raw_default_painter = nullptr;
      if (textra_canvas_create_paint(canvas_, &raw_default_painter) !=
          TEXTRA_STATUS_OK)
        return;
      PaintOwner default_painter(raw_default_painter, textra_paint_destroy);
      auto painter = style.background_painter;
      if (painter == nullptr) {
        painter = default_painter.get();
        textra_paint_set_fill_color(
            painter, static_cast<textra_color_t>(style.background_color));
      }
      for (auto& rect : rects) {
        if ((!textra_capi::operation || !textra_capi::operation->error) &&
            TEXTRA_CANVAS_CALLBACK(canvas_, draw_rect)) {
          textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_rect)(
              canvas_->native_canvas, rect.GetLeft(), line->GetLineTop(),
              rect.GetRight(), line->GetLineBottom(), painter));
        }
      }
    }
    start_char = range.GetRange().GetEnd();
  }
}
void LayoutDrawer::DrawLineDecoration(TextLine* i_line,
                                      uint32_t char_start_in_para,
                                      uint32_t char_end_in_para) const {
  auto* line = TTDYNAMIC_CAST<TextLineImpl*>(i_line);
  auto& paragraph = *line->GetParagraph();
  auto& style_manager = paragraph.style_manager_;
  auto start_char = char_start_in_para;
  StyleRange range;
  float line_y = 0;
  std::vector<RectF> rects;
  while (start_char < char_end_in_para) {
    style_manager->GetStyleRange(&range, start_char, Style::DecorationFlag);
    auto end_char = std::min(range.GetRange().GetEnd(), char_end_in_para);
    const auto& decorate_style = range.GetStyle().GetImpl();
    if (static_cast<DecorationType>(decorate_style.decoration_type) !=
        DecorationType::kNone) {
      const auto& default_text_style =
          line->GetParagraph()->GetDefaultStyleImpl().GetImpl();
      rects = line->GetCharRangeBounds(start_char, end_char, false);
      switch (static_cast<DecorationType>(decorate_style.decoration_type)) {
        case DecorationType::kNone:
          TTASSERT(false);
          break;
        case DecorationType::kUnderLine: {
          // TODO(hfuttyh): Improve underline positioning by:
          // 1. Reading font's suggested position
          // 2. Allowing client to specify an offset
          constexpr float kDefaultUnderlineOffset = -2.f;
          line_y = line->GetLineBottom() + kDefaultUnderlineOffset;
          break;
        }
        case DecorationType::kOverline:
          break;
        case DecorationType::kLineThrough:
          line_y = (line->GetLineTop() + line->GetLineBottom()) / 2;
          break;
      }
      textra_paint_t* raw_painter = nullptr;
      if (textra_canvas_create_paint(canvas_, &raw_painter) != TEXTRA_STATUS_OK)
        return;
      PaintOwner painter(raw_painter, textra_paint_destroy);
      textra_paint_set_fill_color(painter.get(),
                                  decorate_style.decoration_color);
      textra_paint_set_stroke_color(painter.get(),
                                    decorate_style.decoration_color);
      textra_paint_set_cap(painter.get(),
                           static_cast<textra_paint_cap_t>(TEXTRA_PAINT_CAP_ROUND));
      auto stroke_width = painter->stroke_width;
      switch (static_cast<LineType>(decorate_style.decoration_style)) {
        case LineType::kSolid: {
          float draw_stroke_width =
              default_text_style.shape_style->text_size *
              default_text_style.shape_style->text_scale / 14.f *
              decorate_style.decoration_thickness_multiplier;
          textra_paint_set_stroke_width(painter.get(), draw_stroke_width);
          line_y -= draw_stroke_width / 2;
          break;
        }
        case LineType::kDashed: {
          float draw_stroke_width =
              kUnderlineDefaultStrokeWidth *
              decorate_style.decoration_thickness_multiplier;
          textra_paint_set_stroke_width(painter.get(), draw_stroke_width);
          line_y -= draw_stroke_width / 2;
          break;
        }
        default:
          break;
      }
      for (auto& rect : rects) {
        switch (static_cast<LineType>(decorate_style.decoration_style)) {
          case LineType::kSolid: {
            if ((!textra_capi::operation || !textra_capi::operation->error) &&
                TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)) {
              textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)(
                  canvas_->native_canvas, rect.GetLeft(), line_y,
                  rect.GetRight(), line_y, painter.get()));
            }
            break;
          }
          case LineType::kDashed: {
            const float dash_len = decorate_style.decoration_element_length;
            if (!std::isfinite(dash_len) || dash_len <= 0.f) {
              break;
            }
            float side_margin_limit = decorate_style.decoration_side_margin;
            if (!std::isfinite(side_margin_limit) || side_margin_limit < 0.f) {
              side_margin_limit = 0.f;
            }
            const float side_margin = std::clamp(
                ((rect.GetWidth() - dash_len) / 2), 0.f, side_margin_limit);
            const float total_len = rect.GetWidth() - 2 * side_margin;
            float gap_len = decorate_style.decoration_gap_length;
            if (!std::isfinite(gap_len) || gap_len < 0.f) {
              gap_len = 0.f;
            }
            int num_full_dashes = static_cast<int>(
                std::floor((total_len + gap_len) / (dash_len + gap_len)));
            const int num_dashes = std::max(num_full_dashes, 1);
            if (num_dashes > 1) {
              const int num_gaps = num_dashes - 1;
              gap_len = (total_len - dash_len * num_full_dashes) / num_gaps;
            }
            for (int i = 0; i < num_dashes; i++) {
              const float x_start =
                  rect.GetLeft() + side_margin + i * (dash_len + gap_len);
              const float x_end =
                  std::min(x_start + dash_len, rect.GetRight() - side_margin);
              if ((!textra_capi::operation || !textra_capi::operation->error) &&
                  TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)) {
                textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)(
                    canvas_->native_canvas, x_start, line_y, x_end, line_y,
                    painter.get()));
              }
            }
            break;
          }
          default:
            break;
        }
      }
      textra_paint_set_stroke_width(painter.get(), stroke_width);
    }
    start_char = range.GetRange().GetEnd();
  }
}
void LayoutDrawer::DrawDrawerPiece(const TextLine* line,
                                   const DrawerPiece* run_range,
                                   uint32_t char_start_in_piece,
                                   uint32_t char_end_in_piece) const {
  const auto* run = run_range->GetRun();
  const auto& metrics = run->GetMetrics();
  if (run->IsTextRun() || (run->IsGhostRun() && run->GetCharCount() > 0)) {
    if (run->shape_result_.GlyphCount() == 0) {
      return;
    }
    auto y_offset = run_range->GetYOffsetInLine();
    auto y = line->GetLineTop() + y_offset;
    RectF background_rect =
        RectF::MakeLTRB(run_range->GetXOffset() +
                            run_range->GetWidthInRange(0, char_start_in_piece),
                        line->GetLineTop(),
                        run_range->GetXOffset() +
                            run_range->GetWidthInRange(0, char_end_in_piece),
                        line->GetLineBottom());
    const auto& layout_style = run->GetLayoutStyle().GetImpl();
    const auto v_align = static_cast<CharacterVerticalAlignment>(
        layout_style.vertical_alignment);
    if (v_align == CharacterVerticalAlignment::kSubScript ||
        v_align == CharacterVerticalAlignment::kSuperScript) {
      background_rect.SetTop(y + metrics.GetMaxAscent());
      background_rect.SetBottom(y + metrics.GetMaxDescent());
    } else {
      background_rect.SetTop(line->GetLineTop());
      background_rect.SetBottom(line->GetLineBottom());
    }

    auto piece_start =
        run_range->GetStartCharPosInParagraph() - run->GetStartCharPos();
    auto piece_end =
        run_range->GetEndCharPosInParagraph() - run->GetStartCharPos();
    auto& result = run->shape_result_;
    auto glyph_start = result.CharToGlyph(piece_start);
    auto glyph_end = result.CharToGlyph(piece_end);
    auto glyph_count = glyph_end - glyph_start;
    std::vector<float> pos_x(glyph_count);
    std::vector<float> pos_y(glyph_count);
    const auto skew_extra_width = run->GetSkewExtraWidth();
    const float char_x_pos =
        FloatsLarger(skew_extra_width, 0.f) ? skew_extra_width : 0.f;
    const auto resolve_positions = [&](uint32_t char_count,
                                       const auto& get_codepoint) {
      GetGlyphPositions(result, glyph_start, glyph_count, run->IsRtl(),
                        layout_style.letter_spacing, char_x_pos,
                        char_count, get_codepoint, pos_x.data(), pos_y.data());
    };
    if (run->IsGhostRun()) {
      const auto content = run->GetGhostContent();
      resolve_positions(content.GetCharCount(), [&content](uint32_t idx) {
        return content.GetUnicode(idx);
      });
    } else if (const auto* paragraph = run->GetParagraph();
               paragraph != nullptr) {
      const auto content =
          paragraph->GetContent(run->GetStartCharPos(), run->GetCharCount());
      resolve_positions(content.GetCharCount(), [&content](uint32_t idx) {
        return content.GetUnicode(idx);
      });
    } else {
      resolve_positions(0, [](uint32_t) { return 0u; });
    }
    auto draw_glyph_offset =
        result.CharToGlyph(char_start_in_piece + piece_start) - glyph_start;
    DrawTextRun(
        run, piece_start + char_start_in_piece, piece_start + char_end_in_piece,
        run_range->GetXOffset() + run->GetPunctuationDrawOffset(), y,
        pos_x.data() + draw_glyph_offset, pos_y.data() + draw_glyph_offset,
        background_rect.ToArrayLTWH().data());
    background_rect.SetLeft(background_rect.GetRight());
    // TODO(hfuttyh) need to implement
    // if (run_range->GetHyphnateRun()) {
    //   const auto* hyphnate_run = run_range->GetHyphnateRun();
    //   background_rect.SetWidth(hyphnate_run->GetWidth(0, nullptr));
    //   DrawTextRun(hyphnate_run, 0, hyphnate_run->GetCharCount(),
    //               background_rect.GetLeft(), y, background_rect);
    // }
  }
  if (run->GetType() == RunType::kInlineObject) {
    auto y_offset = run_range->GetYOffsetInLine();
    auto y = line->GetLineTop() + y_offset;
    auto* delegate = run->GetRunDelegate();
    if (!(!textra_capi::operation || !textra_capi::operation->error)) return;
    if (!delegate || !delegate->callbacks.draw) {
      textra_capi::Fail(TEXTRA_STATUS_UNSUPPORTED);
      return;
    }
    auto* operation = textra_capi::operation;
    auto* previous = operation ? operation->delegate_canvas : nullptr;
    if (operation) operation->delegate_canvas = canvas_;
    auto status = delegate->callbacks.draw(delegate->userdata, canvas_,
                                           run_range->GetXOffset(),
                                           y + metrics.GetMaxAscent());
    if (operation) operation->delegate_canvas = previous;
    textra_capi::Fail(status);
  }
}
float LayoutDrawer::DrawTextRun(const BaseRun* run, uint32_t start_char_in_run,
                                uint32_t end_char_in_run, float x, float y,
                                float* pos_x, float* pos_y,
                                float* background_rect) const {
  auto piece_start = start_char_in_run;
  auto char_end_pos = end_char_in_run;
  const auto& layout_style = run->GetLayoutStyle().GetImpl();
  const auto* paragraph = run->GetParagraph();
  StyleManager* style_manager = nullptr;
  if (paragraph != nullptr) {
    style_manager = paragraph->style_manager_.get();
  }
  constexpr auto kDrawingStyleFlags =
      Style::ForegroundColorFlag | Style::ForegroundGradientFlag |
      Style::ForegroundPainterFlag | Style::HostForegroundPaintFlag |
      Style::BaselineOffsetFlag | Style::TextStrokeStyleFlag |
      Style::TextShadowListFlag | Style::TextSkewFlag | Style::BoldFlag |
      Style::ItalicFlag;
  while (piece_start < char_end_pos) {
    const textra_style_t* style = nullptr;
    textra_paint_t* raw_default_painter = nullptr;
    if (textra_canvas_create_paint(canvas_, &raw_default_painter) !=
        TEXTRA_STATUS_OK)
      return x;
    PaintOwner default_painter(raw_default_painter, textra_paint_destroy);
    textra_paint_t* painter = nullptr;
    auto piece_end = char_end_pos;
    std::optional<StyleRange> style_range;
    textra_style_t default_style;
    if (style_manager != nullptr && run->GetType() != RunType::kGhostRun) {
      const auto* defaults =
          style_manager->GetDefaultStyleIfUnstyled(kDrawingStyleFlags);
      if (defaults && !defaults->foreground_gradient &&
          !defaults->foreground_paint && !defaults->shadows &&
          !defaults->foreground_painter) {
        // Snapshot scalars across callbacks. Resource-bearing styles retain
        // the existing owned range snapshot below.
        default_style = *defaults;
        style = &default_style;
      } else {
        style_range.emplace();
        style_manager->GetStyleRange(&*style_range,
                                     run->GetStartCharPos() + piece_start,
                                     kDrawingStyleFlags);
        piece_end = std::min(char_end_pos, style_range->GetRange().GetEnd() -
                                               run->GetStartCharPos());
        style = &style_range->GetStyle().GetImpl();
      }
      painter = style->foreground_painter;
    } else {
      style = &layout_style;
    }
    if (painter == nullptr) {
      painter = default_painter.get();
      auto& fd = layout_style.shape_style->font_descriptor;
      if (!(fd.family_count == 0)) {
        textra_paint_set_font_family(
            painter, fd.families[0].name,
            static_cast<uint32_t>(fd.families[0].length));
      }
      textra_paint_set_fill_color(
          painter, static_cast<textra_color_t>(style->foreground_color));
      if ((style->flags & Style::ForegroundGradientFlag) &&
          style->foreground_gradient) {
        textra_paint_set_fill_gradient(painter, style->foreground_gradient);
        textra_paint_set_fill_color(painter, TEXTRA_COLOR_WHITE);
      }
      if (style->flags & Style::TextStrokeStyleFlag)
        textra_paint_set_stroke_color(
            painter, static_cast<textra_color_t>(style->text_stroke));
      else
        textra_paint_clear_stroke_color(painter);
      textra_paint_set_stroke_width(
          painter, static_cast<uint16_t>(style->text_stroke >> 32) / 10.f);
      if (style->shadow_count) {
        textra_paint_set_shadows(painter, style->shadows, style->shadow_count);
      }
    }
    textra_paint_set_text_skew(painter, style->text_skew);
    auto& result = run->shape_result_;
    auto glyph_start = result.CharToGlyph(piece_start);
    auto glyph_end = result.CharToGlyph(piece_end);
    auto glyph_count = glyph_end - glyph_start;
    if (glyph_start == glyph_end) {
      if (piece_start == piece_end) {
        piece_end++;
      }
    } else {
      const auto piece_y = y + style->baseline_offset;
      std::vector<uint16_t> glyphs(glyph_count);
      std::vector<const textra_font_t*> fonts(glyph_count);
      uint32_t prev_start = 0;
      uint32_t prev_glyph_id = run->IsRtl() ? glyph_count - 1 : 0;
      for (uint32_t k = 0; k < glyph_count; k++) {
        auto invert_glyph_id =
            glyph_start + (run->IsRtl() ? glyph_count - k - 1 : k);
        glyphs[k] = result.Glyphs(invert_glyph_id);
        fonts[k] = result.Font(invert_glyph_id).get();
        if (k > 0 && fonts[k] != fonts[k - 1] &&
            !textra_font_equal(fonts[k], fonts[k - 1])) {
          DrawGlyphsOrText(run, glyphs.data() + prev_start, k - prev_start,
                           result.Font(prev_glyph_id + glyph_start), x, piece_y,
                           pos_x + prev_start, pos_y + prev_start, painter,
                           *style);
          prev_start = k;
          prev_glyph_id = invert_glyph_id - glyph_start;
        }
      }
      DrawGlyphsOrText(run, glyphs.data() + prev_start,
                       glyph_count - prev_start,
                       result.Font(prev_glyph_id + glyph_start), x, piece_y,
                       pos_x + prev_start, pos_y + prev_start, painter, *style);
    }
    piece_start = piece_end;
    pos_x += glyph_count;
    pos_y += glyph_count;
  }
  return x;
}

void LayoutDrawer::DrawGlyphsOrText(const BaseRun* run, uint16_t* glyphs,
                                    uint32_t glyph_count, const FontRef& font,
                                    float ox, float oy, float* pos_x,
                                    float* pos_y, textra_paint_t* p,
                                    const textra_style_t& style) const {
  if (glyph_count == 0) return;
  while (glyph_count > 0 && glyphs[glyph_count - 1] == 0) glyph_count--;
  /* tricky rtl implemention */
  if ((!textra_capi::operation || !textra_capi::operation->error) &&
      TEXTRA_CANVAS_CALLBACK(canvas_, draw_glyphs)) {
    auto drawing_paint = *p;
    if (style.foreground_paint) drawing_paint.host = style.foreground_paint;

    if (!font) {
      textra_capi::Fail(TEXTRA_STATUS_UNSUPPORTED);
    } else {
      PrepareDrawingPaint(&drawing_paint, *font,
                          run->GetLayoutStyle()
                              .GetImpl()
                              .shape_style->font_descriptor.font_style,
                          style);
      textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_glyphs)(
          canvas_->native_canvas, font.get(), glyph_count, glyphs,
          run->IsRtl() ? TEXTRA_WRITE_DIRECTION_RTL
                       : TEXTRA_WRITE_DIRECTION_LTR,
          ox, oy, pos_x, pos_y, &drawing_paint));
    }
  }
#if defined(DRAW_AUXILIARY_LINE)
  textra_paint_t* raw_painter = nullptr;
  if (textra_canvas_create_paint(canvas_, &raw_painter) != TEXTRA_STATUS_OK)
    return;
  PaintOwner painter(raw_painter, textra_paint_destroy);
  textra_paint_set_stroke_color(painter.get(), TEXTRA_COLOR_RED);
  textra_paint_set_stroke_width(painter.get(), 1);
  if ((!textra_capi::operation || !textra_capi::operation->error) &&
      TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)) {
    textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_line)(
        canvas_->native_canvas, ox, oy, ox + pos_x[glyph_count - 1], oy,
        painter.get()));
  }
  textra_paint_set_stroke_color(painter.get(), TEXTRA_COLOR_BLUE);
  auto metrics = run->GetMetrics();
  if ((!textra_capi::operation || !textra_capi::operation->error) &&
      TEXTRA_CANVAS_CALLBACK(canvas_, draw_rect)) {
    textra_capi::Fail(TEXTRA_CANVAS_CALLBACK(canvas_, draw_rect)(
        canvas_->native_canvas, ox, oy + metrics.GetMaxAscent(),
        ox + pos_x[glyph_count - 1], oy + metrics.GetMaxDescent(),
        painter.get()));
  }
#endif
}
}  // namespace tttext
}  // namespace ttoffice
