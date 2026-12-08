// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_STYLE_STYLE_MANAGER_H_
#define SRC_TEXTLAYOUT_STYLE_STYLE_MANAGER_H_
#ifdef GTEST
#include <gtest/gtest.h>
#endif
#include "src/textlayout/style/style.h"
#include <textra/textra_color.h>

#include <list>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "src/capi/textra_style_internal.h"
#include "src/textlayout/utils/log_util.h"
#include "src/textlayout/utils/tt_range.h"
namespace ttoffice {
namespace tttext {
class BaseRun;
class GhostRun;
class StyleManager;

class StyleRange {
  friend StyleManager;
  friend BaseRun;
  friend GhostRun;

 public:
  StyleRange() : range_(0, 0), style_(&style_storage_, ClearStyle) {
    InitializeStyle(&style_storage_);
  }
  StyleRange(const Range& range, const textra_style_t& style) : StyleRange() {
    range_ = range;
    style_ = style;
  }
  StyleRange(const StyleRange& other)
      : StyleRange(other.range_, other.style_.GetImpl()) {}
  StyleRange& operator=(const StyleRange& other) {
    range_ = other.range_;
    style_ = other.style_;
    return *this;
  }

 public:
  const Range& GetRange() const { return range_; }
  const Style& GetStyle() const { return style_; }

 private:
  Range range_;
  // style_ clears the resources before this inline storage is destroyed.
  textra_style_t style_storage_;
  Style style_;
};
/**
 * Value range list for a single attribute, merges ranges with the same value
 */
class AttributesRangeList {
#define PRINTLOG
#ifdef GTEST
  FRIEND_TEST(AttributesRangeListTest, SetRangeValue);
#endif

 public:
  using ValueType = uint64_t;
  static constexpr ValueType Undefined() { return -1; }
  using UniqueAttributeRange = std::pair<Range, ValueType>;
  using AttributeRange = std::pair<Range, ValueType>;

 public:
  AttributesRangeList() : merge_range_(true) {}
  AttributesRangeList(const AttributesRangeList& other) { *this = other; }

 public:
  void SetMergeRange(const bool merge) { merge_range_ = merge; }
  void SetRangeValue(const Range& range, ValueType value);
  void ClearRangeValue(const Range& range) {
    SetRangeValue(range, Undefined());
  }
  void Clear() { range_list_.clear(); }
  bool Empty() const { return range_list_.empty(); }
  ValueType GetAttrValue(uint32_t idx) const;
  bool ContainsValue(ValueType value) const {
    for (const auto& range : range_list_) {
      if (range.second == value) return true;
    }
    return false;
  }
  /**
   * Query the style range that idx belongs to, returns the unmatched range if
   * no match is found
   * @param idx
   * @return
   */
  AttributeRange GetAttributeRange(uint32_t idx) const;

 public:
  AttributesRangeList& operator=(const AttributesRangeList& other) {
    for (const auto& [fst, snd] : other.range_list_) {
      range_list_.emplace_back(fst, snd);
    }
    merge_range_ = other.merge_range_;
    return *this;
  }

 protected:
  std::vector<UniqueAttributeRange> range_list_;
  bool merge_range_{};
};
class StyleManager {
 public:
  struct StyleState {
    AttributesRangeList style_list_[kMaxAttrType];
  };

  StyleManager() { style_list_[kDecorationType].SetMergeRange(false); }
  StyleManager(const StyleManager& other) = delete;

 private:
  template <class T>
  static uint64_t PackValue(const T& t) {
    uint64_t ret = 0;
    memcpy(&ret, &t, sizeof(t));
    return ret;
  }

  template <class T>
  T UnPackValue(const uint64_t v) const {
    T ret;
    memcpy(&ret, &v, sizeof(T));
    return ret;
  }

 public:
  void SetParagraphStyle(const textra_style_t& default_style) {
    default_style_ = default_style;
  }

  void SetForegroundColor(const textra_color_t attr, const uint32_t start,
                          const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kForegroundColor].SetRangeValue(Range{start, end}, attr);
  }

  textra_color_t GetForegroundColor(const uint32_t idx) const {
    const auto value = style_list_[kForegroundColor].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? static_cast<textra_color_t>(default_style_.GetImpl().foreground_color)
               : textra_color_t(value & 0xFFFFFFFF);
  }

  void SetBackgroundColor(const textra_color_t attr, const uint32_t start,
                          const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kBackgroundColor].SetRangeValue(Range{start, end}, attr);
  }

  textra_color_t GetBackgroundColor(const uint32_t idx) const {
    const auto value = style_list_[kBackgroundColor].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? static_cast<textra_color_t>(default_style_.GetImpl().background_color)
               : textra_color_t(value & 0xFFFFFFFF);
  }

  void SetDecorationColor(const textra_color_t attr, const uint32_t start,
                          const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationColor].SetRangeValue(Range{start, end}, attr);
  }

  textra_color_t GetDecorationColor(const uint32_t idx) const {
    const auto value = style_list_[kDecorationColor].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (static_cast<textra_color_t>(
                     default_style_.GetImpl().decoration_color))
               : textra_color_t(value & 0xFFFFFFFF);
  }

  void SetDecorationType(const DecorationType attr, const uint32_t start,
                         const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationType].SetRangeValue(Range{start, end},
                                               PackValue(attr));
  }

  DecorationType GetDecorationType(const uint32_t idx) const {
    const auto value = style_list_[kDecorationType].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (static_cast<DecorationType>(
                     default_style_.GetImpl().decoration_type))
               : UnPackValue<DecorationType>(value);
  }

  void SetDecorationThicknessMultiplier(const float attr, const uint32_t start,
                                        const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationThicknessMultiplier].SetRangeValue(Range{start, end},
                                                              PackValue(attr));
  }

  float GetDecorationThicknessMultiplier(const uint32_t idx) const {
    const auto value =
        style_list_[kDecorationThicknessMultiplier].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetImpl().decoration_thickness_multiplier)
               : UnPackValue<float>(value);
  }

  void SetDecorationElementLength(const float attr, const uint32_t start,
                                  const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationElementLength].SetRangeValue(Range{start, end},
                                                        PackValue(attr));
  }

  float GetDecorationElementLength(const uint32_t idx) const {
    const auto value = style_list_[kDecorationElementLength].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetImpl().decoration_element_length)
               : UnPackValue<float>(value);
  }

  void SetDecorationGapLength(const float attr, const uint32_t start,
                              const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationGapLength].SetRangeValue(Range{start, end},
                                                    PackValue(attr));
  }

  float GetDecorationGapLength(const uint32_t idx) const {
    const auto value = style_list_[kDecorationGapLength].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetImpl().decoration_gap_length)
               : UnPackValue<float>(value);
  }

  void SetDecorationSideMargin(const float attr, const uint32_t start,
                               const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationSideMargin].SetRangeValue(Range{start, end},
                                                     PackValue(attr));
  }

  float GetDecorationSideMargin(const uint32_t idx) const {
    const auto value = style_list_[kDecorationSideMargin].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetImpl().decoration_side_margin)
               : UnPackValue<float>(value);
  }

  void SetForegroundPainter(const textra_paint_t* attr, const uint32_t start,
                            const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kForegroundPainter].SetRangeValue(Range{start, end},
                                                  PackValue(attr));
  }

  textra_paint_t* GetForegroundPainter(const uint32_t idx) const {
    const auto value = style_list_[kForegroundPainter].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetForegroundPainter())
               : UnPackValue<textra_paint_t*>(value);
  }

  void SetBackgroundPainter(const textra_paint_t* attr, const uint32_t start,
                            const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kBackgroundPainter].SetRangeValue(Range{start, end},
                                                  PackValue(attr));
  }

  textra_paint_t* GetBackgroundPainter(const uint32_t idx) const {
    const auto value = style_list_[kBackgroundPainter].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetBackgroundPainter())
               : UnPackValue<textra_paint_t*>(value);
  }

  void SetWordBreak(const WordBreakType attr, const uint32_t start,
                    const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kWordBreak].SetRangeValue(Range{start, end}, PackValue(attr));
  }

  // Conservative range query: the default may be overridden everywhere.
  // Reading the current ranges avoids invalidation on clear or restore.
  bool MayHaveKeepAll() const {
    return static_cast<WordBreakType>(default_style_.GetImpl().word_break) ==
               WordBreakType::kKeepAll ||
           style_list_[kWordBreak].ContainsValue(
               PackValue(WordBreakType::kKeepAll));
  }

  WordBreakType GetWordBreak(const uint32_t idx) const {
    const auto value = style_list_[kWordBreak].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (static_cast<WordBreakType>(
                     default_style_.GetImpl().word_break))
               : UnPackValue<WordBreakType>(value);
  }

  void SetBaselineOffset(const float attr, const uint32_t start,
                         const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kBaselineOffset].SetRangeValue(Range{start, end},
                                               PackValue(attr));
  }

  float GetBaselineOffset(const uint32_t idx) const {
    const auto value = style_list_[kBaselineOffset].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetImpl().baseline_offset)
               : UnPackValue<float>(value);
  }

  void SetTextSkew(const float attr, const uint32_t start,
                   const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kTextSkew].SetRangeValue(Range{start, end}, PackValue(attr));
  }

  float GetTextSkew(const uint32_t idx) const {
    const auto value = style_list_[kTextSkew].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (default_style_.GetImpl().text_skew)
               : UnPackValue<float>(value);
  }

  using TextShadowList = std::vector<textra_text_shadow_t>;
  void SetTextShadowList(const TextShadowList& attr, const uint32_t start,
                         const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    resource_styles_.emplace_back();
    resource_styles_.back().SetTextShadowList(attr);
    style_list_[kTextShadowList].SetRangeValue(
        Range{start, end}, PackValue(&resource_styles_.back().GetImpl()));
  }
  TextShadowList GetTextShadowList(const uint32_t idx) const {
    const auto value = style_list_[kTextShadowList].GetAttrValue(idx);
    const auto* source = value == AttributesRangeList::Undefined()
                             ? &default_style_.GetImpl()
                             : reinterpret_cast<const textra_style_t*>(value);
    TextShadowList shadows;
    for (uint32_t i = 0; i < source->shadow_count; ++i) {
      const auto& shadow = source->shadows[i];
      shadows.push_back(shadow);
    }
    return shadows;
  }

  void SetDecorationStyle(const LineType attr, const uint32_t start,
                          const uint32_t len = 1) {
    constexpr auto max_end = Range::MaxIndex();
    const auto end = len > max_end - start ? max_end : start + len;
    style_list_[kDecorationStyle].SetRangeValue(Range{start, end},
                                                PackValue(attr));
  }

  LineType GetDecorationStyle(const uint32_t idx) const {
    const auto value = style_list_[kDecorationStyle].GetAttrValue(idx);
    return value == AttributesRangeList::Undefined()
               ? (static_cast<LineType>(
                     default_style_.GetImpl().decoration_style))
               : UnPackValue<LineType>(value);
  }

  void ApplyStyleInRange(const textra_style_t& style, const uint32_t start,
                         const uint32_t len);
  AttributesRangeList::ValueType GetTypeValue(const AttributeType type,
                                              const uint32_t idx) const {
    return style_list_[type].GetAttrValue(idx);
  }
  void ClearStyleInRange(const AttributeType type, const Range& range) {
    style_list_[type].ClearRangeValue(range);
  }
  void SaveStyle();
  void RestoreStyle();
  bool HasSavedStyle() const { return !style_state_stack_.empty(); }

  Style GetStyle(const uint32_t index) const;
  // Borrows the default style until this manager is changed.
  const textra_style_t* GetDefaultStyleIfUnstyled(AttrType flag) const;
  void GetStyleRange(StyleRange* style_range, uint32_t start_char,
                     AttrType flag = Style::FullFlag,
                     Range::RangeType end_char = Range::MaxIndex()) const;
  void GetStyleRange(Range* range, uint32_t start_char,
                     AttrType flag = Style::FullFlag,
                     Range::RangeType end_char = Range::MaxIndex()) const;

  void ClearExtraAttributes(const AttributeType extra_attr) {
    extra_style_list_[extra_attr].Clear();
  }
  void SetExtraFloatAttributesInRange(AttributeType extra_attr, float value,
                                      uint32_t start, uint32_t len);
  float GetExtraFloatAttributes(AttributeType extra_attr, uint32_t idx,
                                float default_value = 0);

 private:
  void SetStyle(textra_style_t* style, uint64_t value,
                AttributeType type) const;
  static AttributesRangeList::ValueType GetStyleValue(
      const textra_style_t* style, AttributeType type);

 private:
  AttributesRangeList style_list_[kMaxAttrType];
  std::map<AttrType, AttributesRangeList> extra_style_list_;
  Style default_style_;
  std::list<Style> resource_styles_;
  std::vector<StyleState> style_state_stack_;
};
}  // namespace tttext
}  // namespace ttoffice

#endif  // SRC_TEXTLAYOUT_STYLE_STYLE_MANAGER_H_
