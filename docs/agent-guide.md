# socket-programming

Socket programming examples for Linux and Windows, kept as two separate
native trees, `linux/` and `Winsock/`. The trees share no abstraction
layer, and their naming, brace style, and build systems differ.

- Read `README.md` first. "Layout" and "Coding style" give the rules of
  each tree, including the rules that no formatter checks. The `linux/`
  and `Winsock/` sections explain the build, helpers, and kernel or
  Winsock behavior that each example handles.
- `linux/` follows the c-programming coding style (GNU11) with the
  differences that `README.md` lists under "Coding style". `Winsock/`
  keeps the Windows style and builds with MSVC (`Winsock/Winsock.slnx`).
- Every source file uses LF; `.gitattributes` keeps CRLF only for
  Windows-only project and script files (`.slnx`, `.vcxproj`, `.props`,
  `.targets`, `.bat`, `.ps1`). Each tree has its own `.clang-format`.
  The root `.editorconfig` covers `linux/`, and `Winsock/.editorconfig`
  covers `Winsock/`.
- `make -C linux` builds the debug and sanitize programs via the shared
  `linux/build.mk`, and `make -C linux format-check` fails when a file
  needs reformatting. `Winsock/` is built on Windows with Visual Studio
  (MSVC) and cannot be built or checked from Linux.
- `addr_manage add`, `addr_manage del` and `nflog_listen` change kernel
  state and need `CAP_NET_ADMIN`. `README.md` runs them only in a
  throwaway VM.

## 6. Fail fast at dead ends

When a dispatch enumerates a closed set of cases — across preprocessor
branches (`#if`/`#elif`), C control flow (`if`/`else if`, `switch`), build
scripts (CMake, Make), or helper scripts — do not end the chain at
`else if` or omit `default`. Terminate it with an explicit `else` or
`default` branch that logs or prints the diagnostic context (the offending
value, state, or configuration) and fails immediately (`#error`, `abort`,
non-zero exit, or `FATAL_ERROR`). Crashing clearly with the cause is
better than continuing in an undefined or half-working state. Leave
optional filters and binary feature toggles out of this rule when falling
through is the intended normal path.
