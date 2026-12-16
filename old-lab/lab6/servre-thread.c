#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>

#define PORT 8080
#define BUF  1024

struct client_info {
    int  fd;
    char ip[INET_ADDRSTRLEN];
    int  port;
};

void *recvMsg(void *arg) {
    struct client_info *client = (struct client_info *)arg;
    char buffer[BUF];

    while (1) {
        memset(buffer, 0, BUF);
        ssize_t n = recv(client->fd, buffer, BUF - 1, 0);
        if (n <= 0) {                      
            printf("Client %s:%d disconnected\n", client->ip, client->port);
            break;
        }
        printf("[%s:%d]: %s", client->ip, client->port, buffer);

        printf("You (to %s:%d): ", client->ip, client->port);
        if (fgets(buffer, BUF, stdin) == NULL) exit(0);
        send(client->fd, buffer, strlen(buffer), 0);
    }

    close(client->fd);
    free(client);
    return NULL;
}

int main(int argc, char* argv[]) {

    for (int i = 0; i < argc; i++) {
        printf("argv[%d]: %s\n", i, argv[i]);
    }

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

        pthread_t thread;
        if (pthread_create(&thread, NULL, recvMsg, client) != 0) {
            perror("pthread_create");
            close(connfd);
            free(client);
            continue;
        }
        pthread_detach(thread);
    }

    close(listenfd);
    return 0;
}