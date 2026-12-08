# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0.

# The parent provides skia/skity (possibly IMPORTED) targets with their SDK
# include paths and link dependencies. These adapters never link Textra core.
get_filename_component(textra_source_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

if(TARGET skia)
    add_library(textra_capi_skia INTERFACE)
    target_include_directories(textra_capi_skia INTERFACE ${textra_source_root}/public)
    target_compile_features(textra_capi_skia INTERFACE cxx_std_17)
    if(MSVC)
        target_compile_options(textra_capi_skia INTERFACE /EHs-c-)
    else()
        target_compile_options(textra_capi_skia INTERFACE -fno-exceptions)
    endif()
    target_link_libraries(textra_capi_skia INTERFACE skia)
endif()

# Ordinary Skity is header-only. The CoreText bridge uses SDK C++ internally;
# its public declarations and callback tables retain C linkage.
if(TARGET skity)
    add_library(textra_capi_skity INTERFACE)
    target_include_directories(textra_capi_skity INTERFACE
        ${textra_source_root}/public)
    target_compile_features(textra_capi_skity INTERFACE c_std_11)
    target_link_libraries(textra_capi_skity INTERFACE skity)
    if(APPLE)
        add_library(textra_capi_skity_coretext STATIC
            ${textra_source_root}/src/ports/skity_coretext/textra_skity_coretext_bridge.cc)
        target_include_directories(textra_capi_skity_coretext PUBLIC
            ${textra_source_root}/public)
        target_compile_features(textra_capi_skity_coretext PRIVATE cxx_std_17)
        target_link_libraries(textra_capi_skity_coretext PUBLIC
            skity "-framework CoreText" "-framework CoreFoundation")
        set_target_properties(textra_capi_skity_coretext PROPERTIES
            POSITION_INDEPENDENT_CODE ON)
    endif()
endif()
