// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

/**
 * @brief A centralized header to define enum classes used across text styles,
 * paragraph styles, and layout process.
 *
 * The defined enum classes include:
 * - Text styling (decoration types, colors, font attributes)
 * - Paragraph formatting (alignment, tab stops, line breaks)
 * - Layout process (run types, boundary types, overflow wrap)
 * - Directional properties (writing direction, alignment)
 */

#ifndef SRC_TEXTLAYOUT_LAYOUT_DEFINITION_H_
#define SRC_TEXTLAYOUT_LAYOUT_DEFINITION_H_

#include <textra/textra_types.h>

#include <cstdint>

#include "src/textlayout/macro.h"

namespace ttoffice {
namespace tttext {
using AttrType = uint32_t;
constexpr float LAYOUT_MAX_UNITS = TEXTRA_LAYOUT_MAX_EXTENT;
constexpr float LAYOUT_MIN_UNITS = -LAYOUT_MAX_UNITS;
constexpr float FAKE_ITALIC_SKEW = -0.25f;
enum AttributeType : AttrType {
  kLayoutAttrStart = 0,
  kFontDescriptor = kLayoutAttrStart,
  kTextSize,
  kTextScale,
  kVerticalAlignment,
  kWordSpacing,
  kLetterSpacing,
  kLayoutAttrEnd,
  kStyleManagerAttrStart = kLayoutAttrEnd,
  kForegroundColor = kStyleManagerAttrStart,
  kBackgroundColor,
  kDecorationColor,
  kDecorationType,
  kDecorationStyle,
  //  kDecorationMode,
  kDecorationThicknessMultiplier,
  kTextStrokeStyle,
  kBold,
  kItalic,
  kTextShadowList,
  kForegroundPainter,
  kBackgroundPainter,
  kWordBreak,
  kBaselineOffset,
  kTextSkew,
  kDecorationElementLength,
  kDecorationGapLength,
  kDecorationSideMargin,
  kForegroundGradient,
  kHostForegroundPaint,
  kStyleManagerAttrEnd,
  kMaxAttrType = kStyleManagerAttrEnd,
  kExtraAttrStart = 128,
  kExtraBaselineOffset
};

enum class LayoutResult : uint8_t {
  kNormal,
  kRelayoutPage,
  kRelayoutLine,
  kBreakPage,
  kBreakColumn,
  kBreakLine,
  kUnsupported,
};
enum class ParagraphHorizontalAlignment : uint8_t {
  kLeft,
  kCenter,
  kRight,
  kJustify,
  kDistributed,
  kStart,
  kEnd,
};
enum class ParagraphVerticalAlignment : uint8_t {
  kTop,
  kCenter,
  // kBaseline,
  kBottom
};
enum class CharacterVerticalAlignment : uint8_t {
  kTop,
  kTextTop,
  kSuperScript,
  kMiddle,
  kBaseLine,
  kSubScript,
  kTextBottom,
  kBottom,
};
enum class ScriptType : uint8_t { kNormal, kSuperScript, kSubScript };
enum class TabLeaderType : uint8_t {
  kNone,
  kDot,
  kHeavy,
  kHyphen,
  kMiddleDot,
  kUnderScore
};
enum class TabStopType : uint8_t {
  kClear,
  kStart,
  kBar,
  kCenter,
  kDecimal,
  kEnd,
  kNum
};
enum class RulerType : uint8_t { kAtLeast, kAuto, kExact };
enum class LineHeightTrim : uint8_t {
  kNone,
  kFirstLineTop,
  kLastLineBottom,
  kBoth,
};
enum class InlineVerticalAlignmentMode : uint8_t {
  kLegacy,
  kLineBox,
};
enum class LineBreakType : uint8_t {
  kNotDefined,
  kNoBreak,
  kAllowBreak,
  kBreakLine,
  kBreakColumn,
  kBreakPage,
};
enum class WordBreakType : uint8_t {
  kNormal,
  kBreakAll,
  kKeepAll,
};
enum class OverflowWrap : uint8_t { kNormal, kAnywhere, kBreakWord };
enum class RunType : uint8_t {
  kTextRun = 0,
  kGhostRun = 1,
  kSpaceRun = 2,
  kTabRun = 3,  // tab \t
  kPunctuationRun = 4,

  kInlineObject = 1 << 3,
  kFloatObject = kInlineObject + 1,
  kBlockStart = 1 << 4,
  kBlockEnd = kBlockStart + 1,
  kControlRun = 1 << 7,
  kCRRun = kControlRun + 2,    // \n
  kFFRun = kControlRun + 3,    // \f
  kLFRun = kControlRun + 4,    // \r
  kNLFRun = kControlRun + 5,   // \u2028
  kCRLFRun = kControlRun + 6,  // \r\n
};
enum class WriteDirection : uint8_t {
  kAuto = 0,
  kLTR = 1,
  kRTL = 2,
  kTTB = 3,
  kBTT = 4,
};
enum class LayoutMode : uint8_t { kIndefinite, kDefinite, kAtMost };
enum class ThemeCategory : uint8_t {
  kNormal = 0,
  kLink = 1,
  kBackground = 2,
  kBorder = 3,
  kFootnote = 4
};
enum class DecorationType : uint8_t {
  kNone = 0x0,
  kUnderLine = 0x1,
  kOverline = 0x2,
  kLineThrough = 0x4,
};
enum class DecorationMode { kGaps, kThrough };
enum class ColorType : uint8_t { kUndefined, kARGB, kTheme };
enum class LineType : uint8_t {
  kNone,
  kHidden,
  kSolid,
  kDotted,
  kDashed,
  kDouble,
  kInset,
  kOutset,
  kGroove,
  kRidge,
  kWavy
};
enum class FillType : uint8_t { kNone, kSolid };
enum class BoundaryType : uint8_t {
  kNone,
  kGraphme,
  kWord,
  kLineBreakable,
  kMustLineBreak,
  kParagraph
};
enum LineBreakStrategy : uint8_t {
  kAvoidBreakAroundPunctuation = 1,
  kLineBreakStrategyDefault = 0xff,
};
enum class PunctuationType : uint8_t { kNone, kOpen, kClose, kCenter };
enum class PunctuationCompressOption : uint8_t {
  kNone = 0,
  kAll = 1 << 0,
  kLineEdge = 1 << 1,
  kAdjacent = 1 << 2,
};
struct PunctuationCompressConfig {
  char32_t unicode{};
  PunctuationType type{PunctuationType::kNone};
  float default_compress_ratio{};
  float line_edge_compress_ratio{};
  float adjacent_compress_ratio{};
};
constexpr PunctuationCompressOption operator|(PunctuationCompressOption lhs,
                                              PunctuationCompressOption rhs) {
  return static_cast<PunctuationCompressOption>(static_cast<uint8_t>(lhs) |
                                                static_cast<uint8_t>(rhs));
}
enum FeatureOption : uint8_t {
  kLastLineCanOverflow,
  kSkipSpaceBeforeFirstLine,
  kTrimLineTailSpace,
  kHarmonyShaperForceUseLowAPI,
  kSystemFontAdjust,
  kDisableShapeCache,
  kAndroidMetricsRound,
};
enum class DominantBaseline : uint8_t {
  kAlphabetic,
  kTop,
  kMiddle,
  kBottom,
  kIdeographic,
  kHanging,
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_LAYOUT_DEFINITION_H_
