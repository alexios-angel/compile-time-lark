#ifndef CTPARSING_TESTS_CHECK_HPP
#define CTPARSING_TESTS_CHECK_HPP

/// What a CHECK(...) states has to be true twice: while the test compiles, and
/// again when it runs.
namespace check {

/// Hands a statement to GoogleTest, as a test that is named after its file and
/// line. What only runs is better written as a TEST. This header doesn't
/// include GoogleTest, which takes longer to read than most tests to compile.
struct statement {
  statement(const char *file, int line, const char *text, bool (*holds)());
};

} // namespace check

#define CHECK_JOIN(a, b) a##b
#define CHECK_NAME(line) CHECK_JOIN(statement_, line)

#define CHECK(...)                                                             \
  static_assert(__VA_ARGS__);                                                  \
  static const check::statement CHECK_NAME(__LINE__) {                         \
    __FILE__, __LINE__, #__VA_ARGS__,                                          \
        [] { return static_cast<bool>(__VA_ARGS__); }                          \
  }

#endif
