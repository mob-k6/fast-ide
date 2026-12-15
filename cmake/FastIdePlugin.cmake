# fastide_add_plugin(<target> SOURCES <files>...)
#
# Builds a Fast IDE plugin shared library from portable C/C++ source:
#   Linux   lib<target>.so
#   Windows <target>.dll
#   macOS   lib<target>.dylib
# The same source therefore builds for every OS/architecture the host CI
# offers; only the artifact name and loader differ. Include the SDK header
# from plugins/sdk/ and export fastide_plugin_info() (API v2, preferred) or
# fastide_languages_json() (API v1). See plugins/sdk/fastide_plugin.h.
include_guard(GLOBAL)

function(fastide_add_plugin target)
    cmake_parse_arguments(FPI "" "" "SOURCES" ${ARGN})
    if(NOT FPI_SOURCES)
        message(FATAL_ERROR "fastide_add_plugin(${target}) needs SOURCES ...")
    endif()
    add_library(${target} SHARED ${FPI_SOURCES})
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/plugins/sdk)
    target_compile_definitions(${target} PRIVATE FASTIDE_PLUGIN_BUILDING=1)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME ${target}
        POSITION_INDEPENDENT_CODE ON
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden)
    # NOTE: do not force a static CRT on Windows (/MT) — the plugin loads
    # into the host process and must share its CRT (default /MD).
endfunction()
