#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>

#define PORT 8080
#define BUF  1024

struct client_info{
    int  fd;
    char ip[INET_ADDRSTRLEN];
    int  port;
};

static struct client_info **clients = NULL;
static int client_count = 0;
static int client_cap = 0;
static pthread_mutex_t clients_lock = PTHREAD_MUTEX_INITIALIZER;

static int add_client(struct client_info *c) {
    pthread_mutex_lock(&clients_lock);
    if (client_count == client_cap) {
        int newcap = client_cap ? client_cap * 2 : 4;
        struct client_info **tmp = realloc(clients, newcap * sizeof(*clients));
        if (!tmp) {
            pthread_mutex_unlock(&clients_lock);
            return -1;
        }
        clients = tmp;
        client_cap = newcap;
    }
    clients[client_count++] = c;
    pthread_mutex_unlock(&clients_lock);
    return 0;
}

static void remove_client(struct client_info *c) {
    pthread_mutex_lock(&clients_lock);
    for (int i = 0; i < client_count; i++) {
        if (clients[i] == c) {
            clients[i] = clients[--client_count];
            break;
        }
    }
    pthread_mutex_unlock(&clients_lock);
}

static void broadcast(struct client_info *sender, const char *msg) {
    char out[BUF + 64];
    snprintf(out, sizeof(out), "[%s:%d]: %s", sender->ip, sender->port, msg);

    pthread_mutex_lock(&clients_lock);
    for (int i = 0; i < client_count; i++)
        if (clients[i] != sender)
            send(clients[i]->fd, out, strlen(out), 0);
    pthread_mutex_unlock(&clients_lock);
}


void *recvMsg(void *arg) {
    struct client_info *client = (struct client_info *)arg;

    char buffer[BUF];
    char message[BUF];
    int msg_len = 0;

    while (1) {
        memset(buffer, 0, BUF);

        ssize_t n = recv(client->fd, buffer, BUF, 0);

        if (n <= 0) {
            printf("Client %s:%d disconnected\n",
                   client->ip, client->port);
            break;
        }

        // Process complete newline-separated messages
        for (ssize_t i = 0; i < n; i++) {
            if (buffer[i] == '\n') {
                message[msg_len] = '\0';

                printf("[%s:%d]: %s\n",
                       client->ip, client->port, message);

                // Preserve newline for other clients
                message[msg_len] = '\n';
                message[msg_len + 1] = '\0';

                broadcast(client, message);

                msg_len = 0;
            }
            else if (msg_len < BUF - 2) {
                message[msg_len++] = buffer[i];
            }
        }
    }

    remove_client(client);
    close(client->fd);
    free(client);

    return NULL;
}


int main(void) {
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
    printf("Server listening on port %d...\n", PORT);

    while (1) {
        struct sockaddr_in cliaddr;
        socklen_t clilen = sizeof(cliaddr);
        int connfd = accept(listenfd, (struct sockaddr *)&cliaddr, &clilen);
        if (connfd < 0) { perror("accept"); continue; }

        struct client_info *client = malloc(sizeof(*client));
        if (!client) { close(connfd); continue; }
        client->fd = connfd;
        client->port = ntohs(cliaddr.sin_port);
        inet_ntop(AF_INET, &cliaddr.sin_addr, client->ip, sizeof(client->ip));

        printf("Client connected from %s:%d\n", client->ip, client->port);

        if (add_client(client) < 0) {
            close(connfd);
            free(client);
            continue;
        }

        pthread_t thread;
        if (pthread_create(&thread, NULL, recvMsg, client) != 0) {
            perror("pthread_create");
            remove_client(client);
            close(connfd);
            free(client);
            continue;
        }
        pthread_detach(thread);
    }

    close(listenfd);
    return 0;
}