#include <iostream>
#include <string>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>

using namespace std;

int main()
{
    // Create UDP socket
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd == -1)
    {
        perror("socket");
        return 1;
    }

    // Configure server address
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(9000);

    // Bind socket
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind");
        close(fd);
        return 1;
    }

    cout << "UDP Server listening on port 9000..." << endl;

    while (true)
    {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);

        char buffer[1024];

        int n = recvfrom(fd, buffer, sizeof(buffer), 0,
                         (struct sockaddr *)&client_addr, &addr_len);

        if (n == -1)
        {
            perror("recvfrom");
            continue;
        }

        // Get sender IP address
        char client_ip[INET_ADDRSTRLEN];

        inet_ntop(AF_INET, &client_addr.sin_addr,
                  client_ip, sizeof(client_ip));

        int client_port = ntohs(client_addr.sin_port);

        // Construct response
        string response = string(client_ip) + ":" +
                          to_string(client_port) + " " +
                          string(buffer, n);

        cout << "Received: " << string(buffer, n) << endl;

        // Echo response to client
        sendto(fd, response.c_str(), response.size(), 0,
               (struct sockaddr *)&client_addr, addr_len);

        cout << "Sent: " << response << endl;
    }

    close(fd);
    return 0;
}
