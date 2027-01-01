#ifndef CTPARSING__BLOCKS__HPP
#define CTPARSING__BLOCKS__HPP

#include "../ctll/utilities.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#if defined(_M_X64) && !defined(__clang__) && !defined(CTPARSING_NO_SIMD)
#include <emmintrin.h>
#include <intrin.h>
#endif
#endif

// Many bytes at once, with what the processor has for that. Nothing here is
// for a constant. CTPARSING_NO_SIMD asks for none of it.
//
//                        compares      looks up
//   x86-64               16 bytes      32, if the processor has AVX2
//   x86-64 with -mavx2   32 bytes      32
//   AArch64                            16
//   x86-64 with MSVC     16 bytes
//
// A `byte_block` is compared with others of its kind. A `table_block` looks
// each of its bytes up in a table. Compilers of the GNU kind have operators for
// both, and headers with names for the rest would take them longer than all of
// this library.
//
// The blocks began as those of notre: https://github.com/alexios-angel/notre

/// For a function that has to become a part of its callers. That a class has
/// its body isn't enough in a module, where it has to say inline as well.
#ifdef _MSC_VER
#define CTPARSING_ALWAYS_INLINE __forceinline
#else
#define CTPARSING_ALWAYS_INLINE inline __attribute__((always_inline))
#endif

#if defined(__GNUC__) && defined(__SSE2__) && !defined(CTPARSING_NO_SIMD)
#define CTPARSING_HAS_BLOCKS
#ifdef __AVX2__
#define CTPARSING_HAS_TABLES
#define CTPARSING_FOR_TABLES CTPARSING_ALWAYS_INLINE
#elif defined(__clang__) || !defined(CTPARSING_IN_A_MODULE)
// Nobody has told the compiler that there is AVX2, so the program has to ask.
// In a module, GCC forgets for which processor a function is.
#define CTPARSING_HAS_TABLES
#define CTPARSING_ASKS_FOR_TABLES
#define CTPARSING_FOR_TABLES __attribute__((target("avx2"))) inline
#endif
#elif defined(__GNUC__) && defined(__aarch64__) && defined(__ARM_NEON) &&      \
    !defined(__AARCH64EB__) && !defined(CTPARSING_NO_SIMD)
#define CTPARSING_HAS_TABLES
#define CTPARSING_FOR_TABLES CTPARSING_ALWAYS_INLINE
#elif defined(_M_X64) && !defined(__clang__) && !defined(CTPARSING_NO_SIMD)
#define CTPARSING_HAS_BLOCKS
#endif

namespace ctparsing::detail {

#if defined(CTPARSING_HAS_BLOCKS) && defined(__GNUC__)
#ifdef __AVX2__
inline constexpr int block_width = 32;
#else
inline constexpr int block_width = 16;
#endif
using byte_block __attribute__((vector_size(block_width))) = unsigned char;
using byte_mask __attribute__((vector_size(block_width))) = signed char;

inline byte_block load_block(const char *from) noexcept {
  byte_block all;
  __builtin_memcpy(&all, from, sizeof(all));
  return all;
}
/// Eight bytes, as often as they fit.
inline byte_block fill_block(std::uint64_t eight) noexcept {
  using numbers __attribute__((vector_size(block_width))) = std::uint64_t;
  return reinterpret_cast<byte_block>(numbers{} + eight);
}
/// A bit for each byte of a mask.
inline std::uint32_t bits_of(byte_mask which) noexcept {
  using chars __attribute__((vector_size(block_width))) = char;
#ifdef __AVX2__
  return static_cast<std::uint32_t>(
      __builtin_ia32_pmovmskb256(reinterpret_cast<chars>(which)));
#else
  return static_cast<std::uint32_t>(
      __builtin_ia32_pmovmskb128(reinterpret_cast<chars>(which)));
#endif
}
#elif defined(CTPARSING_HAS_BLOCKS)
inline constexpr int block_width = 16;

/// MSVC has no operators for blocks.
struct byte_block {
  __m128i all;
  friend byte_block operator|(byte_block one, byte_block other) noexcept {
    return {_mm_or_si128(one.all, other.all)};
  }
  friend byte_block operator-(byte_block one, byte_block other) noexcept {
    return {_mm_sub_epi8(one.all, other.all)};
  }
  friend byte_block operator==(byte_block one, byte_block other) noexcept {
    return {_mm_cmpeq_epi8(one.all, other.all)};
  }
  friend byte_block operator<=(byte_block one, byte_block other) noexcept {
    return {_mm_cmpeq_epi8(_mm_min_epu8(one.all, other.all), one.all)};
  }
};
using byte_mask = byte_block;

inline byte_block load_block(const char *from) noexcept {
  return {_mm_loadu_si128(reinterpret_cast<const __m128i *>(from))};
}
inline byte_block fill_block(std::uint64_t eight) noexcept {
  return {_mm_set1_epi64x(static_cast<long long>(eight))};
}
inline std::uint32_t bits_of(byte_mask which) noexcept {
  return static_cast<std::uint32_t>(_mm_movemask_epi8(which.all));
}
#endif

#ifdef CTPARSING_HAS_TABLES
#ifdef __aarch64__
inline constexpr int table_width = 16;
inline constexpr int bits_for_byte = 4;
using table_bits = std::uint64_t;
#else
inline constexpr int table_width = 32;
inline constexpr int bits_for_byte = 1;
using table_bits = std::uint32_t;
#endif
using table_block __attribute__((vector_size(table_width))) = unsigned char;

CTPARSING_FOR_TABLES table_block load_table_block(const char *from) noexcept {
  table_block all;
  __builtin_memcpy(&all, from, sizeof(all));
  return all;
}

#ifdef __aarch64__
/// What a table of 16 bytes has for the lower half of each byte.
CTPARSING_FOR_TABLES table_block look_up(table_block table,
                                         table_block here) noexcept {
  here &= 0x0F;
  __asm__("tbl %0.16b, {%1.16b}, %0.16b" : "+w"(here) : "w"(table));
  return here;
}
/// Four bits for each byte that is 0.
CTPARSING_FOR_TABLES table_bits zeros_of(table_block all) noexcept {
  using pairs __attribute__((vector_size(16))) = std::uint16_t;
  using bytes __attribute__((vector_size(8))) = unsigned char;
  const auto half = __builtin_convertvector(
      reinterpret_cast<pairs>(all == table_block{}) >> 4, bytes);
  table_bits bits;
  __builtin_memcpy(&bits, &half, sizeof(bits));
  return bits;
}
#else
/// What a table of 16 bytes, which is there twice, has for the lower half of
/// each byte. For those beyond ASCII, that is 0.
CTPARSING_FOR_TABLES table_block look_up(table_block table,
                                         table_block here) noexcept {
  using chars __attribute__((vector_size(table_width))) = char;
  return reinterpret_cast<table_block>(__builtin_ia32_pshufb256(
      reinterpret_cast<chars>(table), reinterpret_cast<chars>(here)));
}
/// A bit for each byte that is 0.
CTPARSING_FOR_TABLES table_bits zeros_of(table_block all) noexcept {
  using chars __attribute__((vector_size(table_width))) = char;
  return static_cast<table_bits>(__builtin_ia32_pmovmskb256(
      reinterpret_cast<chars>(all == table_block{})));
}
#endif

/// Whether this processor can look bytes up.
inline bool has_tables() noexcept {
#ifdef CTPARSING_ASKS_FOR_TABLES
  return __builtin_cpu_supports("avx2");
#else
  return true;
#endif
}
#endif

} // namespace ctparsing::detail

#endif
