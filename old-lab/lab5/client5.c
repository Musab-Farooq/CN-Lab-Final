#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 8080
#define BUF  1024

int main(void) {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) { perror("socket"); exit(1); }

    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_port   = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &servaddr.sin_addr); /* server IP */

    if (connect(sockfd, (struct sockaddr *)&servaddr,
                sizeof(servaddr)) < 0) {
        perror("connect"); exit(1);
    }
    printf("Connected to server.\n");

    char buf[BUF];
    while (1) {
        printf("You: ");
        if (fgets(buf, BUF, stdin) == NULL) break;
        send(sockfd, buf, strlen(buf), 0);

        memset(buf, 0, BUF);
        int n = recv(sockfd, buf, BUF - 1, 0);
        if (n <= 0) { printf("Server disconnected.\n"); break; }
        printf("Server: %s", buf);
        if((buf[0] == 'B' || buf[0] == 'b' || buf[1] == 'y' || buf[1] == 'Y' || buf[2] == 'e' || buf[2] == 'E') && (buf[3] == '\n' && buf[4] == '\0')){
            break;
        }
    }
    close(sockfd);
    return 0;
}
