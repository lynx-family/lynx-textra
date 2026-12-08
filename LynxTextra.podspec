# Copyright 2019 The Lynx Authors. All rights reserved.
# coding: utf-8

Pod::Spec.new do |s|
  s.name                     = "LynxTextra"
  s.version                  = "1.0.0"
  s.summary                  = "LynxTextra is a high-performance text layout engine."
  s.description              = <<-DESC
    LynxTextra is a high-performance, cross-platform text layout engine.
    This podspec allows you to use LynxTextra in your iOS project.
  DESC
  s.homepage                 = "https://github.com/lynx-family/lynx-textra"
  s.license                  = { :type => "Apache-2.0", :file => "LICENSE" }
  s.author                   = "Lynx"
  s.source                   = { :git => "https://github.com/lynx-family/lynx-textra.git", :tag => s.version.to_s }
  s.ios.deployment_target    = "10.0"
  s.requires_arc             = true
  s.static_framework         = true


  s.subspec "LynxTextra" do |sp|
    sp.header_mappings_dir    = "public"
    sp.preserve_paths         = "public/textra/platform/**/*",
                                "src/ports/skity_coretext/*.cc"
    sp.public_header_files    = "public/textra/*.h"

    sp.private_header_files   = "public/textra/platform/**/*.{h,hpp}",
                                "src/capi/*.h",
                                "src/ports/native/*.h",
                                "src/ports/native/ios/*.h",
                                "src/ports/rendering_backend_internal.h",
                                "src/ports/platform_helper.h",
                                "src/ports/shaper/coretext/*.{h,hpp}",
                                "src/textlayout/*.{h,hpp}",
                                "src/textlayout/icu_substitute/bidi/*.{h,hpp}",
                                "src/textlayout/icu_substitute/bidi/algorithm/*.{h,hpp}",
                                "src/textlayout/internal/*.{h,hpp}",
                                "src/textlayout/run/*.{h,hpp}",
                                "src/textlayout/style/*.{h,hpp}",
                                "src/textlayout/utils/*.{h,hpp}"

    sp.source_files           = "public/textra/*.h",
                                "public/textra/platform/**/*.{h,hpp}",
                                "src/capi/*.{c,cc,h}",
                                "src/ports/native/android_runtime.cc",
                                "src/ports/native/native_helpers.h",
                                "src/ports/backend_operations.h",
                                "src/ports/native/ios.mm",
                                "src/textlayout/fontmgr_collection.h",
                                "src/textlayout/backend_resources.h",
                                "src/textlayout/icu_wrapper.h",
                                "src/textlayout/layout_definition.h",
                                "src/textlayout/layout_drawer.h",
                                "src/textlayout/layout_drawer_listener.h",
                                "src/textlayout/layout_page_listener.h",
                                "src/textlayout/layout_region.h",
                                "src/textlayout/macro.h",
                                "src/textlayout/paragraph.h",
                                "src/textlayout/style/paragraph_style.h",
                                "src/ports/native/ios/ios_canvas_base.h",
                                "src/ports/native/ios/ios_font_manager.h",
                                "src/ports/native/ios/typeface_coretext.h",
                                "src/ports/platform_helper.h",
                                "src/ports/native/ios/coregraphics_gradient.h",
                                "src/textlayout/text_layout.h",
                                "src/textlayout/text_line.h",
                                "src/ports/platform_helper.c",
                                "src/ports/shaper/coretext/default_font_policy.h",
                                "src/ports/shaper/coretext/font_feature_settings.h",
                                "src/ports/shaper/coretext/shape_text_encoding.h",
                                "src/ports/rendering_backend_internal.h",
                                "src/ports/platform_helper.h",
                                "src/ports/shaper/coretext/shaper_core_text.h",
                                "src/ports/shaper/coretext/shaper_core_text.mm",
                                "src/ports/shaper/coretext/shaper_core_text_self_rendering.h",
                                "src/ports/shaper/coretext/shaper_core_text_self_rendering.mm",
                                "src/textlayout/font_descriptor_internal.h",
                                "src/textlayout/dominate_baseline.cc",
                                "src/textlayout/dominate_baseline.h",
                                "src/textlayout/fontmgr_collection.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_brackets.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_brackets.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_character.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_character.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_line.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_line.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_mirror.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_mirror.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_run.cpp",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_run.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_writer.cc",
                                "src/textlayout/icu_substitute/bidi/algorithm/bidi_writer.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/u_character.h",
                                "src/textlayout/icu_substitute/bidi/algorithm/ucharacter_enums.h",
                                "src/textlayout/icu_substitute/bidi/bidi_wrapper.cc",
                                "src/textlayout/icu_substitute/bidi/bidi_wrapper.h",
                                "src/textlayout/internal/boundary_analyst.cc",
                                "src/textlayout/internal/boundary_analyst.h",
                                "src/textlayout/internal/justify_analyst.cc",
                                "src/textlayout/internal/justify_analyst.h",
                                "src/textlayout/internal/line_range.h",
                                "src/textlayout/internal/run_range.h",
                                "src/textlayout/layout_drawer.cc",
                                "src/textlayout/layout_measurer.cc",
                                "src/textlayout/layout_measurer.h",
                                "src/textlayout/layout_position.h",
                                "src/textlayout/layout_region.cc",
                                "src/textlayout/paragraph_impl.cc",
                                "src/textlayout/paragraph_impl.h",
                                "src/textlayout/run/base_run.cc",
                                "src/textlayout/run/base_run.h",
                                "src/textlayout/run/ghost_run.h",
                                "src/textlayout/run/layout_metrics.h",
                                "src/textlayout/run/object_run.h",
                                "src/textlayout/shape_cache.h",
                                "src/textlayout/single_line_paragraph_impl.h",
                                "src/textlayout/style/paragraph_style.cc",
                                "src/textlayout/style/style.cc",
                                "src/textlayout/style/style.h",
                                "src/textlayout/style/style_manager.cc",
                                "src/textlayout/style/style_manager.h",
                                "src/textlayout/style_attributes.h",
                                "src/textlayout/text_layout.cc",
                                "src/textlayout/text_layout_impl.cc",
                                "src/textlayout/text_layout_impl.h",
                                "src/textlayout/text_line_impl.cc",
                                "src/textlayout/text_line_impl.h",
                                "src/textlayout/tt_shaper.cc",
                                "src/textlayout/tt_shaper.h",
                                "src/textlayout/utils/float_comparison.h",
                                "src/textlayout/utils/grapheme_utils.h",
                                "src/textlayout/utils/unicode_script.h",
                                "src/textlayout/utils/log_util.h",
                                "src/textlayout/utils/lru_cache.h",
                                "src/textlayout/utils/tt_point.cc",
                                "src/textlayout/utils/tt_point.h",
                                "src/textlayout/utils/tt_range.cc",
                                "src/textlayout/utils/tt_range.h",
                                "src/textlayout/utils/tt_rangef.cc",
                                "src/textlayout/utils/tt_rangef.h",
                                "src/textlayout/utils/tt_rect.h",
                                "src/textlayout/utils/tt_rectf.cc",
                                "src/textlayout/utils/tt_rectf.h",
                                "src/textlayout/utils/tt_size.h",
                                "src/textlayout/utils/tt_string.cc",
                                "src/textlayout/utils/tt_string.h",
                                "src/textlayout/utils/tt_string_piece.cc",
                                "src/textlayout/utils/tt_string_piece.h",
                                "src/textlayout/utils/type_helper.h",
                                "src/textlayout/utils/u_8_string.cc",
                                "src/textlayout/utils/u_8_string.h",
                                "src/textlayout/utils/value_utils.h"

    sp.pod_target_xcconfig    = {
                                  "GCC_PREPROCESSOR_DEFINITIONS" => "TTTEXT_OS_IOS TEXTRA_ENABLE_IOS_BACKEND ENABLE_CTSHAPER TEXTRA_CAPI_BUILD USE_LRU_CACHE=1",
                                  "HEADER_SEARCH_PATHS" => "\"${PODS_TARGET_SRCROOT}/\" \
                                                        \"${PODS_TARGET_SRCROOT}/public/\" \
                                                        \"${PODS_TARGET_SRCROOT}/src/\" \
                                                        \"${PODS_TARGET_SRCROOT}/src/ports/shaper/coretext/\"",
                                  "CLANG_CXX_LANGUAGE_STANDARD" => "c++17",
                                  "GCC_SYMBOLS_PRIVATE_EXTERN" => "YES",
                                  "GCC_INLINES_ARE_PRIVATE_EXTERN" => "YES",
                                  "GCC_ENABLE_CPP_EXCEPTIONS" => "NO"
                                }

  end
end
