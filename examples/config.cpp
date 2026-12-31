// Define your own little language and bake documents written in it
// into the binary: the grammar below is invented for this example, and
// the config is checked against it - keywords, nesting, value types -
// while the code compiles. A typo in either one is a build failure.
//
// Build: make config

#include <ctlark.hpp>
#include <iostream>

static constexpr ctll::fixed_string grammar = R"x(
start: server+
server: "server" ESCAPED_STRING "{" setting* "}"
setting: NAME "=" value
?value: SIGNED_NUMBER -> number
      | "on"          -> on
      | "off"         -> off
      | ESCAPED_STRING -> string

NAME: /[a-z_]+/
%import common.ESCAPED_STRING
%import common.SIGNED_NUMBER
%import common.WS
%ignore WS
%ignore /#[^\n]*/
)x";

constexpr auto config = ctlark::parse<grammar, R"x(
# upstream servers, tried in order
server "web-1" {
    port = 8080
    tls = on
}
server "web-2" {
    port = 9090
    tls = off
    note = "spare"
}
)x">();

// requirements checked at build time
static_assert(config.count<"server">() == 2);
static_assert(config.get<"server">().child<0>().value() == "\"web-1\"");

// a compile-time query: the port of the first tls-enabled server
template <typename Setting> constexpr bool is_tls_on(Setting) {
  return Setting::template contains<"on">() &&
         Setting::template child<0>().value() == std::string_view{"tls"};
}
constexpr int first_tls_port = [] {
  int port = -1;
  ctlark::for_each_child(config, [&](auto server) {
    bool tls = false;
    int this_port = -1;
    ctlark::for_each_child(server, [&](auto item) {
      if constexpr (decltype(item)::node_kind == ctlark::kind::tree) {
        if constexpr (decltype(item)::data() == std::string_view{"setting"}) {
          if (is_tls_on(item)) {
            tls = true;
          }
          if constexpr (decltype(item)::template contains<"number">()) {
            if (item.template child<0>().value() == std::string_view{"port"}) {
              int v = 0;
              for (const char c :
                   item.template get<"number">().template child<0>().value()) {
                v = v * 10 + (c - '0');
              }
              this_port = v;
            }
          }
        }
      }
    });
    if (tls && port < 0) {
      port = this_port;
    }
  });
  return port;
}();
static_assert(first_tls_port == 8080);

int main() {
  std::cout << "first tls port: " << first_tls_port << "\n\nservers:\n";
  ctlark::for_each_child(config, [](auto server) {
    std::cout << "  " << server.template child<0>().value() << " ("
              << server.child_count() - 1 << " settings)\n";
  });
  std::cout << "\n" << config.pretty();
}
