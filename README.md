# socket-programming

Native socket programming examples for Linux (`linux/`) and Windows (`Winsock/`), kept as two independent trees with no shared abstraction layer. Naming, brace style, line endings, and build systems follow each platform.

## Targets

- **`linux/`**: Linux (`x86_64`, `aarch64`, `riscv64`) with GCC or Clang (`-std=gnu11`) and GNU Make (`linux/Makefile` + `linux/build.mk`). Cross builds follow kernel conventions (`CROSS_COMPILE=`, `LLVM=1`, `CC=`).
- **`Winsock/`**: Windows (`x64`) with Visual Studio / MSVC (`Winsock/Winsock.slnx`, `/std:c11` via `Directory.Build.targets`). Cannot be built or validated from Linux.

## Layout

| Path | Contents |
|---|---|
| `linux/common/` | `log.{c,h}`, `net_util.{c,h}` — logging, socket, and signal helpers |
| `linux/tcp/`, `linux/udp/` | TCP and UDP echo servers and clients |
| `linux/zerocopy/` | `sendfile`, `splice`, `MSG_ZEROCOPY`, `TCP_ZEROCOPY_RECEIVE` examples |
| `linux/netlink/` | `nl_util.{c,h}`, `link_dump`, `route_monitor`, `addr_manage`, `sock_diag_dump`, `genl_family_list`, `nflog_listen` |
| `linux/Makefile`, `linux/build.mk` | Linux build configuration and shared Make rules |
| `Winsock/Common/NetUtils/` | Winsock helper static library (`NetUtils.c`, `NetUtils.h`) |
| `Winsock/Tcp/` | `TcpEchoServer/`, `TcpEchoClient/` |
| `Winsock/Winsock.slnx` | Visual Studio solution (`Directory.Build.props`, `Directory.Build.targets`) |
| `scripts/` | `audit-binaries.py`, `check-column-limit.py`, `runtime.py`, `shell-completion.sh`, `tests.json`, `tools.py` |

Linux binaries go to `linux/bin/<arch>-linux-<cc>/<mode>/<topic>/<name>` and intermediates to `linux/build/<target>/`.

## Build and run

### Linux (`linux/`)

Make defaults to native `CC` on the host architecture. Set `CROSS_COMPILE=`, `LLVM=1`, `CC=`, or `TARGET_ARCH=` to target another toolchain or architecture; the build checks the compiler target, then compiles and links the requested sources. A target mismatch or a compiler or linker error stops the build. Run `source scripts/shell-completion.sh` in Bash or Zsh for `make` tab completion.

With `argcomplete` installed, the same Bash or Zsh script enables Tab completion
for `./scripts/runtime.py` and `./scripts/tools.py` when run from the checkout.

For Clang cross builds, `LLVM=1 CROSS_COMPILE=<prefix>` derives the target
and sysroot from the matching GCC toolchain. Set `SYSROOT=<dir>` to select
headers and libraries explicitly. The same sysroot is used by QEMU user mode.

GNU builds use BFD and GNU `readelf`, and Debug uses gprof where it links.
Clang builds use LLD and `llvm-readelf`. Use GDB for GCC output and LLDB for
Clang output. On targets with the Clang XRay runtime, build with
`CFLAGS=-fxray-instrument LDFLAGS=-fxray-instrument`, set
`XRAY_OPTIONS="patch_premain=true xray_mode=xray-basic"` when running the binary
and analyze its trace with `llvm-xray account --instr_map=<binary> <trace>`.

```bash
make -C linux                                   # debug and sanitize builds (one job per CPU)
make -C linux release                           # -O2, hardened, PIE, LTO
make -C linux LLVM=1                            # build with clang + lld
make -C linux CROSS_COMPILE=aarch64-linux-gnu-  # cross-build for aarch64
make -C linux compdb                             # export compiler commands for editor tools
make -C linux help                              # goals, variables, and programs
```

All modes pass `-std=gnu11 -Wall -Wextra -pedantic -Wshadow -Wno-unused-parameter -Wformat -Werror=format-security -pthread -I.`:

- **Debug**: `-O0 -ggdb3 -pg`, frame pointers, `-no-pie -rdynamic` (ready for `gdb`, `perf`, `valgrind`, `uftrace`, `strace -k`).
- **Sanitize**: Debug plus `-fsanitize=<SANITIZE> -fno-sanitize-recover=all` (`address,undefined` by default).
- **Release**: `-O2 -g -fexceptions`, stack/CFI hardening, `_FORTIFY_SOURCE=3`, PIE, full RELRO, LTO.

Goals: `all`, `debug`, `sanitize`, `release`, `check`, `compdb`, `clean`, `distclean`, `list`, `help`.
Variables: `PROFILE=debug|release`, `SANITIZE=<list>`, `CROSS_COMPILE=<prefix>`, `LLVM=1`, `CC=<compiler>`, `TARGET_ARCH=<arch>`.

```bash
B=linux/bin/x86_64-linux-gcc/debug

# TCP / UDP echo (port 5000; run one server at a time)
$B/tcp/tcp_echo_server &
$B/tcp/tcp_echo_client 127.0.0.1 "hello, socket"

$B/udp/udp_echo_server &
$B/udp/udp_echo_client 127.0.0.1 "hello, udp"

# Zero-copy (ports 5000 / 5001 / 5002)
$B/zerocopy/sendfile_server linux/Makefile &
$B/zerocopy/sendfile_client 127.0.0.1

$B/zerocopy/splice_echo_server &
$B/tcp/tcp_echo_client 127.0.0.1 "hello, splice"

$B/zerocopy/zerocopy_recv_server &
$B/zerocopy/msg_zerocopy_client 127.0.0.1

# Netlink (read-only, unprivileged)
$B/netlink/link_dump
$B/netlink/addr_manage list
$B/netlink/sock_diag_dump
$B/netlink/genl_family_list
$B/netlink/route_monitor            # until SIGINT or SIGTERM

# Netlink (modifies kernel state; needs CAP_NET_ADMIN — run only in a throwaway VM)
$B/netlink/addr_manage add lo 127.9.9.9/32
$B/netlink/addr_manage del lo 127.9.9.9/32
$B/netlink/nflog_listen 5
```

### Windows (`Winsock/`)

Open `Winsock/Winsock.slnx` in Visual Studio and build `Debug`, `Sanitize` (ASan), or `Release` (`x64`) with MSVC. `Winsock/Directory.Build.props` and `Winsock/Directory.Build.targets` apply `/std:c11 /W4 /utf-8`, Release hardening (CFG/CET/ASLR), and Sanitize ASan across all projects. `NetUtils.h` links Winsock via `#pragma comment(lib, "ws2_32.lib")`.

## Verification

Build and test in one shell command, or repeat the second command against an
existing build. Substitute the target reported by Make for the example preset.

```sh
make -C linux check &&
  python3 scripts/runtime.py test x86_64-linux-gcc
```

Use `python3 scripts/runtime.py --help` to run or debug one binary. For editor
indexes, run `make -C linux compdb` followed by `python3 scripts/tools.py index`.

- `make -C linux check` builds every supported profile.
  `python3 scripts/runtime.py test x86_64-linux-gcc` runs the netlink smoke tests
  (`link_dump` and `genl_family_list`). Run `genl_family_list` on the target Linux kernel
  or in a full guest when QEMU user mode cannot open `NETLINK_GENERIC`.
- `python3 scripts/tools.py --help` lists audit, source checks, and editor commands.
- `addr_manage add`/`del` and `nflog_listen` were verified in a QEMU VM; read-only netlink tools match `ip`, `ss`, and `genl` on the host.

## Design notes

### Linux signal and concurrency discipline

- Atomic close-on-exec descriptors (`SOCK_CLOEXEC`, `O_CLOEXEC`, `pipe2`, `accept4`).
- The shutdown handler stores the signal number in a lock-free atomic. Shutdown signals unblock inside `ppoll`, and waiters check for shutdown at least every 100 ms while idle.
- `SIGPIPE` is ignored (`SIG_IGN`) and `send` uses `MSG_NOSIGNAL`, turning resets into `EPIPE`.
- All `AF_INET` sockets use `SOCK_NONBLOCK` and `splice` uses `SPLICE_F_NONBLOCK`; all waiting goes through `ppoll`.
- `pthread_sigmask` return values are copied into `errno` before returning `-1`.
- Linux programs use the `PRINT_*` API from `common/log.h`. Logs go to stderr and `PRINT_RESULT()` writes to stdout with the same timestamp, level, PID/TID, and source location.
- `PRINT_QUEUED_INFO()` lets a signal handler or forked child send a complete record to a bounded nonblocking queue. Normal code drains the queue.
- Pipe and socket logs use nonblocking writes and may lose output under backpressure. Blocking pipes require access to `/proc/self/fd` for the separate nonblocking descriptor.
- `nl_get_next_seq_helper` allocates nonzero netlink sequence numbers using a lock-free atomic.
- `linux/.clangd` disables `UnusedIncludes` because clangd attributes `sigset_t` to internal glibc headers.

### Linux zero-copy (`linux/zerocopy/`)

- `sendfile_server.c` / `sendfile_client.c`: page-cache-to-socket transfer via `sendfile(2)` (port 5001).
- `splice_echo_server.c`: socket → pipe → socket echo via `splice(2)` (port 5000, compatible with `tcp_echo_client`).
- `msg_zerocopy_client.c` / `zerocopy_recv_server.c`: `SO_ZEROCOPY` + `MSG_ERRQUEUE` completions and `mmap` + `TCP_ZEROCOPY_RECEIVE` + `madvise(MADV_DONTNEED)` (port 5002). `TCP_ZEROCOPY_RECEIVE` never blocks (`ppoll` waits; EOF returns `EIO`; unmapped tail arrives in `recv_skip_hint`). Only full pages map; over loopback, `SO_EE_CODE_ZEROCOPY_COPIED` is expected.

### Linux netlink (`linux/netlink/`)

- Covers `link_dump` (`RTM_GETLINK` + `IFLA_EXT_MASK`), `route_monitor` (`RTNLGRP_*`, `SIGUSR1` stats with `SA_RESTART`, `ENOBUFS` gap accounting), `sock_diag_dump` (`SOCK_DIAG_BY_FAMILY`, requires `CONFIG_INET_DIAG`), `genl_family_list` (`CTRL_CMD_GETFAMILY` + `CTRL_ATTR_MCAST_GROUPS`), `addr_manage` (`RTM_NEWADDR`/`RTM_DELADDR` with `NLM_F_ACK`), and `nflog_listen` (`NETLINK_NETFILTER`, 4 KiB copy range).
- Checks `MSG_TRUNC`, `nl_pid == 0` kernel origin, `int` remaining lengths for `NLMSG_OK`/`RTA_OK`, `NLA_TYPE_MASK`, `NLM_F_DUMP_INTR`, and `NLMSG_DONE` status.

### Winsock (`Winsock/`)

Native Winsock helpers (`NetStartupHelper`, `NetCleanupHelper`, `ListenTcpHelper`, `ConnectTcpHelper`, `BindUdpHelper`, `ConnectUdpHelper`, `SendAllHelper`, `FormatAddrHelper`, `FormatPeerHelper`, `NET_PERROR_HELPER`, `WSAGetLastError`).

## Coding style

Per section 1.1 of [`c-programming/docs/coding-style.en.md`](https://github.com/yugeun-song/c-programming/blob/main/docs/coding-style.en.md) ([Korean edition](https://github.com/yugeun-song/c-programming/blob/main/docs/coding-style.ko.md)), each tree follows its platform style:

- **`linux/`**: `c-programming` style (GNU11, K&R braces, `snake_case`, 100 columns, `linux/.clang-format`, root `.editorconfig`), with include guards omitting `linux/` (`COMMON_LOG_H`) and `<linux/errqueue.h>` sorted last.
- **`Winsock/`**: Windows/Microsoft style (C11, Allman braces, `PascalCase`, 120 columns, `Winsock/.clang-format`, `Winsock/.editorconfig` with `root = true`).
- **Line endings**: `linux/` and repository-root text files use LF; the entire `Winsock/` tree (sources, headers, configs, and Visual Studio files) and Windows scripts (`.bat`, `.ps1`) use CRLF. `.gitattributes`, `.editorconfig`, `Winsock/.editorconfig`, `linux/.clang-format`, and `Winsock/.clang-format` enforce this split.
