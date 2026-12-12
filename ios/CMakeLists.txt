cmake_minimum_required(VERSION 3.28)
project(PES2018iOS LANGUAGES CXX OBJCXX)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PES_IOS_VERSION LIMIT_COUNT 1)
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" PES_IOS_SHORT_VERSION "${PES_IOS_VERSION}")
if(NOT PES_IOS_SHORT_VERSION)
    message(FATAL_ERROR "Invalid iOS version")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
configure_file(Info.plist "${CMAKE_CURRENT_BINARY_DIR}/DiagnosticInfo.plist" @ONLY)
include("../cmake/PPCFixture.cmake")

string(TOLOWER "${CMAKE_OSX_SYSROOT}" ios_sysroot)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" OR NOT ios_sysroot MATCHES "iphoneos"
   OR NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    message(FATAL_ERROR "Use iOS / iphoneos / arm64 for the device prototype.")
endif()

set(MOLTENVK_ROOT "" CACHE PATH "MoltenVK directory extracted from the verified official iOS release")
set(mvk_archive "${MOLTENVK_ROOT}/MoltenVK/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a")
if(NOT EXISTS "${mvk_archive}" OR NOT EXISTS "${MOLTENVK_ROOT}/MoltenVK/include/vulkan/vulkan.h")
    message(FATAL_ERROR "MoltenVK iOS archive or headers missing. Run ios/dependencies.sh first.")
endif()
find_program(GLSLANG_VALIDATOR NAMES glslangValidator glslang REQUIRED NO_CMAKE_FIND_ROOT_PATH)

set(shaders "")
foreach(shader triangle.vert triangle.frag)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${shader}.spv")
    add_custom_command(OUTPUT "${output}"
        COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.1 -o "${output}" "${source}"
        DEPENDS "${source}" VERBATIM)
    list(APPEND shaders "${output}")
endforeach()
set_source_files_properties(${shaders} "${MOLTENVK_ROOT}/LICENSE"
    PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

set(runtime "${CMAKE_CURRENT_SOURCE_DIR}/../runtime")
# Compile the kernel dispatcher and address space used by the guest runtime.
# The standalone app can build this subset without an executable image.
add_library(pes-ios-kernel STATIC
    "${runtime}/guest_memory.cpp"
    "${runtime}/ios/host_memory.cpp"
    "${runtime}/kernel/clock.cpp"
    "${runtime}/kernel/objects.cpp"
    "${runtime}/kernel/window_trace.cpp")
set_target_properties(pes-ios-kernel PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES)

target_sources(pes-ppc-fixture PRIVATE "${runtime}/kernel/input.cpp" "${runtime}/apu/audio.cpp")

add_executable(PES2018-iOS MACOSX_BUNDLE App.mm FileInspection.mm InputView.mm
    "${runtime}/platform.cpp"
    "${runtime}/ios/audio.mm"
    "${runtime}/ios/host_memory.cpp"
    "${runtime}/ios/input.cpp"
    "${runtime}/ios/read_only_mount.cpp"
    "${runtime}/ios/triangle.cpp"
    "${runtime}/gpu/vulkan/shader_translator.cpp"
    "${runtime}/gpu/vulkan/spirv.cpp"
    "${runtime}/install/xex.cpp"
    "${runtime}/install/crypto.cpp"
    "${runtime}/kernel/durable.cpp"
    "${MOLTENVK_ROOT}/LICENSE"
    ${shaders})
set_target_properties(PES2018-iOS PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/DiagnosticInfo.plist"
    XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "io.github.mateo34x.pes2018ios"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
    XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY 1)
# Compile the existing synthetic dispatcher test as a callable diagnostic.
add_library(pes-ios-dispatcher-probe STATIC "../tests/kernel_dispatcher_test.cpp")
target_include_directories(pes-ios-dispatcher-probe PRIVATE "${runtime}")
target_compile_definitions(pes-ios-dispatcher-probe PRIVATE PES_IOS_REAL_GUEST=1)
set_target_properties(pes-ios-dispatcher-probe PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES)
target_link_libraries(PES2018-iOS PRIVATE pes-ios-dispatcher-probe pes-ppc-fixture pes-ios-kernel)

target_include_directories(PES2018-iOS PRIVATE "${runtime}" "${MOLTENVK_ROOT}/MoltenVK/include")
target_compile_options(PES2018-iOS PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
target_link_options(PES2018-iOS PRIVATE "LINKER:-ObjC")
target_link_libraries(PES2018-iOS PRIVATE "${mvk_archive}")
foreach(framework UIKit Foundation QuartzCore Metal CoreGraphics IOSurface AVFoundation
                  AVFAudio AudioToolbox GameController UniformTypeIdentifiers)
    find_library(${framework}_FRAMEWORK ${framework} REQUIRED)
    target_link_libraries(PES2018-iOS PRIVATE "${${framework}_FRAMEWORK}")
endforeach()
