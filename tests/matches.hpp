#ifndef CTPARSING_TESTS_MATCHES_HPP
#define CTPARSING_TESTS_MATCHES_HPP

#include <ctparsing.hpp>

/// Whether a terminal matches up to `end`, or not at all when that is -1. The
/// lexer tries it only where it can begin.
template <typename Machine, typename Symbol>
constexpr bool matches_to(Machine &matcher, const Symbol &terminal, int at,
                          int end) noexcept {
  return matcher.match(terminal.program, at) == end && !matcher.overflow &&
         (end <= at ||
          terminal.can_begin(ctparsing::detail::byte_at(matcher.text, at)));
}

/// Says whether the terminals T0, T1 and so on of a grammar match as much of a
/// text as they should. The matches begin at `at`. The ends are listed, with -1
/// where nothing matches. It must not matter how soon the machine begins to
/// remember where it has failed.
template <CTPARSING_STRING_INPUT grammar, std::size_t N>
constexpr bool matches(std::string_view text, int at,
                       const int (&ends)[N]) noexcept {
  using namespace ctparsing::detail;
  // GCC 9 copies a whole constant for each element of it that it reads, so the
  // tables are copied once.
  const auto tables = grammar_def<grammar>::tables;
  const grammar_view g = tables.view();
  constexpr std::size_t registers = registers_for(grammar_def<grammar>::view);
  int number[registers]{};
  int place[registers]{};
  int stack[600]{};
  std::uint64_t dead[64]{};
  machine matcher{g, text, {number, place, stack, 600, dead, 64}};
  bool all = true;
  for (std::size_t i = 0; all && i < 2 * N; ++i) {
    if (i == N) {
      matcher.patience = 1;
    }
    // The start rule names them all, so they come right behind it.
    all = matches_to(matcher, tables.syms[i % N + 1], at, ends[i % N]);
  }
  return all;
}

#endif
