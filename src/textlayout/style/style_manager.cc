// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/style/style_manager.h"

#include "src/textlayout/macro.h"

#include <algorithm>
#include <limits>
#include <memory>

namespace ttoffice {
namespace tttext {
void AttributesRangeList::SetRangeValue(const Range& range, ValueType value) {
  if (range.Empty()) return;

  auto iter = range_list_.begin();
  bool inserted = false;
  /**
   * Step 1: Delete areas in the list that are contained by range, and insert
   * the range area
   */
  while (iter != range_list_.end()) {
    if (iter->first.GetStart() >= range.GetEnd()) {
      if (!inserted && value != Undefined()) {
        iter = range_list_.insert(iter, std::make_pair(range, value));
        inserted = true;
      }
      break;
    }
    if (range.Contain(iter->first)) {
      iter = range_list_.erase(iter);
      continue;
    }
    if (auto r2 = iter->first.Difference(range); !r2.Empty()) {
      iter = range_list_.insert(iter + 1, std::make_pair(r2, iter->second));
    }
    if (range < iter->first) {
      TTASSERT(!inserted);
      iter = range_list_.insert(iter, std::make_pair(range, value));
      ++iter;
      inserted = true;
    }
    ++iter;
  }
  if (!inserted && value != Undefined()) {
    range_list_.emplace_back(std::make_pair(range, value));
  }
  /**
   * Check if adjacent areas can be merged into one
   */
  if (merge_range_) {
    iter = range_list_.begin();
    while (iter != range_list_.end() && iter + 1 != range_list_.end()) {
      if (auto next = iter + 1; iter->first.IsAdjacent(next->first)) {
        if (iter->second == next->second) {
          iter->first.Merge(next->first);
          range_list_.erase(next);
          continue;
        }
      }
      ++iter;
    }
  }
#ifdef TTTEXT_DEBUG
  iter = range_list_.begin();
  while (iter != range_list_.end() && iter + 1 != range_list_.end()) {
    TTASSERT(iter->first < (iter + 1)->first);
    ++iter;
  }
#endif
}
AttributesRangeList::ValueType AttributesRangeList::GetAttrValue(
    const uint32_t idx) const {
  for (const auto& [fst, snd] : range_list_) {
    if (fst > idx) break;
    if (fst.Contain(idx)) {
      return snd;
    }
  }
  return Undefined();
}
AttributesRangeList::AttributeRange AttributesRangeList::GetAttributeRange(
    const uint32_t idx) const {
  uint32_t miss_start = 0;
  uint32_t miss_end = std::numeric_limits<uint32_t>::max();
  for (const auto& [fst, snd] : range_list_) {
    if (fst > idx) {
      miss_end = fst.GetStart();
      break;
    }
    if (fst.Contain(idx)) {
      return {fst, snd};
    }
    miss_start = fst.GetEnd();
  }
  return {Range{miss_start, miss_end}, Undefined()};
}
void StyleManager::ApplyStyleInRange(const textra_style_t& style,
                                     const uint32_t start, const uint32_t len) {
  for (auto id = kStyleManagerAttrStart; id < kStyleManagerAttrEnd;
       id = static_cast<AttributeType>(id + 1)) {
    if (!(style.flags & (1u << id))) continue;
    auto value = GetStyleValue(&style, id);
    if (id == kTextShadowList || id == kHostForegroundPaint ||
        id == kForegroundGradient) {
      resource_styles_.emplace_back(style);
      value = reinterpret_cast<AttributesRangeList::ValueType>(
          &resource_styles_.back().GetImpl());
    }
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[id].SetRangeValue(Range{start, end}, value);
  }
}
void StyleManager::SaveStyle() {
  StyleState state;
  for (AttrType k = 0; k < kMaxAttrType; k++) {
    state.style_list_[k] = style_list_[k];
  }
  style_state_stack_.push_back(state);
}
void StyleManager::RestoreStyle() {
  if (style_state_stack_.empty()) {
    return;
  }
  const auto& state = style_state_stack_.back();
  for (AttrType k = 0; k < kMaxAttrType; k++) {
    style_list_[k].Clear();
    style_list_[k] = state.style_list_[k];
  }
  style_state_stack_.pop_back();
}
Style StyleManager::GetStyle(const uint32_t index) const {
  Style ret(default_style_);
  for (auto idk = kStyleManagerAttrStart; idk < kStyleManagerAttrEnd;
       idk = static_cast<AttributeType>(idk + 1)) {
    if (const auto var = GetTypeValue(idk, index);
        var != AttributesRangeList::Undefined()) {
      SetStyle(&ret.GetImpl(), var, idk);
    }
  }
  return ret;
}
const textra_style_t* StyleManager::GetDefaultStyleIfUnstyled(
    AttrType flag) const {
  for (auto id = kStyleManagerAttrStart; id < kStyleManagerAttrEnd;
       id = static_cast<AttributeType>(id + 1)) {
    if ((flag & (1u << id)) && !style_list_[id].Empty()) return nullptr;
  }
  return &default_style_.GetImpl();
}
void StyleManager::GetStyleRange(StyleRange* style_range,
                                 const uint32_t start_char, const uint32_t flag,
                                 const Range::RangeType end_char) const {
  auto* style = &style_range->style_.GetImpl();
  const auto* default_style = &default_style_.GetImpl();
  const auto end = end_char;
  auto range_start = start_char;
  auto range_end = end;
  for (auto id = kStyleManagerAttrStart; id < kStyleManagerAttrEnd;
       id = static_cast<AttributeType>(id + 1)) {
    if (const auto style_flag = 1u << id; flag & style_flag) {
      if (style_list_[id].Empty()) {
        SetStyle(style, GetStyleValue(default_style, id), id);
        style->flags =
            (style->flags & ~style_flag) | (default_style->flags & style_flag);
        continue;
      }
      auto [fst, snd] = style_list_[id].GetAttributeRange(start_char);
      if (snd != AttributesRangeList::Undefined()) {
        SetStyle(style, snd, id);
      } else {
        SetStyle(style, GetStyleValue(default_style, id), id);
        style->flags =
            (style->flags & ~style_flag) | (default_style->flags & style_flag);
      }
      range_start = std::max(range_start, fst.GetStart());
      range_end = std::min(range_end, fst.GetEnd());
    }
  }
  style_range->range_ = Range{range_start, range_end};
  TTASSERT(style_range->range_.Contain(start_char));
}
void StyleManager::GetStyleRange(Range* range, const uint32_t start_char,
                                 const AttrType flag,
                                 const Range::RangeType end_char) const {
  const auto end = end_char;
  auto range_start = start_char;
  auto range_end = end;
  for (auto id = kStyleManagerAttrStart; id < kStyleManagerAttrEnd;
       id = static_cast<AttributeType>(id + 1)) {
    if (const auto style_flag = 1u << id; flag & style_flag) {
      auto [fst, snd] = style_list_[id].GetAttributeRange(start_char);
      range_start = std::max(range_start, fst.GetStart());
      range_end = std::min(range_end, fst.GetEnd());
    }
  }
  *range = Range{range_start, range_end};
  TTASSERT(range->Contain(start_char));
}
void StyleManager::SetExtraFloatAttributesInRange(
    const AttributeType extra_attr, const float value, const uint32_t start,
    const uint32_t len) {
  auto& range_list = extra_style_list_[extra_attr];
  range_list.SetRangeValue(Range{start, start + len}, PackValue(value));
}
float StyleManager::GetExtraFloatAttributes(const AttributeType extra_attr,
                                            const uint32_t idx,
                                            const float default_value) {
  float ret = default_value;
  const auto& range_list = extra_style_list_[extra_attr];
  if (const auto attr = range_list.GetAttrValue(idx);
      attr != AttributesRangeList::Undefined()) {
    ret = UnPackValue<float>(attr);
  }
  return ret;
}
void StyleManager::SetStyle(textra_style_t* target, uint64_t value,
                            const AttributeType type) const {
  auto& style = *target;
  switch (type) {
    case kForegroundColor:
      style.foreground_color = static_cast<uint32_t>(value);
      break;
    case kBackgroundColor:
      style.background_color = static_cast<uint32_t>(value);
      break;
    case kDecorationColor:
      style.decoration_color = static_cast<uint32_t>(value);
      break;
    case kDecorationType:
      style.decoration_type = static_cast<textra_decoration_t>(value);
      break;
    case kDecorationStyle:
      style.decoration_style = static_cast<textra_line_style_t>(value);
      break;
    case kDecorationThicknessMultiplier:
      style.decoration_thickness_multiplier = UnPackValue<float>(value);
      break;
    case kDecorationElementLength:
      style.decoration_element_length = UnPackValue<float>(value);
      break;
    case kDecorationGapLength:
      style.decoration_gap_length = UnPackValue<float>(value);
      break;
    case kDecorationSideMargin:
      style.decoration_side_margin = UnPackValue<float>(value);
      break;
    case kBold:
      style.bold = static_cast<textra_bool_t>(value);
      break;
    case kItalic:
      style.italic = static_cast<textra_bool_t>(value);
      break;
    case kWordBreak:
      style.word_break = static_cast<textra_word_break_t>(value);
      break;
    case kBaselineOffset:
      style.baseline_offset = UnPackValue<float>(value);
      break;
    case kTextSkew:
      style.text_skew = UnPackValue<float>(value);
      break;
    case kTextStrokeStyle:
      style.text_stroke = value;
      break;
    case kForegroundPainter:
      style.foreground_painter = reinterpret_cast<textra_paint_t*>(value);
      break;
    case kBackgroundPainter:
      style.background_painter = reinterpret_cast<textra_paint_t*>(value);
      break;
    case kForegroundGradient: {
      const auto* source = reinterpret_cast<const textra_style_t*>(value);
      if (style.foreground_gradient != source->foreground_gradient)
        textra_style_set_foreground_gradient(&style,
                                             source->foreground_gradient);
      break;
    }
    case kHostForegroundPaint: {
      const auto* source = reinterpret_cast<const textra_style_t*>(value);
      if (style.foreground_paint != source->foreground_paint)
        textra_style_set_foreground_paint(&style, source->foreground_paint);
      break;
    }
    case kTextShadowList: {
      const auto* source = reinterpret_cast<const textra_style_t*>(value);
      if (style.shadows != source->shadows ||
          style.shadow_count != source->shadow_count)
        textra_style_set_text_shadows(&style, source->shadows,
                                      source->shadow_count);
      break;
    }
    default:
      TTASSERT(false);
      return;
  }
  style.flags |= 1u << type;
}
AttributesRangeList::ValueType StyleManager::GetStyleValue(
    const textra_style_t* source, const AttributeType type) {
  const auto& style = *source;
  switch (type) {
    case kForegroundColor:
      return static_cast<uint64_t>(style.foreground_color);
    case kBackgroundColor:
      return static_cast<uint64_t>(style.background_color);
    case kDecorationColor:
      return static_cast<uint64_t>(style.decoration_color);
    case kDecorationType:
      return static_cast<uint64_t>(style.decoration_type);
    case kDecorationStyle:
      return static_cast<uint64_t>(style.decoration_style);
    case kDecorationThicknessMultiplier:
      return PackValue(style.decoration_thickness_multiplier);
    case kDecorationElementLength:
      return PackValue(style.decoration_element_length);
    case kDecorationGapLength:
      return PackValue(style.decoration_gap_length);
    case kDecorationSideMargin:
      return PackValue(style.decoration_side_margin);
    case kBold:
      return static_cast<uint64_t>(style.bold);
    case kItalic:
      return static_cast<uint64_t>(style.italic);
    case kWordBreak:
      return static_cast<uint64_t>(style.word_break);
    case kBaselineOffset:
      return PackValue(style.baseline_offset);
    case kTextSkew:
      return PackValue(style.text_skew);
    case kTextStrokeStyle:
      return style.text_stroke;
    case kForegroundPainter:
      return reinterpret_cast<uint64_t>(style.foreground_painter);
    case kBackgroundPainter:
      return reinterpret_cast<uint64_t>(style.background_painter);
    case kForegroundGradient:
    case kHostForegroundPaint:
    case kTextShadowList:
      return reinterpret_cast<uint64_t>(&style);
    default:
      TTASSERT(false);
      return AttributesRangeList::Undefined();
  }
}
}  // namespace tttext
}  // namespace ttoffice
