# Instructions for AI assistants

- Run `./check` before you say that something works. CI runs the same script.
- A wrong tree is the worst fault that ctparsing can have. Mend it before anything else, and keep the
  grammar and the text as a test. Right is what Python's lark says: add the case to `tests/lark.toml`
  and run `tools/ask_lark.py`, which writes lark's answers to `tests/terminals.cpp` and
  `tests/trees.cpp`. Where ctparsing differs on purpose, the README says so.
- The work has to grow with the length of a grammar and of a text, never with a power of it. No
  grammar may take all of a computer's time or memory while it compiles.
- The headers have to compile as C++17 with GCC 9 and later, clang 14 and later, and Visual Studio
  2019 and later. There a text is a `const auto &` to a constexpr variable. Templates that take one
  say `CTPARSING_STRING_INPUT`.
- Tests run with GoogleTest. A `CHECK(...)` has to hold while compiling, and once more when it runs.
  What can only run is a `TEST` like any other. A program in `tests/refused/` must not compile, and
  its first line has what the compiler has to say.
- Break new code on purpose, and see that a test notices.
- Change the README when what a user sees changes.
- `include/ctll/` comes from CTRE by Hana Dusíková. The language of grammars and the shape of trees
  are lark's, by Erez Shinan. The credit to both stays in `NOTICE` and in the README.

## Where things are

- `include/ctparsing.hpp`: what users call. Everything under `ctparsing::detail` may change.
- `include/ctparsing/lark.hpp`: the parser as an object. `node.hpp` has the trees that it gives, and
  `place.hpp` walks through their nodes, without recursion and without memory. `line_marks.hpp` knows
  the lines of a long text. `parse_tree.hpp` has the trees that own all of it, `tree_text.hpp` their
  text, and `unexpected.hpp` what becomes of a wrong one. `read_text.hpp` makes these trees. The names
  are those of Python's lark, and what has a name there does the same here.
- `include/ctparsing/transformer.hpp` makes something else of a tree, and `numbers.hpp` numbers of texts.
- `include/ctparsing/static_parse.hpp` makes the tables of a grammar and the tree of a text, each once.
- `include/ctparsing/reader.hpp` reads the text of a grammar into the nodes of `ast.hpp`, and
  `regex_reader.hpp` its regexes. `common.hpp` has the terminals that `%import common.NAME` brings.
- `include/ctparsing/compile.hpp` makes the tables of `grammar.hpp` from these nodes. While that goes
  on, `grammar_tables.hpp` has them, with a name from `names.hpp` for each terminal that has none.
  `rule_maker.hpp` makes the productions of each rule, and `program_maker.hpp` a program
  (`program.hpp`) of each terminal. Only the memory is a template. All the rest is plain code, which
  the compiler reads once for all grammars.
- `include/ctparsing/earley.hpp` parses. `lexer.hpp` finds the next token for it with `machine.hpp`,
  `chart.hpp` keeps all ways to read the tokens so far, and `tree_builder.hpp` makes the tree. None
  of these is a template on the grammar or the text: they get tables and memory as pointers.
  `parse_memory.hpp` has that memory, in arrays or on the heap, and says how much a text gets.
- `include/ctparsing/automaton_maker.hpp` makes the tables of `automaton.hpp`, for grammars that never
  need more than one token to know how to go on. `lr_rules.hpp` writes the rules for it, `lalr.hpp`
  makes the states of a parser from them, and `dfa.hpp` those of a lexer, which knows characters only
  as the classes of `char_classes.hpp`. `automaton_memory.hpp` has the memory for all of it, and
  `late_automaton.hpp` decides who makes the tables: the compiler for a small grammar, and the program
  for a large one. In the program they are made once, so `run_once.hpp` keeps compilers from making
  that faster, which would take them longer than it ever takes.
- `include/ctparsing/shift_reduce.hpp` is the fast parser that reads a text with these tables, if the
  program runs. Where it makes a tree, that is the one of Earley's parser. `tests/automaton.cpp`
  compares both, and with `--gtest_random_seed=1` and so on it makes up other grammars.
  `benchmarks/speed.cpp` measures it.
- `include/ctparsing/characters.hpp` knows UTF-8, letters and classes, with the tables that
  `tools/unicode_tables.py` writes. They change with the version of Python that it names.
- `include/ctparsing/byte_run.hpp` goes over many bytes at once, in a program that runs. `blocks.hpp`
  has the instructions for that, and says which ones a processor knows.
- `include/ctparsing/lift.hpp` turns a parsed text into the types of `tree.hpp` and `text.hpp`.
- `include/ctparsing/output.hpp` has the sinks that all printed text goes to, and Python's way to quote.
- `include/ctparsing/diag.hpp` words the errors, and `debug.hpp` shows what the parser does.
- compile-time-json, -json5, -xml, -yaml and -python have this repository as a submodule at
  `external/compile-time-parsing`. After a push, `tools/sync-vendor.sh` moves them to the new commit.
  Build and test each before you commit that there, and never edit the submodule itself.

## Commits

- Hooks check each commit. When one is refused, read every line of the list, mend the message or
  the code, and commit again. Never use `--no-verify`.
- Write `area: do x` as the subject, at most 75 characters. Then say why the change is made, and
  after that what it does, wrapped at 72.
- Write for a reader who has this repository and nothing else. Name no step of a plan, no file that
  git does not track, and nothing that was said in a conversation.
- One logical change to a commit. Do not add a `Signed-off-by` line.
- End with `Co-Authored-By: <your model and version> <noreply@your-maker>`. Name the model, not the
  tool that runs it.
