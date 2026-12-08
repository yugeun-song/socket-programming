SUPPORTED_ARCHES := x86_64 aarch64 riscv64
STD := gnu11
SCRIPTS_DIR := ../scripts
CPPFLAGS_EXTRA := -I.
CFLAGS_EXTRA := -pthread
LDLIBS := -pthread

SRC_DIRS := tcp udp zerocopy netlink epoll unix_domain
LIB_SRCS := $(wildcard common/*.c) netlink/nl_util.c
PROGRAMS := $(patsubst %.c,%,$(filter-out $(LIB_SRCS),$(wildcard $(addsuffix /*.c,$(SRC_DIRS)))))

TESTS := link_dump genl_family_list
link_dump_TEST = $(2) $(1)/netlink/link_dump > /dev/null
genl_family_list_TEST = $(2) $(1)/netlink/genl_family_list > /dev/null

include build.mk
