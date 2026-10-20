#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h> 
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 8080
#define BUF  1024

int main(void) {

    signal(SIGPIPE, SIG_IGN);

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

    int client_count = 0;

    while (1) {                                              
        struct sockaddr_in cliaddr;
        socklen_t clilen = sizeof(cliaddr);
        int connfd = accept(listenfd, (struct sockaddr *)&cliaddr,
                            &clilen);
        if (connfd < 0) { perror("accept"); continue; }      

        client_count++;

        /* print the client's IP address and port number */
        char cliip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cliaddr.sin_addr, cliip, sizeof(cliip));
        printf("Client connected from %s:%d\n",
               cliip, ntohs(cliaddr.sin_port));


        char greeting[BUF];
        snprintf(greeting, sizeof(greeting),
                 "Welcome! You are client #%d, connected from %s:%d\n",
                 client_count, cliip, ntohs(cliaddr.sin_port));
        send(connfd, greeting, strlen(greeting), 0);


        char buf[BUF];
        while (1) {
            memset(buf, 0, BUF);
            int n = recv(connfd, buf, BUF - 1, 0);
            if (n <= 0) { printf("Client disconnected.\n"); break; }
            printf("[%s:%d] Client: %s", cliip, ntohs(cliaddr.sin_port), buf);

            double a, b, result = 0;
            char op;
            int pos = 0, ok = 0;

            if (sscanf(buf, " %lf %c %lf %n", &a, &op, &b, &pos) == 3
                && buf[pos] == '\0') {
                ok = 1;
                switch (op) {
                    case '+': result = a + b; break;
                    case '-': result = a - b; break;
                    case '*': result = a * b; break;
                    case '/': if (b == 0) ok = 0; else result = a / b; break;
                    default:  ok = 0;
                }
            }

            if (ok) snprintf(buf, BUF, "%.10g\n", result);
            else    snprintf(buf, BUF, "ERROR\n");

            send(connfd, buf, strlen(buf), 0);
        }
        close(connfd);   /* stays: closes only THIS client */
    }                                                        

    close(listenfd);
    return 0;
}
