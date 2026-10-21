#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <pthread.h>
#include <stdint.h>
#include <libgen.h>

#define PORT       8080
#define BUF        4096

static int my_id = -1;
static char my_dir[256];

static int send_all(int fd, const void *buf, size_t len) {
    const char *p = buf;
    while (len > 0) {
        ssize_t n = send(fd, p, len, 0);
        if (n <= 0) {
            return -1;
        }
        p   += n;
        len -= n;
    }
    return 0;
}

static int recv_all(int fd, void *buf, size_t len) {
    char *p = buf;
    while (len > 0) {
        ssize_t n = recv(fd, p, len, 0);
        if (n <= 0) { 
            return -1;
        }
        p   += n;
        len -= n;
    }
    return 0;
}

static int send_msg(int fd, const char *msg) {
    uint32_t len = htonl((uint32_t)strlen(msg));
    
    if (send_all(fd, &len, 4) < 0) {
        return -1;
    }

    return send_all(fd, msg, strlen(msg));
}

static int recv_msg(int fd, char *out, size_t out_sz) {
    uint32_t nlen;
    
    if (recv_all(fd, &nlen, 4) < 0) {
        return -1;
    }
    
    uint32_t len = ntohl(nlen);
    if (len >= out_sz) {
        len = (uint32_t)(out_sz - 1);
    }

    if (len > 0 && recv_all(fd, out, len) < 0) {
        return -1;
    }
    
    out[len] = '\0';
    
    return (int)len;
}

static int handle_chunk(int fd) {
    uint32_t net_idx;
    if (recv_all(fd, &net_idx, 4) < 0) 
    {
        return -1;
    }
    
    uint32_t chunk_idx = ntohl(net_idx);

    uint32_t net_name_len;
    if (recv_all(fd, &net_name_len, 4) < 0) {
        return -1;
    }
    
    uint32_t name_len = ntohl(net_name_len);

    char filename[256];
    if (name_len >= sizeof(filename)) {
        name_len = sizeof(filename) - 1;
    }
    
    if (recv_all(fd, filename, name_len) < 0) {
        return -1;
    }
    
    filename[name_len] = '\0';

    uint32_t net_data_len;
    if (recv_all(fd, &net_data_len, 4) < 0) {
        return -1;
    }
    
    uint32_t data_len = ntohl(net_data_len);

    unsigned char *data = malloc(data_len);
    if (!data) return -1;
    if (recv_all(fd, data, data_len) < 0) { free(data); return -1; }

    char path[512];
    snprintf(path, sizeof(path), "%s/%s.chunk_%u", my_dir, filename, chunk_idx);

    FILE *fp = fopen(path, "wb");
    if (fp) {
        fwrite(data, 1, data_len, fp);
        fclose(fp);
        printf("\n[client %d] Saved chunk %u (%u bytes) -> %s\n",
               my_id, chunk_idx, data_len, path);
    } else {
        perror("fopen chunk");
    }
    free(data);
    return 0;
}

static void *receiver_thread(void *arg) {
    int fd = *(int *)arg;
    char msg[BUF];

    while (1) {
        if (recv_msg(fd, msg, sizeof(msg)) < 0) {
            printf("\n[client %d] Server disconnected.\n", my_id);
            break;
        }

        if (strcmp(msg, "CHUNK") == 0) {
            if (handle_chunk(fd) < 0) {
                printf("\n[client %d] Error receiving chunk.\n", my_id);
                break;
            }
        } else if (strcmp(msg, "DONE") == 0) {
            printf("\n[client %d] File distribution complete.\n", my_id);
        } else if (strcmp(msg, "READY") == 0) {
        } else if (strcmp(msg, "UPLOAD_OK") == 0) {
            printf("\n[client %d] Server confirmed upload.\n", my_id);
        } else {
            printf("\n[server]: %s\n", msg);
        }
        printf("client %d> ", my_id);
        fflush(stdout);
    }
    return NULL;
}

static void upload_file(int fd, const char *filepath) {
    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        perror("Cannot open file");
        return;
    }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    /* extract just the filename from the path */
    char tmp[256];
    strncpy(tmp, filepath, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    char *fname = basename(tmp);

    /* send UPLOAD command */
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "UPLOAD %s", fname);
    if (send_msg(fd, cmd) < 0) { fclose(fp); return; }

    usleep(100000);

    uint32_t net_size = htonl((uint32_t)file_size);
    if (send_all(fd, &net_size, 4) < 0) { fclose(fp); return; }

    unsigned char fbuf[BUF];
    size_t bytes_read;
    long total = 0;
    while ((bytes_read = fread(fbuf, 1, BUF, fp)) > 0) {
        if (send_all(fd, fbuf, bytes_read) < 0) break;
        total += (long)bytes_read;
    }
    fclose(fp);
    printf("[client %d] Uploaded '%s' (%ld bytes)\n", my_id, fname, total);
}

int main(void) {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) { perror("socket"); exit(1); }

    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_port   = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &servaddr.sin_addr);

    if (connect(sockfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) {
        perror("connect"); exit(1);
    }
    printf("Connected to server.\n");

    char msg[BUF];
    if (recv_msg(sockfd, msg, sizeof(msg)) < 0) {
        printf("Failed to receive ID.\n");
        close(sockfd);
        return 1;
    }
    sscanf(msg, "ID %d", &my_id);
    printf("Assigned client ID: %d\n", my_id);

    const char *home = getenv("HOME");
    if (!home) home = "/tmp";
    snprintf(my_dir, sizeof(my_dir), "%s/client_%d", home, my_id);
    mkdir(my_dir, 0755);
    printf("Chunk storage directory: %s\n\n", my_dir);

    pthread_t rtid;
    pthread_create(&rtid, NULL, receiver_thread, &sockfd);
    pthread_detach(rtid);

    char line[512];
    while (1) {
        printf("client %d> ", my_id);
        fflush(stdout);
        if (fgets(line, sizeof(line), stdin) == NULL) break;

        line[strcspn(line, "\n")] = '\0';

        if (strncmp(line, "upload ", 7) == 0) {
            upload_file(sockfd, line + 7);
        } else if (strcmp(line, "quit") == 0) {
            break;
        } else if (strlen(line) > 0) {
            printf("Commands:  upload <filepath>  |  quit\n");
        }
    }

    close(sockfd);
    printf("Disconnected.\n");
    return 0;
}
