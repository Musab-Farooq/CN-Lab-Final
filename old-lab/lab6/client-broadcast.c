#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>

#define PORT 8080
#define BUF  1024

/* receiver thread: only recv and print */
void *recvMsg(void *arg) {
    int fd = *(int *)arg;
    char buffer[BUF];

    while (1) {
        memset(buffer, 0, BUF);
        ssize_t n = recv(fd, buffer, BUF - 1, 0);
        if (n <= 0) {
            printf("\nServer closed the connection.\n");
            exit(0);
        }
        printf("\r%s", buffer);      /* \r overwrites the "You: " prompt */
        printf("You: ");
        fflush(stdout);
    }
    return NULL;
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

    pthread_t thread;
    pthread_create(&thread, NULL, recvMsg, &sockfd);
    pthread_detach(thread);

    /* main thread: only read the keyboard and send */
    char buffer[BUF];
    while (1) {
        printf("You: ");
        fflush(stdout);
        if (fgets(buffer, BUF, stdin) == NULL) break;   /* Ctrl+D quits */
        send(sockfd, buffer, strlen(buffer), 0);
    }

    close(sockfd);
    return 0;
}