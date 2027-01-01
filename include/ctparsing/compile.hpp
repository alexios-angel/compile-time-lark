#ifndef CTPARSING__COMPILE__HPP
#define CTPARSING__COMPILE__HPP

#include "grammar_tables.hpp"
#include "program_maker.hpp"
#include "reader.hpp"
#include "rule_maker.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// Makes the tables of a grammar (grammar.hpp) from its text. First come its
// symbols and nodes (reader.hpp), then the productions of its rules
// (rule_maker.hpp), and then a program for each terminal that they use
// (program_maker.hpp).
//
// Only the memory depends on the length of the text. So the compiler reads all
// the rest once, however many grammars there are.

namespace ctparsing::detail {

/// Room for all that a grammar of some length can have.
constexpr work_counts most_counts(int length) noexcept {
  work_counts most{};
  most.pool_count = 4 * length + 512;
  most.sym_count = length + 256;
  most.prod_count = 4 * length + 512;
  most.rhs_count = 8 * length + 1024;
  most.ignored_count = most.sym_count;
  most.code_count = 2 * length + 512;
  most.set_count = length + 128;
  most.item_count = 2 * length + 256;
  most.node_count = 4 * length + 320;
  most.alt_count = length + 32;
  most.regex_count = length / 3 + 64;
  most.template_count = length / 7 + 1; // each is as long as a{b}:b
  most.param_count = length / 2 + 1;    // and each of these as a,
  most.instance_count = length + 32;
  most.part_count = 2 * length + 256;
  most.option_count = most.alt_count;
  return most;
}
template <std::size_t Length> struct limits_for {
  static constexpr work_counts most = most_counts(static_cast<int>(Length));
};

/// The tables of a grammar, or what is wrong with it.
template <typename Limits>
struct made_grammar : grammar_arrays<Limits>, grammar_report {};

/// The arrays that are needed only while the tables are made.
template <typename Limits> struct work_arrays {
  cnode nodes[Limits::most.node_count]{};
  calt alts[Limits::most.alt_count]{};
  regex_text regexes[Limits::most.regex_count]{};
  ctemplate templates[Limits::most.template_count]{};
  cparam params[Limits::most.param_count]{};
  cinstance instances[Limits::most.instance_count]{};
  cpart parts[Limits::most.part_count]{};
  coption options[Limits::most.option_count]{};
  int last_prod[Limits::most.sym_count]{};
  int first_in_group[Limits::most.sym_count + 1]{};
  int older_group[Limits::most.sym_count + 1]{};
  int groups[Limits::most.rhs_count]{};
  int group_of_row[Limits::most.sym_count]{};

  constexpr grammar_room room(grammar_arrays<Limits> &made) noexcept {
    return {made.pool,
            made.syms,
            made.prods,
            made.rhs_pool,
            made.rhs_dropped,
            made.ignored,
            made.code,
            made.set_ascii,
            made.set_negative,
            made.set_items,
            made.item_low,
            made.item_high,
            nodes,
            alts,
            regexes,
            templates,
            params,
            instances,
            parts,
            options,
            last_prod,
            {first_in_group, older_group, groups, Limits::most.sym_count,
             Limits::most.rhs_count},
            group_of_row};
  }
};

/// Makes the tables of a grammar, or says what is wrong with it.
constexpr void make_tables(grammar_tables &g, std::string_view text) noexcept {
  reader from{{text}, g};
  if (!from.read()) {
    g.fail("ctparsing: the grammar text is not valid Lark");
    g.text_ok = false;
    g.text_error_at = static_cast<std::size_t>(from.problem_at);
    g.text_error = from.problem;
    return;
  }
  g.validate();
  rule_maker rules{g};
  rules.make();
  program_maker programs{g};
  programs.make();
}

/// Makes the tables of a text that is no longer than Length.
template <std::size_t Length>
constexpr auto compile_tables(std::string_view text) noexcept {
  using limits = limits_for<Length>;
  made_grammar<limits> made{};
  work_arrays<limits> memory{};
  grammar_tables g{memory.room(made), {}, {}, limits::most};
  make_tables(g, text);
  static_cast<table_counts &>(made) = g;
  static_cast<grammar_report &>(made) = g;
  return made;
}

} // namespace ctparsing::detail

#endif
