# Changelog

All notable changes to SALT-FM are documented here. Format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

- `saltfm` parses Fortran sources that have `use mpi`, `use mpi_f08`,
  or `include 'mpif.h'`. Before, the parse failed: Flang cannot read the
  `mpi.mod` files of an MPI that another compiler built, and SALT-FM had
  none of its own. Now the build makes the `mpi` and `mpi_f08` modules
  and `mpif.h` from MPICH 5.0.2 for the parse, and the install keeps
  them in `include/salt/mpi/mpich`, with MPICH's license. The parse
  reads SALT-FM's `mpif.h`, also when a `-I` directory of the build has
  one that Flang cannot parse; the output keeps the `include` line. The
  new `--mpi=<mpich|none>` option selects the files; `none` does not
  read them, as before. The CMake variable `SALT_MPICH` gives the MPICH
  source: `download` (the default), a tarball, a source directory, or
  `OFF`. The build needs Python 3 for these files. With LLVM 19, there
  is no `mpi_f08` module. If SALT-FM was built without these files
  (`SALT_MPICH=OFF`, no Python 3, a failed download, a failed MPICH
  `configure`, or an `mpi` module that Flang could not check), the
  parse warns and does not read MPI files by default, `--mpi=mpich`
  stops with an error, and `--mpi=none` does not warn. With
  `--tau_build_uses_salt_flang`, the parse reads the MPI files of the
  build, and `--mpi` has no effect
  ([#92](https://github.com/ParaToolsInc/SALT-FM/issues/92)).

- `saltfm` keeps all of the code on a C or C++ line that holds more
  than one place for timer code: the opening brace of a routine, a
  `return` statement, or the closing brace. A one-line routine always
  has more than one. Before, the code between those places was lost,
  so, for example, `int kept() { return 33; }` lost its `return` with
  `--tau_use_cxx_api`, and a one-line `void` routine lost its body
  without it. The output often compiled with no error, but the program
  gave wrong results
  ([#82](https://github.com/ParaToolsInc/SALT-FM/issues/82)).
- Each `return` statement gets its own value in the timer code. Before,
  without `--tau_use_cxx_api`, each `return` on a line took the value
  of the first one, and a name holding `return`, as in
  `int return_code = 3; return return_code;`, gave an output that did
  not compile. So did a `return;` in a string, as in
  `const char *x = "return;"; return x;`. A `return` statement over
  more than one line got its timer code twice when the closing brace
  was on its last line, and gave an output that did not compile when a
  `;` came before it on its first line. Its timer code also lost the
  line ends of the statement, so `return -` with `-x;` on the next
  line became `--x`, and a `//` comment at the end of a line hid the
  rest of the timer code
  ([#82](https://github.com/ParaToolsInc/SALT-FM/issues/82)).
- `saltfm` no longer reads past the end of its list of places for
  timer code in each C or C++ source. The read did not change the
  output, but stopped a `saltfm` built with AddressSanitizer
  ([#84](https://github.com/ParaToolsInc/SALT-FM/issues/84)).
- A C++ function defaulted outside its class, as `S::S() = default;`,
  or in its class with `--tau_instrument_inline`, gets no timer.
  Before, the timer code went into its declaration, with or without
  `--tau_use_cxx_api`, so the output did not compile
  ([#119](https://github.com/ParaToolsInc/SALT-FM/issues/119)).
- `saltfm` keeps the other statements on the line of a Fortran
  `return` or `if (<cond>) return`, such as `y = 1; if (x > 0) return`
  or `if (x > 0) return; y = 3`, in their order, and puts the
  `TAU_PROFILE_STOP` call directly before the `return`, so it runs only
  when the `return` runs. Before, the output lost the statements before
  and after an `if (<cond>) return` on its line, also over continuation
  lines, with exit status 0, and the stop of a `return` with other
  statements on its line ran before the line, as in
  `if (x > 0) then; return; end if`, which stopped the timer twice when
  the `return` did not run. A comment after an `if (<cond>) return`
  stays, and `if (x > 0) return; return` no longer stops `saltfm` with
  an error. The `if (<cond>) then` that replaces an
  `if (<cond>) return` keeps the condition as written, on the same
  lines, so its lines get no longer, and a character literal keeps its
  text at any fixed-form line length, such as with
  `-ffixed-line-length=132`. Before, the condition went on one line,
  which could pass column 132, or in fixed form the line length, past
  which the compiler ignores the text
  ([#118](https://github.com/ParaToolsInc/SALT-FM/issues/118)).
- A branch to a labeled Fortran `return`, as from `go to 20` to
  `20 return`, now stops the timer: the label moves to a `continue`
  statement before the `TAU_PROFILE_STOP` call and the `return`.
  Before, the branch skipped the stop. The stop of the procedure end
  goes directly before the `contains` statement of a procedure with
  internal procedures, or else before its End statement, and gets its
  label in the same way. Before, a `contains` or End statement on the
  line of an `if (<cond>) return` or a `return`, as in
  `if (x > 0) return; contains` or
  `if (x > 0) return; end subroutine s`, stopped `saltfm` with an error
  about points out of line order, the stop ran before the other
  statements on the line of a `contains` or End statement, as `y = 1`
  in `y = 1; contains`, and a `go to` to a labeled End statement
  skipped it. A `;` at the start of a continuation line, before a
  `return` or an `if (<cond>) return`, as after `y = 1 &`, is no longer
  lost, which made the output fail to compile.
- A Fortran procedure or main program whose first executable statement
  shares its line with the procedure statement or a declaration, as in
  `subroutine s(y); integer y; y = 1; end subroutine s`, gets no timer,
  and a main program no setup code, as both would go before that line,
  so before the other statements on it. When `saltfm` would instrument
  the procedure, or give the main program setup code, it prints a
  warning that names the file, the line, and the procedure; for a main
  program it also says that it gets no setup code. `saltfm` writes a
  comment in place of the timer and exits with status 0. The other
  procedures keep their timers. Before, `saltfm` stopped with an error
  about points out of line order, or wrote the timer before the line,
  so the output did not compile.
- The Fortran write error tests turn off LLVM symbolization, so they
  also pass when Flang can find an `llvm-symbolizer`, such as one next
  to `flang-new` or on `PATH`. Before, they failed there: the
  symbolizer could not write its temporary file under the tests' file
  size limit, and Flang stopped with
  `LLVM ERROR: IO failure on output stream` before `saltfm` reported
  the write error.
- For Fortran, `saltfm` and `fparse-llvm` print their messages, such as
  `input file:`, `Removed unknown flag:`, and `Running:`, on standard
  error. Before, they went to standard output, so with
  `--tau_output=-`, they came before the instrumented source there,
  which then did not compile. `--show` still prints the command and
  its environment on standard output.
- With `SALT_FORTRAN_VERBOSE` on, the Flang plugin prints its messages
  on standard error too. Before, they went to standard output, so with
  `--tau_output=-`, Flang stopped with
  `LLVM ERROR: IO failure on output stream` after it wrote the
  instrumented source.
- For Fortran, `--tau_output=-` no longer stops on a failed assertion
  when LLVM is built with assertions.
- With `--tau_output=-`, a source that the file lists of a selective
  instrumentation file exclude is copied to standard output. Before,
  the copy went to a file named `-`.
- A Fortran procedure whose first executable statement ends in a
  macro, as `print *, __FILE__` or `x = ONE` with `#define ONE 1`, gets
  its timer. Before, when no macro came after it in the file, it got
  no timer, and `saltfm` printed
  `ERROR: execution part had no start source location!` and exited
  with status 0
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- A Fortran procedure with a timer call in a file that an `include`
  line or `#include` brings in, at its first executable statement, a
  `return`, or its `contains` or End statement, gets no timer, and
  `saltfm` prints a warning that names the procedure and the file.
  Flang numbers the lines of an included file within that file, so
  before, the timer calls went on unrelated lines of the input: the
  output lost a line of code or did not compile, with exit status 0,
  or `saltfm` stopped with an error about points out of line order.
  Internal procedures and their containing procedure get their timers
  or not on their own, and a procedure that includes only
  declarations keeps its timer. A main program whose first executable
  statement is in an included file gets no timer and no setup code, and
  `saltfm` prints a warning that says so, keeps the timers of the other
  procedures, and exits with status 0, since the program may set up TAU
  elsewhere. Before, its setup code was lost with no message. A main
  program with only a later timer call in an included file keeps its
  setup code
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- A Fortran procedure whose `contains`, End, or `return` statement
  ends in a macro, as `y = y + 2; CONT` with `#define CONT contains`,
  gets no timer, and `saltfm` prints a warning that names it, as the
  output cannot put a timer stop before the text of the macro. Before,
  the stop of a `contains` from a macro went after the internal
  procedures, so the output did not compile
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- A C or C++ function with a place for timer code in a file that an
  `#include` brings in, at its opening or closing brace or a `return`
  statement, gets no timer, and `saltfm` prints a warning that names
  the function and the file. Before, the timer code went by the line
  number in the included file onto a line of the input, which could
  split that line, so that the output did not compile, and a `return`
  in the included file did not stop the timer. A function that
  includes only declarations keeps its timer. With `--tau_use_cxx_api`,
  only the opening brace counts, as the timer code goes only there
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- Without `--tau_use_cxx_api`, the timer code of a C or C++ `return`
  statement takes the statement up to the `;` that the compiler reads.
  Before, it took the first `;` after `return` in the text, so a `;` in
  a character or string literal, a comment, or a lambda, as in
  `return strcmp(s, ";") == 0;`, cut the statement, and the output did
  not compile. A function gets no timer, and `saltfm` prints a warning
  that names it, when a macro gives that `;`, as in `return ZERO` with
  `#define ZERO 0;`, or when a `return` statement holds another one, as
  a GNU statement expression can. Before, the output of both did not
  compile. A function also gets no timer, with a warning that says why,
  when a directive, such as `#if` or an `#include` that gives the `;`,
  comes between a `return` statement and its `;`
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- A C or C++ `main` that gets no timer, as its closing brace or a
  `return` statement has no place for timer code, keeps its setup code.
  Before, it lost its setup code too
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- Without `--tau_use_cxx_api`, a `return` statement in the body of a
  C++ lambda gets no timer code, as it returns from the lambda, not
  from the function. Before, one that ended in a macro, as `return NIL;`
  with `#define NIL nullptr`, got the timer code of the function, so
  the output could fail to compile, and a lambda body from a macro, as
  `[] BODY` with `#define BODY { return 0; }`, left the function and
  every later function in the source without timer stops. A `return`
  statement in a GNU statement expression in a lambda capture gets its
  timer code; before, it got none. A `return` statement in a method of
  a class in a function, or in a block with `-fblocks`, no longer gets
  the timer code of the function either. Before, the output did not
  compile where the return types differed, stopped the timer of the
  function on each call of the method or block where they matched, and
  with `--tau_instrument_inline` had the timer code of such a `return`
  statement twice. With `--tau_instrument_inline`, a function gets no
  timer, with a warning, when one of its `return` statements holds such
  a method, as a lambda can, since the method gets its own timer code
  there. Before, the output did not compile
  ([#116](https://github.com/ParaToolsInc/SALT-FM/issues/116)).
- The C and C++ warnings about a function that gets no timer have the
  format of the Fortran ones, with the file and line of the function,
  as compiler messages give them, and its signature, as in
  `[SALT] f.c:3: warning: not instrumenting function 'int f(void)': a macro gives its braces or a return statement`.
  A warning about `main` says when it gets no setup code, as when its
  opening brace comes from a macro or an included file. Before, the
  warning named the file but not the line, took two lines, and did not
  say that `main` got no setup code.
- When the selective instrumentation lists exclude a Fortran subroutine
  or function, none of its internal procedures gets a timer, as the
  README says. Before, only the first one got no timer; the ones after
  it got timers. The internal procedures of an excluded main program
  still get their timers.
- When the `;` after a Fortran `return`, `contains`, or End statement
  is on a continuation line, as in `10 return &` and then `; ! c2`, the
  output keeps the `&` and the lines through that `;` as written.
  Before, it dropped the `&`, so the `;` started a line, which the
  Fortran standard does not allow. Flang and gfortran accepted it. A
  comment after such a statement and a `;`, as `! continued` in
  `if (x > 0) return; & ! continued`, now stays on its line when the
  next statement is on a later line. Before, the output dropped it.
- `saltfm --lang=c++` reads C and C++ sources as C++, and `--lang=c`
  reads them as C. Before, `--lang` only chose the C and C++
  instrumentor over the Fortran one, and Clang took the language from
  the extension, so a C++ header named `.h` failed with errors such as
  `unknown type name 'template'`. An `-x` in the compiler flags after
  `--` still sets the language
  ([#142](https://github.com/ParaToolsInc/SALT-FM/issues/142)).
- `saltfm` reads sources and headers with the extensions `.cp`,
  `.cxx`, `.CXX`, `.c++`, `.C++`, `.H`, `.hh`, `.hpp`, and `.hxx` as
  C++, as Clang does. Before, a run with only such sources stopped
  with `language not detected` unless given `--lang`. Without
  `--lang`, `saltfm` now also takes a `.h` header and reads it as C,
  as Clang does; `--lang=c` or `--lang=c++` chooses, as does an `-x`
  in the compiler flags after `--`
  ([#142](https://github.com/ParaToolsInc/SALT-FM/issues/142)).
- For C and C++, `saltfm` drops the linker flags `-L`, `-l`, `-Wl,`,
  and `-Xlinker` from the compiler flags after `--`, with the value of
  a separate `-L`, `-l`, or `-Xlinker`. Before, it kept them, so Clang
  warned, for example
  `argument unused during compilation: '-L/usr/lib'`.
- A C++ `constexpr` or `consteval` function, method, or constructor
  gets no timer, as timer calls cannot run at compile time. `saltfm`
  warns when an entry of the selective instrumentation include list
  names one exactly, not through a wildcard, and the exclude list does
  not match it. Before, it got a timer with `--tau_instrument_inline`
  or when the include list matched it, so the output could fail to
  compile. A function whose `return` statement holds a `constexpr`
  method, as a lambda can, keeps its timer with
  `--tau_instrument_inline`
  ([#147](https://github.com/ParaToolsInc/SALT-FM/issues/147)).

## [0.6.0] - 2026-10-26

- `saltfm` stops with an error, and writes no output, when
  `--tau_output` comes with more than one source, instead of writing
  only the last source to the output. So does more than one Fortran
  source without `--tau_output`, which instrumented only the last one
  and ignored the others. For Fortran, each file before `--` is a
  source, unless it is an option or the value of an option that
  `saltfm` knows, so give compiler flags after `--`
  ([#111](https://github.com/ParaToolsInc/SALT-FM/issues/111)).
- Before `--`, `-o <file>`, `-o=<file>`, `--o <file>`, and
  `--o=<file>` name the output file, as `--tau_output` does, and
  `-o<file>` is an error. C and C++ refused `-o`, and
  Fortran ignored it or took `<file>` as the source. After `--`, `-o`,
  `--o`, or `--output` and its value are build options, not a source.
  Giving the output file more than once, with `-o` or `--tau_output`,
  is an error ([#111](https://github.com/ParaToolsInc/SALT-FM/issues/111)).
- `saltfm` puts each TAU call of a Fortran source on its physical line,
  its position in the file, when the source has `#line` directives,
  such as `#line 100 "orig.f90"`, or the `# 100 "orig.f90"` line
  markers of `cpp` and fypp. Before, it used the computed line, the
  line number that the `#line` directives give, so it wrote no TAU
  calls or put them on wrong lines, with exit status 0, or Flang
  aborted, as with an instrumented output as the input. The timer names
  give the computed file and lines, as compiler messages do. When the
  instrumentation points are out of line order, which instrumented code
  in an included file can cause, `saltfm` stops with an error and exit
  status 1 and writes no output, instead of aborting
  ([#112](https://github.com/ParaToolsInc/SALT-FM/issues/112)).
- C and C++ timer names give the computed file and lines, from `#line`
  directives and line markers, as Fortran timer names and compiler
  messages do. The TAU calls stay on their physical lines. Timers
  in sources with `#line` directives, such as the output of bison or
  flex, get new names
  ([#112](https://github.com/ParaToolsInc/SALT-FM/issues/112)).
- Compiler messages and debug info for instrumented C, C++, and
  Fortran code give the original file and line when the source has
  `#line` directives or line markers. Before, the `#line` directives
  that `saltfm` writes after each TAU call gave the physical line, so
  the code after it got a wrong line, and in Fortran the name of the
  source instead of the computed file
  ([#112](https://github.com/ParaToolsInc/SALT-FM/issues/112)).
- C and C++ functions whose start comes from a macro, such as `DEF(f)`
  after `#define DEF(n) int n(void)`, get timers; before, they got none.
  `saltfm` warns about a function whose opening brace, or, with the C
  API, closing brace or a return statement comes from a macro, and
  leaves it uninstrumented, instead of writing its TAU calls on wrong
  lines. A return statement whose last token is a macro, such as
  `return` and then `ONE;` on the next line, gets its TAU call right.
  Where a macro gives the start or the closing brace of a function, its
  timer name gives the line of the macro, not of its `#define`.
- The timer name of a C or C++ function declared earlier in the file
  comes from the definition: its line, and its signature, such as
  `int f(void)` instead of `int f()`, which changes the TAU name and
  what selective instrumentation files match. Before, it could come
  from the declaration. An `inline` definition after a declaration
  without `inline` gets a timer only with `--tau_instrument_inline`,
  as other inline functions do; before, `--tau_use_cxx_api` timed it,
  and the C API wrote a timer start with no stop.
- Fortran timer names and `[SALT]` notes give the file name of a
  `#line` directive as written; before, each `\` in it was doubled, as
  in Flang's messages.
- The new `--tau_build_uses_salt_flang` option of `saltfm` and
  `fparse-llvm`, or the `SALT_BUILD_USES_SALT_FLANG` environment
  variable set to any value except empty, `0`, `false`, `no`, or `off`,
  in any case, is for a build that compiles with the same LLVM Flang
  version that SALT-FM parses with. The Fortran parse then reads and
  writes `.mod` files instead of `.saltmod` files, so it finds the
  modules of the build and of its libraries, such as `use mpi`, and the
  intrinsic modules of the Flang that runs. When Flang refuses a module
  file, `fparse-llvm` adds a note that the build and its libraries must
  use SALT-FM's Flang version
  ([#40](https://github.com/ParaToolsInc/SALT-FM/issues/40)).
- `fparse-llvm` passes `-fdefault-real-8`, `-fdefault-integer-8`, and
  `-fdefault-double-8` to Flang instead of removing them, so a generic
  call resolves to the same specific procedure as in the build. It
  still removes `-fdefault-double-8` without `-fdefault-real-8`, which
  Flang refuses and gfortran accepts
  ([#40](https://github.com/ParaToolsInc/SALT-FM/issues/40)).
- `SALT_FORTRAN_VERBOSE` follows the rule of the other on/off
  environment variables: `false`, `no`, and `off`, in any case, now
  turn the Flang plugin's messages off, as empty and `0` do.
- The Flang plugin builds and runs with LLVM and Flang 23: it follows
  the renamed OpenMP parse-tree nodes, finds the intrinsic modules in
  the Clang resource directory, and passes them to the frontend as
  intrinsic module paths
  ([#70](https://github.com/ParaToolsInc/SALT-FM/issues/70)).
- CI builds and tests against LLVM 23 in
  `ghcr.io/paratoolsinc/salt-dev:1.8`, and the README lists that image
  in its supported-versions table
  ([#70](https://github.com/ParaToolsInc/SALT-FM/issues/70)).
- With LLVM 19 to 22, SALT-FM now instruments Fortran sources that use
  `use, intrinsic :: <module>` or `use omp_lib`, and SALT-FM's copies
  of the compiler modules no longer hide a user module of the same
  name, such as a user `iso_fortran_env`
  ([#74](https://github.com/ParaToolsInc/SALT-FM/issues/74)).
- `fparse-llvm` runs the Flang driver that SALT-FM was configured with,
  not the first `flang-new` on `PATH`, and stops with an error when the
  driver's LLVM major version differs from the build's. If that driver
  is missing, it warns and uses `flang` or `flang-new` from `PATH`. The
  new `--flang_exe=<path>` option (also accepted by `saltfm`) and the
  `SALT_FLANG_EXE` environment variable select another driver
  ([#75](https://github.com/ParaToolsInc/SALT-FM/issues/75)).
- The tests write their outputs under `test-output/` in the build
  directory instead of the build root. The new `clean-test-artifacts`
  target removes `test-output/`, and `clean` now also removes
  `test-output/` and CTest's `Testing/` directory. A narrow
  `ctest -R <test>` also runs the setup and producer tests that it needs
  ([#78](https://github.com/ParaToolsInc/SALT-FM/issues/78)).
- `saltfm` exits with an error that names the file when it cannot open
  or write its output, for example a missing directory, an output path
  that is a directory, a read-only file or directory, or a full disk.
  Before, C and C++ instrumentation reported success and left the old
  output in place, and Fortran crashed when it could not open the file
  and failed without naming the file when a write failed.
- For C, C++, and Fortran, `saltfm` writes each output to a temporary
  file in the output's directory and renames it to the output only when
  the run succeeds. A run that fails, for example on a full disk, no
  longer leaves a partial output for TAU's compiler wrapper to compile.
  The output's directory must be writable. An output that is not a
  regular file, such as `/dev/null`, is still written directly
  ([#95](https://github.com/ParaToolsInc/SALT-FM/issues/95)).
- With more than one C or C++ source and no `--tau_output`, `saltfm`
  keeps its outputs only when every source succeeds, so an error in a
  later source, such as a bad configuration file, no longer leaves the
  output of an earlier one
  ([#104](https://github.com/ParaToolsInc/SALT-FM/issues/104)).
- When Clang reports errors in a C or C++ source, `saltfm` now exits
  with a non-zero status and writes no instrumented output. Before, it
  exited with status 0 and wrote output instrumented from the partial
  parse tree that Clang builds after errors, which can miss timers.
  With `--tau_fabricate_unknown_types` (or
  `SALT_FABRICATE_UNKNOWN_TYPES`), for which Clang still reports
  errors, `saltfm` keeps the old behavior
  ([#85](https://github.com/ParaToolsInc/SALT-FM/issues/85)).
- For C, C++, and Fortran, `saltfm` now removes a regular file already
  at the `--tau_output` path before instrumentation starts, so a
  failed run never leaves a stale one for TAU's compiler wrapper to
  compile. It does not remove a read-only file; the run then fails to
  open it for writing and exits with an error. It stops with an error
  when it cannot remove a writable file
  ([#85](https://github.com/ParaToolsInc/SALT-FM/issues/85)).
- When the `--tau_output` path is an input source, the configuration
  file, or the selective instrumentation file, `saltfm` now stops with
  an error before it writes anything, for C, C++, and Fortran; before,
  it overwrote or removed that file
  ([#85](https://github.com/ParaToolsInc/SALT-FM/issues/85)).
- New C and C++ option `--tau_allow_parse_errors` (or
  `SALT_ALLOW_PARSE_ERRORS=1`), off by default, makes `saltfm` warn
  about Clang errors, write output instrumented from the partial parse
  tree that Clang builds, and exit with status 0, as before. If you run
  `saltfm` outside your build, without the project's include paths,
  most sources have Clang errors, so `saltfm` now fails on them; set
  `SALT_ALLOW_PARSE_ERRORS=1` to keep the old behavior.
  `--tau_fabricate_unknown_types` also allows the errors and now prints
  the same warning
  ([#66](https://github.com/ParaToolsInc/SALT-FM/issues/66)).
- When a C or C++ source does not exist, `saltfm` leaves no file at
  the output path, even with `--tau_allow_parse_errors` or
  `--tau_fabricate_unknown_types`; before, it left an empty file.
- `fparse-llvm` matches an argument to the flags it knows only as a
  whole. Before, it also forwarded to Flang an argument that only
  contained one, such as a file name like `my-Stuff.f95` (`-S`) or
  flags such as `-fno-wrapv` (`-w`) and `-fopenmp-simd` (`-fopenmp`),
  which it now drops as unknown flags. It also silently dropped an
  argument that contained `-W` and a letter other than `l`, such as
  the include or module path `-I/path/proj-Wave/inc`, which it now
  forwards.
- When testing is on, configuring stops with an error if the source or
  build directory path contains a space, since TAU's compiler wrappers
  and the test checks cannot handle such paths and the tests would fail.
  Configure with `-DBUILD_TESTING=OFF` to build in such a path.
- On macOS, the Flang plugin builds and runs with Homebrew `flang`,
  which now ships a CMake package. SALT-FM copies the contents of
  Homebrew's intrinsic module files, which are symbolic links; before,
  it copied the links, which did not resolve in the build tree, and
  `use, intrinsic` failed.
- When the file lists of a selective instrumentation file exclude a C or
  C++ source file, `saltfm` writes the source to the output file after
  a `#line 1 "<source>"` directive, as the Fortran instrumentor does, so
  TAU's compiler wrappers compile it without timers. Before, it wrote
  no output file, so the wrappers compiled the original source instead.
  C and C++ file list entries now match the source path as given to
  `saltfm`, as the Fortran instrumentor does, and the `#line` directives
  of the output name that path; before, both used Clang's absolute path
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- The selective instrumentation file parser removes the whitespace at
  the two ends of each line, as TAU does. Before, it removed only the
  leading whitespace, so a `BEGIN_` or `END_` line with trailing spaces,
  tabs, or a CRLF line ending was not recognized, and an entry kept its
  trailing whitespace and did not match. Lines longer than 64 KiB no
  longer stop the parse, and the `BEGIN_INSTRUMENT_SECTION` warning goes
  to stderr on its own line
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- The C/C++ instrumentor and the Fortran plugin match selective
  instrumentation entries with one wildcard matcher that follows TAU:
  `#` (routines) or `*` (files) matches zero or more characters, `?`
  matches one character, and every other character is literal. Before,
  C and C++ built regular expressions, so `.`, `[`, and `$` in an entry
  had their regular expression meanings, `?` was literal in routines and
  optional in files, and results varied with the C++ library. Fortran
  treated `?` as literal and matched file entries only against the
  basename, so an entry with a `/` never matched; such an entry now
  matches the whole source path
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- Fortran routine names in selective instrumentation lists ignore case,
  so `COMPUTE` selects subroutine `compute`. File entries and C and C++
  routine entries stay case-sensitive. TAU matches Fortran names with
  case, so this differs from TAU
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- The C/C++ instrumentor honors a selective instrumentation include list
  (`BEGIN_INCLUDE_LIST`): when it is not empty, only the routines it
  matches get timers, as in TAU and the Fortran plugin. Before, it only
  opted inline functions in to instrumentation
  ([#46](https://github.com/ParaToolsInc/SALT-FM/issues/46)).
- When a selective instrumentation file excludes the main program, an
  include list leaves it out, or, with
  `--tau_excluded_main_setup=file`, the file lists exclude its file,
  SALT-FM removes only main's timer and, unless
  `--tau_excluded_main_setup=none`, keeps its setup code, which for TAU
  is `TAU_INIT` and `TAU_PROFILE_SET_NODE(0)`, or `TAU_PROFILE_INIT` and
  `TAU_PROFILE_SET_NODE(0)` in Fortran, and for perfstubs and ITT
  `PERFSTUBS_INITIALIZE()`. Before, C and C++ removed the setup code
  too, so a program run without MPI or `tau_exec` wrote
  `profile.-1.0.0` and a threaded program could fail with timer errors;
  Fortran ignored the routine lists for the main program. SALT-FM warns
  when an include list that is not empty leaves out the main program
  and no exclude list entry names it, unless
  `--tau_excluded_main_setup=none`
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- Configuration files give main's setup code apart from its timer: the
  new optional `main_setup_insert` is written at the start of `main`
  whether or not main is instrumented, and `main_insert` and
  `main_insert_scope` now hold only main's timer, written after the
  setup code. The new optional `main_setup_insert_noargs` replaces
  `main_setup_insert` for a `main` without parameters; it takes the
  place of SALT-FM's built-in replacement of `TAU_INIT(&argc, &argv);`
  with a comment, so a custom file that writes that call needs it. For
  Fortran, the new optional `program_setup_insert` likewise takes the
  setup code and the declarations out of `program_insert`. A custom
  configuration file whose `main_insert` or `program_insert` still
  holds setup code keeps working for an instrumented main, but that
  code is not written when the selective instrumentation lists leave
  main out; move it to the new entries. In TAU's output, main's timer
  now comes after `TAU_INIT` and `TAU_PROFILE_SET_NODE(0)`
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- Quotes in a selective instrumentation file list entry are part of the
  pattern, as in TAU, so `"*.c"` matches only a file name that has the
  quotes. SALT-FM warns about each file entry that starts with `"`,
  naming the line. Before, it removed the quotes, as it still does in
  routine lists
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- On macOS, the first configure of a new build directory applies the
  deployment target raised to match the LLVM library. Before, only a
  second configure did, so the first build linked for macOS 11.0 and ld
  printed hundreds of "built for newer 'macOS' version" warnings.
- When a selective instrumentation file leaves out a C or C++ routine,
  including main, its `return` lines stay as written. Before, a `return`
  that shared its line with other code, as in `int f(void) { return 1; }`
  or `if (n) return 1;`, was written as the code before it followed by
  the whole line again, which nested a function definition or repeated
  the condition, and with `--tau_use_cxx_api` the rest of a one-line
  routine was dropped
  ([#71](https://github.com/ParaToolsInc/SALT-FM/issues/71)).
- By default, SALT-FM no longer parses a source that the file lists of
  a selective instrumentation file exclude: it copies the source after
  a `#line 1` directive, so a Clang or Flang error in the source no
  longer makes `saltfm` fail, and excluding a file works around a
  source that SALT-FM cannot parse. The main program in such a source
  gets no setup code, so a program run without MPI or `tau_exec` writes
  `profile.-1.0.0`; SALT-FM warns when an excluded source seems to
  contain the main program (in Fortran, a `program` statement). The
  new option `--tau_excluded_main_setup=<none|routine|file>` (or
  `SALT_EXCLUDED_MAIN_SETUP`; default `routine`) selects which excluded
  main programs get setup code: `file` parses all sources and gives
  such a main its setup code, and `none` also gives no setup code to a
  main that the routine lists leave out
  ([#88](https://github.com/ParaToolsInc/SALT-FM/issues/88)).
- Unless `--tau_excluded_main_setup=file`, SALT-FM still parses an
  excluded Fortran source that seems to define a module, or that holds
  an INCLUDE line or an `#include`, which can bring one in, so that
  Flang writes the module files that other sources need; if Flang
  fails, it warns and copies the source. The new option
  `--tau_parse_excluded_modules=<off|modules-only|submodules-and-modules>`
  (or `SALT_PARSE_EXCLUDED_MODULES`; default `modules-only`) turns this
  parse off, or also parses a source that seems to define a submodule,
  whose module file only its own child submodules need. SALT-FM installs
  a new helper program, `salt-selectfile`, that `fparse-llvm` runs to
  apply the file lists before Flang runs
  ([#88](https://github.com/ParaToolsInc/SALT-FM/issues/88)).
- `saltfm` and `fparse-llvm` find their own directory without the
  `dirname` program, and also when the path they are run by uses `\`
  separators, as under MSYS
  ([#88](https://github.com/ParaToolsInc/SALT-FM/issues/88)).
- In C and C++ output, the file name of the `#line` directives escapes
  `\` and `"`, and writes a line break as `\n`, so that compiler
  messages, `__FILE__`, and debug information name a source whose path
  holds them. Before, a `"` broke the `#line` directive, and the
  compiler read a `\` as the start of an escape. Fortran output keeps
  the name as written, since Flang and ifx read it that way; gfortran
  reads escapes, and Flang rejects a `"`
  ([#88](https://github.com/ParaToolsInc/SALT-FM/issues/88),
  [#97](https://github.com/ParaToolsInc/SALT-FM/issues/97)).
- `${full_timer_name}` is written for its string literal. In C and C++,
  a `\` comes before each `\` and `"` of the file path and the
  signature, such as `operator""_km` or `S<'\n'>`, and a line break is
  written as `\n`. In Fortran, each `"` is doubled, and the split name
  never breaks the pair across lines.
  Before, such a path or signature broke the inserted code or changed
  the timer name, in Fortran a `$&` or `$1` in the path was replaced as
  a regex format escape, and in C and C++ a `${full_timer_name}` in
  the path or signature made `saltfm` hang
  ([#88](https://github.com/ParaToolsInc/SALT-FM/issues/88)).
- `saltfm` and `fparse-llvm` take their options only from their
  arguments and the documented `SALT_*` environment variables. Before,
  an environment variable with the name of one of their shell
  variables, such as `show`, `tool`, or `output_file`, changed what
  they did; with `output_file` and no `--tau_output`, `fparse-llvm`
  removed and overwrote the file that it named. Without an input file,
  `fparse-llvm` now stops with `ERROR: no input file`, and `--show`
  prints the command; before, both stopped on an unset shell variable.
- For C, C++, and Fortran, `saltfm` stops with an error, exit status 1,
  and no output when a source needs the configuration file, and the
  file is missing, cannot be read, does not parse, lacks a key that the
  run needs, or has a value of the wrong type. The error names the
  file, and the bad key or the parse error position. Before, `saltfm`
  crashed, or wrote broken output and exited with status 0. Fortran
  exited with status 253 for a missing file or key, and 252 for an
  unreadable selective instrumentation file
  ([#51](https://github.com/ParaToolsInc/SALT-FM/issues/51),
  [#54](https://github.com/ParaToolsInc/SALT-FM/issues/54),
  [#83](https://github.com/ParaToolsInc/SALT-FM/issues/83),
  [#90](https://github.com/ParaToolsInc/SALT-FM/issues/90)).
- The configuration file can use YAML aliases, such as `include: *x`,
  and can start with the YAML document marker `---`.
- C and C++ no longer need the `instrumentation` key in the
  configuration file, which only names the instrumentation in the log.
- Without `--config_file`, Fortran also reads the configuration file
  that `SALT_CONFIG_FILE` names, as C and C++ do. Before, Fortran
  ignored it and read the installed `config.yaml`. An empty
  `SALT_CONFIG_FILE` selects the installed file, as an unset one does;
  before, C and C++ stopped with an error. Fortran stops with an error
  for an empty `--config_file=` or a `--config_file` without a value, as
  C and C++ do; before, it read `config_files/tau_config.yaml` in the
  working directory, or the default file.
- `saltfm` stops with an error and writes no output when
  `--tau_output` or `--tau_select_file` has an empty value, or ends
  the arguments without one. Before, it wrote the default output file
  or instrumented every routine; C and C++ stopped only for a missing
  value. When an option error stops C or C++, `saltfm` now also
  removes a stale file at the `--tau_output` path.
- SALT-FM copies a Fortran source that the file lists exclude without
  reading the configuration file, so a bad one does not stop the copy
  ([#90](https://github.com/ParaToolsInc/SALT-FM/issues/90)).
- For C and C++, `saltfm` stops with an error and writes no output when
  it cannot read the selective instrumentation file. Before, it
  instrumented every routine and exited with status 0. Fortran now
  reports this error in one line, as C and C++ do. A directory given as
  the selective instrumentation file is now this error in C, C++, and
  Fortran; before, all three instrumented every routine.
- `saltfm` and `fparse-llvm` read a source as Fortran if its extension
  is `.f`, `.for`, `.ftn`, `.f77`, `.fpp`, `.f90`, `.f95`, `.f03`,
  `.f08`, or `.f18`, in lowercase or uppercase (but not `.F77`). Before,
  they knew only `.f`, `.f90`, and `.f03`, and their uppercase forms.
  Without such a source, `fparse-llvm` takes the first argument that is
  not a flag as the input file; before, it could take a flag. A flag
  that ends in a Fortran extension, such as `-DSRC=util.f90`, is no
  longer taken as the input file; before, Flang read standard input,
  and `saltfm` could leave an empty output. Without
  `--tau_output`, the output name of a fixed-form source ends in
  `.inst.F`, and that of a free-form source in `.inst.F90`
  ([#102](https://github.com/ParaToolsInc/SALT-FM/issues/102)).
- `saltfm` takes the language only from a source, not from an option
  value such as `--tau_output=out.inst.F90` or
  `--tau_output out.inst.F90`.
- C and C++ ignore `--flang_exe`; before, they stopped with an
  unknown-argument error.
- The README instructions work again: the example runs
  `build/bin/saltfm` and TAU's compiler wrappers, and the TAU
  configuration uses `-dwarf=download`. Before, the example used a
  wrong path and defines that `CMakeLists.txt` no longer has, and TAU's
  `configure` rejected `-libdwarf=download`.

## [0.5.0] - 2026-10-09

- New C/C++ option `--tau_fabricate_unknown_types` (or
  `SALT_FABRICATE_UNKNOWN_TYPES=1`), off by default, fabricates
  declarations for unknown namespaces, class templates, and qualified
  types, so functions whose signatures use types the parser cannot
  resolve are still instrumented. Timer names use the spelled types
  when a type is invalid, so unknown types no longer show up as `int`
  ([#67](https://github.com/ParaToolsInc/SALT-FM/pull/67) by @nchaimov).
- `--tau_instrument_inline` now takes effect; it was stored in a
  per-translation-unit `static` in a header, so the instrumentor never
  saw it
  ([#69](https://github.com/ParaToolsInc/SALT-FM/pull/69) by @nchaimov):
  - [#68](https://github.com/ParaToolsInc/SALT-FM/issues/68) - C++
    methods defined inside the class body can now be instrumented with
    `--tau_instrument_inline` (reported by @giltirn).
- Selective instrumentation files keep the TAU/PDT syntax: a leading `#`
  inside `BEGIN_`/`END_` list blocks still starts a comment, and a
  pattern starting with the `#` wildcard must be quoted (`"#foo#"`).
  SALT-FM now warns when a comment line in a routine include or exclude
  list could be an unquoted pattern (`#` followed directly by anything
  but whitespace or one of a few punctuation characters used in rulers,
  such as `=`, `/` or `|`) and suggests quoting it; comments such as
  `# note` or `#=====` stay silent. Suspicious quoting in any list
  block, FILE lists included (missing closing quote, non-blank text after
  the closing quote, empty quoted pattern), also emits a warning instead
  of silently altering the entry
  ([#65](https://github.com/ParaToolsInc/SALT-FM/pull/65) by @zbeekman):
  - [#64](https://github.com/ParaToolsInc/SALT-FM/issues/64) - exclude
    list entries starting with an unquoted wildcard were silently
    dropped as comments (reported by @giltirn).
- `spack.yaml` lists its compilers as package externals, since Spack's
  `develop` branch (the upcoming 1.3), which CI uses through
  `setup-spack`, removed the `compilers` section; released Spack 0.23
  and later already read compiler externals
  ([#65](https://github.com/ParaToolsInc/SALT-FM/pull/65) by @zbeekman).

## [0.4.1] - 2026-05-12

- macOS build robustness: configure-time auto-detection of
  `CMAKE_OSX_SYSROOT`, `CMAKE_PREFIX_PATH`, and `-stdlib=libc++`;
  deployment target aligned with the LLVM dylib (cached with `FORCE`
  so the raised value persists across re-configures and is visible to
  cmake-gui / ccmake); sysroot and resource-dir injected for
  `cparse-llvm` LibTooling; fail-fast `<ryml_all.hpp>` configure-time
  probe so misconfigured toolchains surface at configure rather than
  mid-build
  ([#61](https://github.com/ParaToolsInc/salt/pull/61) by @zbeekman):
  - [#60](https://github.com/ParaToolsInc/salt/issues/60) - macOS
    toolchain auto-detect plus fail-fast on misconfigured SDK / libc++
    setups.
- CMake test refactor: `compile_instrumented` split into focused
  helpers; `${CMAKE_BINARY_DIR}/{GCC,LLVM}` namespacing applied to TAU
  test directories; profile-dir and run-check fixtures shared across
  C/C++ and Fortran (Fortran TAU tests gain the `rm_old` / `mkdir`
  fixtures they were missing); ctest labels added for grouping;
  GCC/LLVM compiler-classifier regexes anchored so `clang++` no
  longer matches the `g++` alternative and gets misrouted into the
  GCC build subdir
  ([#61](https://github.com/ParaToolsInc/salt/pull/61) by @zbeekman):
  - [#28](https://github.com/ParaToolsInc/salt/issues/28) - CMake test
    logic cleanup (folding C/C++ and Fortran into a single helper was
    dropped as too broad; flag handling diverges).
- New `macos-latest` GitHub Actions job using Homebrew LLVM and Flang
  (no TAU on this leg)
  ([#61](https://github.com/ParaToolsInc/salt/pull/61) by @zbeekman).
- TAU-on-macOS dispatch fixes: `-optShared` forced for TAU tests;
  `tau_exec -T` tags derived per TAU variant; `TAU_ROOT` cache-shadow
  bug fixed; TAU's `bin/` directory prepended to ctest `PATH` so
  `tau_exec` / `tau_cc.sh` / `tau_f90.sh` can resolve their sibling
  helpers (`tau-config`, `tau_compiler.sh`) in in-tree TAU installs,
  which on macOS is the common layout
  ([#61](https://github.com/ParaToolsInc/salt/pull/61) by @zbeekman).
- `build_and_test.sh` hardened on macOS: honors caller-provided
  `CC` / `CXX`, only auto-selects Homebrew `llvm`+`flang` on Darwin
  when both formulae are installed and only fills in the env vars that
  were not set explicitly; passes `--no-tests=error` so an empty test
  set is a failure. Bash 3.2 empty-array `set -u` forwarding fixed in
  the `saltfm` and `fparse-llvm` wrappers
  ([#61](https://github.com/ParaToolsInc/salt/pull/61) by @zbeekman).
- User-facing strings in README, CMake status / error messages, and
  the `saltfm` / `fparse-llvm` wrapper banners normalized to the
  canonical `SALT-FM` spelling
  ([#61](https://github.com/ParaToolsInc/salt/pull/61) by @zbeekman,
  refs [#48](https://github.com/ParaToolsInc/salt/pull/48)).

## [0.4.0] - 2026-05-08

- macOS build support and LLVM 22 added to the CI test matrix; bumps
  `.VERSION` to 0.4.0 and makes `cparse-llvm --version` report the SALT-FM
  version (previously only the LLVM banner)
  ([#48](https://github.com/ParaToolsInc/salt/pull/48) by @zbeekman).
- F2018 separate-module-procedure (R1538) support in the Flang plugin,
  including pure/elemental skipping for the body form whose attributes
  live on the parent module's interface
  ([#48](https://github.com/ParaToolsInc/salt/pull/48) by @zbeekman):
  - [#33](https://github.com/ParaToolsInc/salt/issues/33) - regression
    coverage confirming Fortran 2008 submodule procedures are
    instrumented in submodule bodies and that the parent module's
    bodyless interface declarations remain untouched.
  - [#58](https://github.com/ParaToolsInc/salt/issues/58) - pure and
    elemental detection on separate-module-procedure bodies
    (`module procedure foo ... end procedure foo`) via the resolved
    Symbol, including the cross-`.mod`-file case. Closes the body-form
    branch of #36; calling-side handling still TODO.
- Fortran instrumentor robustness fixes
  ([#48](https://github.com/ParaToolsInc/salt/pull/48) by @zbeekman):
  - [#31](https://github.com/ParaToolsInc/salt/issues/31) - no longer
    aborts when a labeled CONTINUE terminates a label-DO at the end of
    a procedure body; the body's end line is now captured from the
    wrapping End statement instead of the final construct.
  - [#39](https://github.com/ParaToolsInc/salt/issues/39) - handles
    multi-line `&` continuations inside `if (...) return` statements.
  - Instruments `return <expr>` (the obsolescent F2018 Annex B.3
    alternate-return form) so existing TAU timer starts get matching
    stops. Refs #32.
  - Numeric statement labels on `if (cond) return` are preserved on
    the synthesized `if (cond) then` block (F2018 R601/R863), so any
    `goto N` references in the surrounding procedure continue to
    resolve.
  - Implicit main programs (no `program` statement; F2018 R1101 makes
    the program-stmt optional) get a synthesized timer name combining
    the input file's basename with a fixed `._implicit_main_` marker,
    and a real start line from the first executable statement,
    instead of the previous empty name and `{0,...}` source range.
- TAU timer source-range field now emits real start/end columns for
  both fparse-llvm (PDT-style inclusive last-char convention) and
  cparse-llvm (signature start to body close brace), instead of the
  previously hardcoded `,1}` placeholders
  ([#48](https://github.com/ParaToolsInc/salt/pull/48) by @zbeekman,
  closes [#49](https://github.com/ParaToolsInc/salt/issues/49)
  and [#50](https://github.com/ParaToolsInc/salt/issues/50)).
- Regression coverage for cparse-llvm's bodyless `FunctionDecl` handling
  (forward declarations, pure-virtual methods); paired with a stub TU
  so the instrumented binary also links and runs end-to-end
  ([#48](https://github.com/ParaToolsInc/salt/pull/48) by @zbeekman,
  refs [#53](https://github.com/ParaToolsInc/salt/issues/53)).
- LLVM 20, 21, and 22 build compatibility while preserving LLVM 19 support,
  with the CI matrix expanded against `salt-dev:1.3` (LLVM 19), `:1.4`
  (LLVM 20), and `:1.5` (LLVM 21), and a `spack concretize` smoketest
  ([#45](https://github.com/ParaToolsInc/salt/pull/45) by @zbeekman):
  - [#34](https://github.com/ParaToolsInc/salt/issues/34) - Fortran build
    support for LLVM 20.
  - [#30](https://github.com/ParaToolsInc/salt/issues/30) - `-Werror`
    restricted to Debug builds so release configurations are not blocked
    by new compiler warnings.
- Selective Instrumentation File (SIF) matcher correctness and coverage
  ([#45](https://github.com/ParaToolsInc/salt/pull/45) by @zbeekman):
  - [#47](https://github.com/ParaToolsInc/salt/issues/47) - Fortran SIF
    matcher now requires a full-string match instead of a substring search,
    so routines and files with overlapping names are no longer incorrectly
    included or excluded.
  - [#29](https://github.com/ParaToolsInc/salt/issues/29) - added tests
    covering SIF routine whitelist/blacklist, file-level include/exclude,
    combined INCLUDE+EXCLUDE semantics, and glob handling.
  - Preserves `*` when converting SIF globs to regular expressions in the
    Flang plugin (regression caught while fixing #47).
- Test-suite resilience: TAU-dependent tests are skipped instead of failing
  the build when the required TAU Makefiles are missing
  ([#45](https://github.com/ParaToolsInc/salt/pull/45) by @zbeekman, closes
  [#44](https://github.com/ParaToolsInc/salt/issues/44) reported by
  @nchaimov).
- Project version is now derived from a committed `.VERSION` file plus
  `git describe` build metadata, replacing hardcoded version constants
  that had drifted to `0.2` after v0.3.0 shipped. A vendored `.githooks/`
  directory (auto-installed by `cmake` configure) and a tag-push CI
  workflow guard against `.VERSION`/tag drift
  ([#45](https://github.com/ParaToolsInc/salt/pull/45) by @zbeekman).
- C++ instrumentation API now reads entries from the configuration file,
  with new scoped variants `main_insert_scope` and
  `function_begin_insert_scope`; minimum required CMake version raised to
  3.23.0 for `FILE_SET`
  ([#43](https://github.com/ParaToolsInc/salt/pull/43) by @nchaimov):
  - [#41](https://github.com/ParaToolsInc/salt/issues/41) - C++ API
    instrumentation now emits `TAU_PROFILE_SET_NODE`.

## [0.3.0] - 2025-02-04

- Fortran module files are handled correctly during instrumentation
  ([#38](https://github.com/ParaToolsInc/salt/pull/38) by @zbeekman).
- Timer names are correct for internal procedures inside Fortran main
  programs ([#37](https://github.com/ParaToolsInc/salt/pull/37) by
  @zbeekman).

## [0.2.0] - 2025-01-28

First public SALT-FM milestone: Fortran instrumentation via the Flang
plugin in addition to the existing C/C++ tooling.

- SALT-FM Fortran instrumentation: Flang plugin, `fparse-llvm` driver, and
  a `saltfm` wrapper script that selects the C/C++ or Fortran instrumentor
  based on source language. Includes selective instrumentation
  (`FILE_INCLUDE_LIST` / `FILE_EXCLUDE_LIST`, routine-level include and
  exclude), `#line` directives in instrumented Fortran output, and
  instrumentation for `if (...) return` statements
  ([#25](https://github.com/ParaToolsInc/salt/pull/25) by @zbeekman, with
  major Fortran-side work by @nchaimov).
- TAU is now optional when building SALT-FM
  ([#25](https://github.com/ParaToolsInc/salt/pull/25) by @zbeekman).
- Funding acknowledgement section added to the README
  ([#27](https://github.com/ParaToolsInc/salt/pull/27) by @nchaimov).
- Project LICENSE ([#26](https://github.com/ParaToolsInc/salt/pull/26) by
  @zbeekman).

## Pre-tag history

Initial public development of the C/C++ instrumentor before any release
tag, ending with the v0.2.0 SALT-FM milestone.

- Refactor of TAU's instrumentor into a standalone repository with a
  frontend / instrumentor API
  ([#7](https://github.com/ParaToolsInc/salt/pull/7) by @vikram8128):
  - [#6](https://github.com/ParaToolsInc/salt/issues/6) - frontend-related
    functions split into a separate source file.
- Configurable instrumentation driven by a YAML configuration file,
  replacing hard-coded instrumentation
  ([#9](https://github.com/ParaToolsInc/salt/pull/9) by @PlatinumCD):
  - [#1](https://github.com/ParaToolsInc/salt/issues/1) - replaced
    hard-coded instrumentation with config-file-driven instrumentation.
- CMake-based build system replacing the previous custom configure script
  ([#10](https://github.com/ParaToolsInc/salt/pull/10) by @zbeekman):
  - [#4](https://github.com/ParaToolsInc/salt/issues/4) - switched build
    system to CMake.
- `--config_file` flag added to `cparse-llvm` so the configuration file
  can be supplied explicitly
  ([#12](https://github.com/ParaToolsInc/salt/pull/12) by @zbeekman):
  - [#11](https://github.com/ParaToolsInc/salt/issues/11) - config file
    can now be passed via flag instead of being implicit.
- `-DTAU_ROOT=<dir>` option for tests to point at an alternate TAU
  installation ([#14](https://github.com/ParaToolsInc/salt/pull/14) by
  @wspear).
- `TAU_PROFILE_SET_NODE` correctly emitted from `main` for C and C++
  instrumentation
  ([#22](https://github.com/ParaToolsInc/salt/pull/22) by @zbeekman):
  - [#21](https://github.com/ParaToolsInc/salt/issues/21) - C/C++ SALT-FM now
    injects instrumentation correctly into `main`.
- Segfault fixed when the trailing `--` argument was omitted from
  `cparse-llvm` invocations
  ([#5](https://github.com/ParaToolsInc/salt/pull/5) by @vikram8128).
- Build fixed under Clang 15 with stricter pedantic diagnostics
  ([#13](https://github.com/ParaToolsInc/salt/pull/13) by @khuck).

[Unreleased]: https://github.com/ParaToolsInc/SALT-FM/compare/v0.6.0...HEAD
[0.6.0]: https://github.com/ParaToolsInc/SALT-FM/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/ParaToolsInc/SALT-FM/compare/v0.4.1...v0.5.0
[0.4.1]: https://github.com/ParaToolsInc/SALT-FM/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/ParaToolsInc/SALT-FM/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/ParaToolsInc/SALT-FM/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/ParaToolsInc/SALT-FM/releases/tag/v0.2.0
