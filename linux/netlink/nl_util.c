#define _GNU_SOURCE

#include "netlink/nl_util.h"

#include <errno.h>
#include <limits.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/net_util.h"

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "netlink sequence requires lock-free int");

static atomic_uint gs_seq_counter;

static ssize_t nl_recv_helper(int fd, void *mut_recv_buf, size_t len)
{
    struct sockaddr_nl from = { 0 };
    socklen_t from_len = sizeof(from);

    const int flags = MSG_TRUNC | MSG_DONTWAIT;
    ssize_t received_bytes = recvfrom(fd, mut_recv_buf, len, flags, (struct sockaddr *)&from,
                                      &from_len);
    if (received_bytes < 0) {
        return -1;
    }
    if (from_len != sizeof(from) || from.nl_pid != 0) {
        errno = EBADMSG;
        return -1;
    }
    if ((size_t)received_bytes > len) {
        errno = EMSGSIZE;
        return -1;
    }
    return received_bytes;
}

int nl_open_helper(int protocol)
{
    int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, protocol);
    if (fd < 0) {
        return -1;
    }

    struct sockaddr_nl addr = {
        .nl_family = AF_NETLINK
    };

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        goto out_close_fd;
    }

    return fd;

out_close_fd:
    close_keeping_errno_helper(fd);
    return -1;
}

int nl_join_group_helper(int fd, unsigned int group)
{
    return setsockopt(fd, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP, &group, sizeof(group));
}

int nl_set_rcvbuf_helper(int fd, int bytes)
{
    if (setsockopt(fd, SOL_SOCKET, SO_RCVBUFFORCE, &bytes, sizeof(bytes)) == 0) {
        return 0;
    }
    return setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bytes, sizeof(bytes));
}

int nl_send_helper(int fd, const void *msg, size_t len)
{
    struct sockaddr_nl kernel = {
        .nl_family = AF_NETLINK
    };
    ssize_t sent_bytes;

    for (;;) {
        sent_bytes = sendto(fd, msg, len, MSG_NOSIGNAL, (struct sockaddr *)&kernel, sizeof(kernel));
        if (sent_bytes >= 0) {
            break;
        }
        if (errno != EINTR) {
            return -1;
        }
    }

    if ((size_t)sent_bytes != len) {
        errno = EMSGSIZE;
        return -1;
    }
    return 0;
}

ssize_t nl_recv_or_shutdown_helper(int fd, void *mut_recv_buf, size_t len,
                                   const sigset_t *wait_signal_mask_nullable)
{
    if (fd < 0) {
        errno = EBADF;
        return -1;
    }

    for (;;) {
        if (wait_signal_mask_nullable != NULL) {
            struct pollfd target = { .fd = fd, .events = POLLIN };
            const struct timespec interval = { .tv_nsec = 100000000 };

            if (should_shut_down_helper() != 0) {
                errno = EINTR;
                return -1;
            }

            int status = ppoll(&target, 1, &interval, wait_signal_mask_nullable);
            if (status < 0) {
                return -1;
            }
            if ((target.revents & POLLNVAL) != 0) {
                errno = EBADF;
                return -1;
            }
            if (should_shut_down_helper() != 0) {
                errno = EINTR;
                return -1;
            }
            if (status == 0) {
                continue;
            }
        } else if (wait_ready_or_shutdown_helper(fd, POLLIN, NULL) < 0) {
            return -1;
        }

        ssize_t received_bytes = nl_recv_helper(fd, mut_recv_buf, len);
        if (received_bytes >= 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
            return received_bytes;
        }
    }
}

int nl_add_attr_helper(struct nlmsghdr *mut_nl_header, size_t capacity, unsigned short type,
                       const void *data_nullable, unsigned short len)
{
    if (mut_nl_header->nlmsg_len < NLMSG_HDRLEN || mut_nl_header->nlmsg_len > capacity ||
        mut_nl_header->nlmsg_len > UINT_MAX - (NLMSG_ALIGNTO - 1) ||
        (len > 0 && data_nullable == NULL) || RTA_LENGTH(len) > USHRT_MAX) {
        errno = EINVAL;
        return -1;
    }

    size_t header_space = NLMSG_ALIGN((size_t)mut_nl_header->nlmsg_len);
    size_t needed_size = header_space + RTA_SPACE(len);
    if (needed_size > capacity || needed_size > UINT_MAX) {
        errno = ENOBUFS;
        return -1;
    }

    struct rtattr *attr = (struct rtattr *)((char *)mut_nl_header + header_space);
    unsigned char *payload = RTA_DATA(attr);

    attr->rta_type = type;
    attr->rta_len = (unsigned short)RTA_LENGTH(len);
    if (len > 0) {
        memcpy(payload, data_nullable, len);
    }

    size_t pad_bytes = RTA_SPACE(len) - RTA_LENGTH(len);
    if (pad_bytes > 0) {
        memset(payload + len, 0, pad_bytes);
    }

    mut_nl_header->nlmsg_len = (unsigned int)needed_size;
    return 0;
}

void nl_parse_attrs_helper(struct rtattr **mut_attr_table, unsigned short max,
                           const struct rtattr *attrs, int len)
{
    memset(mut_attr_table, 0, sizeof(*mut_attr_table) * ((size_t)max + 1));

    int remaining = len;

    for (const struct rtattr *attr = attrs; RTA_OK(attr, remaining);
         attr = RTA_NEXT(attr, remaining)) {
        unsigned short type = (unsigned short)(attr->rta_type & NLA_TYPE_MASK);

        if (type <= max && mut_attr_table[type] == NULL) {
            mut_attr_table[type] = (struct rtattr *)attr;
        }
    }
}

const char *nl_attr_string_helper(const struct rtattr *attr_nullable)
{
    if (attr_nullable == NULL) {
        return NULL;
    }

    const char *text = RTA_DATA(attr_nullable);
    return (memchr(text, '\0', RTA_PAYLOAD(attr_nullable)) != NULL) ? text : NULL;
}

const void *nl_attr_addr_helper(const struct rtattr *attr_nullable, int family)
{
    size_t size;
    if (family == AF_INET) {
        size = sizeof(struct in_addr);
    } else if (family == AF_INET6) {
        size = sizeof(struct in6_addr);
    } else {
        return NULL;
    }
    if (attr_nullable == NULL || RTA_PAYLOAD(attr_nullable) != size) {
        return NULL;
    }
    return RTA_DATA(attr_nullable);
}

int nl_check_error_helper(const struct nlmsghdr *nl_header)
{
    if (nl_header->nlmsg_type != NLMSG_ERROR) {
        return 0;
    }

    const struct nlmsgerr *error_msg = NLMSG_DATA(nl_header);

    if (nl_header->nlmsg_len < NLMSG_LENGTH(sizeof(*error_msg))) {
        errno = EBADMSG;
        return -1;
    }
    if (error_msg->error == 0) {
        return 0;
    }

    errno = (error_msg->error < 0 && error_msg->error != INT_MIN) ? -error_msg->error : EBADMSG;
    return -1;
}

int nl_check_done_helper(const struct nlmsghdr *nl_header)
{
    int error_code;

    if (nl_header->nlmsg_len == NLMSG_HDRLEN) {
        return 0;
    }
    if (nl_header->nlmsg_len < NLMSG_LENGTH(sizeof(error_code))) {
        errno = EBADMSG;
        return -1;
    }

    memcpy(&error_code, NLMSG_DATA(nl_header), sizeof(error_code));
    if (error_code == 0) {
        return 0;
    }

    errno = (error_code < 0 && error_code != INT_MIN) ? -error_code : EBADMSG;
    return -1;
}

unsigned int nl_get_next_seq_helper(void)
{
    unsigned int seq;
    do {
        seq = atomic_fetch_add_explicit(&gs_seq_counter, 1, memory_order_relaxed) + 1;
    } while (seq == 0);
    return seq;
}
