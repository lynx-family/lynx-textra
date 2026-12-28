// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "examples/json_parser/json_parser.h"

#include <cassert>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "rapidjson/document.h"
#include "rapidjson/error/en.h"
#include "rapidjson/rapidjson.h"

using namespace rapidjson;

namespace {
constexpr float kDefaultTextSize = 30.f;

using StyleOwner =
    std::unique_ptr<textra_style_t, decltype(&textra_style_destroy)>;
using ParagraphStyleOwner =
    std::unique_ptr<textra_paragraph_style_t,
                    decltype(&textra_paragraph_style_destroy)>;
void CheckStatus(textra_status_t status) {
  if (status != TEXTRA_STATUS_OK)
    throw std::runtime_error("Textra status: " + std::to_string(status));
}
StyleOwner GetDefaultStyle() {
  textra_style_t* style = nullptr;
  CheckStatus(textra_style_create(&style));
  StyleOwner owner(style, textra_style_destroy);
  CheckStatus(textra_style_set_text_size(style, kDefaultTextSize));
  return owner;
}
ParagraphStyleOwner GetDefaultParagraphStyle() {
  textra_paragraph_style_t* style = nullptr;
  CheckStatus(textra_paragraph_style_create(&style));
  ParagraphStyleOwner owner(style, textra_paragraph_style_destroy);
  auto defaults = GetDefaultStyle();
  CheckStatus(textra_paragraph_style_set_default_style(style, defaults.get()));
  return owner;
}
}  // namespace

// Check if a field exists in the JSON Value
bool HasOptionalField(const Value& data, const char* field_name) {
  return data.HasMember(field_name);
}

// Get a required field from JSON Value and convert it to the specified type
template <typename T>
T GetRequiredField(const Value& data, const char* field_name) {
  assert(data.HasMember(field_name) && "Required field not found");
  auto& field_value = data[field_name];
  if constexpr (std::is_same_v<T, bool>) {
    return field_value.GetBool();
  } else if constexpr (std::is_same_v<T, int>) {
    return field_value.GetInt();
  } else if constexpr (std::is_same_v<T, float>) {
    return field_value.GetFloat();
  } else if constexpr (std::is_same_v<T, double>) {
    return field_value.GetDouble();
  } else if constexpr (std::is_same_v<T, std::string>) {
    return field_value.GetString();
  } else if constexpr (std::is_same_v<T, Value::ConstObject>) {
    return field_value.GetObject();
  } else if constexpr (std::is_same_v<T, Value::ConstArray>) {
    return field_value.GetArray();
  }
  throw std::runtime_error("Unsupported type for field: " +
                           std::string(typeid(T).name()));
}

namespace ttoffice {
namespace tttext {
namespace {

// Parse JSON string into a Document object
Document ParseJsonContent(const std::string& content) {
  Document doc;
  ParseResult parse_result =
      doc.Parse<kParseCommentsFlag | kParseTrailingCommasFlag>(content.c_str());

  if (parse_result.IsError()) {
    throw std::runtime_error(
        "Unable to parse JSON: " +
        std::string(GetParseError_En(parse_result.Code())));
  }
  return doc;
}

// Convert ARGB hex string to uint32_t color value
uint32_t ParseArgbColor(const std::string& color_str) {
  // Remove the '#' prefix
  std::string hex = color_str;
  if (hex[0] == '#') {
    hex = hex.substr(1);
  }
  // Convert hex string to uint32_t
  return std::stoul(hex, nullptr, 16);
}

void ParseTextShadowList(const Value& style_data, StyleOwner& style) {
  if (!HasOptionalField(style_data, "text_shadow_list")) {
    return;
  }

  const auto& shadow_list_data = style_data["text_shadow_list"];
  if (!shadow_list_data.IsArray()) {
    return;
  }

  std::vector<textra_text_shadow_t> text_shadow_list;
  for (size_t i = 0; i < shadow_list_data.Size(); i++) {
    const auto& shadow_data = shadow_list_data[i];
    if (shadow_data.IsObject()) {
      textra_text_shadow_t shadow{};

      // Parse color
      auto color_str = GetRequiredField<std::string>(shadow_data, "color");
      shadow.argb = textra_color_t(ParseArgbColor(color_str));

      // Parse offset
      if (HasOptionalField(shadow_data, "offset")) {
        const auto& offset_data = shadow_data["offset"];
        if (offset_data.IsArray() && offset_data.Size() >= 2) {
          shadow.offset_x = offset_data[0].GetFloat();
          shadow.offset_y = offset_data[1].GetFloat();
        }
      }

      // Parse blur_radius
      shadow.blur_radius = GetRequiredField<double>(shadow_data, "blur_radius");

      text_shadow_list.push_back(shadow);
    }
  }
  CheckStatus(textra_style_set_text_shadows(
      style.get(), text_shadow_list.data(),
      static_cast<uint32_t>(text_shadow_list.size())));
}

// Parse JSON Value into Style object
void ParseFontDescriptor(const Value& style_data, textra_style_t* style) {
  if (HasOptionalField(style_data, "font_descriptor")) {
    const auto& font_descriptor_data = style_data["font_descriptor"];
    textra_font_descriptor_t* descriptor = nullptr;
    CheckStatus(textra_font_descriptor_create(&descriptor));
    std::unique_ptr<textra_font_descriptor_t,
                    decltype(&textra_font_descriptor_destroy)>
        font_descriptor(descriptor, textra_font_descriptor_destroy);

    // Parse font family list
    if (HasOptionalField(font_descriptor_data, "font_family_list")) {
      const auto& family_list =
          font_descriptor_data["font_family_list"].GetArray();
      for (const auto& family : family_list) {
        if (family.IsString()) {
          CheckStatus(textra_font_descriptor_add_family(
              font_descriptor.get(), family.GetString(),
              family.GetStringLength(), TEXTRA_TRUE));
        }
      }
    }

    // Parse font style
    if (HasOptionalField(font_descriptor_data, "font_style")) {
      const auto& font_style_data = font_descriptor_data["font_style"];

      // Parse weight
      auto font_weight = 400;
      if (HasOptionalField(font_style_data, "weight")) {
        auto weight = GetRequiredField<std::string>(font_style_data, "weight");
        if (weight == "kInvisible")
          font_weight = 0;
        else if (weight == "kThin")
          font_weight = 100;
        else if (weight == "kExtraLight")
          font_weight = 200;
        else if (weight == "kLight")
          font_weight = 300;
        else if (weight == "kNormal")
          font_weight = 400;
        else if (weight == "kMedium")
          font_weight = 500;
        else if (weight == "kSemiBold")
          font_weight = 600;
        else if (weight == "kBold")
          font_weight = 700;
        else if (weight == "kExtraBold")
          font_weight = 800;
        else if (weight == "kBlack")
          font_weight = 900;
        else if (weight == "kExtraBlack")
          font_weight = 1000;
        else
          throw std::runtime_error("Invalid font weight value: " + weight);
      }

      // Parse width
      auto font_width = 5;
      if (HasOptionalField(font_style_data, "width")) {
        auto width = GetRequiredField<std::string>(font_style_data, "width");
        if (width == "kUltraCondensed")
          font_width = 1;
        else if (width == "kExtraCondensed")
          font_width = 2;
        else if (width == "kCondensed")
          font_width = 3;
        else if (width == "kSemiCondensed")
          font_width = 4;
        else if (width == "kNormal")
          font_width = 5;
        else if (width == "kSemiExpanded")
          font_width = 6;
        else if (width == "kExpanded")
          font_width = 7;
        else if (width == "kExtraExpanded")
          font_width = 8;
        else if (width == "kUltraExpanded")
          font_width = 9;
        else
          throw std::runtime_error("Invalid font width value: " + width);
      }

      // Parse slant
      auto font_slant = 0;
      if (HasOptionalField(font_style_data, "slant")) {
        auto slant = GetRequiredField<std::string>(font_style_data, "slant");
        if (slant == "kUpright") {
          font_slant = 0;
        } else if (slant == "kItalic") {
          font_slant = 1;
        } else if (slant == "kOblique") {
          font_slant = 2;
        } else {
          throw std::runtime_error("Invalid font slant value: " + slant);
        }
      }

      textra_font_style_t font_style{
          font_weight, static_cast<uint32_t>(font_width),
          static_cast<textra_font_slant_t>(font_slant)};
      CheckStatus(textra_font_descriptor_set_font_style(font_descriptor.get(),
                                                        &font_style));
    }

    CheckStatus(textra_style_set_font_descriptor(style, font_descriptor.get()));
  }
}

StyleOwner ParseStyle(const Value& style_data) {
  if (!style_data.IsObject()) {
    throw std::runtime_error("Style data must be an object");
  }
  auto style = GetDefaultStyle();

  ParseFontDescriptor(style_data, style.get());

  // Parse TextSize
  if (HasOptionalField(style_data, "text_size")) {
    auto text_size = GetRequiredField<float>(style_data, "text_size");
    CheckStatus(textra_style_set_text_size(style.get(), text_size));
  }

  // Parse TextScale
  if (HasOptionalField(style_data, "text_scale")) {
    auto text_scale = GetRequiredField<float>(style_data, "text_scale");
    CheckStatus(textra_style_set_text_scale(style.get(), text_scale));
  }

  // Parse ForegroundColor
  if (HasOptionalField(style_data, "foreground_color")) {
    auto fg_color =
        GetRequiredField<std::string>(style_data, "foreground_color");
    CheckStatus(textra_style_set_foreground_color(
        style.get(), textra_color_t(ParseArgbColor(fg_color))));
  }

  // Parse BackgroundColor
  if (HasOptionalField(style_data, "background_color")) {
    auto bg_color =
        GetRequiredField<std::string>(style_data, "background_color");
    CheckStatus(textra_style_set_background_color(
        style.get(), textra_color_t(ParseArgbColor(bg_color))));
  }

  // Parse DecorationColor
  if (HasOptionalField(style_data, "decoration_color")) {
    auto decoration_color =
        GetRequiredField<std::string>(style_data, "decoration_color");
    CheckStatus(textra_style_set_decoration_color(
        style.get(), textra_color_t(ParseArgbColor(decoration_color))));
  }

  // Parse DecorationType
  if (HasOptionalField(style_data, "decoration_type")) {
    auto decoration_type =
        GetRequiredField<std::string>(style_data, "decoration_type");
    if (decoration_type == "kNone") {
      CheckStatus(textra_style_set_decoration_type(style.get(),
                                                   TEXTRA_DECORATION_NONE));
    } else if (decoration_type == "kUnderLine") {
      CheckStatus(textra_style_set_decoration_type(
          style.get(), TEXTRA_DECORATION_UNDERLINE));
    } else if (decoration_type == "kOverline") {
      CheckStatus(textra_style_set_decoration_type(style.get(),
                                                   TEXTRA_DECORATION_OVERLINE));
    } else if (decoration_type == "kLineThrough") {
      CheckStatus(textra_style_set_decoration_type(
          style.get(), TEXTRA_DECORATION_LINE_THROUGH));
    } else {
      throw std::runtime_error("Invalid decoration_type value: " +
                               decoration_type);
    }
  }

  // Parse DecorationStyle
  if (HasOptionalField(style_data, "decoration_style")) {
    auto decoration_style =
        GetRequiredField<std::string>(style_data, "decoration_style");
    if (decoration_style == "kSolid") {
      CheckStatus(textra_style_set_decoration_style(style.get(),
                                                    TEXTRA_LINE_STYLE_SOLID));
    } else if (decoration_style == "kDouble") {
      CheckStatus(textra_style_set_decoration_style(style.get(),
                                                    TEXTRA_LINE_STYLE_DOUBLE));
    } else if (decoration_style == "kDotted") {
      CheckStatus(textra_style_set_decoration_style(style.get(),
                                                    TEXTRA_LINE_STYLE_DOTTED));
    } else if (decoration_style == "kDashed") {
      CheckStatus(textra_style_set_decoration_style(style.get(),
                                                    TEXTRA_LINE_STYLE_DASHED));
    } else if (decoration_style == "kWavy") {
      CheckStatus(textra_style_set_decoration_style(style.get(),
                                                    TEXTRA_LINE_STYLE_WAVY));
    } else {
      throw std::runtime_error("Invalid decoration_style value: " +
                               decoration_style);
    }
  }

  // Parse DecorationThicknessMultiplier
  if (HasOptionalField(style_data, "decoration_thickness_multiplier")) {
    auto thickness =
        GetRequiredField<float>(style_data, "decoration_thickness_multiplier");
    CheckStatus(textra_style_set_decoration_thickness_multiplier(style.get(),
                                                                 thickness));
  }

  // Parse DecorationElementLength
  if (HasOptionalField(style_data, "decoration_element_length")) {
    auto element_length =
        GetRequiredField<float>(style_data, "decoration_element_length");
    CheckStatus(textra_style_set_decoration_element_length(style.get(),
                                                           element_length));
  }

  // Parse DecorationGapLength
  if (HasOptionalField(style_data, "decoration_gap_length")) {
    auto gap_length =
        GetRequiredField<float>(style_data, "decoration_gap_length");
    CheckStatus(
        textra_style_set_decoration_gap_length(style.get(), gap_length));
  }

  // Parse DecorationSideMargin
  if (HasOptionalField(style_data, "decoration_side_margin")) {
    auto side_margin =
        GetRequiredField<float>(style_data, "decoration_side_margin");
    CheckStatus(
        textra_style_set_decoration_side_margin(style.get(), side_margin));
  }

  // Parse Bold
  if (HasOptionalField(style_data, "bold")) {
    auto bold = GetRequiredField<bool>(style_data, "bold");
    CheckStatus(textra_style_set_bold(style.get(), bold));
  }

  // Parse Italic
  if (HasOptionalField(style_data, "italic")) {
    auto italic = GetRequiredField<bool>(style_data, "italic");
    CheckStatus(textra_style_set_italic(style.get(), italic));
  }

  // Parse VerticalAlignment
  if (HasOptionalField(style_data, "vertical_alignment")) {
    auto alignment =
        GetRequiredField<std::string>(style_data, "vertical_alignment");
    if (alignment == "kTop") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_TOP));
    } else if (alignment == "kTextTop") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_TEXT_TOP));
    } else if (alignment == "kMiddle") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_MIDDLE));
    } else if (alignment == "kBaseLine") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_BASELINE));
    } else if (alignment == "kBottom") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_BOTTOM));
    } else if (alignment == "kTextBottom") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_TEXT_BOTTOM));
    } else if (alignment == "kSuperScript") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_SUPER_SCRIPT));
    } else if (alignment == "kSubScript") {
      CheckStatus(textra_style_set_vertical_alignment(
          style.get(), TEXTRA_CHARACTER_ALIGNMENT_SUB_SCRIPT));
    } else {
      throw std::runtime_error("Invalid vertical_alignment value: " +
                               alignment);
    }
  }

  // Parse WordSpacing
  if (HasOptionalField(style_data, "word_spacing")) {
    auto spacing = GetRequiredField<float>(style_data, "word_spacing");
    CheckStatus(textra_style_set_word_spacing(style.get(), spacing));
  }

  // Parse LetterSpacing
  if (HasOptionalField(style_data, "letter_spacing")) {
    auto spacing = GetRequiredField<float>(style_data, "letter_spacing");
    CheckStatus(textra_style_set_letter_spacing(style.get(), spacing));
  }

  // Parse ForegroundPainter
  if (HasOptionalField(style_data, "foreground_painter")) {
    // NOTE: Not supported yet
  }

  // Parse BackgroundPainter
  if (HasOptionalField(style_data, "background_painter")) {
    // NOTE: Not supported yet
  }

  // Parse WordBreak
  if (HasOptionalField(style_data, "word_break")) {
    auto word_break = GetRequiredField<std::string>(style_data, "word_break");
    if (word_break == "kNormal") {
      CheckStatus(
          textra_style_set_word_break(style.get(), TEXTRA_WORD_BREAK_NORMAL));
    } else if (word_break == "kBreakAll") {
      CheckStatus(textra_style_set_word_break(style.get(),
                                              TEXTRA_WORD_BREAK_BREAK_ALL));
    } else if (word_break == "kKeepAll") {
      CheckStatus(
          textra_style_set_word_break(style.get(), TEXTRA_WORD_BREAK_KEEP_ALL));
    } else {
      throw std::runtime_error("Invalid word_break value: " + word_break);
    }
  }

  // Parse BaselineOffset
  if (HasOptionalField(style_data, "baseline_offset")) {
    auto offset = GetRequiredField<float>(style_data, "baseline_offset");
    CheckStatus(textra_style_set_baseline_offset(style.get(), offset));
  }

  ParseTextShadowList(style_data, style);

  return style;
}

// Parse JSON Value into ParagraphStyle object
void ParseParagraphAlignment(const Value& style_data,
                             textra_paragraph_style_t* para_style) {
  if (HasOptionalField(style_data, "horizontal_alignment")) {
    auto alignment =
        GetRequiredField<std::string>(style_data, "horizontal_alignment");
    if (alignment == "kLeft") {
      CheckStatus(textra_paragraph_style_set_horizontal_alignment(
          para_style, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT));
    } else if (alignment == "kCenter") {
      CheckStatus(textra_paragraph_style_set_horizontal_alignment(
          para_style, TEXTRA_HORIZONTAL_ALIGNMENT_CENTER));
    } else if (alignment == "kRight") {
      CheckStatus(textra_paragraph_style_set_horizontal_alignment(
          para_style, TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT));
    } else if (alignment == "kJustify") {
      CheckStatus(textra_paragraph_style_set_horizontal_alignment(
          para_style, TEXTRA_HORIZONTAL_ALIGNMENT_JUSTIFY));
    } else if (alignment == "kDistributed") {
      CheckStatus(textra_paragraph_style_set_horizontal_alignment(
          para_style, TEXTRA_HORIZONTAL_ALIGNMENT_DISTRIBUTED));
    } else {
      throw std::runtime_error("Invalid horizontal_alignment value: " +
                               alignment);
    }
  }
}

ParagraphStyleOwner ParseParagraphStyle(const Value& style_data) {
  if (!style_data.IsObject()) {
    throw std::runtime_error("Paragraph style data must be an object");
  }

  auto para_style = GetDefaultParagraphStyle();

  // Parse horizontal_alignment
  ParseParagraphAlignment(style_data, para_style.get());

  if (HasOptionalField(style_data, "max_justify_ratio")) {
    auto ratio = GetRequiredField<float>(style_data, "max_justify_ratio");
    if (textra_paragraph_style_set_float_property(
            para_style.get(), TEXTRA_PROPERTY_MAX_JUSTIFY_RATIO, ratio) !=
        TEXTRA_STATUS_OK) {
      throw std::runtime_error("max_justify_ratio must be between 0 and 1");
    }
  }

  // Parse vertical_alignment
  if (HasOptionalField(style_data, "vertical_alignment")) {
    auto alignment =
        GetRequiredField<std::string>(style_data, "vertical_alignment");
    if (alignment == "kTop") {
      CheckStatus(textra_paragraph_style_set_vertical_alignment(
          para_style.get(), TEXTRA_VERTICAL_ALIGNMENT_TOP));
    } else if (alignment == "kCenter") {
      CheckStatus(textra_paragraph_style_set_vertical_alignment(
          para_style.get(), TEXTRA_VERTICAL_ALIGNMENT_CENTER));
    } else if (alignment == "kBottom") {
      CheckStatus(textra_paragraph_style_set_vertical_alignment(
          para_style.get(), TEXTRA_VERTICAL_ALIGNMENT_BOTTOM));
    } else {
      throw std::runtime_error("Invalid vertical_alignment value: " +
                               alignment);
    }
  }

  if (HasOptionalField(style_data, "dominant_baseline")) {
    auto baseline =
        GetRequiredField<std::string>(style_data, "dominant_baseline");
    if (baseline == "kAlphabetic") {
      CheckStatus(textra_paragraph_style_set_dominant_baseline(
          para_style.get(), TEXTRA_DOMINANT_BASELINE_ALPHABETIC));
    } else if (baseline == "kTop") {
      CheckStatus(textra_paragraph_style_set_dominant_baseline(
          para_style.get(), TEXTRA_DOMINANT_BASELINE_TOP));
    } else if (baseline == "kMiddle") {
      CheckStatus(textra_paragraph_style_set_dominant_baseline(
          para_style.get(), TEXTRA_DOMINANT_BASELINE_MIDDLE));
    } else if (baseline == "kBottom") {
      CheckStatus(textra_paragraph_style_set_dominant_baseline(
          para_style.get(), TEXTRA_DOMINANT_BASELINE_BOTTOM));
    } else if (baseline == "kHanging") {
      CheckStatus(textra_paragraph_style_set_dominant_baseline(
          para_style.get(), TEXTRA_DOMINANT_BASELINE_HANGING));
    } else if (baseline == "kIdeographic") {
      CheckStatus(textra_paragraph_style_set_dominant_baseline(
          para_style.get(), TEXTRA_DOMINANT_BASELINE_IDEOGRAPHIC));
    } else {
      throw std::runtime_error("Invalid dominant_baseline value: " + baseline);
    }
  }

  // Parse default_style
  if (HasOptionalField(style_data, "default_style")) {
    auto default_style = ParseStyle(style_data["default_style"]);
    CheckStatus(textra_paragraph_style_set_default_style(para_style.get(),
                                                         default_style.get()));
  }

  // Parse indent
  if (HasOptionalField(style_data, "indent")) {
    const auto& indent_data = style_data["indent"];

    if (HasOptionalField(indent_data, "start")) {
      auto start = GetRequiredField<float>(indent_data, "start");
      CheckStatus(
          textra_paragraph_style_set_start_indent(para_style.get(), start));
    }

    if (HasOptionalField(indent_data, "start_chars")) {
      auto start_chars = GetRequiredField<int>(indent_data, "start_chars");
      CheckStatus(textra_paragraph_style_set_start_indent_in_chars(
          para_style.get(), start_chars));
    }

    if (HasOptionalField(indent_data, "end")) {
      auto end = GetRequiredField<float>(indent_data, "end");
      CheckStatus(textra_paragraph_style_set_end_indent(para_style.get(), end));
    }

    if (HasOptionalField(indent_data, "end_chars")) {
      auto end_chars = GetRequiredField<int>(indent_data, "end_chars");
      CheckStatus(textra_paragraph_style_set_end_indent_in_chars(
          para_style.get(), end_chars));
    }

    if (HasOptionalField(indent_data, "first_line")) {
      auto first_line = GetRequiredField<float>(indent_data, "first_line");
      CheckStatus(textra_paragraph_style_set_first_line_indent(para_style.get(),
                                                               first_line));
    }

    if (HasOptionalField(indent_data, "first_line_chars")) {
      auto first_line_chars =
          GetRequiredField<int>(indent_data, "first_line_chars");
      CheckStatus(textra_paragraph_style_set_first_line_indent_in_chars(
          para_style.get(), first_line_chars));
    }

    if (HasOptionalField(indent_data, "hanging")) {
      auto hanging = GetRequiredField<float>(indent_data, "hanging");
      CheckStatus(
          textra_paragraph_style_set_hanging_indent(para_style.get(), hanging));
    }

    if (HasOptionalField(indent_data, "hanging_chars")) {
      auto hanging_chars = GetRequiredField<int>(indent_data, "hanging_chars");
      CheckStatus(textra_paragraph_style_set_hanging_indent_in_chars(
          para_style.get(), hanging_chars));
    }
  }

  // Parse spacing
  if (HasOptionalField(style_data, "spacing")) {
    const auto& spacing_data = style_data["spacing"];

    if (HasOptionalField(spacing_data, "after_px")) {
      auto after_px = GetRequiredField<float>(spacing_data, "after_px");
      CheckStatus(
          textra_paragraph_style_set_spacing_after(para_style.get(), after_px));
    }

    if (HasOptionalField(spacing_data, "before_px")) {
      auto before_px = GetRequiredField<float>(spacing_data, "before_px");
      CheckStatus(textra_paragraph_style_set_spacing_before(para_style.get(),
                                                            before_px));
    }

    if (HasOptionalField(spacing_data, "line_px")) {
      auto line_px = GetRequiredField<float>(spacing_data, "line_px");
      if (HasOptionalField(spacing_data, "line_rule")) {
        auto line_rule =
            GetRequiredField<std::string>(spacing_data, "line_rule");
        if (line_rule == "kAuto") {
          CheckStatus(textra_paragraph_style_set_line_height_in_px(
              para_style.get(), line_px, TEXTRA_LINE_HEIGHT_RULE_AT_LEAST));
        } else if (line_rule == "kAtLeast") {
          CheckStatus(textra_paragraph_style_set_line_height_in_px_at_least(
              para_style.get(), line_px));
        } else if (line_rule == "kExact") {
          CheckStatus(textra_paragraph_style_set_line_height_in_px_exact(
              para_style.get(), line_px));
        } else {
          throw std::runtime_error("Invalid spacing.line_rule value: " +
                                   line_rule);
        }
      }
    } else if (HasOptionalField(spacing_data, "line_percent")) {
      auto line_percent = GetRequiredField<float>(spacing_data, "line_percent");
      CheckStatus(textra_paragraph_style_set_line_height_in_percent(
          para_style.get(), line_percent));
    }

    if (HasOptionalField(spacing_data, "line_space_before_px")) {
      auto line_space_before =
          GetRequiredField<float>(spacing_data, "line_space_before_px");
      CheckStatus(textra_paragraph_style_set_line_space_before(
          para_style.get(), line_space_before));
    }

    if (HasOptionalField(spacing_data, "line_space_after_px")) {
      auto line_space_after =
          GetRequiredField<float>(spacing_data, "line_space_after_px");
      CheckStatus(textra_paragraph_style_set_line_space_after(
          para_style.get(), line_space_after));
    }
  }

  // Parse write_direction
  if (HasOptionalField(style_data, "write_direction")) {
    auto direction =
        GetRequiredField<std::string>(style_data, "write_direction");
    if (direction == "kAuto") {
      CheckStatus(textra_paragraph_style_set_write_direction(
          para_style.get(), TEXTRA_WRITE_DIRECTION_AUTO));
    } else if (direction == "kLTR") {
      CheckStatus(textra_paragraph_style_set_write_direction(
          para_style.get(), TEXTRA_WRITE_DIRECTION_LTR));
    } else if (direction == "kRTL") {
      CheckStatus(textra_paragraph_style_set_write_direction(
          para_style.get(), TEXTRA_WRITE_DIRECTION_RTL));
    } else if (direction == "kTTB" || direction == "kBTT") {
      throw std::runtime_error("kBTT is currently not supported");
    } else {
      throw std::runtime_error("Invalid write_direction value: " + direction);
    }
  }

  // Parse ellipsis
  if (HasOptionalField(style_data, "ellipsis")) {
    auto ellipsis = GetRequiredField<std::string>(style_data, "ellipsis");
    CheckStatus(textra_paragraph_style_set_ellipsis(
        para_style.get(), ellipsis.data(),
        static_cast<uint32_t>(ellipsis.size())));
  }

  // Parse ellipsis_delegate
  if (HasOptionalField(style_data, "ellipsis_delegate")) {
    // TODO(hfuttyh): Implement ellipsis delegate parsing
  }

  // Parse max_lines
  if (HasOptionalField(style_data, "max_lines")) {
    auto max_lines = GetRequiredField<int>(style_data, "max_lines");
    CheckStatus(
        textra_paragraph_style_set_max_lines(para_style.get(), max_lines));
  }

  if (HasOptionalField(style_data, "line_height_trim")) {
    const auto trim =
        GetRequiredField<std::string>(style_data, "line_height_trim");
    if (trim == "kNone") {
      CheckStatus(textra_paragraph_style_set_line_height_trim(
          para_style.get(), TEXTRA_LINE_HEIGHT_TRIM_NONE));
    } else if (trim == "kFirstLineTop") {
      CheckStatus(textra_paragraph_style_set_line_height_trim(
          para_style.get(), TEXTRA_LINE_HEIGHT_TRIM_FIRST_LINE_TOP));
    } else if (trim == "kLastLineBottom") {
      CheckStatus(textra_paragraph_style_set_line_height_trim(
          para_style.get(), TEXTRA_LINE_HEIGHT_TRIM_LAST_LINE_BOTTOM));
    } else if (trim == "kBoth") {
      CheckStatus(textra_paragraph_style_set_line_height_trim(
          para_style.get(), TEXTRA_LINE_HEIGHT_TRIM_BOTH));
    } else {
      throw std::runtime_error("Invalid line_height_trim value: " + trim);
    }
  }

  // Parse line_height_override
  if (HasOptionalField(style_data, "line_height_override")) {
    auto override = GetRequiredField<bool>(style_data, "line_height_override");
    CheckStatus(textra_paragraph_style_set_line_height_override(
        para_style.get(), override));
  }

  if (HasOptionalField(style_data, "half_leading")) {
    auto override = GetRequiredField<bool>(style_data, "half_leading");
    CheckStatus(
        textra_paragraph_style_set_half_leading(para_style.get(), override));
  }

  if (HasOptionalField(style_data, "enable_text_bounds")) {
    auto override = GetRequiredField<bool>(style_data, "enable_text_bounds");
    textra_paragraph_style_set_text_bounds_enabled(para_style.get(), override);
  }

  // Parse overflow_wrap
  if (HasOptionalField(style_data, "overflow_wrap")) {
    auto wrap = GetRequiredField<std::string>(style_data, "overflow_wrap");
    if (wrap == "kNormal") {
      CheckStatus(textra_paragraph_style_set_overflow_wrap(
          para_style.get(), TEXTRA_OVERFLOW_WRAP_NORMAL));
    } else if (wrap == "kAnywhere") {
      CheckStatus(textra_paragraph_style_set_overflow_wrap(
          para_style.get(), TEXTRA_OVERFLOW_WRAP_ANYWHERE));
    } else if (wrap == "kBreakWord") {
      CheckStatus(textra_paragraph_style_set_overflow_wrap(
          para_style.get(), TEXTRA_OVERFLOW_WRAP_BREAK_WORD));
    } else {
      throw std::runtime_error("Invalid overflow_wrap value: " + wrap);
    }
  }

  // Parse allow_break_around_punctuation
  if (HasOptionalField(style_data, "allow_break_around_punctuation")) {
    auto allow_break =
        GetRequiredField<bool>(style_data, "allow_break_around_punctuation");
    textra_paragraph_style_set_break_around_punctuation_allowed(
        para_style.get(), allow_break);
  }

  return para_style;
}

JsonParagraph ParseParagraph(const Value& data) {
  textra_paragraph_options_t options{};
  options.struct_size = sizeof(options);
  auto paragraph_style = data.HasMember("paragraph_style")
                             ? ParseParagraphStyle(data["paragraph_style"])
                             : GetDefaultParagraphStyle();
  textra_paragraph_t* paragraph = nullptr;
  CheckStatus(textra_paragraph_create(&options, &paragraph));
  JsonParagraph owner(paragraph, textra_paragraph_destroy);
  CheckStatus(
      textra_paragraph_set_paragraph_style(paragraph, paragraph_style.get()));
  if (data.HasMember("runs")) {
    for (const auto& run : data["runs"].GetArray()) {
      if (!run.HasMember("type") ||
          std::strcmp(run["type"].GetString(), "text") != 0)
        continue;
      StyleOwner style(nullptr, textra_style_destroy);
      if (run.HasMember("style")) style = ParseStyle(run["style"]);
      const auto& text = run["content"];
      CheckStatus(textra_paragraph_add_text_run(
          paragraph, style.get(), text.GetString(), text.GetStringLength()));
    }
  }
  return owner;
}

// Parse JSON Value into textra_text_context_t object
JsonContext ParseContext(const Value& data) {
  textra_text_context_t* raw = nullptr;
  CheckStatus(textra_text_context_create(&raw));
  JsonContext context(raw, textra_text_context_destroy);

  // try to get paragraphs - layout_configuration
  if (HasOptionalField(data, "paragraphs")) {
    auto paragraphs_data =
        GetRequiredField<Value::ConstArray>(data, "paragraphs");
    for (const auto& paragraph_data : paragraphs_data) {
      if (HasOptionalField(paragraph_data, "layout_configuration")) {
        const auto& layout_config = paragraph_data["layout_configuration"];

        if (HasOptionalField(layout_config, "last_line_can_overflow")) {
          bool last_line_can_overflow =
              GetRequiredField<bool>(layout_config, "last_line_can_overflow");
          CheckStatus(textra_text_context_set_feature(
              context.get(), TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW,
              last_line_can_overflow));
        }

        if (HasOptionalField(layout_config, "skip_spacing_before_first_line")) {
          bool skip_spacing = GetRequiredField<bool>(
              layout_config, "skip_spacing_before_first_line");
          CheckStatus(textra_text_context_set_feature(
              context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE,
              skip_spacing));
        }
      }
    }
  }

  return context;
}

// Parse JSON Value into a list of Paragraph objects
std::vector<JsonParagraph> ParseParagraphList(const Value& doc) {
  auto paragraphs_data = GetRequiredField<Value::ConstArray>(doc, "paragraphs");
  std::vector<JsonParagraph> paragraphs;
  for (const auto& paragraph_data : paragraphs_data) {
    paragraphs.push_back(ParseParagraph(paragraph_data));
  }
  return paragraphs;
}

// Parse JSON Value into a list of LayoutRegion objects
std::vector<textra_layout_region_options_t> ParseLayoutRegions(
    const Value& data) {
  if (!HasOptionalField(data, "layout_region")) {
    return {};
  }

  const auto& layout_region_data = data["layout_region"];
  auto regions_data =
      GetRequiredField<Value::ConstArray>(layout_region_data, "regions");
  std::vector<textra_layout_region_options_t> layout_regions;
  for (const auto& region_data : regions_data) {
    auto width = GetRequiredField<float>(region_data, "width");
    auto height = GetRequiredField<float>(region_data, "height");

    auto get_layout_mode = [](const Value& data,
                              const char* field_name) -> textra_layout_mode_t {
      if (!HasOptionalField(data, field_name)) {
        return TEXTRA_LAYOUT_MODE_DEFINITE;
      }
      auto mode_str = GetRequiredField<std::string>(data, field_name);
      if (mode_str == "kAtMost") {
        return TEXTRA_LAYOUT_MODE_AT_MOST;
      } else if (mode_str == "kDefinite") {
        return TEXTRA_LAYOUT_MODE_DEFINITE;
      } else if (mode_str == "kIndefinite") {
        return TEXTRA_LAYOUT_MODE_INDEFINITE;
      } else {
        throw std::runtime_error("Invalid layout mode: " + mode_str);
      }
    };

    auto width_mode = get_layout_mode(region_data, "width_mode");
    auto height_mode = get_layout_mode(region_data, "height_mode");

    textra_layout_region_options_t options{};
    options.struct_size = sizeof(options);
    options.width = width;
    options.height = height;
    options.width_mode = width_mode;
    options.height_mode = height_mode;
    layout_regions.push_back(options);
  }

  return layout_regions;
}

// Parse JSON Value into DebugSettings object
DebugSettings ParseDebugSettings(const Value& data) {
  if (!HasOptionalField(data, "debug_settings")) {
    return {};
  }

  DebugSettings debug_settings;
  const auto& debug_settings_data = data["debug_settings"];
  if (HasOptionalField(debug_settings_data, "draw_line_rectangle")) {
    auto draw_line_rectangle =
        GetRequiredField<bool>(debug_settings_data, "draw_line_rectangle");
    debug_settings.draw_line_rectangle_ = draw_line_rectangle;
  }
  return debug_settings;
}

void ParseModifiers(const Value& data,
                    std::vector<ModifyHAlignParams>& modify_align) {
  if (!HasOptionalField(data, "modifiers")) {
    return;
  }
  const auto& modifiers = data["modifiers"];
  if (!modifiers.IsArray()) {
    return;
  }
  for (auto& item : modifiers.GetArray()) {
    auto type = GetRequiredField<std::string>(item, "type");
    if (type == "ModifyLineHAlign") {
      auto region_index = GetRequiredField<int32_t>(item, "region_index");
      auto line_index = GetRequiredField<int32_t>(item, "line_index");
      auto value = GetRequiredField<std::string>(item, "value");
      auto align = TEXTRA_HORIZONTAL_ALIGNMENT_LEFT;
      if (value == "kRight") {
        align = TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT;
      } else if (value == "kCenter") {
        align = TEXTRA_HORIZONTAL_ALIGNMENT_CENTER;
      } else if (value == "kJustify") {
        align = TEXTRA_HORIZONTAL_ALIGNMENT_JUSTIFY;
      } else if (value == "kDistributed") {
        align = TEXTRA_HORIZONTAL_ALIGNMENT_DISTRIBUTED;
      }
      modify_align.emplace_back(ModifyHAlignParams{
          .region_index_ = region_index,
          .line_index_ = line_index,
          .alignment_ = align,
      });
    }
  }
}
}  // namespace

// Parse JSON string into TTText C++ objects
std::unique_ptr<JsonDocumentContent> ParseJsonStringIntoTTTextObject(
    const std::string& json_content) {
  // Create JSON Document
  Document doc = ParseJsonContent(json_content);

  // Parse JSON, create C++ objects
  auto paragraphs = ParseParagraphList(doc);
  auto tttext_context = ParseContext(doc);
  auto layout_regions = ParseLayoutRegions(doc);
  auto debug_settings = ParseDebugSettings(doc);

  std::vector<ModifyHAlignParams> modify_align;
  ParseModifiers(doc, modify_align);
  // Return result
  auto result = std::make_unique<JsonDocumentContent>();
  result->paragraphs_ = std::move(paragraphs);
  result->layout_regions_ = std::move(layout_regions);
  result->tttext_context_ = std::move(tttext_context);
  result->modify_align_params_ = std::move(modify_align);
  result->debug_settings_ = debug_settings;
  return result;
}

// Perform layout for JSON document content
JsonRegion LayoutJsonDocument(JsonDocumentContent* doc,
                              const textra_text_layout_options_t& options) {
  textra_text_layout_t* engine = nullptr;
  CheckStatus(textra_text_layout_create(&options, &engine));
  doc->layout_.reset(engine);
  textra_layout_region_options_t region_options{};
  region_options.struct_size = sizeof(region_options);
  region_options.width = 1000;
  region_options.height = 600;
  region_options.width_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  region_options.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  if (!doc->layout_regions_.empty())
    region_options = doc->layout_regions_.front();
  auto layout = [&](const textra_layout_region_options_t& config) {
    textra_layout_region_t* region = nullptr;
    CheckStatus(textra_layout_region_create(&config, &region));
    JsonRegion owner(region, textra_layout_region_destroy);
    float bottom = 0;
    for (const auto& paragraph : doc->paragraphs_) {
      CheckStatus(textra_text_context_reset(doc->tttext_context_.get()));
      CheckStatus(textra_text_context_set_layout_bottom(
          doc->tttext_context_.get(), bottom));
      textra_layout_flow_t flow;
      CheckStatus(textra_text_layout_layout(engine, paragraph.get(), region,
                                            doc->tttext_context_.get(), &flow));
      CheckStatus(textra_text_context_get_layout_bottom(
          doc->tttext_context_.get(), &bottom));
    }
    return owner;
  };
  auto region = layout(region_options);
  if (region_options.width_mode == TEXTRA_LAYOUT_MODE_AT_MOST ||
      region_options.height_mode == TEXTRA_LAYOUT_MODE_AT_MOST) {
    textra_layout_region_metrics_t metrics{};
    metrics.struct_size = sizeof(metrics);
    CheckStatus(textra_layout_region_get_metrics(region.get(), &metrics));
    if (region_options.width_mode == TEXTRA_LAYOUT_MODE_AT_MOST)
      region_options.width = metrics.width;
    if (region_options.height_mode == TEXTRA_LAYOUT_MODE_AT_MOST)
      region_options.height = metrics.height;
    region = layout(region_options);
  }
  textra_layout_region_metrics_t metrics{};
  metrics.struct_size = sizeof(metrics);
  CheckStatus(textra_layout_region_get_metrics(region.get(), &metrics));
  for (const auto& modify : doc->modify_align_params_) {
    if (modify.region_index_ == 0 && modify.line_index_ >= 0 &&
        static_cast<uint32_t>(modify.line_index_) < metrics.line_count)
      CheckStatus(textra_text_line_set_horizontal_alignment(
          region.get(), modify.line_index_, modify.alignment_));
  }
  return region;
}
}  // namespace tttext
}  // namespace ttoffice
