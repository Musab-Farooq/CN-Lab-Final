#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 8080
#define BUF  1024

int main(void) {
    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0) { perror("socket"); exit(1); }

    /* allow a quick restart without "Address already in use" */
    int opt = 1;
    setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in servaddr;
    memset(&servaddr, 0, sizeof(servaddr));
    servaddr.sin_family      = AF_INET;
    servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
    servaddr.sin_port        = htons(PORT);

    if (bind(listenfd, (struct sockaddr *)&servaddr,
             sizeof(servaddr)) < 0) {
        perror("bind"); exit(1);
    }
    if (listen(listenfd, 10) < 0) { perror("listen"); exit(1); }
    printf("Server listening on port %d...\n", PORT);

    struct sockaddr_in cliaddr;
    socklen_t clilen = sizeof(cliaddr);
    int connfd = accept(listenfd, (struct sockaddr *)&cliaddr,
                        &clilen);
    if (connfd < 0) { perror("accept"); exit(1); }

    /* print the client's IP address and port number */
    char cliip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &cliaddr.sin_addr, cliip, sizeof(cliip));
    printf("Client connected from %s:%d\n",
           cliip, ntohs(cliaddr.sin_port));

    char buf[BUF];
    while (1) {
        memset(buf, 0, BUF);
        int n = recv(connfd, buf, BUF - 1, 0);
        if (n <= 0) { printf("Client disconnected.\n"); break; }
        printf("Client: %s", buf);
        if((buf[0] == 'B' || buf[0] == 'b' || buf[1] == 'y' || buf[1] == 'Y' || buf[2] == 'e' || buf[2] == 'E') && (buf[3] == '\n' && buf[4] == '\0')){
            break;
        }
        
        int i=0;
        while(buf[i] != '\n'){
            if(buf[i] >= 97 && buf[i] <= 122){
                buf[i] = buf[i] - 32; 
            }
            i++;
        }

        printf("You: ");
        // if (fgets(buf, BUF, stdin) == NULL) break;
        send(connfd, buf, strlen(buf), 0);
    }
    close(connfd);
    close(listenfd);
    return 0;
}
