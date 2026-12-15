#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define IP_HDR_LEN   20
#define ICMP_HDR_LEN 8

static uint16_t compute_checksum_net(const uint8_t *data, size_t len) {
    uint32_t sum = 0;
    size_t i = 0;

    while (i + 1 < len) {
        uint16_t word = ((uint16_t)data[i] << 8) | (uint16_t)data[i + 1];
        sum += word;
        i += 2;
    }

    if (i < len) {
        sum += (uint16_t)data[i] << 8;
    }

    while (sum >> 16) {
        sum = (sum & 0xFFFFu) + (sum >> 16);
    }

    uint16_t checksum_host = (uint16_t)(~sum & 0xFFFFu);
    return htons(checksum_host);
}

static void write_u16_be(uint8_t *dst, uint16_t val) {
    dst[0] = (uint8_t)((val >> 8) & 0xFFu);
    dst[1] = (uint8_t)(val & 0xFFu);
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: sudo %s <src_ip> <dst_ip>\n", argv[0]);
        fprintf(stderr, "Example: sudo %s 127.0.0.1 127.0.0.1\n", argv[0]);
        return EXIT_FAILURE;
    }

    struct in_addr src_addr, dst_addr;
    if (inet_pton(AF_INET, argv[1], &src_addr) != 1) {
        fprintf(stderr, "Invalid source IPv4 address: %s\n", argv[1]);
        return EXIT_FAILURE;
    }
    if (inet_pton(AF_INET, argv[2], &dst_addr) != 1) {
        fprintf(stderr, "Invalid destination IPv4 address: %s\n", argv[2]);
        return EXIT_FAILURE;
    }

    int sockfd = socket(PF_INET, SOCK_RAW, IPPROTO_RAW);
    if (sockfd < 0) {
        perror("socket (run with sudo)");
        return EXIT_FAILURE;
    }

    int hdrincl = 1;
    if (setsockopt(sockfd, IPPROTO_IP, IP_HDRINCL, &hdrincl, sizeof(hdrincl)) < 0) {
        perror("setsockopt IP_HDRINCL");
        close(sockfd);
        return EXIT_FAILURE;
    }

    const char *payload = "EC330-Raw-ICMP!";
    size_t payload_len = strlen(payload);
    size_t icmp_total_len = ICMP_HDR_LEN + payload_len;
    size_t packet_len = IP_HDR_LEN + icmp_total_len;

    uint8_t packet[1500];
    memset(packet, 0, sizeof(packet));

    packet[0] = (4u << 4) | 5u;             // Version = 4, IHL = 5 (20 bytes)
    packet[1] = 0x00;                      // TOS / DSCP / ECN
    write_u16_be(&packet[2], (uint16_t)packet_len); // Total Length
    write_u16_be(&packet[4], 0x1234u);     // Identification
    write_u16_be(&packet[6], 0x0000u);     // Flags & Fragment Offset
    packet[8] = 64u;                       // TTL
    packet[9] = IPPROTO_ICMP;              // Protocol = 1 (ICMP)
    packet[10] = 0x00;                     // IP Checksum placeholder (high byte)
    packet[11] = 0x00;                     // IP Checksum placeholder (low byte)

    memcpy(&packet[12], &src_addr.s_addr, 4); // Source IP
    memcpy(&packet[16], &dst_addr.s_addr, 4); // Destination IP

    uint16_t ip_csum_net = compute_checksum_net(packet, IP_HDR_LEN);
    memcpy(&packet[10], &ip_csum_net, 2);

    uint8_t *icmp = packet + IP_HDR_LEN;
    icmp[0] = 8u;                          // Type = 8 (Echo Request)
    icmp[1] = 0u;                          // Code = 0
    icmp[2] = 0x00;                        // ICMP Checksum placeholder
    icmp[3] = 0x00;
    write_u16_be(&icmp[4], 0xBEEFu);       // Identifier
    write_u16_be(&icmp[6], 1u);            // Sequence Number
    memcpy(icmp + ICMP_HDR_LEN, payload, payload_len);


    uint16_t icmp_csum_net = compute_checksum_net(icmp, icmp_total_len);
    memcpy(&icmp[2], &icmp_csum_net, 2);

    struct sockaddr_in dest_sin;
    memset(&dest_sin, 0, sizeof(dest_sin));
    dest_sin.sin_family = AF_INET;
    dest_sin.sin_addr = dst_addr;

    ssize_t sent = sendto(sockfd,
                          packet,
                          packet_len,
                          0,
                          (struct sockaddr *)&dest_sin,
                          sizeof(dest_sin));
    if (sent < 0) {
        perror("sendto");
        close(sockfd);
        return EXIT_FAILURE;
    }

    printf("Sent %zd-byte raw IPv4/ICMP Echo Request (%s -> %s)\n",
           sent, argv[1], argv[2]);
    printf("  IP Header Checksum (net bytes): 0x%02X%02X\n", packet[10], packet[11]);
    printf("  ICMP Type=%u Code=%u ID=0x%04X Seq=%u Checksum (net bytes): 0x%02X%02X\n",
           icmp[0], icmp[1], 0xBEEFu, 1u, icmp[2], icmp[3]);

    close(sockfd);
    return EXIT_FAILURE == 0 ? 1 : 0;
}