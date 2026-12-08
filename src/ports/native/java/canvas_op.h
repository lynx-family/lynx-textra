// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_PORTS_NATIVE_JAVA_CANVAS_OP_H_
#define SRC_PORTS_NATIVE_JAVA_CANVAS_OP_H_

#include <cstdint>

namespace ttoffice {
namespace tttext {
// Wire opcodes shared with Android TTTextDefinition.CanvasOp. Preserve values.
enum class CanvasOp : uint8_t {
  kStartPaint = 0,
  kEndPaint,
  kSave,
  kRestore,
  kTranslate,
  kScale,
  kRotate,
  kSkew,
  kClipRect,
  kClear,
  kClearRect,
  kFillRect,
  kDrawColor,
  kDrawLine,
  kDrawRect,
  kDrawOval,
  kDrawCircle,
  kDrawArc,
  kDrawPath,
  kDrawArcTo,
  kDrawText,
  kDrawGlyphs,
  kDrawRunDelegate,
  kDrawImage,
  kDrawImageRect,
  kDrawBackgroundDelegate,
  kDrawBlockRegion,
  kDrawRoundRect,
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_NATIVE_JAVA_CANVAS_OP_H_
