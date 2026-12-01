# FetchContent PATCH_COMMAND for Dafin's private FreeType: ftcalc.c #undefs FT_MulFix (the inline
# macro) before defining the function, which would also drop dafin_ft_prefix.h's rename; put the
# rename back right after the #undef. Idempotent.
set(_f "${FT_SOURCE_DIR}/src/base/ftcalc.c")
file(READ "${_f}" _s)
if(NOT _s MATCHES "define FT_MulFix dafin_FT_MulFix")
    string(REPLACE "#  undef FT_MulFix\n" "#  undef FT_MulFix\n#  define FT_MulFix dafin_FT_MulFix\n" _s "${_s}")
    if(NOT _s MATCHES "define FT_MulFix dafin_FT_MulFix")
        message(FATAL_ERROR "PatchFreeType: FT_MulFix #undef not found in ${_f}")
    endif()
    file(WRITE "${_f}" "${_s}")
endif()
