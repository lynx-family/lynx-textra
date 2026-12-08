// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "native_paragraph.h"

#include <textra/textra.h>

#include "arkui_base_node.h"
#include "harmony_run_delegate.h"
#include "js_value_helper.h"
#include "napi_init.h"

namespace ttoffice {
namespace tttext {
void JsObjToParagraphStyle(napi_env env, napi_value& js_obj,
                           textra_paragraph_style_t* paragraph_style) {
  uint32_t alignment = 0;
  JsValueHelperGetUint32Property(env, js_obj, "alignment", &alignment);
  textra_paragraph_style_set_horizontal_alignment(
      paragraph_style, static_cast<textra_horizontal_alignment_t>(alignment));
}

void JsObjToRunStyle(napi_env env, napi_value& js_obj, textra_style_t* style) {
  napi_value js_value;
  napi_get_named_property(env, js_obj, "font_families", &js_value);
  std::vector<std::string> families;
  JsValueHelperGetStringArrayValue(env, js_value, families);
  textra_font_descriptor_t* descriptor = nullptr;
  if (textra_font_descriptor_create(&descriptor) != TEXTRA_STATUS_OK) return;
  for (const auto& family : families)
    textra_font_descriptor_add_family(descriptor, family.data(),
                                      static_cast<uint32_t>(family.size()),
                                      TEXTRA_FALSE);
  textra_style_set_font_descriptor(style, descriptor);
  textra_font_descriptor_destroy(descriptor);

  double text_size = 14;
  JSValueHelperGetDoubleProperty(env, js_obj, "text_size", &text_size);
  textra_style_set_text_size(style, static_cast<float>(text_size));
  uint32_t color = 0xff000000;
  JsValueHelperGetUint32Property(env, js_obj, "text_color", &color);
  textra_style_set_foreground_color(style, color);
}

napi_value NAPI_Global_bindNativeParagraph(napi_env env,
                                           napi_callback_info info) {
  auto* native_paragraph = new NativeParagraph();
  size_t argc = 1;
  napi_value args[1];
  napi_value this_arg;
  napi_get_cb_info(env, info, &argc, args, &this_arg, NULL);
  napi_status status =
      napi_wrap(env, args[0], native_paragraph, NAPI_Deref,
                reinterpret_cast<void*>(HintType::kParagraph), NULL);
  if (status != napi_ok) {
    delete native_paragraph;
  }

  return this_arg;
}

napi_value NAPI_Global_setParagraphStyle(napi_env env,
                                         napi_callback_info info) {
  size_t argc = 2;
  napi_value args[2] = {nullptr, nullptr};
  napi_value this_arg = nullptr;
  if (napi_get_cb_info(env, info, &argc, args, &this_arg, nullptr) != napi_ok)
    return nullptr;
  NativeParagraph* native_paragraph;
  napi_unwrap(env, args[0], reinterpret_cast<void**>(&native_paragraph));

  textra_paragraph_style_t* style = nullptr;
  if (textra_paragraph_style_create(&style) != TEXTRA_STATUS_OK) return nullptr;
  JsObjToParagraphStyle(env, args[1], style);
  textra_paragraph_set_paragraph_style(native_paragraph->paragraph_.get(),
                                       style);
  textra_paragraph_style_destroy(style);
  return nullptr;
}

napi_value NAPI_Global_addTextRun(napi_env env, napi_callback_info info) {
  size_t argc = 3;
  napi_value args[3] = {nullptr, nullptr};
  napi_value this_arg;
  napi_get_cb_info(env, info, &argc, args, &this_arg, nullptr);
  NativeParagraph* native_paragraph;
  napi_unwrap(env, args[0], reinterpret_cast<void**>(&native_paragraph));

  std::string content;
  JsValueHelperGetStringValue(env, args[1], content);

  auto content_len = static_cast<uint32_t>(content.length());
  while (content_len && content[content_len - 1] == 0) content_len--;

  textra_style_t* style = nullptr;
  if (textra_style_create(&style) != TEXTRA_STATUS_OK) return nullptr;
  JsObjToRunStyle(env, args[2], style);
  textra_paragraph_add_text_run(native_paragraph->paragraph_.get(), style,
                                content.data(), content_len);
  textra_style_destroy(style);
  return nullptr;
}

napi_value NAPI_Global_addFrameNode(napi_env env, napi_callback_info info) {
  size_t argc = 4;
  napi_value args[4] = {nullptr, nullptr, nullptr, nullptr};
  napi_get_cb_info(env, info, &argc, args, NULL, NULL);
  NativeParagraph* native_paragraph;
  napi_unwrap(env, args[0], reinterpret_cast<void**>(&native_paragraph));

  ArkUI_NodeHandle contentHandle = 0;
  auto status =
      OH_ArkUI_GetNodeHandleFromNapiValue(env, args[1], &contentHandle);
  if (status != napi_ok) {
    return nullptr;
  }

  double width = 0, height = 0;
  napi_get_value_double(env, args[2], &width);
  napi_get_value_double(env, args[3], &height);

  auto delegate =
      std::make_shared<HarmonyRunDelegate>(contentHandle, width, height);
  auto* userdata = new std::shared_ptr<HarmonyRunDelegate>(delegate);
  textra_run_callbacks_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = [](void* userdata, textra_run_metrics_t* metrics) {
    const auto& delegate =
        *static_cast<std::shared_ptr<HarmonyRunDelegate>*>(userdata);
    metrics->ascent = delegate->ascent;
    metrics->descent = delegate->descent;
    metrics->advance = delegate->width;
    return TEXTRA_STATUS_OK;
  };
  callbacks.draw = [](void*, textra_canvas_t*, float, float) {
    // ArkUI lays out and draws the node separately.
    return TEXTRA_STATUS_OK;
  };
  callbacks.destroy = [](void* userdata) {
    auto* delegate =
        static_cast<std::shared_ptr<HarmonyRunDelegate>*>(userdata);
    (*delegate)->resource = nullptr;
    delete delegate;
  };
  textra_run_delegate_t* resource = nullptr;
  if (textra_run_delegate_create(&callbacks, userdata, &resource) !=
      TEXTRA_STATUS_OK) {
    delete userdata;
    return nullptr;
  }
  delegate->resource = resource;
  native_paragraph->run_delegate_list_.push_back(delegate);
  textra_paragraph_add_shape_run(native_paragraph->paragraph_.get(), nullptr,
                                 resource, TEXTRA_FALSE);
  textra_run_delegate_destroy(resource);
  return nullptr;
}
}  // namespace tttext
}  // namespace ttoffice
