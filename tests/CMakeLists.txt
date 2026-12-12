# The checks `ctest` runs: the durable write, the log's repeat counting and the
# software block-compressed decoder. They are defined in a project of their own
# so they can be configured on a tree that cannot build the runtime -- the root
# CMakeLists refuses to configure without the recompiled guest code, which is
# made from the disc's executables and is in no repository, so a CI runner has
# none of it (.github/workflows/tests.yml). The root includes this same file,
# so a local `ctest` runs exactly what CI runs:
#
#   cmake -S tests -B build-tests -G Ninja
#   ctest --test-dir build-tests --output-on-failure
#
# Nothing here needs a disc, a game file, a GPU or the guest image: each check
# depends on one source file and the headers around it.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.20)
    project(pes17checks CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release)
    endif()
    enable_testing()
endif()

set(PES17_RUNTIME "${CMAKE_CURRENT_SOURCE_DIR}/../runtime")
find_package(Threads REQUIRED)

# bc_decoder.cpp includes <vulkan/vulkan.h> for the format constants it answers
# with. It opens no device and calls into no driver, so the headers are all it
# needs; Windows has none to find and fetches them as the root build does. The
# root build has already done this when it includes this file, hence the test
# for the target rather than for the platform alone.
if(NOT TARGET Vulkan::Vulkan)
    if(WIN32)
        include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/vulkan-windows.cmake")
    else()
        find_package(Vulkan)
    endif()
endif()

# ---- durable writes --------------------------------------------------------
# Unlike the tools in ../tools, which are harnesses to be read, this asserts:
# a save survives losing the process part-way, a replacement leaves the previous
# contents whole, a successful write leaves no `.tmp`, one left by a dead run is
# not mistaken for the target, and sizes round-trip across block boundaries.
add_executable(durable-test
    "${CMAKE_CURRENT_SOURCE_DIR}/durable_test.cpp"
    "${PES17_RUNTIME}/kernel/durable.cpp")
target_include_directories(durable-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME durable COMMAND durable-test)

# ---- the log's repeat counting ---------------------------------------------
# The rule that keeps a run readable when it logs one thing a thousand times
# (runtime/log.h): a line is written as it doubles with the count beside it, two
# lines differing only by an address are one kind, and a repetition in progress
# cannot flood.
add_executable(log-test
    "${CMAKE_CURRENT_SOURCE_DIR}/log_repeat_test.cpp")
target_include_directories(log-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME log COMMAND log-test)

# ---- the software block-compressed decoder ---------------------------------
# What a GPU without native BC support samples (bc_decoder.cpp), checked against
# a decoder written from the formats themselves -- so a wrong index bit order,
# an endpoint swap or a row stride fails here rather than looking like a bad
# texture on one phone.
add_executable(bc-test
    "${CMAKE_CURRENT_SOURCE_DIR}/bc_decoder_test.cpp"
    "${PES17_RUNTIME}/gpu/vulkan/bc_decoder.cpp")
target_include_directories(bc-test PRIVATE "${PES17_RUNTIME}")
if(TARGET Vulkan::Headers)
    target_link_libraries(bc-test PRIVATE Vulkan::Headers)
elseif(EXISTS "${Vulkan_INCLUDE_DIR}/vulkan/vulkan.h")
    target_include_directories(bc-test PRIVATE "${Vulkan_INCLUDE_DIR}")
else()
    message(FATAL_ERROR "The BC test requires Vulkan headers. Set Vulkan_INCLUDE_DIR.")
endif()
target_compile_definitions(bc-test PRIVATE PES17_HAVE_VULKAN=1)
add_test(NAME bc COMMAND bc-test)

add_executable(descriptor-limits-test descriptor_limits_test.cpp)
target_include_directories(descriptor-limits-test PRIVATE "${PES17_RUNTIME}")
if(TARGET Vulkan::Headers)
    target_link_libraries(descriptor-limits-test PRIVATE Vulkan::Headers)
else()
    target_include_directories(descriptor-limits-test PRIVATE "${Vulkan_INCLUDE_DIR}")
endif()
add_test(NAME descriptor-limits COMMAND descriptor-limits-test)

# ---- volume textures -------------------------------------------------------
# Where every level of a 3D texture lives in guest memory (runtime/gpu/texture.cpp),
# checked against Xenia's GetGuestTextureLayout transcribed for the comparison:
# the spans, the level offsets, and that untiling a volume reads each level from
# its own place. The depth term of a volume's level stride is what the code
# called unchecked.
add_executable(volume-test
    "${CMAKE_CURRENT_SOURCE_DIR}/texture_volume_test.cpp"
    "${PES17_RUNTIME}/gpu/texture.cpp")
target_include_directories(volume-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME volume COMMAND volume-test)

# ---- release tag order -----------------------------------------------------
# launcher/version.h decides whether a release is newer than the running build
# (launcher/update.cpp). A tag it cannot read means the launcher never offers
# that release -- which is what happened to this project's own -alpha tags --
# so the order and the refusals are checked here, with no network or launcher.
add_executable(version-test
    "${CMAKE_CURRENT_SOURCE_DIR}/version_test.cpp")
target_include_directories(version-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../launcher")
add_test(NAME version COMMAND version-test)

# ---- system music queries --------------------------------------------------
# XMP replies gate the title's own music. Check the real big-endian packet and
# output handling without the game image, Android or an audio device.
add_executable(xmp-test "${CMAKE_CURRENT_SOURCE_DIR}/xmp_test.cpp")
target_include_directories(xmp-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME xmp COMMAND xmp-test)

# ---- the store of converted textures ---------------------------------------
# What one session converts (BC to ASTC) the next reads back from disk
# (runtime/gpu/vulkan/texture_store.cpp): byte for byte, never for other source
# bytes, a record cut short by a crash dropped, another encoder's file restarted.
# POSIX only, as the store is: Windows samples BC itself and keeps nothing.
if(NOT WIN32)
    add_executable(texture-store-test
        "${CMAKE_CURRENT_SOURCE_DIR}/texture_store_test.cpp"
        "${PES17_RUNTIME}/gpu/vulkan/texture_store.cpp")
    target_include_directories(texture-store-test PRIVATE "${PES17_RUNTIME}")
    target_link_libraries(texture-store-test PRIVATE Threads::Threads)
    add_test(NAME texture-store COMMAND texture-store-test)
endif()

# ---- the pipelines a run skipped -------------------------------------------
# What a run keeps of the pipelines a draw was skipped for want of
# (runtime/gpu/vulkan/skipped_keys.cpp), which the next run builds before the
# title asks: a key is one entry, the oldest goes past the cap, a save is whole
# or leaves the previous file, and a file cut short by a crash is refused rather
# than half read. The module has no Vulkan in it, so none is needed here.
add_executable(skipped-keys-test
    "${CMAKE_CURRENT_SOURCE_DIR}/skipped_keys_test.cpp"
    "${PES17_RUNTIME}/gpu/vulkan/skipped_keys.cpp")
target_include_directories(skipped-keys-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME skipped-keys COMMAND skipped-keys-test)

if(WIN32)
    # The same rule the game is linked with: no C++ runtime beside the
    # executable. Without it a check that pulls in one more libstdc++ symbol
    # than the shell's PATH can supply -- a std::filesystem one, say -- fails at
    # process start (0xc0000139) instead of failing on the code under test, and
    # a check that never starts looks like a check that never ran.
    target_link_options(durable-test PRIVATE -static)
    target_link_options(log-test PRIVATE -static)
    target_link_options(bc-test PRIVATE -static)
    target_link_options(volume-test PRIVATE -static)
    target_link_options(version-test PRIVATE -static)
    target_link_options(xmp-test PRIVATE -static)
    target_link_options(skipped-keys-test PRIVATE -static)
endif()

# ---- the dynamic scene scale -------------------------------------------------
# The policy that lowers the match's render scale when its GPU time runs over
# the frame and when the phone reports heat, and raises it again when there is
# room (runtime/gpu/vulkan/dynamic_scale.h). Header-only arithmetic.
add_executable(dynamic-scale-test
    "${CMAKE_CURRENT_SOURCE_DIR}/dynamic_scale_test.cpp")
target_include_directories(dynamic-scale-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME dynamic-scale COMMAND dynamic-scale-test)

if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(ios-host-memory-test
        ios_host_memory_test.cpp
        "${PES17_RUNTIME}/ios/host_memory.cpp")
    target_include_directories(ios-host-memory-test PRIVATE "${PES17_RUNTIME}")
    add_test(NAME ios-host-memory COMMAND ios-host-memory-test)

    add_executable(read-only-mount-test read_only_mount_test.cpp "${PES17_RUNTIME}/ios/read_only_mount.cpp")
    target_include_directories(read-only-mount-test PRIVATE "${PES17_RUNTIME}")
    add_test(NAME read-only-mount COMMAND read-only-mount-test)
    set_tests_properties(read-only-mount PROPERTIES TIMEOUT 10)
endif()

add_executable(xex-info-test
    xex_info_test.cpp
    "${PES17_RUNTIME}/install/xex.cpp"
    "${PES17_RUNTIME}/install/crypto.cpp")
target_include_directories(xex-info-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME xex-info COMMAND xex-info-test)

add_executable(kernel-dispatcher-test
    kernel_dispatcher_test.cpp
    "${PES17_RUNTIME}/kernel/clock.cpp"
    "${PES17_RUNTIME}/kernel/objects.cpp"
    "${PES17_RUNTIME}/kernel/window_trace.cpp")
target_include_directories(kernel-dispatcher-test PRIVATE "${PES17_RUNTIME}")
target_link_libraries(kernel-dispatcher-test PRIVATE Threads::Threads)
add_test(NAME kernel-dispatcher COMMAND kernel-dispatcher-test)
set_tests_properties(kernel-dispatcher PROPERTIES TIMEOUT 10)

if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(platform-thread-test
        platform_thread_test.cpp
        "${PES17_RUNTIME}/platform.cpp")
    target_include_directories(platform-thread-test PRIVATE "${PES17_RUNTIME}")
    target_link_libraries(platform-thread-test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    add_test(NAME platform-thread COMMAND platform-thread-test)
    set_tests_properties(platform-thread PROPERTIES TIMEOUT 10)
endif()

if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(guest-mapping-test
        guest_mapping_test.cpp
        "${PES17_RUNTIME}/guest_memory.cpp"
        "${PES17_RUNTIME}/ios/host_memory.cpp")
    target_include_directories(guest-mapping-test PRIVATE "${PES17_RUNTIME}")
    add_test(NAME guest-mapping COMMAND guest-mapping-test)
endif()

if(PES_GUEST_FIXTURE_DIR)
    include("../cmake/PPCFixture.cmake")
    add_executable(ppc-fixture-test ppc_fixture/main.cpp
        "${PES17_RUNTIME}/guest_memory.cpp" "${PES17_RUNTIME}/ios/host_memory.cpp")
    target_link_libraries(ppc-fixture-test PRIVATE pes-ppc-fixture)
    add_test(NAME ppc-fixture COMMAND ppc-fixture-test)
    set_tests_properties(ppc-fixture PROPERTIES TIMEOUT 10)

    add_executable(ios-input-test ios_input_test.cpp
        "${PES17_RUNTIME}/guest_memory.cpp" "${PES17_RUNTIME}/ios/host_memory.cpp"
        "${PES17_RUNTIME}/kernel/input.cpp" "${PES17_RUNTIME}/ios/input.cpp")
    target_compile_definitions(ios-input-test PRIVATE PES_TEST_NATIVE_IOS_INPUT=1)
    target_include_directories(ios-input-test PRIVATE "${PES17_RUNTIME}" "${guest_generated}"
        "${pes_simde}" "${pes_simde}/simde")
    target_link_libraries(ios-input-test PRIVATE Threads::Threads)
    add_test(NAME ios-input COMMAND ios-input-test)
endif()

add_executable(xenos-color-probe-test xenos_color_probe_test.cpp
    "${PES17_RUNTIME}/gpu/vulkan/shader_translator.cpp" "${PES17_RUNTIME}/gpu/vulkan/spirv.cpp")
target_include_directories(xenos-color-probe-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME xenos-color-probe COMMAND xenos-color-probe-test)

add_executable(pcm-frame-test pcm_frame_test.cpp)
target_include_directories(pcm-frame-test PRIVATE "${PES17_RUNTIME}")
add_test(NAME pcm-frame COMMAND pcm-frame-test)

add_executable(pcm-queue-test pcm_queue_test.cpp)
target_include_directories(pcm-queue-test PRIVATE "${PES17_RUNTIME}")
target_link_libraries(pcm-queue-test PRIVATE Threads::Threads)
add_test(NAME pcm-queue COMMAND pcm-queue-test)
set_tests_properties(pcm-queue PROPERTIES TIMEOUT 10)
