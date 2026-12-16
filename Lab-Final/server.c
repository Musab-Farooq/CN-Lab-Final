#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define STUDENT_ID "528553"
#define REQ_BUF_SIZE 32768
#define FILE_BUF_SIZE 16384
#define PATH_BUF_SIZE 4096

struct client_info {
    int fd;
    char ip[INET_ADDRSTRLEN];
    int port;
    const char *doc_root;
};

static int send_all(int fd, const void *buf, size_t len) {
    const char *ptr = (const char *)buf;
    size_t sent = 0;

    while (sent < len) {
        ssize_t n = send(fd, ptr + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

static const char *get_content_type(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *filename = slash ? slash + 1 : path;
    const char *ext = strrchr(filename, '.');

    if (!ext) {
        return "application/octet-stream";
    }
    if (strcmp(ext, ".html") == 0) {
        return "text/html";
    }
    if (strcmp(ext, ".txt") == 0) {
        return "text/plain";
    }
    return "application/octet-stream";
}

static int send_headers(int fd, const char *status, const char *content_type, size_t content_length) {
    char header[1024];
    int len = snprintf(header, sizeof(header),
                       "HTTP/1.1 %s\r\n"
                       "Content-Type: %s\r\n"
                       "Content-Length: %zu\r\n"
                       "Connection: close\r\n"
                       "X-Student-ID: %s\r\n"
                       "\r\n",
                       status, content_type, content_length, STUDENT_ID);
    if (len < 0 || (size_t)len >= sizeof(header)) {
        return -1;
    }
    return send_all(fd, header, (size_t)len);
}

static void send_error_response(int fd, const char *status, const char *message) {
    char body[512];
    int body_len = snprintf(body, sizeof(body),
                            "<!DOCTYPE html>\n"
                            "<html><head><title>%s</title></head>"
                            "<body><h1>%s</h1><p>%s</p></body></html>\n",
                            status, status, message);
    if (body_len < 0 || (size_t)body_len >= sizeof(body)) {
        return;
    }
    if (send_headers(fd, status, "text/html", (size_t)body_len) == 0) {
        send_all(fd, body, (size_t)body_len);
    }
}

static int recv_http_request(int fd, char *buf, size_t buf_size) {
    size_t total = 0;

    while (total < buf_size - 1) {
        ssize_t n = recv(fd, buf + total, buf_size - 1 - total, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return (total == 0) ? 0 : -2;
        }
        total += (size_t)n;
        buf[total] = '\0';

        if (strstr(buf, "\r\n\r\n") != NULL) {
            return 1;
        }
    }
    return -2;
}

static void serve_static_file(int client_fd, const char *fs_path) {
    struct stat st;
    if (stat(fs_path, &st) < 0 || !S_ISREG(st.st_mode)) {
        send_error_response(client_fd, "404 Not Found", "The requested file was not found.");
        return;
    }

    int file_fd = open(fs_path, O_RDONLY);
    if (file_fd < 0) {
        send_error_response(client_fd, "404 Not Found", "The requested file could not be opened.");
        return;
    }

    const char *content_type = get_content_type(fs_path);
    if (send_headers(client_fd, "200 OK", content_type, (size_t)st.st_size) == 0) {
        char file_buf[FILE_BUF_SIZE];
        ssize_t r;
        while ((r = read(file_fd, file_buf, sizeof(file_buf))) > 0) {
            if (send_all(client_fd, file_buf, (size_t)r) < 0) {
                break;
            }
        }
    }

    close(file_fd);
}

static void *handle_client(void *arg) {
    struct client_info *client = (struct client_info *)arg;
    char req_buf[REQ_BUF_SIZE];

    int status = recv_http_request(client->fd, req_buf, sizeof(req_buf));
    if (status == 0 || status == -1) {
        close(client->fd);
        free(client);
        return NULL;
    }
    if (status == -2) {
        send_error_response(client->fd, "400 Bad Request", "incomplete HTTP request.");
        close(client->fd);
        free(client);
        return NULL;
    }

    char *line_end = strstr(req_buf, "\r\n");
    if (!line_end) {
        send_error_response(client->fd, "400 Bad Request", "Missing CRLF in request line.");
        close(client->fd);
        free(client);
        return NULL;
    }

    size_t line_len = (size_t)(line_end - req_buf);
    char request_line[2048];
    if (line_len >= sizeof(request_line)) {
        send_error_response(client->fd, "400 Bad Request", "Request line too long.");
        close(client->fd);
        free(client);
        return NULL;
    }
    memcpy(request_line, req_buf, line_len);
    request_line[line_len] = '\0';

    printf("%s:%d %s\n", client->ip, client->port, request_line);
    fflush(stdout);

    char parse_buf[2048];
    memcpy(parse_buf, request_line, line_len + 1);
    char *saveptr = NULL;
    char *method = strtok_r(parse_buf, " \t", &saveptr);
    char *path = strtok_r(NULL, " \t", &saveptr);
    char *version = strtok_r(NULL, " \t", &saveptr);
    char *extra = strtok_r(NULL, " \t", &saveptr);

    if (!method || !path || !version || extra != NULL || strncmp(version, "HTTP/", 5) != 0) {
        send_error_response(client->fd, "400 Bad Request", "Invalid HTTP request line.");
        close(client->fd);
        free(client);
        return NULL;
    }

    if (strcmp(method, "GET") != 0) {
        send_error_response(client->fd, "501 Not Implemented", "Only GET requests are supported.");
        close(client->fd);
        free(client);
        return NULL;
    }

    char *query = strchr(path, '?');
    if (query) {
        *query = '\0';
    }

    if (strcmp(path, "/") == 0) {
        path = "/one.html";
    }

    if (path[0] != '/' || strstr(path, "..") != NULL) {
        send_error_response(client->fd, "400 Bad Request", "Invalid request path.");
        close(client->fd);
        free(client);
        return NULL;
    }

    char fs_path[PATH_BUF_SIZE];
    int path_len;
    if (strcmp(client->doc_root, "/") == 0) {
        path_len = snprintf(fs_path, sizeof(fs_path), "%s", path);
    } else {
        path_len = snprintf(fs_path, sizeof(fs_path), "%s%s", client->doc_root, path);
    }

    if (path_len < 0 || (size_t)path_len >= sizeof(fs_path)) {
        send_error_response(client->fd, "404 Not Found", "Requested path is too long.");
    } else {
        serve_static_file(client->fd, fs_path);
    }

    close(client->fd);
    free(client);
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <port> <document_root>\n", argv[0]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);

    char *endptr = NULL;
    long port = strtol(argv[1], &endptr, 10);
    if (*argv[1] == '\0' || *endptr != '\0' || port < 1 || port > 65535) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    char doc_root[PATH_BUF_SIZE];
    snprintf(doc_root, sizeof(doc_root), "%s", argv[2]);
    size_t root_len = strlen(doc_root);
    while (root_len > 1 && doc_root[root_len - 1] == '/') {
        doc_root[--root_len] = '\0';
    }

    struct stat root_st;
    if (stat(doc_root, &root_st) < 0 || !S_ISDIR(root_st.st_mode)) {
        fprintf(stderr, "Document root is not a valid directory: %s\n", doc_root);
        return EXIT_FAILURE;
    }

    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int opt = 1;
    if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(listenfd);
        return EXIT_FAILURE;
    }

    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
    servaddr.sin_port = htons((uint16_t)port);

    if (bind(listenfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) {
        perror("bind");
        close(listenfd);
        return EXIT_FAILURE;
    }

    if (listen(listenfd, 128) < 0) {
        perror("listen");
        close(listenfd);
        return EXIT_FAILURE;
    }

    printf("HTTP server listening on port %ld (root: %s)...\n", port, doc_root);
    fflush(stdout);

    while (1) {
        struct sockaddr_in cliaddr;
        socklen_t clilen = sizeof(cliaddr);
        int connfd = accept(listenfd, (struct sockaddr *)&cliaddr, &clilen);
        if (connfd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            continue;
        }

        struct client_info *client = malloc(sizeof(*client));
        if (!client) {
            close(connfd);
            continue;
        }

        client->fd = connfd;
        client->port = ntohs(cliaddr.sin_port);
        client->doc_root = doc_root;
        inet_ntop(AF_INET, &cliaddr.sin_addr, client->ip, sizeof(client->ip));

        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_client, client) != 0) {
            perror("pthread_create");
            close(connfd);
            free(client);
            continue;
        }
        pthread_detach(tid);
    }

    close(listenfd);
    return EXIT_SUCCESS;
}
