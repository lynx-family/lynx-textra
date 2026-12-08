// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef EXAMPLES_JSON_PARSER_JSON_PARSER_H_
#define EXAMPLES_JSON_PARSER_JSON_PARSER_H_

#include <textra/textra.h>

#include <memory>
#include <string>
#include <vector>

namespace ttoffice {
namespace tttext {

using JsonParagraph =
    std::unique_ptr<textra_paragraph_t, decltype(&textra_paragraph_destroy)>;
using JsonRegion = std::unique_ptr<textra_layout_region_t,
                                   decltype(&textra_layout_region_destroy)>;
using JsonContext = std::unique_ptr<textra_text_context_t,
                                    decltype(&textra_text_context_destroy)>;
using JsonLayout = std::unique_ptr<textra_text_layout_t,
                                   decltype(&textra_text_layout_destroy)>;

struct DebugSettings {
  bool draw_line_rectangle_ = false;
};

struct ModifyHAlignParams {
  int32_t region_index_{0};
  int32_t line_index_{0};
  textra_horizontal_alignment_t alignment_{TEXTRA_HORIZONTAL_ALIGNMENT_LEFT};
};

struct JsonDocumentContent {
  JsonLayout layout_{nullptr, textra_text_layout_destroy};
  std::vector<JsonParagraph> paragraphs_;
  std::vector<textra_layout_region_options_t> layout_regions_;
  JsonContext tttext_context_{nullptr, textra_text_context_destroy};
  std::vector<ModifyHAlignParams> modify_align_params_;
  DebugSettings debug_settings_;
};

/**
 * Parses a JSON string into TTText C++ objects. This enables easy creation of
 * examples and test cases using JSON files, without writing C++ code or
 * recompiling.
 *
 * See ./specification.json for details on how to write the input JSON file,
 * including allowed fields, types, values, and whether each field is required
 * or optional.
 *
 * Clients can use the parsed objects as needed, such as in demo apps or
 * exporting them as images.
 *
 * @param json_content JSON string content to parse.
 * @return TTText C++ objects parsed from the JSON string.
 */
std::unique_ptr<JsonDocumentContent> ParseJsonStringIntoTTTextObject(
    const std::string& json_content);

/**
 * Performs layout for a parsed JSON document content.
 *
 * This function uses the paragraphs, layout regions, and context information in
 * json_doc, together with the provided font collection and shaper type, to
 * layout all paragraphs and returns the final LayoutRegion object.
 *
 * If json_doc->layout_regions_ is empty, a default layout region will be
 * created. If the layout region's width_mode or height_mode is kAtMost, the
 * region size will be automatically adjusted to fit the content.
 *
 * @param json_doc The parsed JSON document content.
 * @param font_collection The font collection to use for layout.
 * @param shaper_type The type of shaper to use for layout.
 * @return The layout region after layout is complete.
 */
JsonRegion LayoutJsonDocument(JsonDocumentContent* json_doc,
                              const textra_text_layout_options_t& options);

}  // namespace tttext
}  // namespace ttoffice

#endif  // EXAMPLES_JSON_PARSER_JSON_PARSER_H_
