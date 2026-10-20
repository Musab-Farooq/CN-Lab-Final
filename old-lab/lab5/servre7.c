#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 8080
#define BUF  1024

int main(void) {
    FILE *fp = fopen("chat_log.txt", "a");

    if (fp == NULL) {
        printf("Error: Could not open or create the file.\n");
        return 1; 
    }

    fprintf(fp, "Chat log file\n\n");
    fflush(fp);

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

    while (1) {                                              
        struct sockaddr_in cliaddr;
        socklen_t clilen = sizeof(cliaddr);
        int connfd = accept(listenfd, (struct sockaddr *)&cliaddr,
                            &clilen);
        if (connfd < 0) { perror("accept"); continue; }      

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
            fprintf(fp, "[%s : %d] %s\n",
               cliip, ntohs(cliaddr.sin_port), buf);
            fflush(fp);

            printf("You: ");
            if (fgets(buf, BUF, stdin) == NULL) exit(0);     
            send(connfd, buf, strlen(buf), 0);
        }
        close(connfd);   /* stays: closes only THIS client */
    }                                                        

    close(listenfd);
    fclose(fp);

    return 0;
}
