# SPDX-License-Identifier: GPL-3.0-only
# The same generated guest and ABI probe are compiled on the host and iPhoneOS.
set(PES_GUEST_FIXTURE_DIR "" CACHE PATH "XenonRecomp fixture output directory")
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "The PowerPC fixture requires Clang, as does the upstream recompiler.")
endif()
set(pes_root "${CMAKE_CURRENT_LIST_DIR}/..")
set(guest_generated "${PES_GUEST_FIXTURE_DIR}")
if(NOT EXISTS "${guest_generated}/fixture_layout.h")
    message(FATAL_ERROR "Generate the original guest with tests/ppc_fixture/generate.py first.")
endif()

add_library(pes-ppc-fixture STATIC
    "${guest_generated}/ppc_recomp.0.cpp"
    "${guest_generated}/ppc_func_mapping.cpp"
    "${pes_root}/tests/ppc_fixture/probe.cpp")
set_target_properties(pes-ppc-fixture PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES)
set(pes_simde "${pes_root}/third_party/XenonRecomp/thirdparty/simde")
target_include_directories(pes-ppc-fixture PRIVATE "${guest_generated}" "${pes_root}/runtime"
    "${pes_simde}" "${pes_simde}/simde")
target_include_directories(pes-ppc-fixture PUBLIC "${pes_root}/tests/ppc_fixture")
target_compile_options(pes-ppc-fixture PRIVATE -ffp-contract=off -fno-strict-aliasing
    "SHELL:-include \"${pes_root}/runtime/mmio_hook.h\"")
