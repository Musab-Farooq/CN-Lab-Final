
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>

#define PORT 8080
#define BUF  1024

int main(void) {
    // Create TCP socket
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);

    if (sockfd < 0) {
        perror("socket");
        exit(1);
    }

    // Configure server address
    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));

    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(PORT);

    inet_pton(AF_INET, "127.0.0.1", &servaddr.sin_addr);

    // Connect to server
    if (connect(sockfd, (struct sockaddr *)&servaddr,
                sizeof(servaddr)) < 0) {
        perror("connect");
        exit(1);
    }

    printf("Connected to server.\n");

    // Send 100 numbered messages
    char buffer[BUF];

    for (int i = 1; i <= 100; i++) {

        snprintf(buffer, BUF, "Message %d\n", i);

        int len = strlen(buffer);
        int total = 0;

        // Ensure the complete message is sent
        while (total < len) {
            int n = send(sockfd, buffer + total,
                         len - total, 0);

            if (n <= 0) {
                perror("send");
                close(sockfd);
                return 1;
            }

            total += n;
        }

        printf("Sent: Message %d\n", i);
    }

    printf("\nAll 100 messages sent.\n");

    // Finish sending and close connection
    shutdown(sockfd, SHUT_WR);
    close(sockfd);

    return 0;
}
