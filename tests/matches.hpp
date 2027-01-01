#ifndef CTLARK_TESTS_MATCHES_HPP
#define CTLARK_TESTS_MATCHES_HPP

#include <ctlark.hpp>

/// Whether a terminal matches up to `end`, or not at all when that is -1. The
/// lexer tries it only where it can begin.
template <typename Machine, typename Symbol>
constexpr bool matches_to(Machine &matcher, const Symbol &terminal, int at,
                          int end) noexcept {
  return matcher.match(terminal.program, at) == end && !matcher.overflow &&
         (end <= at ||
          terminal.can_begin(ctlark::detail::byte_at(matcher.text, at)));
}

/// Says whether the terminals T0, T1 and so on of a grammar match as much of a
/// text as they should. The matches begin at `at`. The ends are listed, with -1
/// where nothing matches. It must not matter how soon the machine begins to
/// remember where it has failed.
template <CTLARK_STRING_INPUT grammar, std::size_t N>
constexpr bool matches(std::string_view text, int at,
                       const int (&ends)[N]) noexcept {
  // GCC 9 copies a whole constant for each element of it that it reads, so the
  // tables are copied once.
  const auto tables = ctlark::detail::grammar_def<grammar>::tables;
  using GT = std::remove_cv_t<decltype(tables)>;
  ctlark::detail::machine<GT, 600, 64> matcher{tables, text};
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
