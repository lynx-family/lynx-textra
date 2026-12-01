// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/textlayout/style/style_manager.h"

#include <textra/macro.h>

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
void StyleManager::ApplyStyleInRange(const StyleImpl& style,
                                     const uint32_t start, const uint32_t len) {
  for (auto id = kStyleManagerAttrStart; id < kStyleManagerAttrEnd;
       id = static_cast<AttributeType>(id + 1)) {
    if (!style.HasStyleAttribute(1u << id)) continue;
    auto value = GetStyleValue(&style, id);
    if (id == kTextShadowList) {
      text_shadow_list_.push_back(style.GetTextShadowList());
      value = reinterpret_cast<AttributesRangeList::ValueType>(
          &text_shadow_list_.back());
    } else if (id == kHostForegroundPaint) {
      auto paint = std::find(host_paints_.begin(), host_paints_.end(),
                             style.GetHostForegroundPaint());
      if (paint == host_paints_.end())
        paint = host_paints_.insert(paint, style.GetHostForegroundPaint());
      value = reinterpret_cast<AttributesRangeList::ValueType>(&*paint);
    } else if (id == kForegroundGradient) {
      auto gradient = std::find(gradients_.begin(), gradients_.end(),
                                style.GetForegroundGradient());
      if (gradient == gradients_.end())
        gradient = gradients_.insert(gradient, style.GetForegroundGradient());
      value = reinterpret_cast<AttributesRangeList::ValueType>(&*gradient);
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
StyleImpl StyleManager::GetStyle(const uint32_t index) const {
  StyleImpl ret(default_style_);
  for (auto idk = kStyleManagerAttrStart; idk < kStyleManagerAttrEnd;
       idk = static_cast<AttributeType>(idk + 1)) {
    if (const auto var = GetTypeValue(idk, index);
        var != AttributesRangeList::Undefined()) {
      SetStyle(&ret, var, idk);
    }
  }
  return ret;
}
void StyleManager::GetStyleRange(StyleRange* style_range,
                                 const uint32_t start_char, const uint32_t flag,
                                 const Range::RangeType end_char) const {
  auto* style = &style_range->style_;
  const auto end = end_char;
  auto range_start = start_char;
  auto range_end = end;
  for (auto id = kStyleManagerAttrStart; id < kStyleManagerAttrEnd;
       id = static_cast<AttributeType>(id + 1)) {
    if (const auto style_flag = 1u << id; flag & style_flag) {
      auto [fst, snd] = style_list_[id].GetAttributeRange(start_char);
      if (snd != AttributesRangeList::Undefined()) {
        SetStyle(style, snd, id);
      } else {
        SetStyle(style, GetStyleValue(&default_style_, id), id);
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
void StyleManager::SetStyle(StyleImpl* style, uint64_t value,
                            const AttributeType type) const {
  switch (type) {
    case AttributeType::kForegroundColor:
      return style->SetForegroundColor(static_cast<uint32_t>(value));
    case AttributeType::kForegroundGradient:
      return style->SetForegroundGradient(
          *reinterpret_cast<const std::shared_ptr<const ResolvedGradient>*>(
              value));
    case AttributeType::kBackgroundColor:
      return style->SetBackgroundColor(static_cast<uint32_t>(value));
    case AttributeType::kDecorationColor:
      return style->SetDecorationColor(static_cast<uint32_t>(value));
    case AttributeType::kDecorationType:
      return style->SetDecorationType(static_cast<DecorationType>(value));
    case AttributeType::kDecorationStyle:
      return style->SetDecorationStyle(static_cast<LineType>(value));
    case AttributeType::kDecorationThicknessMultiplier:
      return style->SetDecorationThicknessMultiplier(UnPackValue<float>(value));
    case AttributeType::kDecorationElementLength:
      return style->SetDecorationElementLength(UnPackValue<float>(value));
    case AttributeType::kDecorationGapLength:
      return style->SetDecorationGapLength(UnPackValue<float>(value));
    case AttributeType::kDecorationSideMargin:
      return style->SetDecorationSideMargin(UnPackValue<float>(value));
    case AttributeType::kTextStrokeStyle:
      return style->SetTextStrokeValue(value);
    case AttributeType::kBold:
      return style->SetBold(value);
    case AttributeType::kItalic:
      return style->SetItalic(value);
    case AttributeType::kTextShadowList:
      return style->SetTextShadowList(
          *reinterpret_cast<const TextShadowList*>(value));
    case AttributeType::kHostForegroundPaint:
      return style->SetHostForegroundPaint(
          *reinterpret_cast<const std::shared_ptr<const HostPaint>*>(value));
    case AttributeType::kForegroundPainter:
      return style->SetForegroundPainter(reinterpret_cast<Painter*>(value));
    case AttributeType::kBackgroundPainter:
      return style->SetBackgroundPainter(reinterpret_cast<Painter*>(value));
    case AttributeType::kWordBreak:
      return style->SetWordBreak(static_cast<WordBreakType>(value));
    case AttributeType::kBaselineOffset:
      return style->SetBaselineOffset(UnPackValue<float>(value));
    case AttributeType::kTextSkew:
      return style->SetTextSkew(UnPackValue<float>(value));
    default:
      TTASSERT(false);
  }
}
AttributesRangeList::ValueType StyleManager::GetStyleValue(
    const StyleImpl* style, const AttributeType type) {
  switch (type) {
    case AttributeType::kForegroundColor:
      return style->GetForegroundColor();
    case AttributeType::kForegroundGradient:
      return reinterpret_cast<uint64_t>(&style->GetForegroundGradient());
    case AttributeType::kBackgroundColor:
      return style->GetBackgroundColor();
    case AttributeType::kDecorationColor:
      return style->GetDecorationColor();
    case AttributeType::kDecorationType:
      return static_cast<uint64_t>(style->GetDecorationType());
    case AttributeType::kDecorationStyle:
      return static_cast<uint64_t>(style->GetDecorationStyle());
    case AttributeType::kDecorationThicknessMultiplier:
      return PackValue(style->GetDecorationThicknessMultiplier());
    case AttributeType::kDecorationElementLength:
      return PackValue(style->GetDecorationElementLength());
    case AttributeType::kDecorationGapLength:
      return PackValue(style->GetDecorationGapLength());
    case AttributeType::kDecorationSideMargin:
      return PackValue(style->GetDecorationSideMargin());
    case AttributeType::kTextStrokeStyle:
      return style->GetTextStrokeValue();
    case AttributeType::kBold:
      return (uint64_t)style->GetBold();
    case AttributeType::kItalic:
      return (uint64_t)style->GetItalic();
    case AttributeType::kTextShadowList:
      return reinterpret_cast<uint64_t>(&style->GetTextShadowList());
    case AttributeType::kHostForegroundPaint:
      return reinterpret_cast<uint64_t>(&style->GetHostForegroundPaint());
    case AttributeType::kForegroundPainter:
      return reinterpret_cast<uint64_t>(style->GetForegroundPainter());
    case AttributeType::kBackgroundPainter:
      return reinterpret_cast<uint64_t>(style->GetBackgroundPainter());
    case AttributeType::kWordBreak:
      return static_cast<uint64_t>(style->GetWordBreak());
    case AttributeType::kBaselineOffset:
      return PackValue(style->GetBaselineOffset());
    case AttributeType::kTextSkew:
      return PackValue(style->GetTextSkew());
    default:
      TTASSERT(false);
      AttributesRangeList::Undefined();
  }
  return AttributesRangeList::Undefined();
}
}  // namespace tttext
}  // namespace ttoffice
