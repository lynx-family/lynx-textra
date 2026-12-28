// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_H_
#define PUBLIC_TEXTRA_TEXTRA_H_

#include <textra/textra_backend.h>
#include <textra/textra_canvas.h>
#include <textra/textra_color.h>
#include <textra/textra_common.h>
#include <textra/textra_font.h>
#include <textra/textra_font_descriptor.h>
#include <textra/textra_font_manager.h>
#include <textra/textra_gradient.h>
#include <textra/textra_layout_drawer.h>
#include <textra/textra_layout_page_listener.h>
#include <textra/textra_layout_region.h>
#include <textra/textra_paint.h>
#include <textra/textra_paragraph.h>
#include <textra/textra_paragraph_style.h>
#include <textra/textra_path.h>
#include <textra/textra_platform.h>
#include <textra/textra_run_delegate.h>
#include <textra/textra_style.h>
#include <textra/textra_text_context.h>
#include <textra/textra_text_layout.h>
#include <textra/textra_text_line.h>
#include <textra/textra_typeface.h>
#include <textra/textra_types.h>
#include <textra/textra_unicode.h>
#include <textra/textra_value.h>

/* C-only facade declarations. C++ users may include this header too; symbols
 * have C linkage. See textra_common.h for ABI and lifetime rules.
 * Typical order: create manager/collection -> configure styles/paragraph ->
 * create engine/context/region -> layout -> query/draw -> destroy resources.
 * Low-level ICU/shaper implementations remain internal. Host backends register
 * C callback tables and borrow textra_path_t records. Paint values use
 * create/destroy ownership.
 */

#endif  // PUBLIC_TEXTRA_TEXTRA_H_
