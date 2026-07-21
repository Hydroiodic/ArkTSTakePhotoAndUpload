#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define LISTEN_PORT 8888
#define REQUEST_LIMIT 8192
#define LOCK_PATH "/data/take_photo.lock"
#define LOG_PATH "/data/photo_server.log"
#define CAMERA_DIR "/mnt/data/100/media_fuse/Photo/相机"
#define UINPUT_PATH "/bin/uinput"

static pid_t g_active_pid = -1;
static int g_active_lock_fd = -1;

static void append_log(const char *message)
{
    int fd = open(LOG_PATH, O_CREAT | O_WRONLY | O_APPEND, 0644);
    if (fd < 0) {
        return;
    }

    (void)write(fd, message, strlen(message));
    (void)write(fd, "\n", 1);
    close(fd);
}

static void append_errno_log(const char *prefix, const char *detail, int errnum)
{
    char message[512];
    snprintf(message, sizeof(message), "%s %s: %s", prefix, detail, strerror(errnum));
    append_log(message);
}

static void close_active_lock(void)
{
    if (g_active_lock_fd >= 0) {
        close(g_active_lock_fd);
        g_active_lock_fd = -1;
    }
}

static void reap_active_child(void)
{
    if (g_active_pid <= 0) {
        return;
    }

    int status = 0;
    pid_t ret;
    do {
        ret = waitpid(g_active_pid, &status, WNOHANG);
    } while (ret < 0 && errno == EINTR);

    if (ret == g_active_pid) {
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            append_log("take photo worker exited successfully");
        } else if (WIFEXITED(status)) {
            char message[128];
            snprintf(message, sizeof(message), "take photo worker exited with status %d",
                WEXITSTATUS(status));
            append_log(message);
        } else if (WIFSIGNALED(status)) {
            char message[128];
            snprintf(message, sizeof(message), "take photo worker killed by signal %d",
                WTERMSIG(status));
            append_log(message);
        }
        g_active_pid = -1;
        close_active_lock();
    } else if (ret < 0 && errno == ECHILD) {
        g_active_pid = -1;
        close_active_lock();
    }
}

static void redirect_stdio_to_null(void)
{
    int fd = open("/dev/null", O_RDWR);
    if (fd < 0) {
        return;
    }

    dup2(fd, STDIN_FILENO);
    dup2(fd, STDOUT_FILENO);
    dup2(fd, STDERR_FILENO);

    if (fd > STDERR_FILENO) {
        close(fd);
    }
}

static void close_exec_fds(void)
{
    long max_fd = sysconf(_SC_OPEN_MAX);
    if (max_fd < 0 || max_fd > 1024) {
        max_fd = 1024;
    }

    for (int fd = STDERR_FILENO + 1; fd < max_fd; ++fd) {
        close(fd);
    }
}

static void append_command_log(const char *prefix, char *const argv[])
{
    char message[512];
    int used = snprintf(message, sizeof(message), "%s", prefix);
    if (used < 0) {
        return;
    }

    for (size_t i = 0; argv[i] != NULL && (size_t)used < sizeof(message); ++i) {
        int n = snprintf(message + used, sizeof(message) - (size_t)used, " %s", argv[i]);
        if (n < 0) {
            break;
        }
        if ((size_t)n >= sizeof(message) - (size_t)used) {
            used = (int)sizeof(message) - 1;
            break;
        }
        used += n;
    }

    append_log(message);
}

static void remove_camera_files(void)
{
    DIR *dir = opendir(CAMERA_DIR);
    if (dir == NULL) {
        append_errno_log("opendir failed for", CAMERA_DIR, errno);
        return;
    }

    int seen = 0;
    int deleted = 0;
    int skipped = 0;
    int failed = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        ++seen;

        char path[512];
        int path_len = snprintf(path, sizeof(path), "%s/%s", CAMERA_DIR, entry->d_name);
        if (path_len <= 0 || (size_t)path_len >= sizeof(path)) {
            append_log("camera file path too long");
            ++failed;
            continue;
        }

        struct stat st;
        if (lstat(path, &st) < 0) {
            append_errno_log("lstat failed for", path, errno);
            ++failed;
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            ++skipped;
            continue;
        }

        if (unlink(path) < 0) {
            append_errno_log("unlink failed for", path, errno);
            ++failed;
        } else {
            ++deleted;
        }
    }

    closedir(dir);

    char message[160];
    snprintf(message, sizeof(message), "camera cleanup seen=%d deleted=%d skipped=%d failed=%d",
        seen, deleted, skipped, failed);
    append_log(message);
}

static int wait_for_child(pid_t pid, const char *name)
{
    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);

    if (waited < 0) {
        append_errno_log("waitpid failed for", name, errno);
        return -1;
    }

    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        return 0;
    }

    char message[256];
    if (WIFEXITED(status)) {
        snprintf(message, sizeof(message), "%s exited with status %d", name, WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        snprintf(message, sizeof(message), "%s killed by signal %d", name, WTERMSIG(status));
    } else {
        snprintf(message, sizeof(message), "%s ended unexpectedly", name);
    }
    append_log(message);
    return -1;
}

static int run_command(char *const argv[])
{
    append_command_log("running command:", argv);

    pid_t pid = fork();
    if (pid < 0) {
        append_errno_log("fork failed for", argv[0], errno);
        return -1;
    }

    if (pid == 0) {
        redirect_stdio_to_null();
        close_exec_fds();
        execv(argv[0], argv);
        append_errno_log("execv failed for", argv[0], errno);
        _exit(127);
    }

    int result = wait_for_child(pid, argv[0]);
    append_command_log(result == 0 ? "command ok:" : "command failed:", argv);
    return result;
}

static int run_uinput_touch(const char *x, const char *y)
{
    char *const argv[] = {
        (char *)UINPUT_PATH,
        (char *)"-T",
        (char *)"-c",
        (char *)x,
        (char *)y,
        NULL,
    };
    return run_command(argv);
}

static int run_uinput_key(const char *key)
{
    char *const argv[] = {
        (char *)UINPUT_PATH,
        (char *)"-K",
        (char *)"-d",
        (char *)key,
        (char *)"-u",
        (char *)key,
        NULL,
    };
    return run_command(argv);
}

static int run_take_photo_sequence(void)
{
    int result = 0;

    append_log("take photo sequence started");
    remove_camera_files();

    if (run_uinput_touch("155", "400") < 0) {
        result = -1;
    }
    sleep(1);

    if (run_uinput_touch("1075", "2420") < 0) {
        result = -1;
    }
    sleep(8);

    if (run_uinput_key("17") < 0) {
        result = -1;
    }
    sleep(1);

    if (run_uinput_touch("1075", "2420") < 0) {
        result = -1;
    }
    sleep(1);

    if (run_uinput_touch("425", "2650") < 0) {
        result = -1;
    }

    append_log(result == 0 ? "take photo sequence completed" : "take photo sequence failed");
    return result;
}

static int start_take_photo(char *error_buf, size_t error_buf_size)
{
    reap_active_child();

    int lock_fd = open(LOCK_PATH, O_CREAT | O_RDWR, 0600);
    if (lock_fd < 0) {
        snprintf(error_buf, error_buf_size, "open lock failed: %s", strerror(errno));
        return -1;
    }

    if (flock(lock_fd, LOCK_EX | LOCK_NB) < 0) {
        int saved_errno = errno;
        close(lock_fd);
        if (saved_errno == EWOULDBLOCK || saved_errno == EAGAIN) {
            return 1;
        }
        snprintf(error_buf, error_buf_size, "lock failed: %s", strerror(saved_errno));
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        snprintf(error_buf, error_buf_size, "fork failed: %s", strerror(errno));
        close(lock_fd);
        return -1;
    }

    if (pid == 0) {
        (void)setsid();
        redirect_stdio_to_null();
        _exit(run_take_photo_sequence() == 0 ? 0 : 1);
    }

    g_active_pid = pid;
    g_active_lock_fd = lock_fd;
    return 0;
}

static ssize_t send_all(int fd, const char *buf, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        ssize_t ret = send(fd, buf + sent, len - sent, 0);
        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (ret == 0) {
            return -1;
        }
        sent += (size_t)ret;
    }
    return (ssize_t)sent;
}

static void send_response(int client_fd, int status, const char *reason, const char *body)
{
    char header[512];
    size_t body_len = strlen(body);
    int header_len = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: text/plain\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, reason, body_len);

    if (header_len <= 0 || (size_t)header_len >= sizeof(header)) {
        return;
    }

    (void)send_all(client_fd, header, (size_t)header_len);
    (void)send_all(client_fd, body, body_len);
}

static int has_complete_headers(const char *buf, size_t len)
{
    if (len >= 4) {
        for (size_t i = 0; i + 3 < len; ++i) {
            if (buf[i] == '\r' && buf[i + 1] == '\n' &&
                buf[i + 2] == '\r' && buf[i + 3] == '\n') {
                return 1;
            }
        }
    }

    if (len >= 2) {
        for (size_t i = 0; i + 1 < len; ++i) {
            if (buf[i] == '\n' && buf[i + 1] == '\n') {
                return 1;
            }
        }
    }

    return 0;
}

static int read_http_request(int client_fd, char *buf, size_t buf_size)
{
    size_t used = 0;

    while (used + 1 < buf_size) {
        ssize_t nread = recv(client_fd, buf + used, buf_size - used - 1, 0);
        if (nread < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (nread == 0) {
            break;
        }

        used += (size_t)nread;
        buf[used] = '\0';

        if (has_complete_headers(buf, used)) {
            return (int)used;
        }
    }

    buf[used] = '\0';
    return has_complete_headers(buf, used) ? (int)used : -1;
}

static int copy_token(char *dst, size_t dst_size, const char *begin, const char *end)
{
    size_t len = (size_t)(end - begin);
    if (len == 0 || len >= dst_size) {
        return -1;
    }

    memcpy(dst, begin, len);
    dst[len] = '\0';
    return 0;
}

static int parse_request_line(const char *buf, char *method, size_t method_size,
    char *target, size_t target_size, char *version, size_t version_size)
{
    const char *line_end = strchr(buf, '\n');
    if (line_end == NULL) {
        return -1;
    }

    const char *line_stop = line_end;
    if (line_stop > buf && line_stop[-1] == '\r') {
        --line_stop;
    }

    const char *method_end = memchr(buf, ' ', (size_t)(line_stop - buf));
    if (method_end == NULL) {
        return -1;
    }

    const char *target_begin = method_end + 1;
    const char *target_end = memchr(target_begin, ' ', (size_t)(line_stop - target_begin));
    if (target_end == NULL) {
        return -1;
    }

    const char *version_begin = target_end + 1;
    if (version_begin >= line_stop) {
        return -1;
    }

    if (copy_token(method, method_size, buf, method_end) < 0 ||
        copy_token(target, target_size, target_begin, target_end) < 0 ||
        copy_token(version, version_size, version_begin, line_stop) < 0) {
        return -1;
    }

    return 0;
}

static void handle_client(int client_fd)
{
    char request[REQUEST_LIMIT + 1];
    char method[16];
    char target[256];
    char version[32];

    struct timeval timeout;
    timeout.tv_sec = 5;
    timeout.tv_usec = 0;
    (void)setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    if (read_http_request(client_fd, request, sizeof(request)) < 0) {
        send_response(client_fd, 400, "Bad Request", "bad request\n");
        return;
    }

    if (parse_request_line(request, method, sizeof(method), target, sizeof(target),
        version, sizeof(version)) < 0) {
        send_response(client_fd, 400, "Bad Request", "bad request\n");
        return;
    }

    if (strncmp(version, "HTTP/", 5) != 0) {
        send_response(client_fd, 400, "Bad Request", "bad request\n");
        return;
    }

    if (strcmp(method, "GET") != 0) {
        send_response(client_fd, 405, "Method Not Allowed", "method not allowed\n");
        return;
    }

    if (strcmp(target, "/trigger") != 0) {
        send_response(client_fd, 404, "Not Found", "not found\n");
        return;
    }

    char error_buf[256] = {0};
    int result = start_take_photo(error_buf, sizeof(error_buf));
    if (result == 1) {
        send_response(client_fd, 400, "Bad Request", "take photo sequence already running\n");
    } else if (result < 0) {
        char body[320];
        snprintf(body, sizeof(body), "failed to start take photo sequence: %s\n", error_buf);
        send_response(client_fd, 500, "Internal Server Error", body);
    } else {
        send_response(client_fd, 200, "OK", "triggered\n");
    }
}

static int create_listen_socket(void)
{
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        return -1;
    }

    int reuse = 1;
    (void)setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(LISTEN_PORT);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(listen_fd);
        return -1;
    }

    if (listen(listen_fd, 16) < 0) {
        close(listen_fd);
        return -1;
    }

    return listen_fd;
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);

    int listen_fd = create_listen_socket();
    if (listen_fd < 0) {
        fprintf(stderr, "failed to listen on port %d: %s\n", LISTEN_PORT, strerror(errno));
        return EXIT_FAILURE;
    }

    printf("listening on port %d\n", LISTEN_PORT);
    fflush(stdout);

    for (;;) {
        reap_active_child();

        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "accept failed: %s\n", strerror(errno));
            continue;
        }

        handle_client(client_fd);
        close(client_fd);
    }
}
