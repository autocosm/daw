# LAME, which writes MP3 files. It comes with a build for Unix and one for Windows only, so this is a small one for all three.
# It is under the LGPL: whoever wants another version of it in the app can build the app with that one, from this source.
FetchContent_Declare(lame
  URL https://downloads.sourceforge.net/project/lame/lame/3.100/lame-3.100.tar.gz http://archive.ubuntu.com/ubuntu/pool/main/l/lame/lame_3.100.orig.tar.gz
  URL_HASH SHA256=ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e)
FetchContent_MakeAvailable(lame)

file(WRITE ${CMAKE_BINARY_DIR}/lame-config/config.h.new [[
#pragma once
#define PACKAGE "lame"
#define STDC_HEADERS 1
#define PROTOTYPES 1
#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STRCHR 1
#define HAVE_MEMCPY 1
#define USE_FAST_LOG 1
#define LAME_LIBRARY_BUILD 1
#if defined(__SSE2__) || defined(_M_X64)
 #define HAVE_XMMINTRIN_H 1
#endif
typedef float ieee754_float32_t;
typedef double ieee754_float64_t;
typedef long double ieee854_float80_t;
]])
configure_file(${CMAKE_BINARY_DIR}/lame-config/config.h.new ${CMAKE_BINARY_DIR}/lame-config/config.h COPYONLY)

file(GLOB lame_sources ${lame_SOURCE_DIR}/libmp3lame/*.c)
add_library(daw_lame STATIC ${lame_sources} ${lame_SOURCE_DIR}/libmp3lame/vector/xmm_quantize_sub.c)
target_compile_definitions(daw_lame PRIVATE HAVE_CONFIG_H=1)
target_include_directories(daw_lame PRIVATE ${CMAKE_BINARY_DIR}/lame-config ${lame_SOURCE_DIR}/libmp3lame ${lame_SOURCE_DIR}/mpglib SYSTEM PUBLIC ${lame_SOURCE_DIR}/include)
set_target_properties(daw_lame PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(daw_lame PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(daw_lame PRIVATE /w)
else()
  target_compile_options(daw_lame PRIVATE -w)
endif()
