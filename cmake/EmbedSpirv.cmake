# cmake -DINPUT=<file.spv> -DOUTPUT=<file.cpp> -DNAME=<ident> -P EmbedSpirv.cmake
# Turns a SPIR-V binary into a C++ source defining ckmpm::shaders::<NAME>.

file(READ "${INPUT}" hex HEX)
string(LENGTH "${hex}" hex_len)
math(EXPR rem "${hex_len} % 8")
if(hex_len EQUAL 0 OR NOT rem EQUAL 0)
    message(FATAL_ERROR "${INPUT}: not a SPIR-V binary (size must be a non-zero multiple of 4)")
endif()
string(SUBSTRING "${hex}" 0 8 magic)
if(NOT magic STREQUAL "03022307")
    message(FATAL_ERROR "${INPUT}: bad SPIR-V magic number")
endif()

# SPIR-V files are little-endian words; rebuild each uint32_t from its 4 bytes.
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1u," words "${hex}")
# 8 words per line (CMake regex has no {n} repetition).
string(REPEAT "0x[0-9a-f]+u," 8 eight_words)
string(REGEX REPLACE "(${eight_words})" "\\1\n    " words "${words}")
string(STRIP "${words}" words)

file(WRITE "${OUTPUT}"
"// Generated from ${INPUT}. Do not edit.
#include <ckmpm/shaders.hpp>

namespace ckmpm::shaders {
namespace {
alignas(4) constexpr std::uint32_t ${NAME}_words[] = {
    ${words}
};
} // namespace
extern const std::span<const std::uint32_t> ${NAME} = ${NAME}_words;
} // namespace ckmpm::shaders
")
