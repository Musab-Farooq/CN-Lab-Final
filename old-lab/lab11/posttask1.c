#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>

static int create_raw_socket(int proto) {
    int fd = socket(PF_INET, SOCK_RAW, proto);
    if (fd < 0) {
        perror("socket (run with sudo)");
        exit(EXIT_FAILURE);
    }
    return fd;
}


static uint16_t ones_complement_checksum(const uint8_t *data, size_t len) {
    uint32_t sum = 0;
    size_t i = 0;

    while (i + 1 < len) {
        uint16_t word = ((uint16_t)data[i] << 8) | (uint16_t)data[i + 1];
        sum += word;
        i += 2;
    }

    if (i < len) {
        uint16_t word = (uint16_t)data[i] << 8;
        sum += word;
    }

    while (sum >> 16) {
        sum = (sum & 0xFFFFu) + (sum >> 16);
    }

    return (uint16_t)(~sum & 0xFFFFu);
}

int main(void) {
    int tcp_fd  = create_raw_socket(IPPROTO_TCP);
    int udp_fd  = create_raw_socket(IPPROTO_UDP);
    int icmp_fd = create_raw_socket(IPPROTO_ICMP);

    int max_fd = tcp_fd;
    if (udp_fd > max_fd)  max_fd = udp_fd;
    if (icmp_fd > max_fd) max_fd = icmp_fd;

    uint64_t total_checked = 0;
    uint64_t invalid_count = 0;
    uint8_t buffer[65536];

    printf("Verifying IPv4 header checksums: \n\n");
    fflush(stdout);

    while (1) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(tcp_fd, &readfds);
        FD_SET(udp_fd, &readfds);
        FD_SET(icmp_fd, &readfds);

        int ready = select(max_fd + 1, &readfds, NULL, NULL, NULL);
        if (ready < 0) {
            perror("select");
            break;
        }

        int sockets[3] = { tcp_fd, udp_fd, icmp_fd };

        for (int i = 0; i < 3; i++) {
            if (!FD_ISSET(sockets[i], &readfds)) {
                continue;
            }

            ssize_t n = recv(sockets[i], buffer, sizeof(buffer), 0);
            if (n < 20) {
                continue;
            }

            uint8_t version = (buffer[0] >> 4) & 0x0F;
            if (version != 4) {
                continue;
            }

            uint8_t ihl = buffer[0] & 0x0F;
            size_t ip_header_len = (size_t)ihl * 4;
            if (ip_header_len < 20 || (size_t)n < ip_header_len) {
                continue;
            }

            uint16_t wire_checksum = ((uint16_t)buffer[10] << 8) | (uint16_t)buffer[11];
            uint16_t verify_result = ones_complement_checksum(buffer, ip_header_len);

            uint8_t header_copy[60];
            memcpy(header_copy, buffer, ip_header_len);
            header_copy[10] = 0;
            header_copy[11] = 0;
            uint16_t expected_checksum = ones_complement_checksum(header_copy, ip_header_len);

            uint8_t proto = buffer[9];
            const uint8_t *src_ip = &buffer[12];
            const uint8_t *dst_ip = &buffer[16];

            total_checked++;

            if (verify_result != 0x0000) {
                invalid_count++;
                fprintf(stderr,
                        "[INVALID CHECKSUM #%llu] proto=%u | %u.%u.%u.%u -> %u.%u.%u.%u | "
                        "wire=0x%04X, expected=0x%04X, verify_res=0x%04X (total=%llu)\n",
                        (unsigned long long)invalid_count,
                        proto,
                        src_ip[0], src_ip[1], src_ip[2], src_ip[3],
                        dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3],
                        wire_checksum,
                        expected_checksum,
                        verify_result,
                        (unsigned long long)total_checked);
                fflush(stderr);
            } else {
                printf("[OK] proto=%u | %u.%u.%u.%u -> %u.%u.%u.%u | csum=0x%04X | verified=%llu (bad=%llu)\n",
                       proto,
                       src_ip[0], src_ip[1], src_ip[2], src_ip[3],
                       dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3],
                       wire_checksum,
                       (unsigned long long)total_checked,
                       (unsigned long long)invalid_count);
                fflush(stdout);
            }
        }
    }

    close(tcp_fd);
    close(udp_fd);
    close(icmp_fd);
    return 0;
}