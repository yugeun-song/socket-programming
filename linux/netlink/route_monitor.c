#define _DEFAULT_SOURCE

#include <arpa/inet.h>
#include <errno.h>
#include <linux/if_addr.h>
#include <linux/if_link.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/log.h"
#include "common/net_util.h"
#include "netlink/nl_util.h"

#define RCVBUF_BYTES_HELPER (1024 * 1024)

struct event_counts {
    unsigned long long links;
    unsigned long long addrs;
    unsigned long long routes;
    unsigned long long overruns;
};

static volatile sig_atomic_t gs_report_signal_number;

static void handle_report_signal_helper(int signal_number)
{
    gs_report_signal_number = signal_number;
}

static void print_link_event_helper(const struct nlmsghdr *nl_header)
{
    const struct ifinfomsg *link_info = NLMSG_DATA(nl_header);
    if (nl_header->nlmsg_len < NLMSG_LENGTH(sizeof(*link_info))) {
        return;
    }
    struct rtattr *attr_table[IFLA_MAX + 1];

    nl_parse_attrs_helper(attr_table, IFLA_MAX, IFLA_RTA(link_info), (int)IFLA_PAYLOAD(nl_header));

    const char *link_name = nl_attr_string_helper(attr_table[IFLA_IFNAME]);
    if (link_name == NULL) {
        link_name = "?";
    }

    PRINT_RESULT("%s %-10s %s", (nl_header->nlmsg_type == RTM_NEWLINK) ? "link+" : "link-",
                 link_name, ((link_info->ifi_flags & IFF_UP) != 0) ? "UP" : "DOWN");
}

static void print_addr_event_helper(const struct nlmsghdr *nl_header)
{
    const struct ifaddrmsg *addr_info = NLMSG_DATA(nl_header);
    if (nl_header->nlmsg_len < NLMSG_LENGTH(sizeof(*addr_info))) {
        return;
    }
    struct rtattr *attr_table[IFA_MAX + 1];

    nl_parse_attrs_helper(attr_table, IFA_MAX, IFA_RTA(addr_info), (int)IFA_PAYLOAD(nl_header));

    const struct rtattr *addr_attr = attr_table[IFA_LOCAL];
    if (addr_attr == NULL) {
        addr_attr = attr_table[IFA_ADDRESS];
    }
    if (addr_attr == NULL) {
        return;
    }

    char addr_text[INET6_ADDRSTRLEN] = { 0 };
    char link_name[IF_NAMESIZE] = { 0 };

    const void *addr = nl_attr_addr_helper(addr_attr, addr_info->ifa_family);
    if (addr == NULL || inet_ntop(addr_info->ifa_family, addr, addr_text,
                                  sizeof(addr_text)) == NULL) {
        return;
    }
    if (if_indextoname(addr_info->ifa_index, link_name) == NULL) {
        snprintf(link_name, sizeof(link_name), "%u", addr_info->ifa_index);
    }

    PRINT_RESULT("%s %s/%u dev %s", (nl_header->nlmsg_type == RTM_NEWADDR) ? "addr+" : "addr-",
                 addr_text, addr_info->ifa_prefixlen, link_name);
}

static void print_route_event_helper(const struct nlmsghdr *nl_header)
{
    const struct rtmsg *route_info = NLMSG_DATA(nl_header);
    if (nl_header->nlmsg_len < NLMSG_LENGTH(sizeof(*route_info))) {
        return;
    }
    struct rtattr *attr_table[RTA_MAX + 1];

    nl_parse_attrs_helper(attr_table, RTA_MAX, RTM_RTA(route_info), (int)RTM_PAYLOAD(nl_header));

    char addr_text[INET6_ADDRSTRLEN] = { 0 };

    if (attr_table[RTA_DST] == NULL) {
        snprintf(addr_text, sizeof(addr_text), "default");
    } else {
        const void *addr = nl_attr_addr_helper(attr_table[RTA_DST], route_info->rtm_family);
        if (addr == NULL || inet_ntop(route_info->rtm_family, addr, addr_text,
                                      sizeof(addr_text)) == NULL) {
            return;
        }
    }

    PRINT_RESULT("%s %s/%u table %u",
                 (nl_header->nlmsg_type == RTM_NEWROUTE) ? "route+" : "route-", addr_text,
                 route_info->rtm_dst_len, route_info->rtm_table);
}

int main(void)
{
    static const unsigned int s_event_groups[] = {
        RTNLGRP_LINK,
        RTNLGRP_IPV4_IFADDR,
        RTNLGRP_IPV6_IFADDR,
        RTNLGRP_IPV4_ROUTE,
    };
    sigset_t wait_signal_mask;

    if (catch_shutdown_signals_helper(&wait_signal_mask) < 0) {
        PRINT_PERROR(errno, "catch_shutdown_signals_helper()");
        return EXIT_FAILURE;
    }
    if (register_signal_handler_helper(SIGUSR1, handle_report_signal_helper, SA_RESTART) < 0) {
        PRINT_PERROR(errno, "sigaction(SIGUSR1)");
        return EXIT_FAILURE;
    }

    sigset_t signals_to_block;

    if (sigemptyset(&signals_to_block) < 0) {
        PRINT_PERROR(errno, "sigemptyset()");
        return EXIT_FAILURE;
    }
    if (sigaddset(&signals_to_block, SIGUSR1) < 0 ||
        sigdelset(&wait_signal_mask, SIGUSR1) < 0) {
        PRINT_PERROR(errno, "failed to configure SIGUSR1 masks");
        return EXIT_FAILURE;
    }

    int mask_error_code = pthread_sigmask(SIG_BLOCK, &signals_to_block, NULL);
    if (mask_error_code != 0) {
        errno = mask_error_code;
        PRINT_PERROR(errno, "pthread_sigmask()");
        return EXIT_FAILURE;
    }

    int fd = nl_open_helper(NETLINK_ROUTE);
    if (fd < 0) {
        PRINT_PERROR(errno, "nl_open_helper()");
        return EXIT_FAILURE;
    }

    int exit_status = EXIT_FAILURE;

    if (nl_set_rcvbuf_helper(fd, RCVBUF_BYTES_HELPER) < 0) {
        PRINT_PERROR(errno, "setsockopt(SO_RCVBUF)");
        goto out_close_fd;
    }

    const size_t group_count = sizeof(s_event_groups) / sizeof(s_event_groups[0]);

    for (size_t i = 0; i < group_count; ++i) {
        if (nl_join_group_helper(fd, s_event_groups[i]) < 0) {
            PRINT_PERROR(errno, "setsockopt(NETLINK_ADD_MEMBERSHIP)");
            goto out_close_fd;
        }
    }

    PRINT_INFO("watching link, address and IPv4 route events");

    struct event_counts counts = { 0 };
    _Alignas(struct nlmsghdr) char nl_recv_buf[NL_BUF_SIZE_HELPER];

    while (should_shut_down_helper() == 0) {
        int report_signal_number = (int)gs_report_signal_number;
        if (report_signal_number != 0) {
            gs_report_signal_number = 0;
            PRINT_INFO("signal %d: %llu link, %llu address, "
                       "%llu route events, %llu overruns so far",
                       report_signal_number, counts.links, counts.addrs, counts.routes,
                       counts.overruns);
        }

        ssize_t received_bytes = nl_recv_or_shutdown_helper(fd, nl_recv_buf, sizeof(nl_recv_buf),
                                                            &wait_signal_mask);
        if (received_bytes < 0) {
            if (errno == EINTR) {
                continue;
            } else if (errno == ENOBUFS) {
                ++counts.overruns;
                PRINT_INFO("the kernel dropped events, this socket overflowed");
                continue;
            }
            PRINT_PERROR(errno, "nl_recv_helper()");
            goto out_close_fd;
        }

        ssize_t len = received_bytes;

        for (const struct nlmsghdr *nl_header = (const struct nlmsghdr *)nl_recv_buf;
             NLMSG_OK(nl_header, len); nl_header = NLMSG_NEXT(nl_header, len)) {
            switch (nl_header->nlmsg_type) {
            case RTM_NEWLINK:
            case RTM_DELLINK:
                print_link_event_helper(nl_header);
                ++counts.links;
                break;
            case RTM_NEWADDR:
            case RTM_DELADDR:
                print_addr_event_helper(nl_header);
                ++counts.addrs;
                break;
            case RTM_NEWROUTE:
            case RTM_DELROUTE:
                print_route_event_helper(nl_header);
                ++counts.routes;
                break;
            default:
                break;
            }
        }
    }

    PRINT_INFO("stopped by signal %d", get_shutdown_signal_helper());
    exit_status = 0;

out_close_fd:
    close(fd);
    return exit_status;
}
