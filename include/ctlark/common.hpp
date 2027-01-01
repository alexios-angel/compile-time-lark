#ifndef CTLARK__COMMON__HPP
#define CTLARK__COMMON__HPP

#ifndef CTLARK_IN_A_MODULE
#include <string_view>
#endif

// The terminals of lark's common.lark that %import can name. The reader of the
// grammar reads these regexes, too. They match what lark's own definitions
// match, but have fewer ways to go back.

namespace ctlark::detail {

struct common_terminal {
  std::string_view name;
  std::string_view body;
};

inline constexpr common_terminal common_terminals[]{
    {"DIGIT", R"(/[0-9]/)"},
    {"HEXDIGIT", R"(/[0-9a-fA-F]/)"},
    {"INT", R"(/[0-9]+/)"},
    {"SIGNED_INT", R"(/[+-]?[0-9]+/)"},
    {"DECIMAL", R"(/(?:[0-9]+\.[0-9]*|\.[0-9]+)/)"},
    {"_EXP", R"(/[eE][+-]?[0-9]+/)"},
    {"FLOAT",
     R"(/(?:[0-9]+[eE][+-]?[0-9]+|([0-9]+\.[0-9]*|\.[0-9]+)([eE][+-]?[0-9]+)?)/)"},
    {"SIGNED_FLOAT",
     R"(/[+-]?([0-9]+[eE][+-]?[0-9]+|([0-9]+\.[0-9]*|\.[0-9]+)([eE][+-]?[0-9]+)?)/)"},
    {"NUMBER", R"(/([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?/)"},
    {"SIGNED_NUMBER",
     R"(/[+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?/)"},
    {"_STRING_INNER", R"(/.*?/)"},
    {"_STRING_ESC_INNER", R"(/.*?(?<!\\)(\\\\)*?/)"},
    {"ESCAPED_STRING", R"x(/"[^"\\\n]*(\\.[^"\\\n]*)*"/)x"},
    {"LCASE_LETTER", R"(/[a-z]/)"},
    {"UCASE_LETTER", R"(/[A-Z]/)"},
    {"LETTER", R"(/[a-zA-Z]/)"},
    {"WORD", R"(/[a-zA-Z]+/)"},
    {"CNAME", R"(/[_a-zA-Z][_a-zA-Z0-9]*/)"},
    {"WS_INLINE", R"(/[ \t]+/)"},
    {"WS", R"(/[ \t\f\r\n]+/)"},
    {"CR", R"(/\r/)"},
    {"LF", R"(/\n/)"},
    {"NEWLINE", R"(/(\r?\n)+/)"},
    {"SH_COMMENT", R"(/#[^\n]*/)"},
    {"CPP_COMMENT", R"(/\/\/[^\n]*/)"},
    {"C_COMMENT", R"x(/\/\*(?s:.*?)\*\//)x"},
    {"SQL_COMMENT", R"(/--[^\n]*/)"},
};

// the body of common.<name>, empty when there is no such terminal
constexpr std::string_view common_body(std::string_view name) noexcept {
  for (const common_terminal &t : common_terminals) {
    if (t.name == name) {
      return t.body;
    }
  }
  return {};
}

} // namespace ctlark::detail

#endif
