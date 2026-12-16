#ifndef COMMON_LOG_H
#define COMMON_LOG_H

#include <unistd.h>

#define PRINT_EMIT(level, errnum, padding, ...) \
    log_emit(STDERR_FILENO, (level), __FILE__, __LINE__, __func__, (errnum), (padding), __VA_ARGS__)

#define PRINT_RESULT(...) \
    log_emit(STDOUT_FILENO, "INFO", __FILE__, __LINE__, __func__, 0, PRINT_PADDING_ON, __VA_ARGS__)

#define PRINT_QUEUED_INFO(fd, ...) \
    log_emit_queued((fd), "INFO", __FILE__, __LINE__, __func__, 0, PRINT_PADDING_ON, __VA_ARGS__)

#define PRINT_INFO(...) PRINT_EMIT("INFO", 0, PRINT_PADDING_ON, __VA_ARGS__)
#define PRINT_WARN(...) PRINT_EMIT("WARN", 0, PRINT_PADDING_ON, __VA_ARGS__)
#define PRINT_ERR(...) PRINT_EMIT("ERR", 0, PRINT_PADDING_ON, __VA_ARGS__)
#define PRINT_WARN_ERRNO(errnum, ...) PRINT_EMIT("WARN", (errnum), PRINT_PADDING_ON, __VA_ARGS__)
#define PRINT_PERROR(errnum, ...) PRINT_EMIT("ERR", (errnum), PRINT_PADDING_ON, __VA_ARGS__)

#define PRINT_INFO_NO_PADDING(...) PRINT_EMIT("INFO", 0, PRINT_PADDING_OFF, __VA_ARGS__)
#define PRINT_WARN_NO_PADDING(...) PRINT_EMIT("WARN", 0, PRINT_PADDING_OFF, __VA_ARGS__)
#define PRINT_ERR_NO_PADDING(...) PRINT_EMIT("ERR", 0, PRINT_PADDING_OFF, __VA_ARGS__)
#define PRINT_WARN_ERRNO_NO_PADDING(errnum, ...) \
    PRINT_EMIT("WARN", (errnum), PRINT_PADDING_OFF, __VA_ARGS__)
#define PRINT_PERROR_NO_PADDING(errnum, ...) \
    PRINT_EMIT("ERR", (errnum), PRINT_PADDING_OFF, __VA_ARGS__)

enum print_padding {
    PRINT_PADDING_OFF = 0,
    PRINT_PADDING_ON,
};

/*
 * Open the queue before installing a handler or calling fork().
 * Pass mut_fds[1] to the producer and mut_fds[0] to the drain function.
 * Queued logging drops a complete record if it cannot enqueue immediately.
 * Drain in normal execution because writing to the final destination can block.
 */
int log_open_queue(int mut_fds[2]);
int log_drain_queue(int read_fd, int output_fd);

void log_emit_queued(int fd, const char *level, const char *file, int line, const char *func,
                     int errnum, enum print_padding padding, const char *fmt_nullable, ...)
__attribute__((format(printf, 8, 9), cold));
void log_emit(int fd, const char *level, const char *file, int line, const char *func,
              int errnum, enum print_padding padding, const char *fmt_nullable, ...)
__attribute__((format(printf, 8, 9), cold));

#endif /* COMMON_LOG_H */
