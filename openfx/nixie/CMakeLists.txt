cmake_minimum_required(VERSION 3.20)
project(NixieTubeOFX LANGUAGES CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 17)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Build architectures for macOS" FORCE)
endif()

set(RESOLVE_OFX_SDK_DIR
    "/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/OpenFX"
    CACHE PATH "Path to DaVinci Resolve OpenFX Developer SDK")

set(OFX_INCLUDE_DIR "${RESOLVE_OFX_SDK_DIR}/OpenFX-1.4/include")
set(OFX_SUPPORT_INCLUDE_DIR "${RESOLVE_OFX_SDK_DIR}/Support/include")
set(OFX_SUPPORT_LIB_DIR "${RESOLVE_OFX_SDK_DIR}/Support/Library")

if(NOT EXISTS "${OFX_INCLUDE_DIR}/ofxImageEffect.h")
    message(FATAL_ERROR
        "DaVinci Resolve OpenFX SDK not found at '${RESOLVE_OFX_SDK_DIR}'. "
        "Set -DRESOLVE_OFX_SDK_DIR=<path> to the OpenFX directory containing OpenFX-1.4/ and Support/.")
endif()

set(NIXIE_SOURCE_ASSETS_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/nixie"
    CACHE PATH "Directory containing source base_off.exr, delta_0..9.exr, colon_*.exr, and decimal_*.exr")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(ZLIB REQUIRED)

# Pre-cropped bundled assets directory inside build tree
set(NIXIE_PACKED_ASSETS_DIR "${CMAKE_CURRENT_BINARY_DIR}/packed_assets")
set(NIXIE_PACKED_ASSETS_STAMP "${NIXIE_PACKED_ASSETS_DIR}/.packed.stamp")

set(NIXIE_EXR_NAMES
    base_off.exr
    delta_0.exr delta_1.exr delta_2.exr delta_3.exr delta_4.exr
    delta_5.exr delta_6.exr delta_7.exr delta_8.exr delta_9.exr
    colon_off.exr colon_delta.exr decimal_off.exr decimal_delta.exr)

set(NIXIE_SOURCE_EXR_FILES)
set(NIXIE_PACKED_EXR_FILES)
foreach(exr_name ${NIXIE_EXR_NAMES})
    list(APPEND NIXIE_SOURCE_EXR_FILES "${NIXIE_SOURCE_ASSETS_DIR}/${exr_name}")
    list(APPEND NIXIE_PACKED_EXR_FILES "${NIXIE_PACKED_ASSETS_DIR}/${exr_name}")
endforeach()

add_custom_command(
    OUTPUT ${NIXIE_PACKED_EXR_FILES} "${NIXIE_PACKED_ASSETS_STAMP}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_assets.py"
            --input "${NIXIE_SOURCE_ASSETS_DIR}"
            --output "${NIXIE_PACKED_ASSETS_DIR}"
            --stamp "${NIXIE_PACKED_ASSETS_STAMP}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_assets.py" ${NIXIE_SOURCE_EXR_FILES}
    COMMENT "Packing pre-cropped lossless half-float EXR assets"
    VERBATIM
)

add_custom_target(nixie_packed_assets ALL DEPENDS "${NIXIE_PACKED_ASSETS_STAMP}")

# OpenFX C++ Support library
set(OFX_SUPPORT_SOURCES
    "${OFX_SUPPORT_LIB_DIR}/ofxsCore.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsImageEffect.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsInteract.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsLog.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsMultiThread.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsParams.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsProperty.cpp"
    "${OFX_SUPPORT_LIB_DIR}/ofxsPropertyValidation.cpp"
)

add_library(ofxs_support STATIC ${OFX_SUPPORT_SOURCES})
target_include_directories(ofxs_support SYSTEM PUBLIC
    "${OFX_INCLUDE_DIR}"
    "${OFX_SUPPORT_INCLUDE_DIR}"
)
target_compile_options(ofxs_support PRIVATE
    -fvisibility=hidden
    -Wno-deprecated-declarations
    -Wno-unused-parameter
)

# Pure C++ core library (shared between plugin and unit tests)
add_library(nixie_core STATIC
    src/AssetLoader.cpp
    src/DigitAnimator.cpp
    src/PowerFlicker.cpp
    src/TimeDateAnimator.cpp
    src/ColorTransform.cpp
    src/Layout.cpp
    src/LabelRasterizer.mm
    src/MetalFrame.cpp
    src/CpuRenderer.cpp
    src/MetalKernel.mm
)
target_include_directories(nixie_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_include_directories(nixie_core PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
)
target_compile_definitions(nixie_core PRIVATE
    TINYEXR_USE_MINIZ=0
)
target_compile_options(nixie_core PRIVATE
    -fvisibility=hidden
    -Wall -Wextra
)
target_link_libraries(nixie_core PUBLIC
    ZLIB::ZLIB
    "-framework Metal"
    "-framework Foundation"
    "-framework CoreGraphics"
    "-framework CoreText"
)

# OpenFX plugin Mach-O bundle
set(NIXIE_BUNDLE_DIR "${CMAKE_CURRENT_BINARY_DIR}/NixieTube.ofx.bundle")
set(NIXIE_BUNDLE_CONTENTS "${NIXIE_BUNDLE_DIR}/Contents")

add_library(NixieTube MODULE
    src/NixieTubePlugin.cpp
)
add_dependencies(NixieTube nixie_packed_assets)

target_include_directories(NixieTube PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_options(NixieTube PRIVATE
    -fvisibility=hidden
    -Wall -Wextra
)
target_link_libraries(NixieTube PRIVATE
    nixie_core
    ofxs_support
    "-framework Metal"
    "-framework Foundation"
)

set_target_properties(NixieTube PROPERTIES
    PREFIX ""
    SUFFIX ".ofx"
    LIBRARY_OUTPUT_DIRECTORY "${NIXIE_BUNDLE_CONTENTS}/MacOS"
)

add_custom_command(TARGET NixieTube POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${NIXIE_BUNDLE_CONTENTS}/Resources/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Info.plist"
            "${NIXIE_BUNDLE_CONTENTS}/Info.plist"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NIXIE_PACKED_ASSETS_DIR}"
            "${NIXIE_BUNDLE_CONTENTS}/Resources/assets"
    COMMAND ${CMAKE_COMMAND} -E rm -f "${NIXIE_BUNDLE_CONTENTS}/Resources/assets/.packed.stamp"
    COMMENT "Assembling NixieTube.ofx.bundle"
)

add_custom_target(install_ofx
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tools/install.sh" "${NIXIE_BUNDLE_DIR}"
    DEPENDS NixieTube
    COMMENT "Installing NixieTube.ofx.bundle to /Library/OFX/Plugins"
)

enable_testing()

add_executable(test_assets tests/test_assets.cpp)
add_dependencies(test_assets NixieTube)
target_link_libraries(test_assets PRIVATE nixie_core)
target_compile_definitions(test_assets PRIVATE
    NIXIE_TEST_BUNDLED_ASSETS_DIR="${NIXIE_BUNDLE_CONTENTS}/Resources/assets"
    NIXIE_TEST_SOURCE_ASSETS_DIR="${NIXIE_SOURCE_ASSETS_DIR}"
)
add_test(NAME test_assets COMMAND test_assets)

add_executable(test_animator tests/test_animator.cpp)
target_link_libraries(test_animator PRIVATE nixie_core)
add_test(NAME test_animator COMMAND test_animator)

add_executable(test_time_date tests/test_time_date.cpp)
target_link_libraries(test_time_date PRIVATE nixie_core)
add_test(NAME test_time_date COMMAND test_time_date)

add_executable(test_power_flicker tests/test_power_flicker.cpp)
target_link_libraries(test_power_flicker PRIVATE nixie_core)
add_test(NAME test_power_flicker COMMAND test_power_flicker)

add_executable(test_color tests/test_color.cpp)
target_link_libraries(test_color PRIVATE nixie_core)
add_test(NAME test_color COMMAND test_color)

add_executable(test_layout tests/test_layout.cpp)
target_link_libraries(test_layout PRIVATE nixie_core)
add_test(NAME test_layout COMMAND test_layout)

add_executable(test_cpu_renderer tests/test_cpu_renderer.cpp)
target_link_libraries(test_cpu_renderer PRIVATE nixie_core)
add_test(NAME test_cpu_renderer COMMAND test_cpu_renderer)

add_executable(test_metal_parity tests/test_metal_parity.mm)
target_link_libraries(test_metal_parity PRIVATE nixie_core)
add_test(NAME test_metal_parity COMMAND test_metal_parity)
