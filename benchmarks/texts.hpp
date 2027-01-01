#ifndef CTPARSING_BENCHMARKS_TEXTS_HPP
#define CTPARSING_BENCHMARKS_TEXTS_HPP

#include <cstddef>
#include <random>
#include <string>
#include <utility>

// JSON of several kinds, made up at random but always the same.

namespace texts {

class writer {
public:
  /// A list of texts of about this length.
  std::string strings(std::size_t size, int length) {
    std::string text = "[";
    while (text.size() < size) {
      text += text.size() > 1 ? ", \"" : "\"";
      text += words(pick(length / 2, length * 3 / 2)) + "\"";
    }
    return text + "]";
  }

  /// What a server sends to a program: short names, some texts, some numbers.
  std::string messages(std::size_t size, bool is_indented) {
    line_ = is_indented ? "\n      " : "";
    space_ = is_indented ? " " : "";
    std::string text = "{\"statuses\":" + space_ + "[";
    while (text.size() < size) {
      text += (text.back() == '}' ? "," : "") + line_ + message();
    }
    return text + "]}";
  }

  /// A list of places on a map.
  std::string numbers(std::size_t size) {
    std::string text = "[";
    while (text.size() < size) {
      text += (text.size() > 1 ? "," : "") + number();
    }
    return text + "]";
  }

private:
  std::mt19937 random_{1};
  std::string line_;
  std::string space_;

  int pick(int from, int to) {
    return std::uniform_int_distribution<int>{from, to}(random_);
  }
  std::string words(int length) {
    static const char *const all[] = {"the ",  "parser ", "reads ", "a ",
                                      "long ", "text ",   "and ",   "finds ",
                                      "its ",  "end, ",   "then ",  "goes "};
    std::string text;
    while (text.size() < static_cast<std::size_t>(length)) {
      text += all[pick(0, 11)];
    }
    text.resize(static_cast<std::size_t>(length));
    return text;
  }
  std::string number() {
    return std::to_string(pick(-180, 180)) + "." +
           std::to_string(pick(100000, 999999));
  }
  std::string quoted(const std::string &text) { return "\"" + text + "\""; }

  std::string pair(const char *name, const std::string &value) {
    return line_ + quoted(name) + ":" + space_ + value;
  }
  std::string message() {
    const std::string user =
        "{" + pair("id", std::to_string(pick(1, 99999999))) + "," +
        pair("name", quoted(words(pick(5, 15)))) + "," +
        pair("followers", std::to_string(pick(0, 9999))) + "," +
        pair("verified", "true") + "}";
    return "{" + pair("created_at", quoted("Sun Aug 31 00:29:15 +0000 2014")) +
           "," + pair("id", std::to_string(pick(100000000, 999999999))) + "," +
           pair("text", quoted(words(pick(40, 140)))) + "," +
           pair("truncated", "false") + "," + pair("reply_to", "null") + "," +
           pair("user", user) + "," +
           pair("place", "[" + number() + "," + space_ + number() + "]") + "}";
  }
};

/// A text of one of these kinds, or an empty one.
inline std::string make(const std::string &kind, std::size_t size) {
  writer one;
  return kind == "long strings"        ? one.strings(size, 4000)
         : kind == "strings"           ? one.strings(size, 400)
         : kind == "short strings"     ? one.strings(size, 40)
         : kind == "messages"          ? one.messages(size, false)
         : kind == "indented messages" ? one.messages(size, true)
         : kind == "numbers"           ? one.numbers(size)
                                       : std::string{};
}
inline constexpr const char *all_kinds[] = {"long strings",      "strings",
                                            "short strings",     "messages",
                                            "indented messages", "numbers"};

} // namespace texts

#endif
