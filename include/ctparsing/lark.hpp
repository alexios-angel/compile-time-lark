#ifndef CTPARSING__LARK__HPP
#define CTPARSING__LARK__HPP

#include "../ctparsing.hpp"
#include "node.hpp"
#include "parse_tree.hpp"
#include "read_text.hpp"
#include "tree_text.hpp"
#include "unexpected.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#include <type_traits>
#endif

// The parser as an object, with the names that things have in Python's lark:
//
//   constexpr ctparsing::lark<grammar> parser;
//
//   constexpr auto tree = parser.parse("1 + 2"); // while compiling
//   static_assert(tree.data() == "add");
//
//   const auto tree = parser.parse(line); // in a program that runs
//   std::cout << tree.pretty();

namespace ctparsing {

/// A tree, or what is wrong with its text:
///
///   if (const auto tree = parser.try_parse(line)) {
///     std::cout << tree->pretty();
///   } else {
///     std::cerr << tree.message() << '\n';
///   }
CTLL_EXPORT template <typename Memory> class parsed {
public:
  constexpr parsed(Memory memory, const detail::failure_format &format) noexcept
      : tree_(static_cast<Memory &&>(memory)), format_(format) {}

  /// Whether there is a tree. Otherwise nobody may ask for it.
  constexpr explicit operator bool() const noexcept {
    return format_.failure.kind == detail::perr::nothing;
  }
  constexpr const basic_node<Memory> &operator*() const & noexcept {
    return tree_;
  }
  constexpr basic_node<Memory> &&operator*() && noexcept {
    return static_cast<basic_node<Memory> &&>(tree_);
  }
  constexpr const basic_node<Memory> *operator->() const noexcept {
    return &tree_;
  }

  /// What is wrong: its kind, its place, and what could have come there.
  constexpr error_info_t error() const noexcept {
    const detail::place root = tree_.where();
    return detail::info_of(*root.grammar, format_.failure,
                           std::string_view{root.text, format_.length});
  }
  /// The same in words, with the line of the text. It can be printed.
  constexpr printed<detail::place, detail::failure_format>
  message() const noexcept {
    return {tree_.where(), format_};
  }

  /// Throws if there is no tree. parse() needs that.
  constexpr void check() const {
    if (!*this) {
      detail::report(tree_.where(), format_);
    }
  }

private:
  basic_node<Memory> tree_;
  detail::failure_format format_;
};

/// A parser for a grammar. It reads texts from its start rule, unless it is
/// told of another one.
CTLL_EXPORT template <CTPARSING_STRING_INPUT grammar,
                      CTPARSING_STRING_INPUT start = default_start_rule>
class lark {
  using def = detail::grammar_def<grammar>;
#if CTLL_CNTTP_COMPILER_CHECK
  static constexpr auto start_name = start;
#else
  static constexpr auto &start_name = start;
#endif
  static constexpr std::string_view start_rule =
      detail::bytes_of<start_name>::view;
  static constexpr int usual_start = def::view.find_rule(start_rule);

  static constexpr std::size_t longest_literal = 1024;

  /// Literals of about the same length have trees of the same type.
  static constexpr std::size_t rounded(std::size_t length) noexcept {
    std::size_t room = 32;
    while (room < length && room < longest_literal) {
      room *= 2;
    }
    return room;
  }
  template <std::size_t Length>
  using memory_for = detail::array_memory<rounded(Length)>;

  template <std::size_t Length> static constexpr void has_to_be_short() {
    static_assert(Length <= longest_literal,
                  "ctparsing: this literal is too long for a tree that is a "
                  "value. Write parser.parse<\"...\">() for a constant, or "
                  "parser.parse(std::string_view{\"...\"}) while running");
  }

public:
  static constexpr bool valid = grammar_valid<grammar>;
  static constexpr std::string_view error() noexcept {
    return grammar_error<grammar>();
  }

  constexpr lark() noexcept {
    static_assert(valid, "ctparsing: this grammar can't be used. Print "
                         "ctparsing::grammar_error<grammar>() for the reason");
  }

  /// Whether a text can be parsed.
  template <CTPARSING_STRING_INPUT text, CTPARSING_STRING_INPUT from = start>
  static constexpr bool matches = is_valid<grammar, text, from>;

  /// The tree of a text. The compiler makes it once, and it is there for as
  /// long as the program runs.
  template <CTPARSING_STRING_INPUT text, CTPARSING_STRING_INPUT from = start>
  static constexpr node parse() noexcept {
    using made = detail::parse_def<grammar, text, from>;
    detail::has_to_parse<grammar, text, from>();
    return node{
        detail::place{&made::def::view, detail::bytes_of<made::in>::view.data(),
                      made::result.nodes, nullptr, made::result.root()}};
  }

  /// The tree of a text. Throws unexpected_input if it doesn't match.
  static CTPARSING_CONSTEXPR_VECTOR parse_tree
  parse(std::string_view text, std::string_view from = start_rule) {
    return checked(try_parse(text, from));
  }
  template <std::size_t Length>
  static CTPARSING_CONSTEXPR_VECTOR parse_tree
  parse(char (&text)[Length], std::string_view from = start_rule) {
    return checked(try_parse(text, from));
  }
  /// The same without a copy of the text. The tree takes over a std::string
  /// that nobody else needs, and only looks at what is `borrowed`.
  template <typename Text,
            std::enable_if_t<detail::needs_no_copy<Text>, int> = 0>
  static CTPARSING_CONSTEXPR_VECTOR parse_tree
  parse(Text &&text, std::string_view from = start_rule) {
    return checked(try_parse(static_cast<Text &&>(text), from));
  }
  /// The tree of a literal, which can be a constant. That stops the compiler if
  /// the text doesn't match.
  template <std::size_t Length>
  static constexpr basic_node<memory_for<Length>>
  parse(const char (&text)[Length], std::string_view from = start_rule) {
    has_to_be_short<Length>();
    return read<memory_for<Length>>(text, from);
  }

  /// The tree of a text, or what is wrong with it. Doesn't throw for a text.
  static CTPARSING_CONSTEXPR_VECTOR parsed<detail::heap_tree>
  try_parse(std::string_view text, std::string_view from = start_rule) {
    return read_on_heap(detail::tree_text{text}, from);
  }
  template <std::size_t Length>
  static CTPARSING_CONSTEXPR_VECTOR parsed<detail::heap_tree>
  try_parse(char (&text)[Length], std::string_view from = start_rule) {
    return try_parse(std::string_view{text}, from);
  }
  template <typename Text,
            std::enable_if_t<detail::needs_no_copy<Text>, int> = 0>
  static CTPARSING_CONSTEXPR_VECTOR parsed<detail::heap_tree>
  try_parse(Text &&text, std::string_view from = start_rule) {
    return read_on_heap(detail::tree_text{static_cast<Text &&>(text)}, from);
  }
  template <std::size_t Length>
  static constexpr parsed<memory_for<Length>>
  try_parse(const char (&text)[Length], std::string_view from = start_rule) {
    has_to_be_short<Length>();
    return try_to_read<memory_for<Length>>(text, from);
  }

private:
  static CTPARSING_CONSTEXPR_VECTOR parsed<detail::heap_tree>
  read_on_heap(detail::tree_text text, std::string_view from) {
    detail::heap_tree tree{&def::view, static_cast<detail::tree_text &&>(text)};
    const bool is_usual =
        from.data() == start_rule.data() && from.size() == start_rule.size();
    const int rule = is_usual ? usual_start : def::view.find_rule(from);
    const detail::parse_failure failure =
        detail::read_text<def, usual_start>(tree, rule);
    const std::size_t length = tree.text.view().size();
    return {static_cast<detail::heap_tree &&>(tree), {failure, length, from}};
  }
  static CTPARSING_CONSTEXPR_VECTOR parse_tree
  checked(parsed<detail::heap_tree> made) {
    made.check();
    return *static_cast<parsed<detail::heap_tree> &&>(made);
  }

  template <typename Memory>
  static constexpr detail::parse_failure
  fill(Memory &tree, std::string_view text, std::string_view from) {
    return detail::read_text<def>(tree, text, def::view.find_rule(from));
  }

  template <typename Memory>
  static constexpr parsed<Memory> try_to_read(std::string_view text,
                                              std::string_view from) {
    Memory tree{};
    const detail::parse_failure failure = fill(tree, text, from);
    return {static_cast<Memory &&>(tree), {failure, text.size(), from}};
  }

  template <typename Memory>
  static constexpr basic_node<Memory> read(std::string_view text,
                                           std::string_view from) {
    Memory tree{};
    const detail::parse_failure failure = fill(tree, text, from);
    if (failure.kind != detail::perr::nothing) {
      detail::report(tree.where(), {failure, text.size(), from});
    }
    return basic_node<Memory>{static_cast<Memory &&>(tree)};
  }
};

} // namespace ctparsing

#endif
