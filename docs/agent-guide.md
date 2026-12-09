# socket-programming

Native socket programming examples for Linux (`linux/`) and Windows (`Winsock/`).
The two trees share no abstraction layer; naming, brace style, line endings, and
build systems follow each platform.

- `README.md` documents the directory layout, build/verification commands,
  platform design notes, and coding style (including rules no formatter checks).
- `linux/` follows the `c-programming` style (GNU11, K&R braces, `snake_case`,
  100 columns) and builds via `make -C linux` (`linux/build.mk`). Run
  `python3 scripts/tools.py format-check` to verify formatting.
- `Winsock/` keeps Windows/MSVC style (C11, Allman braces, `PascalCase`, 120
  columns) and builds on Windows with Visual Studio (`Winsock/Winsock.slnx`).
- Line endings: `linux/` and repository-root text files use LF; the entire
  `Winsock/` tree uses CRLF. `.gitattributes`, `.editorconfig`,
  `Winsock/.editorconfig`, `linux/.clang-format`, and `Winsock/.clang-format`
  enforce this split.
- `addr_manage add`, `addr_manage del`, and `nflog_listen` modify kernel state
  and require `CAP_NET_ADMIN`; run them only in a throwaway VM.
