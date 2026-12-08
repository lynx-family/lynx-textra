// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"

#include "paragraph_test.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <functional>

namespace {
using Canvas = textra_canvas_t;
using Paragraph = textra_paragraph_t;
using LayoutMode = textra_layout_mode_t;

using ParagraphStyleOwner =
    std::unique_ptr<textra_paragraph_style_t,
                    decltype(&textra_paragraph_style_destroy)>;
using StyleOwner =
    std::unique_ptr<textra_style_t, decltype(&textra_style_destroy)>;
using ParagraphOwner =
    std::unique_ptr<textra_paragraph_t, decltype(&textra_paragraph_destroy)>;
using RegionOwner = std::unique_ptr<textra_layout_region_t,
                                    decltype(&textra_layout_region_destroy)>;
using LayoutOwner = std::unique_ptr<textra_text_layout_t,
                                    decltype(&textra_text_layout_destroy)>;
using ContextOwner = std::unique_ptr<textra_text_context_t,
                                     decltype(&textra_text_context_destroy)>;
using PaintOwner =
    std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)>;
using DescriptorOwner =
    std::unique_ptr<textra_font_descriptor_t,
                    decltype(&textra_font_descriptor_destroy)>;
void Check(textra_status_t status) { assert(status == TEXTRA_STATUS_OK); }
ParagraphStyleOwner NewParagraphStyle() {
  textra_paragraph_style_t* p = nullptr;
  Check(textra_paragraph_style_create(&p));
  return {p, textra_paragraph_style_destroy};
}
void ApplyStyle(Paragraph* p, const textra_style_t* style, uint32_t start,
                uint32_t count) {
  uint32_t length = 0;
  Check(textra_paragraph_get_char_count(p, &length));
  textra_text_range_t range{std::min(start, length),
                            std::min(start + count, length)};
  Check(textra_paragraph_apply_style(p, style, &range));
}
StyleOwner NewStyle() {
  textra_style_t* p = nullptr;
  Check(textra_style_create(&p));
  return {p, textra_style_destroy};
}
StyleOwner CopyStyle(const StyleOwner& source) {
  textra_style_t* p = nullptr;
  Check(textra_style_clone(source.get(), &p));
  return {p, textra_style_destroy};
}
DescriptorOwner NewDescriptor() {
  textra_font_descriptor_t* p = nullptr;
  Check(textra_font_descriptor_create(&p));
  return {p, textra_font_descriptor_destroy};
}
ParagraphOwner NewParagraph() {
  textra_paragraph_t* p = nullptr;
  textra_paragraph_options_t options{};
  options.struct_size = sizeof(options);
  Check(textra_paragraph_create(&options, &p));
  return {p, textra_paragraph_destroy};
}
PaintOwner NewPaint() {
  textra_paint_t* p = nullptr;
  Check(textra_paint_create(&p));
  return {p, textra_paint_destroy};
}
void ModifyParagraphStyle(
    Paragraph* p,
    const std::function<textra_status_t(textra_paragraph_style_t*)>& modify) {
  textra_paragraph_style_t* style = nullptr;
  Check(textra_paragraph_get_paragraph_style(p, &style));
  std::unique_ptr<textra_paragraph_style_t,
                  decltype(&textra_paragraph_style_destroy)>
      owner(style, textra_paragraph_style_destroy);
  Check(modify(style));
  Check(textra_paragraph_set_paragraph_style(p, style));
}
std::pair<uint32_t, uint32_t> WordBoundary(Paragraph* paragraph, uint32_t i) {
  textra_text_range_t range{};
  Check(textra_paragraph_get_word_boundary(paragraph, i, &range));
  return {range.start, range.end};
}
LayoutOwner NewLayout(const textra_text_layout_options_t& source) {
  auto options = source;
  std::array<textra_font_manager_options_t, 4> managers{};
  std::array<textra_backend_font_manager_api_t, 4> callbacks{};
  const textra_font_manager_options_t** slots[] = {
      &options.default_font_manager, &options.asset_font_manager,
      &options.dynamic_font_manager, &options.test_font_manager};
  for (size_t i = 0; i < 4; ++i) {
    if (!*slots[i] || !(*slots[i])->manager_callbacks) continue;
    managers[i] = **slots[i];
    callbacks[i] = *managers[i].manager_callbacks;
    callbacks[i].destroy = [](void*, void*) {};
    managers[i].manager_callbacks = &callbacks[i];
    *slots[i] = &managers[i];
  }
  textra_text_layout_t* p = nullptr;
  Check(textra_text_layout_create(&options, &p));
  return {p, textra_text_layout_destroy};
}
ContextOwner NewContext() {
  textra_text_context_t* p = nullptr;
  Check(textra_text_context_create(&p));
  return {p, textra_text_context_destroy};
}
RegionOwner NewRegion(float width, float height, LayoutMode wm, LayoutMode hm) {
  textra_layout_region_options_t options{};
  options.struct_size = sizeof(options);
  options.width = std::min(width, 1000000.f);
  options.height = std::min(height, 1000000.f);
  options.width_mode = wm;
  options.height_mode = hm;
  textra_layout_region_t* p = nullptr;
  Check(textra_layout_region_create(&options, &p));
  return {p, textra_layout_region_destroy};
}
void Layout(textra_text_layout_t* engine, Paragraph* paragraph,
            textra_layout_region_t* region, textra_text_context_t* context) {
  textra_layout_flow_t flow;
  Check(textra_text_layout_layout(engine, paragraph, region, context, &flow));
}
void DrawRegion(Canvas* canvas, const textra_layout_region_t* region) {
  textra_layout_drawer_options_t options{};
  options.struct_size = sizeof(options);
  options.canvas = canvas;
  textra_layout_drawer_t* p = nullptr;
  Check(textra_layout_drawer_create(&options, &p));
  std::unique_ptr<textra_layout_drawer_t,
                  decltype(&textra_layout_drawer_destroy)>
      drawer(p, textra_layout_drawer_destroy);
  Check(textra_layout_drawer_draw_region(p, region));
}
textra_layout_region_metrics_t RegionMetrics(
    const textra_layout_region_t* region) {
  textra_layout_region_metrics_t m{};
  m.struct_size = sizeof(m);
  Check(textra_layout_region_get_metrics(region, &m));
  return m;
}
std::shared_ptr<textra_run_delegate_t> NewShape(float width = 20,
                                                float height = 20) {
  struct Shape {
    float width, height;
  };
  auto* state = new Shape{width, height};
  textra_run_callbacks_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = [](void* data, textra_run_metrics_t* metrics) {
    auto* s = static_cast<Shape*>(data);
    metrics->ascent = -s->height;
    metrics->descent = 0;
    metrics->advance = s->width;
    return TEXTRA_STATUS_OK;
  };
  callbacks.draw = [](void* data, Canvas* canvas, float x, float y) {
    auto* s = static_cast<Shape*>(data);
    auto paint = NewPaint();
    textra_paint_set_fill_color(paint.get(), 0xff00ff00);
    return canvas->callbacks->draw_rect(
        canvas->native_canvas, x, y, x + s->width, y + s->height, paint.get());
  };
  callbacks.destroy = [](void* data) { delete static_cast<Shape*>(data); };
  textra_run_delegate_t* delegate = nullptr;
  auto status = textra_run_delegate_create(&callbacks, state, &delegate);
  if (status != TEXTRA_STATUS_OK) delete state;
  Check(status);
  return {delegate, textra_run_delegate_destroy};
}
}  // namespace
ParagraphTest::ParagraphTest(const textra_text_layout_options_t& options)
    : options_(options), painter_(nullptr, textra_paint_destroy) {}
void ParagraphTest::DrawParagraph(Canvas* canvas, Paragraph& paragraph,
                                  float width, LayoutMode width_mode,
                                  LayoutMode height_mode, uint32_t start,
                                  uint32_t end) const {
  auto engine = NewLayout(options_);
  auto region = NewRegion(width, 500, width_mode, TEXTRA_LAYOUT_MODE_AT_MOST);
  auto context = NewContext();
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE,
                                  TEXTRA_FALSE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, TEXTRA_FALSE);
  Layout(engine.get(), &paragraph, region.get(), context.get());
  textra_layout_drawer_options_t options{};
  options.struct_size = sizeof(options);
  options.canvas = canvas;
  textra_layout_drawer_t* raw = nullptr;
  Check(textra_layout_drawer_create(&options, &raw));
  std::unique_ptr<textra_layout_drawer_t,
                  decltype(&textra_layout_drawer_destroy)>
      drawer(raw, textra_layout_drawer_destroy);
  uint32_t char_count = 0;
  textra_paragraph_get_char_count(&paragraph, &char_count);
  auto metrics = RegionMetrics(region.get());
  if (start == 0 && end >= char_count) {
    Check(textra_layout_drawer_draw_region(raw, region.get()));
  } else {
    for (uint32_t i = 0; i < metrics.line_count; ++i) {
      textra_text_range_t range{};
      Check(textra_text_line_get_char_range(region.get(), i, &range));
      range.start = std::max(start, range.start);
      range.end = std::min(end, range.end);
      if (range.start < range.end) {
        textra_text_range_t line_range{};
        Check(textra_text_line_get_char_range(region.get(), i, &line_range));
        range.start -= line_range.start;
        range.end -= line_range.start;
        Check(textra_layout_drawer_draw_line(raw, region.get(), i, &range));
      }
    }
  }
  auto paint = NewPaint();
  if (draw_page_bound_) {
    textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
    canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                                 std::min(width, 1000000.f), 500, paint.get());
  }
  if (draw_layouted_bound_) {
    textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_GREEN);
    canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0, metrics.width,
                                 metrics.height, paint.get());
  }
  if (draw_tight_bound_) {
    for (uint32_t i = 0; i < metrics.line_count; ++i) {
      textra_rect_t bounds{};
      Check(textra_text_line_get_bounds(region.get(), i, nullptr, TEXTRA_TRUE,
                                        &bounds));
      textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_RED);
      canvas->callbacks->draw_rect(canvas->native_canvas, bounds.left,
                                   bounds.top, bounds.right, bounds.bottom,
                                   paint.get());
    }
  }
}
std::vector<std::pair<std::string, ParagraphTest::TestCaseFunction>>
ParagraphTest::GetTestCases() {
  static const std::vector<
      std::pair<std::string, ParagraphTest::TestCaseFunction>>
      kTestCases = {
          // human-friendly test name, function
          {"TestLargeImg", &ParagraphTest::TestLargeImg},
          {"TestSupSub", &ParagraphTest::TestSupSub},
          {"BlockTest", &ParagraphTest::BlockTest},
          {"ParagraphBlockTest", &ParagraphTest::ParagraphBlockTest},
          {"TestMultiParagraph", &ParagraphTest::TestMultiParagraph},
          {"TestDecoration", &ParagraphTest::TestDecoration},
          {"TestRTLDecorationBounds", &ParagraphTest::TestRTLDecorationBounds},
          {"TestOneString", &ParagraphTest::TestOneString},
          {"TestLineSpacing", &ParagraphTest::TestLineSpacing},
          {"TestMaxLine", &ParagraphTest::TestMaxLine},
          {"TestPageHeight", &ParagraphTest::TestPageHeight},
          {"TestGhostContent", &ParagraphTest::TestGhostContent},
          {"TestEllipsis", &ParagraphTest::TestEllipsis},
          {"TestWordBreak", &ParagraphTest::TestWordBreak},
          {"TestLigature", &ParagraphTest::TestLigature},
          {"ShapeWithOffsetYTest", &ParagraphTest::ShapeWithOffsetYTest},
          {"TestFontStyle", &ParagraphTest::TestFontStyle},
          {"TestCRLF", &ParagraphTest::TestCRLF},
          {"TestLineBreak", &ParagraphTest::TestLineBreak},
          {"TestLayoutMode", &ParagraphTest::TestLayoutMode},
          {"TestLayoutMode2", &ParagraphTest::TestLayoutMode2},
          {"TestRTLText", &ParagraphTest::TestRTLText},
          {"TestMultiStyleInWord", &ParagraphTest::TestMultiStyleInWord},
          {"TestLetterSpacing", &ParagraphTest::TestLetterSpacing},
          {"TestLineHeight", &ParagraphTest::TestLineHeight},
          {"TestFontCollection", &ParagraphTest::TestFontCollection},
          {"TestLineHeightOverride", &ParagraphTest::TestLineHeightOverride},
          {"TestEmoji", &ParagraphTest::TestEmoji},
          {"TestIntrinsicWidth", &ParagraphTest::TestIntrinsicWidth},
          {"TestLongestLine", &ParagraphTest::TestLongestLine},
          {"TestAlignment", &ParagraphTest::TestAlignment},
          {"TestStartEndAlignmentWithWriteDirection",
           &ParagraphTest::TestStartEndAlignmentWithWriteDirection},
          {"TestBaselineOffset", &ParagraphTest::TestBaselineOffset},
          {"TestPieceDraw", &ParagraphTest::TestPieceDraw},
          {"TestWordBoundary", &ParagraphTest::TestWordBoundary},
          {"TestRunDelegateEllipsis", &ParagraphTest::TestRunDelegateEllipsis},
          {"TestWhiteSpaceBreakLine", &ParagraphTest::TestWhiteSpaceBreakLine},
          {"TestLayoutedWidth", &ParagraphTest::TestLayoutedWidth},
          {"TestCharacterVerticalAlignment",
           &ParagraphTest::TestCharacterVerticalAlignment},
          {"TestParagraphVerticalAlignment",
           &ParagraphTest::TestParagraphVerticalAlignment},
          {"TestItalicFont", &ParagraphTest::TestItalicFont},
          {"TestCJKBreak", &ParagraphTest::TestCJKBreak},
          {"TestAlignWithBBox", &ParagraphTest::TestAlignWithBBox},
          {"TestModifyHAlignAfterLayout",
           &ParagraphTest::TestModifyHAlignAfterLayout},
          {"TestApplyStyleInRange", &ParagraphTest::TestApplyStyleInRange},
          {"TestTextShadow", &ParagraphTest::TestTextShadow},
          {"TestHalfLeading", &ParagraphTest::TestHalfLeading},
          {"TestDominateBaseline", &ParagraphTest::TestDominateBaseline},
          {"TestPunctuationCompression",
           &ParagraphTest::TestPunctuationCompression},
      };
  return kTestCases;
}

std::vector<std::pair<uint32_t, std::string>>
ParagraphTest::GetTestCaseIdAndName() {
  auto test_cases = GetTestCases();
  std::vector<std::pair<uint32_t, std::string>> test_case_list;
  for (size_t idx = 0; idx < test_cases.size(); ++idx) {
    auto [test_name, _] = test_cases[idx];
    test_case_list.emplace_back(idx, test_name);
  }
  return test_case_list;
}

void ParagraphTest::TestWithId(Canvas* canvas, float width, uint32_t test_id) {
  auto test_cases = GetTestCases();
  if (test_id < test_cases.size()) {
    TestCaseFunction test_case_func = std::get<1>(test_cases[test_id]);
    (this->*test_case_func)(canvas, width);
  }
}
void ParagraphTest::DefaultTest(Canvas* canvas) {
  std::string para_content1 =
      "如果上面加上一行。This is a line of English text.\n"
      "上面再加上一行。\n"
      "\"[ Chapter 1 ]\"هذا نص عربي لا معنى له ، فقط لأغراض الاختبار ، طالما "
      "أنه طويل بما فيه الكفاية ، فكل شيء آخر لا يهم.\n"
      "这一句的显示顺序有问题：为了测试所以加了一堆很长很长啥意义都没有的有的没"
      "的。ه ذ 123 ه فقر ةفي  ا للغ ة الع ربي "
      "ة.中间插入了一段阿拉伯文，阿拉伯文中间又插入了阿拉伯数字。(And there is "
      "also English.)\n"
      "ما هي تجربة إدخال中文文本 الصينية\n"
      "ما هي تجربة إدخال中文文本 الصينية所以在这前面又插上一句\n"
      "123 ه فقر ةفي ا للغ";
  std::string para_hebrew = "שלום, זה קטע בעברית.";
  std::string word_hebrew = "שלום שלום";
  std::string para_arabic =
      "مرحبًا ، هذه فقرة باللغة العربية. المسؤول عن المقررات ومفرداتها والمراجع "
      "المعتمدة لها هم السادة أساتذة المقررات بحسب الجدول الآتي في الأسفل.";
  std::string para_content3 =
      "Word 和 WPS "
      "可以说将桌面客户端中的富文本编辑器做到了极致，至今也是功能强大的富文本编"
      "辑器。هذه فقرةفي الل غة العر بي\n"
      "但是它们的设计初衷就是做一款单机的文字处理软件，自然会遇到不支持互联网上"
      "的音视频格式、存储备份依靠本地计算机的文件系统、多人协作依靠文件拷贝等问"
      "题。中华人民共和国 english text 123456 ه ذ ه فقرةفي ا للغة ا لعر بية "
      "This is an english paragraph";
  std::string para_content4 =
      "向 app 的忠实用户，邀请大家一起来找出并修复 app 的 "
      "bug，一起见证 app 的成长。参与内测有机会获得金币、周边等奖励哦。\n4）"
      "“我也有着想要写书的梦想”\n杯里泡枸杞：我是个学生党，但是我也有着想要写书"
      "的梦想。可我不知道怎么做，官方可以实现我的梦想吗？\nLDY：啥时候可以自己"
      "写书？？？\n……\n回答：每个资深书虫都一定动过自己亲自写一本书的念头，如"
      "果你想尝试，可以点开 app 旗下原创文学平台\n";
  std::string para_content5 =
      "如果上面加上一行。This is a line of English "
      "text.\n上面再加上一行。\n\"[ Chapter 1 ]\"هذا نص عربي لا معنى له ، فقط "
      "لأغراض الاختبار ، طالما أنه طويل بما فيه الكفاية ، فكل شيء آخر لا "
      "يهم."
      "这一句的显示顺序有问题：为了测试所以加了一堆很长很长啥意义都没有的有的没"
      "的。ه ذ 123 ه فقر ةفي  ا للغ ة الع ربي "
      "ة.中间插入了一段阿拉伯文，阿拉伯文中间又插入了阿拉伯数字。(And there is "
      "also English.)\nما هي تجربة إدخال中文文本 الصينية ما هي تجربة "
      "إدخال中文文本 الصيني所以在这前面又插上一句123 ه فقر ةفي ا للغ";
  std::string para_content6 =
      "为了测试所以加了一堆很长很长啥意义都没有的有的没的。ه ذ 123 ه فقر ةفي  "
      "ا للغ ة الع ربي ة.中间插入了一段阿拉伯文";
  std::string word_tai = "วิ中";
  std::string para_tai =
      "วิกฤติเศรษฐกิจครั้งร้ายแรงที่สุดของประเทศไทยในปี พ.ศ. 2540 "
      "ทำให้มุมมองของนักธุรกิจขนาดใหญ่ต่อสังคมการเมืองเปลี่ยนแปลงไป  "
      "นักธุรกิจหมดหวังและเริ่มไม่เชื่อมั่นในความรู้ความสามารถของนักการเมืองและพรรคการเมืองในขณ"
      "ะนั้นว่าจะนำพาเศรษฐกิจของประเทศต่อไปได้อย่างราบรื่น\nวิกฤติเศรษฐกิจไม่เพียงแต่ทำลายความ"
      "เชื่อมั่นของกลุ่มทุนขนาดใหญ่ต่อสังคมการเมืองเท่านั้น  "
      "ที่สำคัญทำให้พวกเขาตัดสินใจสร้างพรรคการเมืองของตัวเองขึ้น  "
      "ส่งผลให้บทบาททางการเมืองของพวกเขาเปลี่ยนแปลงไปอย่างสำคัญ กล่าวคือ "
      "จากที่เคยเล่นบทอยู่หลังฉากทางการเมือง  "
      "พวกเขาได้ก้าวออกมาเป็นตัวแสดงบนเวทีทางการเมืองด้วยตัวเอง\nหลังจากก่อตั้งพรรคการเมืองไ"
      "ด้ราว 1 ปี  กลุ่มทุนที่ใช้นโยบายจากลัทธิอรรถประโยชน์ (Utilitarianism) "
      "ที่ว่ารัฐบาลประชาธิปไตยมีหน้าที่ทำให้ประชาชนมีความสุขมากที่สุด  "
      "ก็สามารถชนะการเลือกตั้งอย่างถล่มทลาย  และมีอำนาจติดต่อกันหลายปี  "
      "วาทกรรมของกลุ่มทุนเรื่องเสรีภาพในการแข่งขันอย่างไม่ขีดจำกัด  "
      "ในท้ายที่สุดกลับพบว่าเป็นการเอื้อต่อการแสวงหาสัมปทาน  "
      "และการผูกขาดโครงการขนาดใหญ่ของภาครัฐ";
  std::string para_indi =
      "शैक्षणिक सत्र 2019-20 के लिए निम्नलिखित समितियों का गठन किया जाता है I सम्बंधित "
      "समिति के प्रभारी एवं सदस्यों से निवेदन है कि वे दी गयी जिम्मेदारी को पूर्ण मनोयोग से "
      "निभाये ताकि विद्यालय का चहुमुखी विकास हो सके I सम्बंधित विभाग के लिए के वि सं / "
      "अधोहस्ताक्षरी द्वारा दिए गए / दिए जाने वाले निर्देशों  के अनुसार  निर्धारित समय "
      "सीमाओं का पालन करते हुए प्रदत्त कार्यों को पूरा किया जाए Iयह आदेश दिनांक "
      "06/04/2019 से प्रभावी माना  जाये . यदि विभागों में कोई बदलाव है तो 08/04/2019 "
      "तक सम्बंधित विभाग का चार्ज नवनियुक्त शिक्षक/कर्मचारी/प्रभारी द्वारा ले लिया जाये I";
  std::string word_indi = "शैक्षणिक中国";
  std::string word_chinese = "中国";
  std::string word_arabic_eng = "حبًاABC";
  std::string word_arabic_chinese = "中文حبًا";
  std::string para_mic =
      "中文حبًا\nशैक्षणिक中国\nวิ中\n วิกฤติเศรษฐกิจครั้งร้ายแรงที่สุดของประเทศไทยในปี พ.ศ. "
      "2540 ทำให้มุมมองของนักธุรกิจขนาดใหญ่ต่อสังคมการเมืองเปลี่ยนแปลงไป  "
      "ะนำพาเศรษฐกิจของประเทศต่อไปได้อย่างราบรื่น शैक्षणिक सत्र 2019-20 के लिए "
      "निम्नलिखित समितियों का गठन किया जाता है I सम्बंधित समिति के प्रभारी एवं सदस्यों से "
      "निवेदन है कि वे दी गयी जिम्मेदारी को पूर्ण मनोयोग से निभाये ताकि विद्यालय का "
      "चहुमुखी विकास हो सके I सम्बंधित विभाग के लिए के वि सं / अधोहस्ताक्षरी द्वारा दिए "
      "गए / दिए जाने वाले निर्देशों  के अनुसार  निर्धारित समय सीमाओं का पालन करते हुए "
      "प्रदत्त कार्यों को पूरा किया जाए Iयह आदेश दिनांक 06/04/2019 से प्रभावी माना  जाये "
      ". यदि विभागों में कोई बदलाव है तो 08/04/2019 तक सम्बंधित विभाग का चार्ज "
      "नवनियुक्त शिक्षक/कर्मचारी/प्रभारी द्वारा ले लिया जाये I "
      "加了一堆很长很长。مرحبًا ، هذه فقرة باللغة "
      "العربية."
      "为了测试所以加了一堆很长很长。为了测试所以加了一堆很长很长。שלום, זה "
      "קטע בעברית. Word 和 WPS "
      "可以说将桌面客户端中的富文本编辑器做到了极致，至今也是功能强大的富文本编"
      "辑器。\r  مرحبًا ، هذه فقرة باللغة العربية. المسؤول عن المقررات "
      "ومفرداتها والمراجع المعتمدة لها هم السادة أساتذة المقررات بحسب الجدول "
      "الآتي في الأسفل.";
  std::string word_arabic = "江南：(⸝⸝･᷄ٹ･᷅)";
  std::string word_test = "ⓗⓔⓛⓛⓞ";
  std::string control_text = "zhong\r\f\u2028\n";
  std::vector<std::string> para_content_vec = {
      para_content1,   word_hebrew,
      para_hebrew,     para_arabic,
      para_content3,   para_indi,
      para_tai,        word_tai,
      word_arabic_eng, word_arabic_chinese,
      word_indi,       word_chinese,
      word_arabic,     word_test};

  for (auto& text : para_content_vec) {
    TestSkParagraph(canvas, text);
    TestTTParagraph(canvas, text, test_width);
  }
}
void ParagraphTest::TestSkParagraph(Canvas* canvas, const std::string& text) {}
void ParagraphTest::TestTTParagraph(Canvas* canvas, const std::string& text,
                                    float width) const {
  auto paragraph = NewParagraph();

  ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_write_direction(
        value, TEXTRA_WRITE_DIRECTION_LTR);
  });
  ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_pr = NewStyle();
  textra_style_set_text_size(run_pr.get(), 20);
  textra_paragraph_add_text_run(paragraph.get(), run_pr.get(), text.c_str(),
                                static_cast<uint32_t>(text.length()));

  // auto start = clock();
  DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_DEFINITE,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
  // // LogUtil::E("TTTextLayout Layout cost:%f",
  // //            (clock() - start)*  1000.f / CLOCKS_PER_SEC);
  // LayoutDrawer ld(canvas);
  // ld.DrawLayoutPage(page_list[0].get());
  //
  // auto height = page_list[0]->GetLayoutedHeight();
  // auto width = page_list[0]->GetLayoutedWidth();
  // auto paint = canvas->CreatePainter();
  // paint->SetFillStyle(FillStyle::kStroke);
  // paint->SetColor(0xFFFF0000);
  // canvas->DrawRect(0, 0, width, height, paint.get());
  // width = page_list[0]->GetPageWidth();
  // height = page_list[0]->GetPageHeight();
  // paint->SetColor(0xFF00FF00);
  // canvas->DrawRect(0, 0, width, height, paint.get());
}
void ParagraphTest::DisplayInfo(Canvas* canvas, float width) const {}
void ParagraphTest::BlockTest(Canvas* canvas, float width) const {
  // Note: not implemented
}
void ParagraphTest::ParagraphBlockTest(Canvas* canvas, float width) const {
  // Note: not implemented
}
void ParagraphTest::TestSupSub(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto run_style = NewStyle();
  float base_size = 24;
  std::string content = "中国中国中国中国";
  textra_style_set_text_size(run_style.get(), base_size);
  textra_paragraph_add_text_run(&paragraph, run_style.get(), content.c_str(),
                                static_cast<uint32_t>(content.length()));
  textra_style_set_text_scale(run_style.get(), 0.58);
  textra_style_set_vertical_alignment(run_style.get(),
                                      TEXTRA_CHARACTER_ALIGNMENT_SUPER_SCRIPT);
  content = "上标";
  textra_paragraph_add_text_run(&paragraph, run_style.get(), content.c_str(),
                                static_cast<uint32_t>(content.length()));
  content = "下标";
  textra_style_set_vertical_alignment(run_style.get(),
                                      TEXTRA_CHARACTER_ALIGNMENT_SUB_SCRIPT);
  textra_paragraph_add_text_run(&paragraph, run_style.get(), content.c_str(),
                                static_cast<uint32_t>(content.length()));
  textra_style_set_text_scale(run_style.get(), 1.0f);
  textra_style_set_vertical_alignment(run_style.get(),
                                      TEXTRA_CHARACTER_ALIGNMENT_BASELINE);
  content = "基线";
  textra_paragraph_add_text_run(&paragraph, run_style.get(), content.c_str(),
                                static_cast<uint32_t>(content.length()));
  auto shape = NewShape();
  textra_style_set_vertical_alignment(run_style.get(),
                                      TEXTRA_CHARACTER_ALIGNMENT_SUPER_SCRIPT);
  textra_paragraph_add_shape_run(&paragraph, run_style.get(), shape.get(),
                                 false);
  textra_style_set_vertical_alignment(run_style.get(),
                                      TEXTRA_CHARACTER_ALIGNMENT_SUB_SCRIPT);
  textra_paragraph_add_shape_run(&paragraph, run_style.get(), shape.get(),
                                 false);
  textra_style_set_vertical_alignment(run_style.get(),
                                      TEXTRA_CHARACTER_ALIGNMENT_BASELINE);
  textra_paragraph_add_shape_run(&paragraph, run_style.get(), shape.get(),
                                 false);

  DrawParagraph(canvas, paragraph, width);
}
void ParagraphTest::TestMultiStyleInWord(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_DISTRIBUTED);
  });
  auto run_style = NewStyle();
  float base_size = 24;
  textra_style_set_text_size(run_style.get(), base_size);
  textra_paragraph_add_text_run(&paragraph, run_style.get(), "two egg",
                                static_cast<uint32_t>(std::strlen("two egg")));
  textra_color_t color(TEXTRA_COLOR_BLUE);
  textra_style_set_foreground_color(run_style.get(), color);
  textra_style_set_decoration_type(run_style.get(),
                                   TEXTRA_DECORATION_UNDERLINE);
  color = TEXTRA_COLOR_RED;
  textra_style_set_decoration_color(run_style.get(), color);
  textra_paragraph_add_text_run(&paragraph, run_style.get(), "s",
                                static_cast<uint32_t>(std::strlen("s")));
  color = TEXTRA_COLOR_GREEN;
  textra_style_set_background_color(run_style.get(), color);
  textra_paragraph_add_text_run(&paragraph, run_style.get(), "dse",
                                static_cast<uint32_t>(std::strlen("dse")));
  textra_style_set_decoration_type(run_style.get(), TEXTRA_DECORATION_NONE);
  textra_style_set_background_color(run_style.get(), textra_color_t(0));
  color = TEXTRA_COLOR_BLACK;
  textra_style_set_foreground_color(run_style.get(), color);
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), " qwerqwerqwerqwe",
      static_cast<uint32_t>(std::strlen(" qwerqwerqwerqwe")));
  DrawParagraph(canvas, paragraph, width);
}
void ParagraphTest::TestMultiParagraph(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  float base_size = 24;
  textra_style_set_text_size(run_style.get(), base_size);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph,
     run_style.get(),
      "You can\nhave Word hyphenate\r\nyour text automatically\n", static_cast<uint32_t>(std::strlen("You can\nhave Word hyphenate\r\nyour text automatically\n")));
  // clang-format on
  auto layout = NewLayout(options_);
  auto page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_DEFINITE);
  auto& page = *page_ptr;
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  Layout(layout.get(), &paragraph, &page, context.get());

  DrawRegion(canvas, &page);
}
void ParagraphTest::TestLargeImg(Canvas* canvas, float width) const {
  auto layout = NewLayout(options_);
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto object = NewShape(test_width + 100, 100);
  textra_paragraph_add_text_run(&paragraph, nullptr, "\n",
                                static_cast<uint32_t>(std::strlen("\n")));
  auto page = NewRegion(test_width, test_height, TEXTRA_LAYOUT_MODE_DEFINITE,
                        TEXTRA_LAYOUT_MODE_DEFINITE);
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  Layout(layout.get(), &paragraph, page.get(), context.get());
  DrawParagraph(canvas, paragraph, width);
}
void ParagraphTest::TestOneString(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  float base_size = 24;
  textra_style_set_text_size(run_style.get(), base_size);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph,
     run_style.get(),
      "############################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################", static_cast<uint32_t>(std::strlen("############################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################################")));
  // clang-format on
  //  textra_style_set_text_size(run_style.get(), 48);
  //  paragraph.ApplyStyleInRange(run_style, 4, 3);
  auto layout = NewLayout(options_);
  auto page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_DEFINITE);
  auto& page = *page_ptr;
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  Layout(layout.get(), &paragraph, &page, context.get());

  DrawRegion(canvas, &page);
  auto paint = NewPaint();
  textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
  canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                               RegionMetrics(&page).width,
                               RegionMetrics(&page).height, paint.get());
}
void ParagraphTest::TestLineSpacing(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto font_size = 24;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_JUSTIFY);
  });
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value,
                                                              font_size * 1.5);
  });
  auto run_style = NewStyle();
  textra_style_set_text_size(run_style.get(), font_size);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph,
     run_style.get(),
      "You can have Word hyphenate your text automatically as you type your text, 24.5% or later, in one pass. You can also use manual hyphenation to have Word make hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual hyphenation provides more control.\n"
      "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n", static_cast<uint32_t>(std::strlen("You can have Word hyphenate your text automatically as you type your text, 24.5% or later, in one pass. You can also use manual hyphenation to have Word make hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual hyphenation provides more control.\n"
      "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n")));
  // clang-format on
  auto layout = NewLayout(options_);
  auto page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_DEFINITE);
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());

  DrawRegion(canvas, page_ptr.get());
  auto paint = NewPaint();
  textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
  canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                               RegionMetrics(page_ptr.get()).width, font_size,
                               paint.get());

  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_percent(value, 1);
  });
  page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                       TEXTRA_LAYOUT_MODE_DEFINITE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  textra_text_context_reset(context.get());
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, width, 0);
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                               RegionMetrics(page_ptr.get()).width, font_size,
                               paint.get());
  canvas->callbacks->restore(canvas->native_canvas);
}

void ParagraphTest::TestDecoration(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  textra_style_set_decoration_type(run_style.get(),
                                   TEXTRA_DECORATION_UNDERLINE);
  textra_style_set_decoration_color(run_style.get(),
                                    textra_color_t(0xFF000000));
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "下划线 Underline",
      static_cast<uint32_t>(std::strlen("下划线 Underline")));
  auto layout = NewLayout(options_);
  auto page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_DEFINITE);
  auto& page = *page_ptr;
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  Layout(layout.get(), &paragraph, &page, context.get());

  DrawRegion(canvas, &page);
  auto paint = NewPaint();
  textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
  canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                               RegionMetrics(&page).width,
                               RegionMetrics(&page).height, paint.get());
}

void ParagraphTest::TestRTLDecorationBounds(Canvas* canvas, float width) const {
  canvas->callbacks->save(canvas->native_canvas);
  {
    auto paragraph = NewParagraph();

    ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_write_direction(
          value, TEXTRA_WRITE_DIRECTION_RTL);
    });
    ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_horizontal_alignment(
          value, TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);
    });

    auto decorated_style = NewStyle();
    textra_style_set_text_size(decorated_style.get(), 32);
    textra_style_set_background_color(decorated_style.get(),
                                      textra_color_t(0x332196F3));
    textra_style_set_decoration_type(decorated_style.get(),
                                     TEXTRA_DECORATION_UNDERLINE);
    textra_style_set_decoration_style(decorated_style.get(),
                                      TEXTRA_LINE_STYLE_SOLID);
    textra_style_set_decoration_color(decorated_style.get(),
                                      textra_color_t(0xFFCC3300));
    textra_paragraph_add_text_run(
        paragraph.get(), decorated_style.get(), "abc שלום",
        static_cast<uint32_t>(std::strlen("abc שלום")));

    auto normal_style = NewStyle();
    textra_style_set_text_size(normal_style.get(), 32);
    textra_paragraph_add_text_run(paragraph.get(), normal_style.get(), " def",
                                  static_cast<uint32_t>(std::strlen(" def")));

    DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
  }

  canvas->callbacks->translate(canvas->native_canvas, 0, 120);
  {
    draw_page_bound_ = false;
    draw_tight_bound_ = true;
    auto paragraph = NewParagraph();
    ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_horizontal_alignment(
          value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
    });

    auto label_style = NewStyle();
    textra_style_set_text_size(label_style.get(), 32);
    textra_paragraph_add_text_run(
        paragraph.get(), label_style.get(), "Italic tight bounds: ",
        static_cast<uint32_t>(std::strlen("Italic tight bounds: ")));

    auto italic_style = NewStyle();
    textra_style_set_text_size(italic_style.get(), 32);
    textra_style_set_italic(italic_style.get(), true);
    textra_style_set_background_color(italic_style.get(),
                                      textra_color_t(0x33FF9800));
    textra_style_set_decoration_type(italic_style.get(),
                                     TEXTRA_DECORATION_UNDERLINE);
    textra_style_set_decoration_style(italic_style.get(),
                                      TEXTRA_LINE_STYLE_DASHED);
    textra_style_set_decoration_color(italic_style.get(),
                                      textra_color_t(0xFF1B5E20));
    textra_style_set_decoration_element_length(italic_style.get(), 8.f);
    textra_style_set_decoration_gap_length(italic_style.get(), 4.f);
    textra_style_set_decoration_side_margin(italic_style.get(), 2.f);
    textra_paragraph_add_text_run(paragraph.get(), italic_style.get(), "abcdef",
                                  static_cast<uint32_t>(std::strlen("abcdef")));

    DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
  }
  canvas->callbacks->restore(canvas->native_canvas);
}

void ParagraphTest::TestMaxLine(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto font_size = 24;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 3);
  });
  auto run_style = NewStyle();
  textra_style_set_text_size(run_style.get(), font_size);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph,
     run_style.get(),
      "You can have Word hyphenate your text automatically as you type your text, 24.5% or later, in one pass. You can also use manual hyphenation to have Word make hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual hyphenation provides more control.\n"
      "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n", static_cast<uint32_t>(std::strlen("You can have Word hyphenate your text automatically as you type your text, 24.5% or later, in one pass. You can also use manual hyphenation to have Word make hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual hyphenation provides more control.\n"
      "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n")));
  // clang-format on
  auto layout = NewLayout(options_);
  auto page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_DEFINITE);
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());

  DrawRegion(canvas, page_ptr.get());
  auto paint = NewPaint();
  textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
  canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                               RegionMetrics(page_ptr.get()).width, font_size,
                               paint.get());

  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 0);
  });
  page_ptr = NewRegion(width, 10000, TEXTRA_LAYOUT_MODE_DEFINITE,
                       TEXTRA_LAYOUT_MODE_DEFINITE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  textra_text_context_reset(context.get());
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, width, 0);
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0,
                               RegionMetrics(page_ptr.get()).width, font_size,
                               paint.get());
  canvas->callbacks->restore(canvas->native_canvas);
}
void ParagraphTest::TestPageHeight(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto font_size = 24;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  textra_style_set_text_size(run_style.get(), font_size);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph,
     run_style.get(),
      "You can have Word hyphenate your text automatically as you type your text, 24.5% or later, in one pass. You can also use manual hyphenation to have Word make hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual hyphenation provides more control.\n"
      "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n", static_cast<uint32_t>(std::strlen("You can have Word hyphenate your text automatically as you type your text, 24.5% or later, in one pass. You can also use manual hyphenation to have Word make hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual hyphenation provides more control.\n"
      "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n")));
  // clang-format on
  auto context = NewContext();

  auto paint = NewPaint();
  textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
  auto page_ptr = NewRegion(width, 50, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_DEFINITE);

  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  auto layout = NewLayout(options_);
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(
      canvas->native_canvas, 0, 0, RegionMetrics(page_ptr.get()).width,
      RegionMetrics(page_ptr.get()).height, paint.get());

  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 0);
  });
  page_ptr = NewRegion(width, 40, TEXTRA_LAYOUT_MODE_DEFINITE,
                       TEXTRA_LAYOUT_MODE_DEFINITE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  textra_text_context_reset(context.get());
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, width, 0);
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(
      canvas->native_canvas, 0, 0, RegionMetrics(page_ptr.get()).width,
      RegionMetrics(page_ptr.get()).height, paint.get());
  canvas->callbacks->restore(canvas->native_canvas);

  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 0);
  });
  page_ptr = NewRegion(width, 40, TEXTRA_LAYOUT_MODE_DEFINITE,
                       TEXTRA_LAYOUT_MODE_DEFINITE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, true);
  textra_text_context_reset(context.get());
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, 2 * width, 0);
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(
      canvas->native_canvas, 0, 0, RegionMetrics(page_ptr.get()).width,
      RegionMetrics(page_ptr.get()).height, paint.get());
  canvas->callbacks->restore(canvas->native_canvas);

  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 0);
  });
  page_ptr = NewRegion(width, 10, TEXTRA_LAYOUT_MODE_DEFINITE,
                       TEXTRA_LAYOUT_MODE_DEFINITE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  textra_text_context_reset(context.get());
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, 0 * width, 100);
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(
      canvas->native_canvas, 0, 0, RegionMetrics(page_ptr.get()).width,
      RegionMetrics(page_ptr.get()).height, paint.get());
  canvas->callbacks->restore(canvas->native_canvas);

  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 0);
  });
  page_ptr = NewRegion(width, 10, TEXTRA_LAYOUT_MODE_DEFINITE,
                       TEXTRA_LAYOUT_MODE_DEFINITE);
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, true);
  textra_text_context_reset(context.get());
  Layout(layout.get(), &paragraph, page_ptr.get(), context.get());
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, 1 * width, 100);
  DrawRegion(canvas, page_ptr.get());
  canvas->callbacks->draw_rect(
      canvas->native_canvas, 0, 0, RegionMetrics(page_ptr.get()).width,
      RegionMetrics(page_ptr.get()).height, paint.get());
  canvas->callbacks->restore(canvas->native_canvas);
}
void ParagraphTest::TestGhostContent(Canvas* canvas, float width) const {
  // Note: not implemented
}
void ParagraphTest::TestLetterSpacing(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  textra_style_set_text_size(run_style.get(), 24);
  textra_style_set_letter_spacing(run_style.get(), 0);
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "letter-spacing:0\n",
      static_cast<uint32_t>(std::strlen("letter-spacing:0\n")));
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "中国人民共和国 letter-spacing:5\n",
      static_cast<uint32_t>(std::strlen("中国人民共和国 letter-spacing:5\n")));
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "letter-spacing:5\n",
      static_cast<uint32_t>(std::strlen("letter-spacing:5\n")));
  textra_style_set_letter_spacing(run_style.get(), 5);
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "中国人民共和国 letter-spacing:5\n",
      static_cast<uint32_t>(std::strlen("中国人民共和国 letter-spacing:5\n")));
  textra_style_set_letter_spacing(run_style.get(), 0);
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "letter-spacing:-5\n",
      static_cast<uint32_t>(std::strlen("letter-spacing:-5\n")));
  textra_style_set_letter_spacing(run_style.get(), -5);
  textra_paragraph_add_text_run(
      &paragraph, run_style.get(), "中国人民共和国 letter-spacing:-5\n",
      static_cast<uint32_t>(std::strlen("中国人民共和国 letter-spacing:-5\n")));
  DrawParagraph(canvas, paragraph, width);
}
void ParagraphTest::TestEllipsis(Canvas* canvas, float width) const {
  auto paragraph_style = NewParagraphStyle();
  textra_paragraph_style_set_horizontal_alignment(
      paragraph_style.get(), TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  textra_paragraph_style_set_ellipsis(paragraph_style.get(), "…", 3);
  auto paragraph = NewParagraph();
  textra_paragraph_set_paragraph_style(paragraph.get(), paragraph_style.get());
  auto run_style = NewStyle();
  float base_size = 24;
  textra_style_set_text_size(run_style.get(), base_size);
  // clang-format off
  textra_paragraph_add_text_run(paragraph.get(),
     run_style.get(),
      "可以说将桌面客户端中的富文本编辑器做到了极致，至今也是功能强大的富文本编辑器”\n", static_cast<uint32_t>(std::strlen("可以说将桌面客户端中的富文本编辑器做到了极致，至今也是功能强大的富文本编辑器”\n")));
  // clang-format on
  DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_AT_MOST);

  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  textra_paragraph_style_set_max_lines(paragraph_style.get(), 1);
  textra_paragraph_set_paragraph_style(paragraph.get(), paragraph_style.get());
  DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_AT_MOST);

  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  paragraph = NewParagraph();
  textra_paragraph_set_paragraph_style(paragraph.get(), paragraph_style.get());
  // bad case: \n in paragraph will not work with at most
  textra_paragraph_add_text_run(
      paragraph.get(), run_style.get(),
      "可以\n说将桌面客户端中的富文本编辑器做到了极致，至今也"
      "是功能强大的富文本编辑器”\n",
      static_cast<uint32_t>(
          std::strlen("可以\n说将桌面客户端中的富文本编辑器做到了极致，至今也"
                      "是功能强大的富文本编辑器”\n")));
  DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_AT_MOST);

  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  textra_paragraph_style_set_horizontal_alignment(
      paragraph_style.get(), TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);
  textra_paragraph_set_paragraph_style(paragraph.get(), paragraph_style.get());
  DrawParagraph(canvas, *paragraph, width, TEXTRA_LAYOUT_MODE_AT_MOST);
}
void ParagraphTest::TestWordBreak(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  float base_size = 24;
  textra_style_set_text_size(run_style.get(), base_size);
  textra_style_set_word_break(run_style.get(), TEXTRA_WORD_BREAK_BREAK_ALL);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph, run_style.get(),
    "You can have Word hyphenate your text automatically as you type your text, "
    "24.5% or later, in one pass. You can also use manual hyphenation to have Word make "
    "hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual "
    "hyphenation provides more control.\n"
    "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n", static_cast<uint32_t>(std::strlen("You can have Word hyphenate your text automatically as you type your text, "
    "24.5% or later, in one pass. You can also use manual hyphenation to have Word make "
    "hyphenation suggestions. Automatic hyphenation is quicker and easier, although manual "
    "hyphenation provides more control.\n"
    "“哦...emm...brotherbrother...dont...kill...me...no...no...no...”\n")));
  // clang-format on
  DrawParagraph(canvas, paragraph, width);
}

void ParagraphTest::TestLigature(Canvas* canvas, float width) const {
#ifdef ANDROID
#else
  // auto fc = std::make_shared<FontCollection>();
  // auto font_mgr = std::make_shared<TestFontMgr>(
  //     std::vector<std::shared_ptr<Typeface>>{TFH_DEFAULT});
  // fc->SetDefaultFontManager(FontManager::RefDefault());
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  auto run_style = NewStyle();
  float base_size = 24;
  textra_style_set_text_size(run_style.get(), base_size);
  // clang-format off
  textra_paragraph_add_text_run(&paragraph, run_style.get(),
    "This is a long and\n Honorificabilitudinitatibus", static_cast<uint32_t>(std::strlen("This is a long and\n Honorificabilitudinitatibus")));
  // clang-format on
  DrawParagraph(canvas, paragraph, width);
#endif
}

void ParagraphTest::ShapeWithOffsetYTest(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto default_rpr = NewStyle();
  textra_style_set_text_size(default_rpr.get(), 24);
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, default_rpr.get());
  });
  textra_paragraph_add_text_run(&paragraph, nullptr, "一二三\n",
                                static_cast<uint32_t>(std::strlen("一二三\n")));
  textra_paragraph_add_text_run(&paragraph, nullptr, "四五六",
                                static_cast<uint32_t>(std::strlen("四五六")));
  auto footnote_shape = NewShape(10, 10);
  // todo: the y offset doesn't work here
  textra_paragraph_add_shape_run(&paragraph, nullptr, footnote_shape.get(),
                                 false);
  DrawParagraph(canvas, paragraph, width);
}
#define EXPECT_EQ(x, y) x
#define EXPECT_FLOAT_EQ(x, y) x
void ParagraphTest::TestFontStyle(Canvas* canvas, float width) const {
  auto default_rpr = NewStyle();
  textra_style_set_text_size(default_rpr.get(), 24);
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, default_rpr.get());
  });
  auto font_size_rpr = NewStyle();
  textra_style_set_text_size(font_size_rpr.get(), 30);
  textra_paragraph_add_text_run(
      &paragraph, font_size_rpr.get(), "字体大小\n",
      static_cast<uint32_t>(std::strlen("字体大小\n")));
  auto font_color_rpr = NewStyle();
  textra_style_set_foreground_color(font_color_rpr.get(),
                                    textra_color_t(0xFF00FF00));
  textra_paragraph_add_text_run(
      &paragraph, font_color_rpr.get(), "字体颜色\n",
      static_cast<uint32_t>(std::strlen("字体颜色\n")));
  auto font_background_color_rpr = NewStyle();
  textra_style_set_background_color(font_background_color_rpr.get(),
                                    textra_color_t(0xFFFF0000));
  textra_paragraph_add_text_run(
      &paragraph, font_background_color_rpr.get(), "字体背景颜色\n",
      static_cast<uint32_t>(std::strlen("字体背景颜色\n")));
  auto font_weight_rpr = NewStyle();
  textra_style_set_bold(font_weight_rpr.get(), true);
  textra_paragraph_add_text_run(
      &paragraph, font_weight_rpr.get(), "字体粗细\n",
      static_cast<uint32_t>(std::strlen("字体粗细\n")));
  // TODO(hfuttyh): italic not working
  auto font_italic_rpr = NewStyle();
  textra_style_set_italic(font_italic_rpr.get(), true);
  textra_paragraph_add_text_run(&paragraph, font_italic_rpr.get(), "斜体字",
                                static_cast<uint32_t>(std::strlen("斜体字")));
  textra_style_set_italic(font_italic_rpr.get(), false);
  textra_paragraph_add_text_run(
      &paragraph, font_italic_rpr.get(), "斜体后文本\n",
      static_cast<uint32_t>(std::strlen("斜体后文本\n")));
  auto decorator_rpr = NewStyle();
  textra_style_set_decoration_type(decorator_rpr.get(),
                                   TEXTRA_DECORATION_UNDERLINE);
  textra_style_set_decoration_color(decorator_rpr.get(),
                                    textra_color_t(0xFF00FF00));
  textra_paragraph_add_text_run(&paragraph, decorator_rpr.get(), "下划线\n",
                                static_cast<uint32_t>(std::strlen("下划线\n")));
  auto text_stroke = NewStyle();
  textra_paragraph_add_text_run(
      &paragraph, text_stroke.get(),
      "文本描边:", static_cast<uint32_t>(std::strlen("文本描边:")));
  textra_style_set_text_stroke(text_stroke.get(), TEXTRA_COLOR_GREEN, 0.5);
  textra_paragraph_add_text_run(
      &paragraph, text_stroke.get(), "中国人, abc\n",
      static_cast<uint32_t>(std::strlen("中国人, abc\n")));
  auto skew = NewStyle();
  textra_paragraph_add_text_run(
      &paragraph, skew.get(),
      "skew倾斜:", static_cast<uint32_t>(std::strlen("skew倾斜:")));
  textra_style_set_text_skew(skew.get(), -0.25);
  textra_paragraph_add_text_run(&paragraph, skew.get(), "往前倾斜",
                                static_cast<uint32_t>(std::strlen("往前倾斜")));
  textra_style_set_text_skew(skew.get(), 0.25);
  textra_paragraph_add_text_run(
      &paragraph, skew.get(), "往后倾斜\n",
      static_cast<uint32_t>(std::strlen("往后倾斜\n")));
  DrawParagraph(canvas, paragraph, width);
}
void ParagraphTest::TestCRLF(Canvas* canvas, float width) const {
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  auto default_rpr = NewStyle();
  textra_style_set_text_size(default_rpr.get(), 24);
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, default_rpr.get());
  });
  textra_paragraph_add_text_run(
      &paragraph, nullptr, "硬换行\\n\n软换行\\r\r四五六",
      static_cast<uint32_t>(std::strlen("硬换行\\n\n软换行\\r\r四五六")));
  DrawParagraph(canvas, paragraph, width);
}

void ParagraphTest::TestLineBreak(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto paragraph_ptr = NewParagraph();
  auto& paragraph = *paragraph_ptr;
  ModifyParagraphStyle(&paragraph, [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  const auto* str = "thisisalongword";
  const int times = static_cast<int>(width / 24 / 9);
  std::string string;
  for (int i = 0; i < times; i++) {
    string += str;
    string += " ";
  }
  textra_paragraph_add_text_run(&paragraph, nullptr, string.c_str(),
                                static_cast<uint32_t>(string.length()));
  textra_paragraph_add_text_run(&paragraph, nullptr, string.c_str(),
                                static_cast<uint32_t>(string.length()));
  textra_paragraph_add_text_run(&paragraph, nullptr, string.c_str(),
                                static_cast<uint32_t>(string.length()));
  DrawParagraph(canvas, paragraph, width);
}
void ParagraphTest::TestLayoutMode(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 48);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  const auto* str = "根据《Global Change Biology》上的一项研究🇨🇳";
  textra_paragraph_add_text_run(para.get(), nullptr, str,
                                static_cast<uint32_t>(std::strlen(str)));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST);
  canvas->callbacks->translate(canvas->native_canvas, 0, 200);
  DrawParagraph(canvas, *para, std::numeric_limits<float>::max(),
                TEXTRA_LAYOUT_MODE_AT_MOST);
  canvas->callbacks->translate(canvas->native_canvas, 0, 200);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_CENTER);
  });
  DrawParagraph(canvas, *para, std::numeric_limits<float>::max(),
                TEXTRA_LAYOUT_MODE_AT_MOST);
}
void ParagraphTest::TestLayoutMode2(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_CENTER);
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "根据《Global Change Biology》上的一项研究根据《Global Change "
      "Biology》上的一项研究根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(std::strlen(
          "根据《Global Change Biology》上的一项研究根据《Global Change "
          "Biology》上的一项研究根据《Global Change Biology》上的一项研究")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST);
  canvas->callbacks->translate(canvas->native_canvas, 0, 200);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST);
}

void ParagraphTest::TestRTLText(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  //  const auto* str = "أنا معجب كبير!";
  const auto* str =
      "!أنا معجب Hello كبير\nאני מעריץ/ה גדול/ה!\nمیں بہت بڑا مداح ہوں!\nأنا "
      "معجب كبير!";
  std::string he = "אני מעריץ/ה גדול/ה!";
  std::string ur = "میں بہت بڑا مداح ہوں!";
  std::string arabic = "أنا معجب كبير!";
  std::string test_str =
      "هذا نص عربي لا معنى له ، فقط لأغراض الاختبار ، طالما أنه طويل بما فيه "
      "الكفاية ، فكل شيء آخر لا يهم";
  std::string cjk = "一段中文";
  std::string eng = "hello world";
  std::string emoji = "🤗🤗🤗";
  std::string cyrillic = "Кириллица";

  std::string para_content5 =
      "如果上面加上一行。This is a line of English "
      "text.\n上面再加上一行。\n\"[ Chapter 1 ]\"هذا نص عربي لا معنى له ، فقط "
      "لأغراض الاختبار ، طالما أنه طويل بما فيه الكفاية ، فكل شيء آخر لا "
      "يهم."
      "这一句的显示顺序有问题：为了测试所以加了一堆很长很长啥意义都没有的有的没"
      "的。ه ذ 123 ه فقر ةفي  ا للغ ة الع ربي "
      "ة.中间插入了一段阿拉伯文，阿拉伯文中间又插入了阿拉伯数字。(And there is "
      "also English.)\nما هي تجربة إدخال中文文本 الصينية ما هي تجربة "
      "إدخال中文文本 الصيني所以在这前面又插上一句123 ه فقر ةفي ا للغ";

  auto ppp = "عربي";

  auto multi_fallback = cjk + emoji + cyrillic + eng + cjk;

  textra_paragraph_add_text_run(para.get(), style.get(), str,
                                static_cast<uint32_t>(std::strlen(str)));
  DrawParagraph(canvas, *para, width);
}

void ParagraphTest::TestLineHeight(Canvas* canvas, float width) const {
  canvas->callbacks->save(canvas->native_canvas);
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 12);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 5);
  });
  auto shape = NewShape(10, 10);
  textra_paragraph_add_shape_run(para.get(), style.get(), shape.get(), false);
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "根据《Global Change Biology》上的一项研究根据《Global Change "
      "Biology》上的一项研究根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(std::strlen(
          "根据《Global Change Biology》上的一项研究根据《Global Change "
          "Biology》上的一项研究根据《Global Change Biology》上的一项研究")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 10);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 20);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_at_least(value, 5);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_at_least(value, 10);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_at_least(value, 20);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->restore(canvas->native_canvas);
  canvas->callbacks->save(canvas->native_canvas);
  canvas->callbacks->translate(canvas->native_canvas, width, 0);
  auto image = NewShape(20, 20);
  para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 5);
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr, "根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(
          std::strlen("根据《Global Change Biology》上的一项研究")));
  textra_paragraph_add_shape_run(para.get(), nullptr, image.get(), false);
  textra_paragraph_add_text_run(
      para.get(), nullptr, "根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(
          std::strlen("根据《Global Change Biology》上的一项研究")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 10);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 20);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_at_least(value, 5);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_at_least(value, 10);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_at_least(value, 20);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->restore(canvas->native_canvas);
}

void ParagraphTest::TestFontCollection(Canvas* canvas, float width) const {
  if (!options_.default_font_manager) return;
  auto source = *options_.default_font_manager;
  auto callbacks = *source.manager_callbacks;
  struct State {
    textra_font_manager_options_t source;
    const char* family;
  };
  State state{source, "NotoSansCJK"};
  callbacks.destroy = [](void*, void*) {};
  callbacks.match_family_style = [](void*, void* object, const char*,
                                    const textra_font_style_t* style,
                                    void** out) {
    const auto& state = *static_cast<State*>(object);
    return state.source.manager_callbacks->match_family_style(
        state.source.userdata, state.source.font_manager, state.family, style,
        out);
  };
  callbacks.match_family_style_literal = callbacks.match_family_style;
  callbacks.match_generic_family = callbacks.match_family_style;
  callbacks.legacy_make_typeface = callbacks.match_family_style;
  callbacks.legacy_make_typeface_literal = callbacks.match_family_style;
  callbacks.match_family_style_character =
      [](void*, void* object, const char*, const textra_font_style_t* style,
         const char* const* languages, uint32_t count, uint32_t character,
         void** out) {
        const auto& state = *static_cast<State*>(object);
        return state.source.manager_callbacks->match_family_style_character(
            state.source.userdata, state.source.font_manager, state.family,
            style, languages, count, character, out);
      };
  callbacks.count_families = [](void*, void*, int32_t* out) {
    *out = 1;
    return TEXTRA_STATUS_OK;
  };
  callbacks.make_from_file = [](void*, void* object, const char* path,
                                int32_t index, void** out) {
    const auto& source = static_cast<State*>(object)->source;
    return source.manager_callbacks->make_from_file(
        source.userdata, source.font_manager, path, index, out);
  };
  callbacks.get_native_font = [](void*, void* object, void* face,
                                 const void** out) {
    const auto& source = static_cast<State*>(object)->source;
    if (source.manager_callbacks->get_native_font)
      return source.manager_callbacks->get_native_font(
          source.userdata, source.font_manager, face, out);
    return source.typeface_callbacks->get_native_font(source.userdata, face,
                                                      out);
  };
  callbacks.create_typeface_from_native_font =
      [](void*, void* object, const void* token, void** out) {
        const auto& source = static_cast<State*>(object)->source;
        if (!source.manager_callbacks->create_typeface_from_native_font) {
          *out = nullptr;
          return TEXTRA_STATUS_UNSUPPORTED;
        }
        return source.manager_callbacks->create_typeface_from_native_font(
            source.userdata, source.font_manager, token, out);
      };
  auto manager = source;
  manager.font_manager = &state;
  manager.manager_callbacks = &callbacks;
  auto options = options_;
  options.default_font_manager = &manager;
  auto paragraph = NewParagraph();
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  const char text[] = "This is a FontCollection Test";
  Check(textra_paragraph_add_text_run(paragraph.get(), style.get(), text,
                                      sizeof(text) - 1));
  State asset_state{source, "Inter"};
  auto asset_manager = manager;
  asset_manager.font_manager = &asset_state;
  auto draw = [&](bool use_asset) {
    auto layout_options = options;
    if (use_asset) layout_options.asset_font_manager = &asset_manager;
    ParagraphTest renderer(layout_options);
    renderer.DrawParagraph(canvas, *paragraph, width,
                           TEXTRA_LAYOUT_MODE_DEFINITE,
                           TEXTRA_LAYOUT_MODE_DEFINITE);
  };
  draw(false);
  canvas->callbacks->translate(canvas->native_canvas, 0, 200);
  draw(true);
}

void ParagraphTest::TestLineHeightOverride(Canvas* canvas, float width) const {
  canvas->callbacks->save(canvas->native_canvas);
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 12);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_override(value, true);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_percent(value, 1);
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "根据《Global Change Biology》上的一项研究根据《Global Change "
      "Biology》上的一项研究根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(std::strlen(
          "根据《Global Change Biology》上的一项研究根据《Global Change "
          "Biology》上的一项研究根据《Global Change Biology》上的一项研究")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_override(value, false);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_px_exact(value, 12);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE);
  canvas->callbacks->restore(canvas->native_canvas);
}
void ParagraphTest::TestEmoji(Canvas* canvas, float width) const {
  const char* content = "🤗🤗🤗测试中文能看到中文吗🤗🤗🤗";
  TestTTParagraph(canvas, content, width);
}

void ParagraphTest::TestIntrinsicWidth(Canvas* canvas, float width) const {
  const char* content = "测试文本一\n测 试 文 本 二\n";
  const char* content2 = "测 试 文 本 二\n";
  auto layout = NewLayout(options_);
  auto context = NewContext();
  textra_text_context_reset(context.get());
  auto paragraph = NewParagraph();
  auto pstyle = NewParagraphStyle();
  textra_paragraph_style_set_horizontal_alignment(
      pstyle.get(), TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);
  textra_paragraph_set_paragraph_style(paragraph.get(), pstyle.get());
  textra_paragraph_add_text_run(paragraph.get(), nullptr, content,
                                static_cast<uint32_t>(std::strlen(content)));
  auto page_ptr = NewRegion(width, 500, TEXTRA_LAYOUT_MODE_AT_MOST,
                            TEXTRA_LAYOUT_MODE_AT_MOST);
  Layout(layout.get(), paragraph.get(), page_ptr.get(), context.get());

  auto paragraph2 = NewParagraph();
  auto pstyle2 = NewParagraphStyle();
  textra_paragraph_style_set_horizontal_alignment(
      pstyle2.get(), TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);
  textra_paragraph_set_paragraph_style(paragraph2.get(), pstyle2.get());
  textra_paragraph_add_text_run(paragraph2.get(), nullptr, content2,
                                static_cast<uint32_t>(std::strlen(content2)));
  auto page_ptr2 = NewRegion(width, 500, TEXTRA_LAYOUT_MODE_AT_MOST,
                             TEXTRA_LAYOUT_MODE_AT_MOST);
  textra_text_context_reset(context.get());
  Layout(layout.get(), paragraph2.get(), page_ptr2.get(), context.get());
  float width1 = 0;
  textra_paragraph_get_intrinsic_widths(paragraph.get(), nullptr, &width1);
  float width2 = 0;
  textra_paragraph_get_intrinsic_widths(paragraph2.get(), nullptr, &width2);
  assert(width1 == width2);
}

void ParagraphTest::TestLongestLine(Canvas* canvas, float width) const {
  const char* content = "测试文本一\n测 试 文 本 二\n";
  const char* content2 = "测 试 文 本 二\n";
  auto layout = NewLayout(options_);
  auto paragraph = NewParagraph();
  auto pstyle = NewParagraphStyle();
  textra_paragraph_style_set_horizontal_alignment(
      pstyle.get(), TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);
  textra_paragraph_set_paragraph_style(paragraph.get(), pstyle.get());
  textra_paragraph_add_text_run(paragraph.get(), nullptr, content,
                                static_cast<uint32_t>(std::strlen(content)));
  auto page_ptr = NewRegion(width, 500, TEXTRA_LAYOUT_MODE_AT_MOST,
                            TEXTRA_LAYOUT_MODE_AT_MOST);
  auto context = NewContext();
  Layout(layout.get(), paragraph.get(), page_ptr.get(), context.get());

  auto paragraph2 = NewParagraph();
  auto pstyle2 = NewParagraphStyle();
  textra_paragraph_style_set_horizontal_alignment(
      pstyle2.get(), TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  textra_paragraph_set_paragraph_style(paragraph2.get(), pstyle2.get());
  textra_paragraph_add_text_run(paragraph2.get(), nullptr, content2,
                                static_cast<uint32_t>(std::strlen(content2)));
  auto page_ptr2 = NewRegion(width, 500, TEXTRA_LAYOUT_MODE_AT_MOST,
                             TEXTRA_LAYOUT_MODE_AT_MOST);
  textra_text_context_reset(context.get());
  Layout(layout.get(), paragraph2.get(), page_ptr2.get(), context.get());
  auto width1 = RegionMetrics(page_ptr.get()).width;
  auto width2 = RegionMetrics(page_ptr2.get()).width;
  assert(width1 == width2);
}
void ParagraphTest::TestAlignment(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);
  });

  std::string para_content5 = R"(如果上面加上一行。
This is a line of English
下面是一段比较长的中文文本，并且会在段中间换行，用来看多行文本的对齐效果。
The following is a relatively long English text, and it will wrap in the middle of the paragraph content.
)";
  textra_paragraph_add_text_run(
      para.get(), style.get(), para_content5.c_str(),
      static_cast<uint32_t>(std::strlen(para_content5.c_str())));
  DrawParagraph(canvas, *para, width);
  canvas->callbacks->translate(canvas->native_canvas, 0, 300);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_JUSTIFY);
  });
  DrawParagraph(canvas, *para, width);
}

void ParagraphTest::TestStartEndAlignmentWithWriteDirection(Canvas* canvas,
                                                            float width) const {
  struct AlignmentCase {
    const char* text;
    textra_write_direction_t write_direction;
    textra_horizontal_alignment_t alignment;
    bool expect_left;
    uint32_t background_color;
  };

  const AlignmentCase kCases[] = {
      {"LTR start", TEXTRA_WRITE_DIRECTION_LTR,
       TEXTRA_HORIZONTAL_ALIGNMENT_START, true, 0x2200AA66},
      {"LTR end", TEXTRA_WRITE_DIRECTION_LTR, TEXTRA_HORIZONTAL_ALIGNMENT_END,
       false, 0x22DD6633},
      {"RTL start", TEXTRA_WRITE_DIRECTION_RTL,
       TEXTRA_HORIZONTAL_ALIGNMENT_START, false, 0x2200AA66},
      {"RTL end", TEXTRA_WRITE_DIRECTION_RTL, TEXTRA_HORIZONTAL_ALIGNMENT_END,
       true, 0x22DD6633},
      {"abc \xD7\x90\xD7\x91\xD7\x92", TEXTRA_WRITE_DIRECTION_AUTO,
       TEXTRA_HORIZONTAL_ALIGNMENT_START, true, 0x2200AA66},
      {"abc \xD7\x90\xD7\x91\xD7\x92", TEXTRA_WRITE_DIRECTION_AUTO,
       TEXTRA_HORIZONTAL_ALIGNMENT_END, false, 0x22DD6633},
      {"\xD7\x90\xD7\x91\xD7\x92 abc", TEXTRA_WRITE_DIRECTION_AUTO,
       TEXTRA_HORIZONTAL_ALIGNMENT_START, false, 0x2200AA66},
      {"\xD7\x90\xD7\x91\xD7\x92 abc", TEXTRA_WRITE_DIRECTION_AUTO,
       TEXTRA_HORIZONTAL_ALIGNMENT_END, true, 0x22DD6633},
  };

  const float page_width = width > 220.f ? width : 220.f;
  const float page_height = 35.f;
  const float page_gap = 6.f;
  const float position_tolerance = 0.5f;

  canvas->callbacks->save(canvas->native_canvas);
  for (const auto& test_case : kCases) {
    auto style = NewStyle();
    textra_style_set_text_size(style.get(), 24);
    textra_style_set_background_color(
        style.get(), textra_color_t(test_case.background_color));

    auto paragraph = NewParagraph();

    ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_write_direction(
          value, test_case.write_direction);
    });
    ModifyParagraphStyle(paragraph.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_horizontal_alignment(
          value, test_case.alignment);
    });
    textra_paragraph_add_text_run(
        paragraph.get(), style.get(), test_case.text,
        static_cast<uint32_t>(std::strlen(test_case.text)));

    auto layout = NewLayout(options_);
    auto context = NewContext();
    textra_text_context_set_feature(
        context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
    textra_text_context_set_feature(
        context.get(), TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
    auto page = NewRegion(page_width, page_height, TEXTRA_LAYOUT_MODE_DEFINITE,
                          TEXTRA_LAYOUT_MODE_AT_MOST);
    Layout(layout.get(), paragraph.get(), page.get(), context.get());

    assert(RegionMetrics(page.get()).line_count == 1u);
    textra_text_line_metrics_t line{};
    Check(textra_text_line_get_metrics(page.get(), 0, &line));

    if (test_case.expect_left) {
      assert(std::fabs(line.bounds.left) < position_tolerance);
    } else {
      assert(std::fabs(line.bounds.right - page_width) < position_tolerance);
    }

    DrawRegion(canvas, page.get());

    auto paint = NewPaint();
    textra_paint_set_stroke_color(paint.get(), TEXTRA_COLOR_BLACK);
    canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0, page_width,
                                 page_height, paint.get());
    textra_paint_set_stroke_color(paint.get(), textra_color_t(0xFF1E88E5));
    canvas->callbacks->draw_line(canvas->native_canvas, 0, 0, 0, page_height,
                                 paint.get());
    textra_paint_set_stroke_color(paint.get(), textra_color_t(0xFFD81B60));
    canvas->callbacks->draw_line(canvas->native_canvas, page_width, 0,
                                 page_width, page_height, paint.get());

    canvas->callbacks->translate(canvas->native_canvas, 0,
                                 page_height + page_gap);
  }
  canvas->callbacks->restore(canvas->native_canvas);
}

void ParagraphTest::TestBaselineOffset(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_override(value, true);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_line_height_in_percent(value, 1.3);
  });

  std::string para_content5 = "如果上面加上一行。";
  textra_paragraph_add_text_run(
      para.get(), style.get(), para_content5.c_str(),
      static_cast<uint32_t>(std::strlen(para_content5.c_str())));
  auto offset_style = NewStyle();
  textra_style_set_baseline_offset(offset_style.get(), -15);
  ApplyStyle(para.get(), offset_style.get(), 3, 1);
  textra_style_set_baseline_offset(offset_style.get(), 15);
  ApplyStyle(para.get(), offset_style.get(), 4, 1);
  textra_style_set_baseline_offset(style.get(), 15);
  auto shape = NewShape();
  textra_paragraph_add_shape_run(para.get(), style.get(), shape.get(), false);
  DrawParagraph(canvas, *para, width);
}
void ParagraphTest::TestPieceDraw(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  textra_style_set_decoration_style(style.get(), TEXTRA_LINE_STYLE_SOLID);
  textra_style_set_decoration_type(style.get(), TEXTRA_DECORATION_LINE_THROUGH);
  textra_style_set_decoration_thickness_multiplier(style.get(), 1);
  textra_style_set_decoration_color(style.get(),
                                    textra_color_t(TEXTRA_COLOR_BLACK));
  textra_style_set_background_color(style.get(),
                                    textra_color_t(TEXTRA_COLOR_GREEN));
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "根据《Global Change Biology》上的一项研究根据《Global Change "
      "Biology》上的一项研究根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(std::strlen(
          "根据《Global Change Biology》上的一项研究根据《Global Change "
          "Biology》上的一项研究根据《Global Change Biology》上的一项研究")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE, 0, 20);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE, 20, 40);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE, 40, 100);
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);

  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_write_direction(
        value, TEXTRA_WRITE_DIRECTION_RTL);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 1);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_ellipsis(
        value, "...", static_cast<uint32_t>(std::strlen("...")));
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE, 0, 10);
}

void ParagraphTest::TestWordBoundary(Canvas* canvas, float width) const {
  {
    const char* text =
        "12345  67890 12345 67890 12345 67890 12345 "
        "67890 12345 67890 12345 67890 12345";
    const size_t len = strlen(text);
    auto style = NewStyle();
    auto para = NewParagraph();
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_default_style(value, style.get());
    });
    textra_paragraph_add_text_run(para.get(), nullptr, text,
                                  static_cast<uint32_t>(std::strlen(text)));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE, 0, 20);
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 0);
      assert(word.first == 0 && word.second == 5);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 1);
      assert(word.first == 0 && word.second == 5);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 2);
      assert(word.first == 0 && word.second == 5);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 3);
      assert(word.first == 0 && word.second == 5);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 4);
      assert(word.first == 0 && word.second == 5);
    }
    {
      // expected value is (5, 7)
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 5);
      assert(word.first == 5 && word.second == 6);
    }
    {
      // expected value is (5, 7)
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 6);
      assert(word.first == 6 && word.second == 7);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 7);
      assert(word.first == 7 && word.second == 12);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 8);
      assert(word.first == 7 && word.second == 12);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 9);
      assert(word.first == 7 && word.second == 12);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 10);
      assert(word.first == 7 && word.second == 12);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 11);
      assert(word.first == 7 && word.second == 12);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 12);
      assert(word.first == 12 && word.second == 13);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 13);
      assert(word.first == 13 && word.second == 18);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 30);
      assert(word.first == 30 && word.second == 31);
    }
    {
      std::pair<uint32_t, uint32_t> word =
          WordBoundary(para.get(), static_cast<uint32_t>(len) - 1);
      assert(word.first == len - 5 && word.second == len);
    }
  }
  {
    const char* text = "文字 引擎";
    auto style = NewStyle();
    auto para = NewParagraph();
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_default_style(value, style.get());
    });
    textra_paragraph_add_text_run(para.get(), nullptr, text,
                                  static_cast<uint32_t>(std::strlen(text)));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE, 0, 20);
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 0);
      assert(word.first == 0 && word.second == 1);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 1);
      assert(word.first == 1 && word.second == 2);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 2);
      assert(word.first == 2 && word.second == 3);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 3);
      assert(word.first == 3 && word.second == 4);
    }
    {
      std::pair<uint32_t, uint32_t> word = WordBoundary(para.get(), 4);
      assert(word.first == 4 && word.second == 5);
    }
  }
}

void ParagraphTest::TestRunDelegateEllipsis(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "根据《Global Change Biology》上的一项研究根据《Global Change "
      "Biology》上的一项研究根据《Global Change Biology》上的一项研究",
      static_cast<uint32_t>(std::strlen(
          "根据《Global Change Biology》上的一项研究根据《Global Change "
          "Biology》上的一项研究根据《Global Change Biology》上的一项研究")));

  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_max_lines(value, 1);
  });
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_ellipsis(
        value, "...", static_cast<uint32_t>(std::strlen("...")));
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
  auto shape = NewShape(96, 24);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_ellipsis_delegate(value, shape.get());
  });
  canvas->callbacks->translate(canvas->native_canvas, 0, 100);
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}

void ParagraphTest::TestWhiteSpaceBreakLine(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "一段文本一段文本一段文本一段文本                           "
      "                                   ",
      static_cast<uint32_t>(std::strlen(
          "一段文本一段文本一段文本一段文本                           "
          "                                   ")));
  textra_paragraph_add_text_run(para.get(), nullptr, "\n",
                                static_cast<uint32_t>(std::strlen("\n")));
  textra_paragraph_add_text_run(para.get(), nullptr, "一段文本",
                                static_cast<uint32_t>(std::strlen("一段文本")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}

void ParagraphTest::TestLayoutedWidth(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "一段文本\n一段文本一段文本一段文本一段文本一段文本一段文本"
      "一段文本一段文本一段文本一段文本一段文本",
      static_cast<uint32_t>(std::strlen(
          "一段文本\n一段文本一段文本一段文本一段文本一段文本一段文本"
          "一段文本一段文本一段文本一段文本一段文本")));
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_hanging_indent(value, 48);
  });
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_horizontal_alignment(
        value, TEXTRA_HORIZONTAL_ALIGNMENT_CENTER);
  });
  canvas->callbacks->translate(canvas->native_canvas, 0, 200);
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}

void ParagraphTest::TestCharacterVerticalAlignment(Canvas* canvas,
                                                   float width) const {
  draw_page_bound_ = false;

  {
    auto style = NewStyle();
    textra_style_set_text_size(style.get(), 24);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TEXT_TOP);
    auto para = NewParagraph();
    auto shape = NewShape(10, 10);
    textra_paragraph_add_shape_run(para.get(), style.get(), shape.get(), false);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "文本内容顶部对齐",
        static_cast<uint32_t>(std::strlen("文本内容顶部对齐")));
    textra_style_set_text_size(style.get(), 48);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "Large Text",
        static_cast<uint32_t>(std::strlen("Large Text")));
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_in_px_exact(value, 100);
    });
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_override(value, true);
    });
    canvas->callbacks->translate(canvas->native_canvas, 0, 50);
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
  }

  {
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_MIDDLE);
    auto shape = NewShape(10, 10);
    textra_paragraph_add_shape_run(para.get(), style.get(), shape.get(), false);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "文本内容居中对齐,",
        static_cast<uint32_t>(std::strlen("文本内容居中对齐,")));
    textra_style_set_text_size(style.get(), 48);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "Large Text",
        static_cast<uint32_t>(std::strlen("Large Text")));
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_in_px_exact(value, 100);
    });
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_override(value, true);
    });
    canvas->callbacks->translate(canvas->native_canvas, 0, 200);
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
  }

  {
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TEXT_BOTTOM);
    auto shape = NewShape(10, 10);
    textra_paragraph_add_shape_run(para.get(), style.get(), shape.get(), false);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "文本内容底部对齐,",
        static_cast<uint32_t>(std::strlen("文本内容底部对齐,")));
    textra_style_set_text_size(style.get(), 48);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "Large Text",
        static_cast<uint32_t>(std::strlen("Large Text")));
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_in_px_exact(value, 100);
    });
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_override(value, true);
    });
    canvas->callbacks->translate(canvas->native_canvas, 0, 200);
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
  }
}

void ParagraphTest::TestParagraphVerticalAlignment(Canvas* canvas,
                                                   float width) const {
  draw_page_bound_ = false;
  width = 1000;
  canvas->callbacks->translate(canvas->native_canvas, 0, 10);
  auto y_step = 80;
  auto line_height = 50.f;

  auto _func = [&](textra_vertical_alignment_t pva) {
    auto pva_text = "";
    switch (pva) {
      case TEXTRA_VERTICAL_ALIGNMENT_TOP:
        pva_text = "PVA:kTop";
        break;
      case TEXTRA_VERTICAL_ALIGNMENT_CENTER:
        pva_text = "PVA:kCenter";
        break;
      case TEXTRA_VERTICAL_ALIGNMENT_BOTTOM:
        pva_text = "PVA:kBottom";
        break;
    }
    auto style = NewStyle();
    auto para = NewParagraph();
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_vertical_alignment(value, pva);
    });
    auto shape = NewShape(10, 10);
    textra_paragraph_add_shape_run(para.get(), style.get(), shape.get(), false);
    textra_style_set_text_size(style.get(), 18);
    textra_paragraph_add_text_run(para.get(), style.get(), pva_text,
                                  static_cast<uint32_t>(std::strlen(pva_text)));
    textra_paragraph_add_text_run(para.get(), style.get(), ":",
                                  static_cast<uint32_t>(std::strlen(":")));
    textra_style_set_text_size(style.get(), 24);
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BASELINE);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "LargeText{",
        static_cast<uint32_t>(std::strlen("LargeText{")));
    textra_style_set_text_size(style.get(), 12);
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TOP);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F00FF00));
    textra_paragraph_add_text_run(para.get(), style.get(), "C:kTop",
                                  static_cast<uint32_t>(std::strlen("C:kTop")));
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TEXT_TOP);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    textra_paragraph_add_text_run(
        para.get(), style.get(), "C:kTextTop",
        static_cast<uint32_t>(std::strlen("C:kTextTop")));
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_MIDDLE);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F00FF00));
    textra_paragraph_add_text_run(
        para.get(), style.get(), "C:kMiddle",
        static_cast<uint32_t>(std::strlen("C:kMiddle")));
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BASELINE);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    textra_paragraph_add_text_run(
        para.get(), style.get(), "C:kBaseLine",
        static_cast<uint32_t>(std::strlen("C:kBaseLine")));
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TEXT_BOTTOM);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F00FF00));
    textra_paragraph_add_text_run(
        para.get(), style.get(), "C:kTextBottom",
        static_cast<uint32_t>(std::strlen("C:kTextBottom")));
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BOTTOM);
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    textra_paragraph_add_text_run(
        para.get(), style.get(), "C:kBottom",
        static_cast<uint32_t>(std::strlen("C:kBottom")));
    textra_style_set_text_size(style.get(), 24);
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BASELINE);
    textra_style_set_background_color(style.get(), textra_color_t(0x00FFFFFF));
    textra_paragraph_add_text_run(para.get(), style.get(), "}End",
                                  static_cast<uint32_t>(std::strlen("}End")));
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_in_px_exact(value,
                                                                line_height);
    });
    ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
      return textra_paragraph_style_set_line_height_override(value, true);
    });
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
  };

  { _func(TEXTRA_VERTICAL_ALIGNMENT_TOP); }
  {
    canvas->callbacks->translate(canvas->native_canvas, 0, y_step);
    _func(TEXTRA_VERTICAL_ALIGNMENT_CENTER);
  }
  {
    canvas->callbacks->translate(canvas->native_canvas, 0, y_step);
    _func(TEXTRA_VERTICAL_ALIGNMENT_BOTTOM);
  }
}

void ParagraphTest::TestItalicFont(Canvas* canvas, float width) const {
  auto style = NewStyle();
  auto para = NewParagraph();
  auto fd = NewDescriptor();
  textra_font_style_t font_style = {400, 5, 1};
  textra_font_descriptor_set_font_style(fd.get(), &font_style);
  textra_style_set_font_descriptor(style.get(), fd.get());
  textra_style_set_text_size(style.get(), 48);
  textra_paragraph_add_text_run(
      para.get(), style.get(), "Italic Large Text,",
      static_cast<uint32_t>(std::strlen("Italic Large Text,")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}

void ParagraphTest::TestCJKBreak(Canvas* canvas, float width) const {
  auto style = NewStyle();
  auto para = NewParagraph();
  textra_style_set_text_size(style.get(), 48);
  textra_paragraph_add_text_run(
      para.get(), style.get(),
      "中文しばらくしてしばらくしてしばらくしてしばらくして",
      static_cast<uint32_t>(
          std::strlen("中文しばらくしてしばらくしてしばらくしてしばらくして")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}

void ParagraphTest::TestPunctuationCompression(Canvas* canvas,
                                               float width) const {
  struct DemoCase {
    const char* disabled_label;
    const char* enabled_label;
    const char* text;
    textra_punctuation_compress_t options;
    textra_horizontal_alignment_t alignment;
    float row_height;
  };
  const DemoCase kCases[] = {
      {"行首压缩：关闭", "行首压缩：开启",
       "清晨，我们来到湖边。\n（远山仍笼在薄雾里。）\n一阵风吹过水面。",
       TEXTRA_PUNCTUATION_COMPRESS_LINE_EDGE, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT,
       130.f},
      {"行尾压缩：关闭（Justify）", "行尾压缩：开启（Justify）",
       "今天的阳光格外灿烂。我们决定去公园散步顺便买一束花。",
       TEXTRA_PUNCTUATION_COMPRESS_LINE_EDGE,
       TEXTRA_HORIZONTAL_ALIGNMENT_JUSTIFY, 110.f},
      {"邻近压缩：关闭", "邻近压缩：开启",
       "主持人追问：“真的确定吗？！”他笑着回答：“当然！！”",
       TEXTRA_PUNCTUATION_COMPRESS_ADJACENT, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT,
       130.f},
  };
  const std::vector<textra_punctuation_compress_config_t> kConfigs = {
      {sizeof(textra_punctuation_compress_config_t), U'（',
       TEXTRA_PUNCTUATION_TYPE_OPEN, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'《',
       TEXTRA_PUNCTUATION_TYPE_OPEN, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'）',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'》',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'，',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'。',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'！',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'？',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'：',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
      {sizeof(textra_punctuation_compress_config_t), U'“',
       TEXTRA_PUNCTUATION_TYPE_OPEN, 0.f, 0.5f, 0.5},
      {sizeof(textra_punctuation_compress_config_t), U'”',
       TEXTRA_PUNCTUATION_TYPE_CLOSE, 0.f, 0.5f, 0.5f},
  };

  const bool draw_page_bound = draw_page_bound_;
  const bool draw_layouted_bound = draw_layouted_bound_;
  draw_page_bound_ = false;
  draw_layouted_bound_ = true;

  canvas->callbacks->save(canvas->native_canvas);
  constexpr float kColumnWidth = 190.f;
  constexpr float kColumnGap = 24.f;
  canvas->callbacks->translate(canvas->native_canvas,
                               (width - 2 * kColumnWidth - kColumnGap) / 2, 0);
  for (const auto& test_case : kCases) {
    const auto draw_sample = [&](const char* label,
                                 textra_punctuation_compress_t options,
                                 bool enabled) {
      auto font_descriptor = NewDescriptor();
      textra_font_descriptor_add_family(font_descriptor.get(), "NotoSansSC",
                                        sizeof("NotoSansSC") - 1, TEXTRA_TRUE);
      auto label_style = NewStyle();
      textra_style_set_font_descriptor(label_style.get(),
                                       font_descriptor.get());
      textra_style_set_text_size(label_style.get(), 13.f);
      textra_style_set_foreground_color(
          label_style.get(), textra_color_t(enabled ? 0xFF168A45 : 0xFF777777));
      auto sample_style = NewStyle();
      textra_style_set_font_descriptor(sample_style.get(),
                                       font_descriptor.get());
      textra_style_set_text_size(sample_style.get(), 18.f);

      auto paragraph = NewParagraph();

      ModifyParagraphStyle(
          paragraph.get(), [&](textra_paragraph_style_t* value) {
            return textra_paragraph_style_set_horizontal_alignment(
                value, test_case.alignment);
          });
      ModifyParagraphStyle(
          paragraph.get(), [&](textra_paragraph_style_t* value) {
            return textra_paragraph_style_set_punctuation_compress(value,
                                                                   options);
          });
      for (const auto& config : kConfigs) {
        ModifyParagraphStyle(
            paragraph.get(), [&](textra_paragraph_style_t* value) {
              return textra_paragraph_style_update_punctuation_config(value,
                                                                      &config);
            });
      }
      textra_paragraph_add_text_run(paragraph.get(), label_style.get(), label,
                                    static_cast<uint32_t>(std::strlen(label)));
      textra_paragraph_add_text_run(paragraph.get(), label_style.get(), "\n",
                                    static_cast<uint32_t>(std::strlen("\n")));
      textra_paragraph_add_text_run(
          paragraph.get(), sample_style.get(), test_case.text,
          static_cast<uint32_t>(std::strlen(test_case.text)));
      DrawParagraph(canvas, *paragraph, kColumnWidth,
                    TEXTRA_LAYOUT_MODE_DEFINITE, TEXTRA_LAYOUT_MODE_INDEFINITE);
    };

    canvas->callbacks->save(canvas->native_canvas);
    draw_sample(test_case.disabled_label, TEXTRA_PUNCTUATION_COMPRESS_NONE,
                false);
    canvas->callbacks->translate(canvas->native_canvas,
                                 kColumnWidth + kColumnGap, 0);
    draw_sample(test_case.enabled_label, test_case.options, true);
    canvas->callbacks->restore(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 0,
                                 test_case.row_height);
  }
  canvas->callbacks->restore(canvas->native_canvas);

  draw_page_bound_ = draw_page_bound;
  draw_layouted_bound_ = draw_layouted_bound;
}

void ParagraphTest::TestAlignWithBBox(Canvas* canvas, float width) const {
  draw_page_bound_ = false;
  {
    canvas->callbacks->save(canvas->native_canvas);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_text_bounds_enabled(para_style.get(), true);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "Inter", sizeof("Inter") - 1,
                                      TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_MIDDLE);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    textra_font_descriptor_clear_families(fd.get());
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_text_size(style.get(), 48);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 300, 0);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_text_bounds_enabled(para_style.get(), false);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_descriptor_add_family(fd.get(), "Inter", sizeof("Inter") - 1,
                                      TEXTRA_TRUE);
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_MIDDLE);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    textra_font_descriptor_clear_families(fd.get());
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_text_size(style.get(), 48);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 0, 100);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_text_bounds_enabled(para_style.get(), true);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_descriptor_add_family(fd.get(), "Inter", sizeof("Inter") - 1,
                                      TEXTRA_TRUE);
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TOP);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    textra_font_descriptor_clear_families(fd.get());
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 48);
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 300, 100);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_text_bounds_enabled(para_style.get(), false);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_descriptor_add_family(fd.get(), "Inter", sizeof("Inter") - 1,
                                      TEXTRA_TRUE);
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_TOP);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    textra_font_descriptor_clear_families(fd.get());
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 48);
    textra_paragraph_add_text_run(para.get(), style.get(), "123",
                                  static_cast<uint32_t>(std::strlen("123")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }
}
void ParagraphTest::TestModifyHAlignAfterLayout(Canvas* canvas,
                                                float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(para.get(), nullptr, "一段文本",
                                static_cast<uint32_t>(std::strlen("一段文本")));
  auto y_offset = CopyStyle(style);
  textra_style_set_baseline_offset(y_offset.get(), 10);
  textra_paragraph_add_text_run(para.get(), y_offset.get(), "一段文本",
                                static_cast<uint32_t>(std::strlen("一段文本")));
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "一段文本一段文本一段文本一段文本一段文本一段文本一段文本"
      "一段文本一段文本一段文本一段文本一段文本",
      static_cast<uint32_t>(
          std::strlen("一段文本一段文本一段文本一段文本一段文本一段文本一段文本"
                      "一段文本一段文本一段文本一段文本一段文本")));
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
  canvas->callbacks->translate(canvas->native_canvas, 0, 200);
  auto layout = NewLayout(options_);
  auto page_ptr = NewRegion(width, 500, TEXTRA_LAYOUT_MODE_DEFINITE,
                            TEXTRA_LAYOUT_MODE_AT_MOST);
  auto context = NewContext();
  textra_text_context_set_feature(
      context.get(), TEXTRA_FEATURE_SKIP_SPACING_BEFORE_FIRST_LINE, false);
  textra_text_context_set_feature(context.get(),
                                  TEXTRA_FEATURE_LAST_LINE_CAN_OVERFLOW, false);
  auto& page = *page_ptr;
  Layout(layout.get(), para.get(), &page, context.get());
  textra_text_line_set_horizontal_alignment(
      &page, 0, TEXTRA_HORIZONTAL_ALIGNMENT_JUSTIFY);
  textra_text_line_set_horizontal_alignment(&page, 1,
                                            TEXTRA_HORIZONTAL_ALIGNMENT_CENTER);
  textra_text_line_set_horizontal_alignment(&page, 2,
                                            TEXTRA_HORIZONTAL_ALIGNMENT_RIGHT);

  DrawRegion(canvas, &page);
}

void ParagraphTest::TestApplyStyleInRange(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(para.get(), nullptr, "一段文本",
                                static_cast<uint32_t>(std::strlen("一段文本")));
  auto y_offset = CopyStyle(style);
  textra_style_set_baseline_offset(y_offset.get(), 10);
  textra_paragraph_add_text_run(para.get(), y_offset.get(), "一段文本",
                                static_cast<uint32_t>(std::strlen("一段文本")));
  textra_paragraph_add_text_run(
      para.get(), nullptr,
      "一段文本一段文本一段文本一段文本一段文本一段文本一段文本"
      "一段文本一段文本一段文本一段文本一段文本",
      static_cast<uint32_t>(
          std::strlen("一段文本一段文本一段文本一段文本一段文本一段文本一段文本"
                      "一段文本一段文本一段文本一段文本一段文本")));
  auto style1 = NewStyle();
  textra_style_set_foreground_color(style1.get(), textra_color_t(0xffff0000));
  ApplyStyle(para.get(), style1.get(), 10, 20);
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}

void ParagraphTest::TestTextShadow(Canvas* canvas, float width) const {
  auto style = NewStyle();
  textra_style_set_text_size(style.get(), 24);
  auto para = NewParagraph();
  ModifyParagraphStyle(para.get(), [&](textra_paragraph_style_t* value) {
    return textra_paragraph_style_set_default_style(value, style.get());
  });
  textra_paragraph_add_text_run(para.get(), nullptr, "一段文本",
                                static_cast<uint32_t>(std::strlen("一段文本")));
  auto text_shadow = CopyStyle(style);
  std::vector<textra_text_shadow_t> shadow_list;
  textra_text_shadow_t shadow;
  shadow.argb = TEXTRA_COLOR_GREEN;
  shadow.offset_x = 5;
  shadow.offset_y = 5;
  shadow.blur_radius = 0.5;
  shadow_list.emplace_back(shadow);
  textra_style_set_text_shadows(text_shadow.get(), shadow_list.data(),
                                static_cast<uint32_t>(shadow_list.size()));
  textra_paragraph_add_text_run(
      para.get(), text_shadow.get(), "textra_text_shadow_t",
      static_cast<uint32_t>(std::strlen("textra_text_shadow_t")));
  auto style1 = NewStyle();
  textra_style_set_foreground_color(style1.get(), textra_color_t(0xffff0000));
  ApplyStyle(para.get(), style1.get(), 10, 20);
  DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_DEFINITE,
                TEXTRA_LAYOUT_MODE_INDEFINITE);
}
void ParagraphTest::TestHalfLeading(Canvas* canvas, float width) const {
  draw_page_bound_ = false;
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 0, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_line_height_override(para_style.get(), true);
    textra_paragraph_style_set_half_leading(para_style.get(), false);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BOTTOM);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "No HalfLeading",
        static_cast<uint32_t>(std::strlen("No HalfLeading")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }

  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 200, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_line_height_override(para_style.get(), true);
    textra_paragraph_style_set_half_leading(para_style.get(), true);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BOTTOM);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "Enable HalfLeading",
        static_cast<uint32_t>(std::strlen("Enable HalfLeading")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }

  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 0, 100);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_line_height_override(para_style.get(), true);
    textra_paragraph_style_set_half_leading(para_style.get(), false);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BOTTOM);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "中文效果",
        static_cast<uint32_t>(std::strlen("中文效果")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }

  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 200, 100);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_line_height_override(para_style.get(), true);
    textra_paragraph_style_set_half_leading(para_style.get(), true);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_vertical_alignment(style.get(),
                                        TEXTRA_CHARACTER_ALIGNMENT_BOTTOM);
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "中文效果",
        static_cast<uint32_t>(std::strlen("中文效果")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);
    canvas->callbacks->restore(canvas->native_canvas);
  }
}
void ParagraphTest::TestDominateBaseline(Canvas* canvas, float width) const {
  draw_page_bound_ = false;
  draw_tight_bound_ = true;
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 10, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_dominant_baseline(para_style.get(),
                                                 TEXTRA_DOMINANT_BASELINE_TOP);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "Top",
                                  static_cast<uint32_t>(std::strlen("Top")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);

    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 100, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_dominant_baseline(
        para_style.get(), TEXTRA_DOMINANT_BASELINE_MIDDLE);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "Middle",
                                  static_cast<uint32_t>(std::strlen("Middle")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);

    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 200, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_dominant_baseline(
        para_style.get(), TEXTRA_DOMINANT_BASELINE_BOTTOM);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(para.get(), style.get(), "Bottom",
                                  static_cast<uint32_t>(std::strlen("Bottom")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);

    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 300, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_dominant_baseline(
        para_style.get(), TEXTRA_DOMINANT_BASELINE_ALPHABETIC);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 50);
    textra_paragraph_add_text_run(para.get(), style.get(), "test",
                                  static_cast<uint32_t>(std::strlen("test")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);

    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 450, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_dominant_baseline(
        para_style.get(), TEXTRA_DOMINANT_BASELINE_HANGING);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "Hanging",
        static_cast<uint32_t>(std::strlen("Hanging")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);

    canvas->callbacks->restore(canvas->native_canvas);
  }
  {
    canvas->callbacks->save(canvas->native_canvas);
    canvas->callbacks->translate(canvas->native_canvas, 550, 10);
    auto style = NewStyle();
    textra_style_set_background_color(style.get(), textra_color_t(0x0F0000FF));
    auto para = NewParagraph();
    auto para_style = NewParagraphStyle();
    textra_paragraph_style_set_dominant_baseline(
        para_style.get(), TEXTRA_DOMINANT_BASELINE_IDEOGRAPHIC);
    textra_paragraph_set_paragraph_style(para.get(), para_style.get());
    auto fd = NewDescriptor();
    textra_font_style_t font_style = {400, 5, 0};
    textra_font_descriptor_set_font_style(fd.get(), &font_style);
    textra_font_descriptor_add_family(fd.get(), "NotoSansCJK",
                                      sizeof("NotoSansCJK") - 1, TEXTRA_TRUE);
    textra_style_set_font_descriptor(style.get(), fd.get());
    textra_style_set_text_size(style.get(), 24);
    textra_paragraph_add_text_run(
        para.get(), style.get(), "Ideographic",
        static_cast<uint32_t>(std::strlen("Ideographic")));
    DrawParagraph(canvas, *para, width, TEXTRA_LAYOUT_MODE_AT_MOST,
                  TEXTRA_LAYOUT_MODE_INDEFINITE);

    canvas->callbacks->restore(canvas->native_canvas);
  }
  draw_tight_bound_ = false;
}

#pragma clang diagnostic pop
