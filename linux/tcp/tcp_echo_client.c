#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "common/log.h"
#include "common/net_util.h"

#define PORT_HELPER 5000
#define BUF_SIZE_HELPER 1024

int main(int argc, char *argv[])
{
    const char *host = (argc > 1) ? argv[1] : "127.0.0.1";
    const char *text_to_send = (argc > 2) ? argv[2] : "hello, socket";

    if (ignore_sigpipe_helper() < 0) {
        PRINT_PERROR(errno, "sigaction(SIGPIPE)");
        return EXIT_FAILURE;
    }

    int fd = tcp_connect_helper(host, PORT_HELPER, NULL);
    if (fd < 0) {
        if (errno == ETIMEDOUT) {
            PRINT_INFO("no answer from %s, TCP gave up establishing the connection", host);
        } else {
            PRINT_PERROR(errno, "tcp_connect_helper()");
        }
        return EXIT_FAILURE;
    }

    int exit_status = EXIT_FAILURE;
    char log_buf[ADDR_TEXT_MAX_HELPER] = { 0 };

    if (format_peer_helper(fd, log_buf, sizeof(log_buf)) < 0) {
        PRINT_PERROR(errno, "format_peer_helper()");
        goto out_close_fd;
    }

    PRINT_INFO("connected to %s", log_buf);

    size_t text_len = strlen(text_to_send);

    if (send_all_or_shutdown_helper(fd, text_to_send, text_len, NULL) < 0) {
        PRINT_PERROR(errno, "send()");
        goto out_close_fd;
    }

    char recv_buf[BUF_SIZE_HELPER];
    size_t expected_total = (text_len < sizeof(recv_buf) - 1) ? text_len : sizeof(recv_buf) - 1;
    if (expected_total < text_len) {
        PRINT_INFO("reading back only %zu of the %zu bytes sent, the buffer holds no more",
                   expected_total, text_len);
    }

    size_t received_total = 0;

    while (received_total < expected_total) {
        size_t chunk_len = expected_total - received_total;
        ssize_t received_bytes = recv_or_shutdown_helper(fd, recv_buf + received_total,
                                                         chunk_len, NULL);
        if (received_bytes < 0) {
            if (errno == ETIMEDOUT) {
                PRINT_INFO("%s stopped answering, TCP gave up on the connection", log_buf);
            } else {
                PRINT_PERROR(errno, "recv()");
            }

            break;
        } else if (received_bytes == 0) {
            break;
        }
        received_total += (size_t)received_bytes;
    }
    recv_buf[received_total] = '\0';

    PRINT_RESULT("received '%s' (%zu bytes) from %s", recv_buf, received_total, log_buf);
    exit_status = 0;

out_close_fd:
    close(fd);
    return exit_status;
}
