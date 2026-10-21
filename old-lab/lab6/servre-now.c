#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>
#include <stdint.h>
#include <errno.h>

#define PORT          8080
#define BUF           4096
#define MAX_CLIENTS   10
#define MIN_CLIENTS   3
#define CHUNK_SIZE    (256 * 1024)   /* 256 KB per chunk */
#define MAX_CHUNKS    256

/* ---- global client table ---- */
typedef struct {
    int   fd;
    int   id;
    char  ip[INET_ADDRSTRLEN];
    int   port;
    int   active;
} client_t;

static client_t  clients[MAX_CLIENTS];
static int       client_count = 0;
static int       next_id      = 1;
static pthread_mutex_t clients_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---- chunk location table ---- */
typedef struct {
    uint32_t chunk_index;
    uint32_t chunk_size;
    int      client_id;
    char     filename[256];
} chunk_record_t;

static chunk_record_t chunk_table[MAX_CHUNKS];
static int            chunk_table_count = 0;
static pthread_mutex_t chunk_table_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---- add a record to the chunk table and print it ---- */
static void chunk_table_add(uint32_t idx, uint32_t size, int client_id,
                            const char *filename) {
    pthread_mutex_lock(&chunk_table_lock);
    if (chunk_table_count < MAX_CHUNKS) {
        chunk_record_t *r = &chunk_table[chunk_table_count++];
        r->chunk_index = idx;
        r->chunk_size  = size;
        r->client_id   = client_id;
        strncpy(r->filename, filename, sizeof(r->filename) - 1);
        r->filename[sizeof(r->filename) - 1] = '\0';
    }

    /* print the full table */
    printf("\n+-------------------------------------------------------+\n");
    printf("|              CHUNK LOCATION TABLE                      |\n");
    printf("+----------+------------+-----------+--------------------+\n");
    printf("| Chunk #  | Size (B)   | Client ID | Filename           |\n");
    printf("+----------+------------+-----------+--------------------+\n");
    for (int i = 0; i < chunk_table_count; i++) {
        printf("| %-8u | %-10u | %-9d | %-18s |\n",
               chunk_table[i].chunk_index,
               chunk_table[i].chunk_size,
               chunk_table[i].client_id,
               chunk_table[i].filename);
    }
    printf("+----------+------------+-----------+--------------------+\n\n");

    pthread_mutex_unlock(&chunk_table_lock);
}

/* ---- clear the chunk table (called before a new distribution) ---- */
static void chunk_table_clear(void) {
    pthread_mutex_lock(&chunk_table_lock);
    chunk_table_count = 0;
    pthread_mutex_unlock(&chunk_table_lock);
}

/* ---- helpers: send / recv exactly n bytes ---- */
static int send_all(int fd, const void *buf, size_t len) {
    const char *p = buf;
    while (len > 0) {
        ssize_t n = send(fd, p, len, 0);
        if (n <= 0) return -1;
        p   += n;
        len -= n;
    }
    return 0;
}

static int recv_all(int fd, void *buf, size_t len) {
    char *p = buf;
    while (len > 0) {
        ssize_t n = recv(fd, p, len, 0);
        if (n <= 0) return -1;
        p   += n;
        len -= n;
    }
    return 0;
}

/* ---- print connected client list ---- */
static void print_client_list(void) {
    printf("\n===== Connected Clients =====\n");
    pthread_mutex_lock(&clients_lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i].active)
            printf("  Client %d  -  %s:%d\n",
                   clients[i].id, clients[i].ip, clients[i].port);
    }
    pthread_mutex_unlock(&clients_lock);
    printf("=============================\n\n");
}

/* ---- send a length-prefixed message ---- */
static int send_msg(int fd, const char *msg) {
    uint32_t len = htonl((uint32_t)strlen(msg));
    if (send_all(fd, &len, 4) < 0) return -1;
    return send_all(fd, msg, strlen(msg));
}

/* ---- receive a length-prefixed message ---- */
static int recv_msg(int fd, char *out, size_t out_sz) {
    uint32_t nlen;
    if (recv_all(fd, &nlen, 4) < 0) return -1;
    uint32_t len = ntohl(nlen);
    if (len >= out_sz) len = (uint32_t)(out_sz - 1);
    if (len > 0 && recv_all(fd, out, len) < 0) return -1;
    out[len] = '\0';
    return (int)len;
}

/* ---- send one chunk to a client ----
   Protocol:  "CHUNK" msg -> chunk_index(4) -> filename_len(4) -> filename
              -> data_len(4) -> data                                       */
static int send_chunk(int fd, uint32_t chunk_idx,
                      const char *orig_name,
                      const void *data, uint32_t data_len) {
    if (send_msg(fd, "CHUNK") < 0) return -1;

    uint32_t net_idx = htonl(chunk_idx);
    if (send_all(fd, &net_idx, 4) < 0) return -1;

    uint32_t name_len = (uint32_t)strlen(orig_name);
    uint32_t net_name_len = htonl(name_len);
    if (send_all(fd, &net_name_len, 4) < 0) return -1;
    if (send_all(fd, orig_name, name_len) < 0) return -1;

    uint32_t net_data_len = htonl(data_len);
    if (send_all(fd, &net_data_len, 4) < 0) return -1;
    if (send_all(fd, data, data_len) < 0) return -1;

    return 0;
}

/* ---- distribute a file among all active clients round-robin ---- */
static void distribute_file(const char *filepath, const char *filename) {
    FILE *fp = fopen(filepath, "rb");
    if (!fp) { perror("fopen distribute"); return; }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    printf("[server] File '%s' size = %ld bytes, chunk size = %d bytes\n",
           filename, file_size, CHUNK_SIZE);

    unsigned char *chunk_buf = malloc(CHUNK_SIZE);
    if (!chunk_buf) { fclose(fp); return; }

    /* snapshot of active clients */
    pthread_mutex_lock(&clients_lock);
    int  active_fds[MAX_CLIENTS];
    int  active_ids[MAX_CLIENTS];
    int  num_active = 0;
    for (int i = 0; i < client_count; i++) {
        if (clients[i].active) {
            active_fds[num_active] = clients[i].fd;
            active_ids[num_active] = clients[i].id;
            num_active++;
        }
    }
    pthread_mutex_unlock(&clients_lock);

    if (num_active < 2) {
        printf("[server] Need at least 2 active clients to distribute.\n");
        free(chunk_buf);
        fclose(fp);
        return;
    }

    /* clear the chunk table for this new distribution */
    chunk_table_clear();

    uint32_t chunk_idx = 0;
    size_t   bytes_read;
    while ((bytes_read = fread(chunk_buf, 1, CHUNK_SIZE, fp)) > 0) {
        int target = chunk_idx % num_active;
        printf("[server] Sending chunk %u (%zu bytes) -> client %d\n",
               chunk_idx, bytes_read, active_ids[target]);
        if (send_chunk(active_fds[target], chunk_idx,
                       filename, chunk_buf, (uint32_t)bytes_read) < 0) {
            printf("[server] Failed to send chunk %u to client %d\n",
                   chunk_idx, active_ids[target]);
        } else {
            /* record in chunk location table and display it */
            chunk_table_add(chunk_idx, (uint32_t)bytes_read,
                            active_ids[target], filename);
        }
        chunk_idx++;
    }

    /* tell every active client that distribution is done */
    for (int i = 0; i < num_active; i++)
        send_msg(active_fds[i], "DONE");

    fclose(fp);
    free(chunk_buf);

    /* delete server copy */
    if (remove(filepath) == 0)
        printf("[server] Deleted local copy of '%s'\n", filename);
    else
        perror("[server] Could not delete local copy");

    printf("[server] Distribution complete: %u chunks across %d clients.\n",
           chunk_idx, num_active);
}

/* ---- per-client thread ---- */
static void *handle_client(void *arg) {
    client_t *me = (client_t *)arg;
    char msg[BUF];

    /* send assigned ID to client */
    snprintf(msg, sizeof(msg), "ID %d", me->id);
    send_msg(me->fd, msg);

    /* command loop */
    while (1) {
        if (recv_msg(me->fd, msg, sizeof(msg)) < 0) break;

        if (strncmp(msg, "UPLOAD", 6) == 0) {
            /* "UPLOAD <filename>" */
            char filename[256];
            if (sscanf(msg + 7, "%255s", filename) != 1) {
                send_msg(me->fd, "ERR bad filename");
                continue;
            }
            send_msg(me->fd, "READY");

            /* receive file size (4 bytes, network order) */
            uint32_t net_size;
            if (recv_all(me->fd, &net_size, 4) < 0) break;
            uint32_t fsize = ntohl(net_size);

            /* receive file data */
            char tmp_path[512];
            snprintf(tmp_path, sizeof(tmp_path), "/tmp/server_%s", filename);
            FILE *fp = fopen(tmp_path, "wb");
            if (!fp) { perror("fopen"); break; }

            uint32_t remaining = fsize;
            unsigned char fbuf[BUF];
            while (remaining > 0) {
                size_t to_read = remaining < BUF ? remaining : BUF;
                if (recv_all(me->fd, fbuf, to_read) < 0) {
                    fclose(fp);
                    goto disc;
                }
                fwrite(fbuf, 1, to_read, fp);
                remaining -= (uint32_t)to_read;
            }
            fclose(fp);
            printf("[server] Received '%s' (%u bytes) from client %d\n",
                   filename, fsize, me->id);

            send_msg(me->fd, "UPLOAD_OK");

            /* distribute to all clients */
            distribute_file(tmp_path, filename);

        } else {
            printf("[client %d]: %s\n", me->id, msg);
        }
    }

disc:
    printf("[server] Client %d (%s:%d) disconnected.\n",
           me->id, me->ip, me->port);

    pthread_mutex_lock(&clients_lock);
    me->active = 0;
    pthread_mutex_unlock(&clients_lock);

    close(me->fd);
    print_client_list();
    return NULL;
}

/* ---- main ---- */
int main(void) {
    setbuf(stdout, NULL);   /* disable buffering so output shows immediately */

    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0) { perror("socket"); exit(1); }

    int opt = 1;
    setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));
    servaddr.sin_family      = AF_INET;
    servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
    servaddr.sin_port        = htons(PORT);

    if (bind(listenfd, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) {
        perror("bind"); exit(1);
    }
    if (listen(listenfd, 10) < 0) { perror("listen"); exit(1); }
    printf("Server listening on port %d ...\n", PORT);
    printf("Waiting for at least %d clients before accepting uploads.\n\n",
           MIN_CLIENTS);

    while (1) {
        struct sockaddr_in cliaddr;
        socklen_t clilen = sizeof(cliaddr);
        int connfd = accept(listenfd, (struct sockaddr *)&cliaddr, &clilen);
        if (connfd < 0) { perror("accept"); continue; }

        pthread_mutex_lock(&clients_lock);
        if (client_count >= MAX_CLIENTS) {
            pthread_mutex_unlock(&clients_lock);
            close(connfd);
            continue;
        }
        client_t *c = &clients[client_count];
        c->fd     = connfd;
        c->id     = next_id++;
        c->port   = ntohs(cliaddr.sin_port);
        c->active = 1;
        inet_ntop(AF_INET, &cliaddr.sin_addr, c->ip, sizeof(c->ip));
        client_count++;
        pthread_mutex_unlock(&clients_lock);

        printf("[server] Client %d connected from %s:%d\n",
               c->id, c->ip, c->port);
        print_client_list();

        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_client, c) != 0) {
            perror("pthread_create");
            close(connfd);
            c->active = 0;
            continue;
        }
        pthread_detach(tid);
    }

    close(listenfd);
    return 0;
}
