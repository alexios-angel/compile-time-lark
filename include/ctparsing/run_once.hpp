#ifndef CTPARSING__RUN_ONCE__HPP
#define CTPARSING__RUN_ONCE__HPP

// For functions that run once in a program, or only while it compiles. The
// makers of the fast parser's tables take about a millisecond. To make them
// faster, compilers took half a second, in each file that reads a text. GCC
// can't be told so in a module.

#if defined(__clang__)
#define CTPARSING_RUN_ONCE_BEGIN _Pragma("clang optimize off")
#define CTPARSING_RUN_ONCE_END _Pragma("clang optimize on")
#elif defined(__GNUC__) && !defined(CTPARSING_IN_A_MODULE)
#define CTPARSING_RUN_ONCE_BEGIN                                               \
  _Pragma("GCC push_options") _Pragma("GCC optimize(\"O0\")")
#define CTPARSING_RUN_ONCE_END _Pragma("GCC pop_options")
#elif defined(_MSC_VER)
#define CTPARSING_RUN_ONCE_BEGIN __pragma(optimize("", off))
#define CTPARSING_RUN_ONCE_END __pragma(optimize("", on))
#else
#define CTPARSING_RUN_ONCE_BEGIN
#define CTPARSING_RUN_ONCE_END
#endif

#endif
