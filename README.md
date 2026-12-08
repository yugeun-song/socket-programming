# socket-programming

Native socket programming examples for Linux (`linux/`) and Windows (`Winsock/`), kept as two independent trees with no shared abstraction layer. Naming, brace style, and build systems follow each platform.

## Targets

- **`linux/`**: Linux (`x86_64`, `aarch64`, `riscv64`) with GCC or Clang (GNU11, `-std=gnu11`) and GNU Make (`linux/Makefile` + shared `linux/build.mk`). Cross builds follow Linux kernel conventions (`CROSS_COMPILE=`, `LLVM=1`, or `CC=`).
- **`Winsock/`**: Windows (`x64`) with Visual Studio / MSVC (`Winsock/Winsock.slnx`, C11 `/std:c11` via `Directory.Build.targets`). Cannot be built or validated from Linux.

## Layout

| Path | Contents |
|---|---|
| `linux/common/` | `log.{c,h}` and `net_util.{c,h}` — shared logging, socket, and signal helpers |
| `linux/tcp/`, `linux/udp/` | TCP and UDP echo servers and clients |
| `linux/zerocopy/` | `sendfile`, `splice`, `MSG_ZEROCOPY`, and `TCP_ZEROCOPY_RECEIVE` examples |
| `linux/netlink/` | `nl_util.{c,h}`, `link_dump`, `route_monitor`, `addr_manage`, `sock_diag_dump`, `genl_family_list`, `nflog_listen` |
| `linux/Makefile`, `linux/build.mk` | Linux build configuration and shared Make rules |
| `Winsock/Common/NetUtils/` | Winsock helper static library (`NetUtils.c`, `NetUtils.h`) |
| `Winsock/Tcp/` | `TcpEchoServer/`, `TcpEchoClient/` |
| `Winsock/Winsock.slnx` | Visual Studio solution (`Directory.Build.props`, `Directory.Build.targets`) |
| `scripts/` | `audit-binaries.py`, `check-column-limit.py` |

Built Linux binaries go to `linux/bin/<arch>-linux-<cc>/<mode>/<topic>/<name>` and intermediates to `linux/build/<target>/`.

## Build and run

The default build uses GNU Make's native `CC` (normally `cc`) with the running
Linux host's architecture. Supply `CROSS_COMPILE=` or a compiler on the command
line for a different target. `TARGET_ARCH=` can assert the requested architecture.
The build checks the compiler's actual Linux target and links a C library probe.
It stops on a target mismatch or when the tools, headers, or libraries cannot
build that target. An explicit `sanitize` goal also fails if its runtime cannot link.

From the repository root, run `source scripts/shell-completion.sh` in Bash or
Zsh. Then use Tab after `make -C linux` for the Linux goals, programs and
options. From `linux/`, use Tab after `make`.


### Linux (`linux/`)

```bash
make -C linux                                   # debug and sanitize builds (one job per CPU)
make -C linux release                           # -O2, hardened, PIE, LTO
make -C linux LLVM=1                            # build with clang + lld
make -C linux CROSS_COMPILE=aarch64-linux-gnu-  # cross-build for aarch64
make -C linux index                             # compile_commands.json, tags, cscope.out
make -C linux help                              # goals, variables, and programs
```

Build modes (all use `-std=gnu11 -Wall -Wextra -pedantic -Wshadow -Wno-unused-parameter -Wformat -Werror=format-security -pthread -I.`):

- **Debug**: `-O0 -ggdb3`, `-pg`, frame pointers, no default hardening, `-no-pie -rdynamic`.
- **Sanitize**: Debug plus `-fsanitize=<SANITIZE> -fno-sanitize-recover=all` (`address,undefined` by default).
- **Release**: `-O2 -g -fexceptions`, stack/CFI hardening, `_FORTIFY_SOURCE=3`, PIE, full RELRO, and LTO.

Goals: `all`, `debug`, `sanitize`, `release`, `check`, `audit`, `index`, `compdb`, `tags`, `cscope`, `clean-index`, `clean`, `distclean`, `format`, `format-check`, `check-column-limit`, `unused`, `tidy`, `clangd-check`, `list`, `help`. Variables: `PROFILE=debug|release`, `SANITIZE=<list>`, `CROSS_COMPILE=<prefix>`, `LLVM=1`, `CC=<compiler>`, `EMULATOR=<command>`.

Running Linux examples:

```bash
B=linux/bin/x86_64-linux-gcc/debug

# TCP / UDP echo (port 5000; run one server at a time)
$B/tcp/tcp_echo_server &
$B/tcp/tcp_echo_client 127.0.0.1 "hello, socket"

$B/udp/udp_echo_server &
$B/udp/udp_echo_client 127.0.0.1 "hello, udp"

# Zero-copy paths (ports 5000 / 5001 / 5002)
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

# Netlink (modifies kernel state; needs CAP_NET_ADMIN -- run only in a throwaway VM)
$B/netlink/addr_manage add lo 127.9.9.9/32
$B/netlink/addr_manage del lo 127.9.9.9/32
$B/netlink/nflog_listen 5
```

### Windows (`Winsock/`)

Open `Winsock/Winsock.slnx` in Visual Studio and build the `Debug`, `Sanitize` (ASan), or `Release` configuration (`x64`) with MSVC. `Winsock/Directory.Build.props` and `Winsock/Directory.Build.targets` apply `/std:c11 /W4 /utf-8`, CFG/CET/ASLR hardening in Release, and ASan in Sanitize across all projects. `#pragma comment(lib, "ws2_32.lib")` in `NetUtils.h` links Winsock.

## Verification

- `make -C linux check` builds Debug, Sanitize, and Release and runs two read-only unprivileged netlink smoke tests (`link_dump`, `genl_family_list`) in each mode.
- `make -C linux audit tidy clangd-check format-check check-column-limit` checks ELF properties, static analysis, and formatting.
- Debug and Sanitize builds keep `-O0 -ggdb3`, frame pointers, `-no-pie`, `-rdynamic`, and `-pg`, so `gdb`, `perf`, `valgrind`, `uftrace`, and `strace -k` work directly without a separate build.
- `addr_manage add`/`del` and `nflog_listen` touch kernel state and were verified in a QEMU VM; the read-only netlink tools match `ip`, `ss`, and `genl` on the host.

## Linux design notes

### Signal and concurrency discipline

Every file under `linux/` is written to be thread-safe and signal-safe:

- Descriptors are created close-on-exec atomically (`SOCK_CLOEXEC`, `O_CLOEXEC`, `pipe2`, `accept4`).
- `sigaction` (never `signal`) installs handlers that only store the signal number in a `volatile sig_atomic_t`. Shutdown signals are blocked and unblocked atomically inside `ppoll` (`wait_ready_or_shutdown_helper`) so no signal is lost between the flag check and the wait.
- `SIGPIPE` is ignored (`SIG_IGN`) and `send` passes `MSG_NOSIGNAL`, turning resets into `EPIPE`.
- All `AF_INET` sockets use `SOCK_NONBLOCK` and `splice` uses `SPLICE_F_NONBLOCK`; waiting happens exclusively in `ppoll`.
- `pthread_sigmask` returns an error number directly rather than setting `errno`; callers copy it into `errno` before returning `-1`.
- Thread-safe library calls only (`strerror_r`, `inet_ntop`, `if_indextoname`); `common/log.c` formats a full line into a local buffer before emitting one `fprintf` (`LOG_RESULT_HELPER` flushes stdout; stderr is unbuffered).
- `nl_get_next_seq_helper` guards netlink sequence numbers with a `pthread_mutex_t`.
- `linux/.clangd` disables `UnusedIncludes` because clangd attributes `sigset_t` to internal glibc headers.

### Zero-copy (`linux/zerocopy/`)

- `sendfile_server.c` / `sendfile_client.c`: transfers a file from page cache to socket via `sendfile(2)` (port 5001).
- `splice_echo_server.c`: echoes socket → pipe → socket via `splice(2)` without user-space copies (port 5000, compatible with `tcp_echo_client`).
- `msg_zerocopy_client.c` / `zerocopy_recv_server.c`: exercises `SO_ZEROCOPY` + `MSG_ERRQUEUE` completion ranges and `mmap` + `TCP_ZEROCOPY_RECEIVE` + `madvise(MADV_DONTNEED)` (port 5002).
  - `TCP_ZEROCOPY_RECEIVE` never blocks (`ppoll` waits; EOF arrives as `EIO`; unmapped tail arrives in `recv_skip_hint`).
  - Only full pages map; over loopback, `SO_EE_CODE_ZEROCOPY_COPIED` is expected because pinned sender pages cannot sit in a local receive queue.

### Netlink (`linux/netlink/`)

- `link_dump` (`RTM_GETLINK` + `IFLA_EXT_MASK`), `route_monitor` (`RTNLGRP_*`, `SIGUSR1` stats with `SA_RESTART`, `ENOBUFS` gap accounting), `sock_diag_dump` (`SOCK_DIAG_BY_FAMILY`, requires `CONFIG_INET_DIAG`), `genl_family_list` (`CTRL_CMD_GETFAMILY` with nested `CTRL_ATTR_MCAST_GROUPS`), `addr_manage` (`RTM_NEWADDR`/`RTM_DELADDR` with `NLM_F_ACK`), and `nflog_listen` (`NETLINK_NETFILTER`, 4 KiB copy range).
- Uses `MSG_TRUNC` to detect oversized messages, `nl_pid == 0` checks for kernel-origin verification, `int` remaining lengths for `NLMSG_OK`/`RTA_OK`, `NLA_TYPE_MASK` for nested attributes, `NLM_F_DUMP_INTR` checks, and `NLMSG_DONE` status extraction.

### Winsock (`Winsock/`)

Native Winsock counterparts (`NetStartupHelper`, `NetCleanupHelper`, `ListenTcpHelper`, `ConnectTcpHelper`, `BindUdpHelper`, `ConnectUdpHelper`, `SendAllHelper`, `FormatAddrHelper`, `FormatPeerHelper`, `NET_PERROR_HELPER`, `WSAGetLastError`).

## Coding style

Per section 1.1 of [`c-programming/docs/coding-style.en.md`](https://github.com/yugeun-song/c-programming/blob/main/docs/coding-style.en.md) ([Korean edition](https://github.com/yugeun-song/c-programming/blob/main/docs/coding-style.ko.md)), `linux/` and `Winsock/` are independent native trees and follow their own platform styles:

- **`linux/`**: follows `c-programming` (GNU11, K&R braces, `snake_case`, 100 columns, `linux/.clang-format`) with two adjustments: include guards omit the `linux/` prefix (`COMMON_LOG_H`), and `<linux/errqueue.h>` sorts last because it uses `struct timespec` without declaring it.
- **`Winsock/`**: keeps Windows/Microsoft style (Allman braces, `PascalCase`, 120 columns, `Winsock/.clang-format` and `Winsock/.editorconfig` with `root = true`).
- **Line endings**: LF for all C sources and headers; CRLF only for Visual Studio project files (`.slnx`, `.vcxproj`, `.vcxproj.filters`, `.props`, `.targets`) and Windows scripts (`.bat`, `.ps1`).
