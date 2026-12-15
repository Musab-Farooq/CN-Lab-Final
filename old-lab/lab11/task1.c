#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>

int main() {

    int sockfd = socket(PF_INET, SOCK_RAW, IPPROTO_TCP);
    if (sockfd < 0) {
        perror("socket (run with sudo)");
        exit(EXIT_FAILURE);
    }

    printf("Listening for incoming IPv4 TCP packets \n\n");

    uint8_t buffer[65536];
    while (1) {
        ssize_t n = recv(sockfd, buffer, sizeof(buffer), 0);
        if (n < 0) {
            perror("recv");
            break;
        }

        if (n < 20) {
            printf("Packet is less then 20 bytes\n");
            continue;
        }

        uint8_t ip_version = (buffer[0] >> 4) & 0x0F;
        if (ip_version != 4) {
            printf("IP version is not IPv4\n");
            continue;
        }

        uint8_t ihl = buffer[0] & 0x0F;
        int ip_header_len = ihl * 4;

        if (ip_header_len < 20 || n < ip_header_len + 4) {
            printf("IP header length is less than 20 bytes or packet is too short for TCP header\n");
            continue;
        }

        uint8_t *src_ip = &buffer[12];
        uint8_t *dst_ip = &buffer[16];

        uint8_t *tcp_start = buffer + ip_header_len;

        uint16_t src_port = ((uint16_t)tcp_start[0] << 8) | tcp_start[1];
        uint16_t dst_port = ((uint16_t)tcp_start[2] << 8) | tcp_start[3];

        printf("Packet (%zd bytes) | Src: %u.%u.%u.%u:%u -> Dst: %u.%u.%u.%u:%u\n",
               n,
               src_ip[0], src_ip[1], src_ip[2], src_ip[3], src_port,
               dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3], dst_port);
    }

    close(sockfd);
    return 0;
}