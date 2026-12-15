#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>

#define WINDOW_SECONDS 60

static int create_raw_socket(int proto) {
    int fd = socket(PF_INET, SOCK_RAW, proto);
    if (fd < 0) {
        perror("socket (run with sudo)");
        exit(EXIT_FAILURE);
    }
    return fd;
}

static void print_window_summary(time_t window_start, time_t now, uint64_t tcp_count, uint64_t udp_count, uint64_t icmp_count) {
    long elapsed = (long)difftime(now, window_start);
    printf("\n60s Window Summary (elapsed: %lds) ---\n", elapsed);
    printf("TCP:  %llu | UDP:  %llu | ICMP: %llu | Total: %llu\n",
           (unsigned long long)tcp_count,
           (unsigned long long)udp_count,
           (unsigned long long)icmp_count,
           (unsigned long long)(tcp_count + udp_count + icmp_count));
    fflush(stdout);
}

int main(void) {
    int tcp_fd  = create_raw_socket(IPPROTO_TCP);   // protocol 6
    int udp_fd  = create_raw_socket(IPPROTO_UDP);   // protocol 17
    int icmp_fd = create_raw_socket(IPPROTO_ICMP);  // protocol 1

    int max_fd = tcp_fd;
    if (udp_fd > max_fd)  max_fd = udp_fd;
    if (icmp_fd > max_fd) max_fd = icmp_fd;

    uint64_t tcp_count = 0;
    uint64_t udp_count = 0;
    uint64_t icmp_count = 0;

    time_t window_start = time(NULL);
    uint8_t buffer[65536];

    printf("Monitoring TCP, UDP, and ICMP packets in 60-second windows... (Ctrl+C to stop)\n\n");
    fflush(stdout);

    while (1) {
        time_t now = time(NULL);
        double elapsed = difftime(now, window_start);

        if (elapsed >= WINDOW_SECONDS) {
            print_window_summary(window_start, now, tcp_count, udp_count, icmp_count);
            
            tcp_count = 0;
            udp_count = 0;
            icmp_count = 0;
            window_start = now;
            elapsed = 0.0;
        }

        double remaining = (double)WINDOW_SECONDS - elapsed;
        if (remaining < 0.0) {
            remaining = 0.0;
        }

        struct timeval timeout;
        timeout.tv_sec = (time_t)remaining;
        timeout.tv_usec = (suseconds_t)((remaining - (double)timeout.tv_sec) * 1000000.0);

        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(tcp_fd, &readfds);
        FD_SET(udp_fd, &readfds);
        FD_SET(icmp_fd, &readfds);

        int ready = select(max_fd + 1, &readfds, NULL, NULL, &timeout);
        if (ready < 0) {
            perror("select");
            break;
        }

        if (ready == 0) {
            continue;
        }

        int sockets[3] = { tcp_fd, udp_fd, icmp_fd };
        const char *proto_names[3] = { "TCP", "UDP", "ICMP" };
        uint64_t *counters[3] = { &tcp_count, &udp_count, &icmp_count };

        for (int i = 0; i < 3; i++) {
            if (!FD_ISSET(sockets[i], &readfds)) {
                continue;
            }

            ssize_t n = recv(sockets[i], buffer, sizeof(buffer), 0);
            if (n < 0) {
                perror("recv");
                continue;
            }

            if (n < 20) {
                printf("Bytes less then 20 (ip header length)");
                continue;
            }

            uint8_t ip_version = (buffer[0] >> 4) & 0x0F;
            if (ip_version != 4) {
                printf("IP version is not IPv4\n");
                continue;
            }

            uint8_t ihl = buffer[0] & 0x0F;
            int ip_header_len = ihl * 4;
            if (ip_header_len < 20 || n < ip_header_len) {
                printf("IP header length is less than 20 bytes or packet is too short for TCP header\n");
                continue;
            }

            uint8_t proto = buffer[9];
            uint8_t *src_ip = &buffer[12];
            uint8_t *dst_ip = &buffer[16];

            (*counters[i])++;

            printf("[%s (proto=%u)] %u.%u.%u.%u -> %u.%u.%u.%u (%zd bytes) | Running 60s: TCP=%llu UDP=%llu ICMP=%llu\n",
                   proto_names[i],
                   proto,
                   src_ip[0], src_ip[1], src_ip[2], src_ip[3],
                   dst_ip[0], dst_ip[1], dst_ip[2], dst_ip[3],
                   n,
                   (unsigned long long)tcp_count,
                   (unsigned long long)udp_count,
                   (unsigned long long)icmp_count);
            fflush(stdout);
        }
    }

    close(tcp_fd);
    close(udp_fd);
    close(icmp_fd);
    return 0;
}