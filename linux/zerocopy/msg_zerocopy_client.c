#define _DEFAULT_SOURCE

#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <linux/errqueue.h>

#include "common/log.h"
#include "common/net_util.h"

#define PORT_HELPER 5002
#define CHUNK_SIZE_HELPER (256 * 1024)
#define CHUNK_COUNT_HELPER 16

union zc_control {
    char raw[CMSG_SPACE(sizeof(struct sock_extended_err) + sizeof(struct sockaddr_in))];
    struct cmsghdr align;
};

struct zc_stats {
    unsigned int completed;
    unsigned int copied;
};

static int drain_completions_helper(int fd, struct zc_stats *mut_stats, int should_wait,
                                    const sigset_t *wait_signal_mask_nullable)
{
    if (should_wait != 0 &&
        wait_ready_or_shutdown_helper(fd, POLLERR, wait_signal_mask_nullable) < 0) {
        return -1;
    }

    union zc_control control;
    struct msghdr msg = {
        .msg_control = control.raw,
        .msg_controllen = sizeof(control.raw)
    };

    for (;;) {
        if (recvmsg(fd, &msg, MSG_ERRQUEUE) >= 0) {
            break;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        } else if (errno != EINTR) {
            return -1;
        }
    }

    const struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    if ((msg.msg_flags & MSG_CTRUNC) != 0 || cmsg == NULL ||
        cmsg->cmsg_len < CMSG_LEN(sizeof(struct sock_extended_err)) ||
        cmsg->cmsg_len > msg.msg_controllen || cmsg->cmsg_level != IPPROTO_IP ||
        cmsg->cmsg_type != IP_RECVERR) {
        errno = EPROTO;
        return -1;
    }

    struct sock_extended_err sock_err;

    memcpy(&sock_err, CMSG_DATA(cmsg), sizeof(sock_err));
    if (sock_err.ee_errno != 0 || sock_err.ee_origin != SO_EE_ORIGIN_ZEROCOPY) {
        errno = EPROTO;
        return -1;
    }

    unsigned int copied_range = sock_err.ee_data - sock_err.ee_info + 1;

    mut_stats->completed += copied_range;
    if ((sock_err.ee_code & SO_EE_CODE_ZEROCOPY_COPIED) != 0) {
        mut_stats->copied += copied_range;
    }
    return 1;
}

int main(int argc, char *argv[])
{
    const char *host = (argc > 1) ? argv[1] : "127.0.0.1";

    char *send_buf = malloc(CHUNK_SIZE_HELPER);
    if (send_buf == NULL) {
        PRINT_PERROR(errno, "malloc()");
        return EXIT_FAILURE;
    }
    memset(send_buf, 'z', CHUNK_SIZE_HELPER);

    int exit_status = EXIT_FAILURE;

    int fd = tcp_connect_helper(host, PORT_HELPER, NULL);
    if (fd < 0) {
        PRINT_PERROR(errno, "tcp_connect_helper()");
        goto out_free_send_buf;
    }

    char log_buf[ADDR_TEXT_MAX_HELPER] = { 0 };

    if (format_peer_helper(fd, log_buf, sizeof(log_buf)) < 0) {
        PRINT_PERROR(errno, "format_peer_helper()");
        goto out_close_fd;
    }

    PRINT_INFO("connected to %s", log_buf);

    int is_zerocopy_enabled = 1;

    if (setsockopt(fd, SOL_SOCKET, SO_ZEROCOPY, &is_zerocopy_enabled,
                   sizeof(is_zerocopy_enabled)) < 0) {
        PRINT_PERROR(errno, "setsockopt(SO_ZEROCOPY)");
        goto out_close_fd;
    }

    struct zc_stats stats = { 0 };
    unsigned long long sent = 0;
    unsigned int pending = 0;
    int has_failed = 0;

    for (int i = 0; i < CHUNK_COUNT_HELPER && has_failed == 0; ++i) {
        size_t offset = 0;

        while (offset < CHUNK_SIZE_HELPER) {
            if (wait_ready_or_shutdown_helper(fd, POLLOUT, NULL) < 0) {
                PRINT_PERROR(errno, "wait_ready_or_shutdown_helper()");
                has_failed = 1;
                break;
            }

            ssize_t sent_bytes = send(fd, send_buf + offset, CHUNK_SIZE_HELPER - offset,
                                      MSG_ZEROCOPY | MSG_NOSIGNAL);
            if (sent_bytes < 0) {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                    continue;
                }
                PRINT_PERROR(errno, "send()");
                has_failed = 1;
                break;
            }
            if (sent_bytes == 0) {
                PRINT_ERR("send() made no progress");
                has_failed = 1;
                break;
            }
            offset += (size_t)sent_bytes;
            ++pending;
        }
        sent += offset;

        if (drain_completions_helper(fd, &stats, 0, NULL) < 0) {
            PRINT_PERROR(errno, "recvmsg(MSG_ERRQUEUE)");
            has_failed = 1;
        }
    }

    while (stats.completed < pending) {
        int drain_status = drain_completions_helper(fd, &stats, 1, NULL);
        if (drain_status < 0) {
            PRINT_PERROR(errno, "recvmsg(MSG_ERRQUEUE)");
            has_failed = 1;
            break;
        } else if (drain_status == 0) {
            PRINT_ERR("%u notifications missing", pending - stats.completed);
            has_failed = 1;
            break;
        }
    }

    PRINT_RESULT("sent %llu bytes to %s in %u zero-copy send() calls", sent, log_buf, pending);
    PRINT_RESULT("%u notifications, %u ranges the kernel copied", stats.completed,
                 stats.copied);
    exit_status = (has_failed != 0) ? EXIT_FAILURE : 0;

out_close_fd:
    close(fd);
out_free_send_buf:
    free(send_buf);
    send_buf = NULL;
    return exit_status;
}
