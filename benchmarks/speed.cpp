// How fast a program reads texts. Each figure is the best of many rounds.
//
//   clang++ -std=c++20 -O2 -mavx2 -Iinclude -o speed benchmarks/speed.cpp
//   ./speed                      all kinds of text in three sizes
//   ./speed KIND BYTES ROUNDS    one of them, for a profiler
#include "texts.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctparsing.hpp>

namespace {

constexpr ctparsing::lark<R"x(
  ?start: value
  ?value: object | array | string
        | SIGNED_NUMBER -> number
        | "true" -> true | "false" -> false | "null" -> null
  array: "[" [value ("," value)*] "]"
  object: "{" [pair ("," pair)*] "}"
  pair: string ":" value
  string: ESCAPED_STRING
  %import common (ESCAPED_STRING, SIGNED_NUMBER, WS)
  %ignore WS
)x">
    parser;

/// How many seconds the quickest of some rounds takes.
template <typename Work> double best_time(const Work &work, int rounds) {
  using clock = std::chrono::steady_clock;
  double best = 1e9;
  for (int i = 0; i < rounds; ++i) {
    const auto start = clock::now();
    work();
    const std::chrono::duration<double> took = clock::now() - start;
    best = took.count() < best ? took.count() : best;
  }
  return best;
}

std::size_t children = 0; // Somebody has to look at the trees.

void show(const std::string &kind, const std::string &text, int rounds) {
  const double copied = best_time(
      [&] { children += parser.parse(text).children().size(); }, rounds);
  const ctparsing::borrowed here{text};
  const double borrowed = best_time(
      [&] { children += parser.parse(here).children().size(); }, rounds);
  const auto size = static_cast<double>(text.size());
  std::printf("%-18s %8zu bytes  %8.3f GB/s  %8.3f GB/s without a copy\n",
              kind.c_str(), text.size(), size / copied / 1e9,
              size / borrowed / 1e9);
}

} // namespace

int main(int count, char **args) {
  if (count == 4) {
    const std::string text =
        texts::make(args[1], static_cast<std::size_t>(std::atoi(args[2])));
    show(args[1], text, std::atoi(args[3]));
    return 0;
  }
  for (const std::size_t size : {1'000U, 10'000U, 100'000U}) {
    for (const char *const kind : texts::all_kinds) {
      show(kind, texts::make(kind, size),
           static_cast<int>(1'000'000'000 / (size * 200)) + 200);
    }
  }
  return children == 0 ? 1 : 0;
}
