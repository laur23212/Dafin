# Dafin's private FreeType: the scene titles' Pillow profiles (gold1x, draft1x, fx1x, pil1x …) copy
# Pillow scripts pixel for pixel, and Pillow's wheels rasterise with FreeType 2.14.3. Older
# FreeTypes hint some fonts a pixel apart (EB Garamond at 94 px is a row taller with 2.13), so the
# scene renderer carries this exact version on every platform instead of the system's or Skia's.
# Every global symbol is renamed dafin_* (freetype/dafin_ft_prefix.h), so it links beside the
# FreeType Skia uses (system, vcpkg or bundled) without clashing.
#
# Defines the static library `dafin_freetype`; link it PRIVATE and include dafin_ft_prefix.h before
# <ft2build.h>.
set(DAFIN_FREETYPE_TAG "VER-2-14-3" CACHE STRING "FreeType tag for the scene renderer (Pillow's)")
# A sandboxed build with no network (Flatpak) passes the FreeType sources it already unpacked:
# -DDAFIN_FREETYPE_DIR=<dir> (relative to the source tree is fine). Same patch, no download.
set(DAFIN_FREETYPE_DIR "" CACHE PATH "Use these FreeType sources instead of downloading them")
if(DAFIN_FREETYPE_DIR)
    get_filename_component(_ft "${DAFIN_FREETYPE_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
    execute_process(COMMAND ${CMAKE_COMMAND} -DFT_SOURCE_DIR=${_ft} -P "${CMAKE_CURRENT_LIST_DIR}/freetype/PatchFreeType.cmake"
                    RESULT_VARIABLE _ft_patch_rc)
    if(NOT _ft_patch_rc EQUAL 0)
        message(FATAL_ERROR "DAFIN_FREETYPE_DIR=${_ft}: patching FreeType failed")
    endif()
else()
    include(FetchContent)
    FetchContent_Declare(dafin_freetype_src
        GIT_REPOSITORY https://github.com/freetype/freetype.git
        GIT_TAG ${DAFIN_FREETYPE_TAG}
        GIT_SHALLOW TRUE
        PATCH_COMMAND ${CMAKE_COMMAND} -DFT_SOURCE_DIR=<SOURCE_DIR> -P "${CMAKE_CURRENT_LIST_DIR}/freetype/PatchFreeType.cmake"
        SOURCE_SUBDIR dafin-no-cmake) # sources only: FreeType's own CMakeLists stays out of the build
    FetchContent_MakeAvailable(dafin_freetype_src)
    set(_ft "${dafin_freetype_src_SOURCE_DIR}")
endif()
add_library(dafin_freetype STATIC
    ${_ft}/src/base/ftsystem.c ${_ft}/src/base/ftinit.c ${_ft}/src/base/ftdebug.c ${_ft}/src/base/ftbase.c
    ${_ft}/src/base/ftbbox.c ${_ft}/src/base/ftglyph.c ${_ft}/src/base/ftbitmap.c ${_ft}/src/base/ftstroke.c
    ${_ft}/src/base/ftmm.c ${_ft}/src/truetype/truetype.c ${_ft}/src/sfnt/sfnt.c ${_ft}/src/cff/cff.c
    ${_ft}/src/psaux/psaux.c ${_ft}/src/pshinter/pshinter.c ${_ft}/src/psnames/psnames.c
    ${_ft}/src/autofit/autofit.c ${_ft}/src/smooth/smooth.c ${_ft}/src/gzip/ftgzip.c)
set_target_properties(dafin_freetype PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
# BEFORE: these headers must win over any other FreeType's on the include path.
target_include_directories(dafin_freetype BEFORE PUBLIC "${_ft}/include" "${CMAKE_CURRENT_LIST_DIR}/freetype")
target_compile_definitions(dafin_freetype PRIVATE FT2_BUILD_LIBRARY "FT_CONFIG_MODULES_H=<dafin_ftmodule.h>")
set(_prefix "${CMAKE_CURRENT_LIST_DIR}/freetype/dafin_ft_prefix.h")
if(MSVC)
    target_compile_options(dafin_freetype PRIVATE "/FI${_prefix}" /w)
else()
    target_compile_options(dafin_freetype PRIVATE -include "${_prefix}" -w)
endif()
