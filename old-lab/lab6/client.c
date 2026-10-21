// #include <stdio.h>
// #include <stdlib.h>
// #include <string.h>
// #include <unistd.h>
// #include <arpa/inet.h>
// #include <sys/socket.h>

// #define PORT 8080
// #define BUF  1024

// #include <stdio.h>
// #include <stdlib.h>
// #include <stdbool.h>


// bool To_binary(const char *input_path, const char *output_bin) {
//     if (!input_path || !output_bin) {
//         return false;
//     }

//     FILE *in_file = fopen(input_path, "rb");
//     if (!in_file) {
//         perror("Error opening uploaded source file");
//         return false;
//     }

//     if (fseek(in_file, 0, SEEK_END) != 0) {
//         fclose(in_file);
//         return false;
//     }
//     long file_size = ftell(in_file);
//     if (file_size < 0) {
//         fclose(in_file);
//         return false;
//     }
//     if (fseek(in_file, 0, SEEK_SET) != 0) {
//         fclose(in_file);
//         return false;
//     }

//     unsigned char *buffer = malloc(file_size);
//     if (!buffer) {
//         perror("Memory allocation failed");
//         fclose(in_file);
//         return false;
//     }

//     size_t bytes_read = fread(buffer, 1, file_size, in_file);
//     fclose(in_file);
    
//     if (bytes_read != (size_t)file_size) {
//         fprintf(stderr, "Error: Incomplete file read.\n");
//         free(buffer);
//         return false;
//     }

//     FILE *out_file = fopen(output_bin, "wb");
//     if (!out_file) {
//         perror("Error opening destination binary file");
//         free(buffer);
//         return false;
//     }

//     size_t bytes_written = fwrite(buffer, 1, file_size, out_file);
//     fclose(out_file);
//     free(buffer);

//     if (bytes_written != (size_t)file_size) {
//         fprintf(stderr, "Error: Incomplete file write.\n");
//         return false;
//     }

//     return true;
// }

// int main(void) {
//     int sockfd = socket(AF_INET, SOCK_STREAM, 0);
//     if (sockfd < 0) { perror("socket"); exit(1); }

//     struct sockaddr_in servaddr;
//     memset(&servaddr, 0, sizeof(servaddr));
//     servaddr.sin_family = AF_INET;
//     servaddr.sin_port   = htons(PORT);
//     inet_pton(AF_INET, "127.0.0.1", &servaddr.sin_addr);

//     if (connect(sockfd, (struct sockaddr *)&servaddr,
//                 sizeof(servaddr)) < 0) {
//         perror("connect"); exit(1);
//     }
//     printf("Connected to server.\n");

//     char buf[BUF];
//     while (1) {
//         printf("You: ");
//         if (fgets(buf, BUF, stdin) == NULL) break;
//         send(sockfd, buf, strlen(buf), 0);

//         memset(buf, 0, BUF);
//         int n = recv(sockfd, buf, BUF - 1, 0);
//         if (n <= 0) { printf("Server disconnected.\n"); break; }
//         printf("Server: %s", buf);
//     }
//     close(sockfd);
//     return 0;
// }


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 8080
#define BUF 1024

bool To_binary(const char *input_path, const char *output_bin) {
    if (!input_path || !output_bin) {
        return false;
    }

    FILE *in_file = fopen(input_path, "rb");
    if (!in_file) {
        perror("Error opening uploaded source file");
        return false;
    }

    if (fseek(in_file, 0, SEEK_END) != 0) {
        fclose(in_file);
        return false;
    }
    long file_size = ftell(in_file);
    if (file_size < 0) {
        fclose(in_file);
        return false;
    }
    if (fseek(in_file, 0, SEEK_SET) != 0) {
        fclose(in_file);
        return false;
    }

    unsigned char *buffer = malloc(file_size);
    if (!buffer) {
        perror("Memory allocation failed");
        fclose(in_file);
        return false;
    }

    size_t bytes_read = fread(buffer, 1, file_size, in_file);
    fclose(in_file);
    
    if (bytes_read != (size_t)file_size) {
        fprintf(stderr, "Error: Incomplete file read.\n");
        free(buffer);
        return false;
    }

    FILE *out_file = fopen(output_bin, "wb");
    if (!out_file) {
        perror("Error opening destination binary file");
        free(buffer);
        return false;
    }

    size_t bytes_written = fwrite(buffer, 1, file_size, out_file);
    fclose(out_file);
    free(buffer);

    if (bytes_written != (size_t)file_size) {
        fprintf(stderr, "Error: Incomplete file write.\n");
        return false;
    }

    return true;
}

void send_binary_file(int sockfd, const char *filename) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        perror("Failed to open file for sending");
        return;
    }

    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    long net_file_size = htonl(file_size); 
    send(sockfd, &net_file_size, sizeof(net_file_size), 0);
    printf("Sending file '%s' (%ld bytes)...\n", filename, file_size);

    char file_buf[BUF];
    size_t bytes_read;
    long total_sent = 0;

    while ((bytes_read = fread(file_buf, 1, sizeof(file_buf), file)) > 0) {
        ssize_t bytes_sent = send(sockfd, file_buf, bytes_read, 0);
        if (bytes_sent < 0) {
            perror("Error sending file data");
            break;
        }
        total_sent += bytes_sent;
    }

    fclose(file);
    printf("File sent successfully! (%ld bytes transmitted)\n", total_sent);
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

    To_binary("/home/musab/Downloads/IoT_Assignment_1_XiL_Report.pdf","user.bin");
    send_binary_file(sockfd, "user.bin");

    char buf[BUF];
    while (1) {
        printf("You: ");
        if (fgets(buf, BUF, stdin) == NULL) break;
        send(sockfd, buf, strlen(buf), 0);

        memset(buf, 0, BUF);
        int n = recv(sockfd, buf, BUF - 1, 0);
        if (n <= 0) { printf("Server disconnected.\n"); break; }
        printf("Server: %s", buf);
    }
    close(sockfd);
    return 0;
}
