# socket-programming

Socket programming examples for Linux and Windows, kept as two separate
native trees, `linux/` and `Winsock/`. The trees share no abstraction
layer, and their naming, brace style, and build systems differ.

- In `README.md`, "Layout" and "Coding style" give the rules of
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
