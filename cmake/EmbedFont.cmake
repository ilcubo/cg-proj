# cmake -DINPUT=<file.ttf> -DOUTPUT=<file.cpp> -DNAME=<ident> -P EmbedFont.cmake
# Turns a font binary into a C++ source defining ckmpm::fonts::<NAME>.

file(READ "${INPUT}" hex HEX)
string(LENGTH "${hex}" hex_len)
math(EXPR rem "${hex_len} % 2")
if(hex_len EQUAL 0 OR NOT rem EQUAL 0)
    message(FATAL_ERROR "${INPUT}: empty or invalid binary length")
endif()

# Convert in 2 KiB chunks so regex replacement stays linear and lines stay short.
set(chunk_size 4096)
string(REPEAT "0x[0-9a-f][0-9a-f]," 16 sixteen_bytes)
set(offset 0)
set(bytes "")
while(offset LESS hex_len)
    math(EXPR remaining "${hex_len} - ${offset}")
    if(remaining GREATER chunk_size)
        set(take ${chunk_size})
    else()
        set(take ${remaining})
    endif()
    string(SUBSTRING "${hex}" ${offset} ${take} chunk)
    string(REGEX REPLACE "(..)" "0x\\1," chunk_words "${chunk}")
    string(REGEX REPLACE "(${sixteen_bytes})" "\\1\n    " chunk_words "${chunk_words}")
    string(STRIP "${chunk_words}" chunk_words)
    if(bytes STREQUAL "")
        set(bytes "    ${chunk_words}")
    else()
        string(APPEND bytes "\n    ${chunk_words}")
    endif()
    math(EXPR offset "${offset} + ${take}")
endwhile()

file(WRITE "${OUTPUT}"
"// Generated from ${INPUT}. Do not edit.
#include <ckmpm/fonts.hpp>

namespace ckmpm::fonts {
namespace {
constexpr std::uint8_t ${NAME}_bytes[] = {
${bytes}
};
} // namespace
extern const std::span<const std::uint8_t> ${NAME} = ${NAME}_bytes;
} // namespace ckmpm::fonts
")
