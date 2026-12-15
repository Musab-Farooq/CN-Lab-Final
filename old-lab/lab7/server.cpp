#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>

using namespace std;

#define PORT 9000

int main()
{
    // Step 1: Create UDP socket
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd == -1)
    {
        cout << "Socket creation failed!" << endl;
        return 1;
    }

    cout << "UDP socket created successfully." << endl;

    // Step 2: Configure server address
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    // Step 3: Bind socket to port 9000
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        cout << "Binding failed!" << endl;
        close(fd);
        return 1;
    }

    cout << "Server bound to port 9000." << endl;
    cout << "Waiting for messages..." << endl;

    // Step 4: Receive datagrams
    while (true)
    {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);

        char buffer[1025];

        int n = recvfrom(fd, buffer, sizeof(buffer) - 1, 0,
                         (struct sockaddr *)&client_addr, &addr_len);

        if (n == -1)
        {
            cout << "Error receiving message!" << endl;
            continue;
        }

        buffer[n] = '\0';

        // Step 5: Extract sender's IP and port
        char client_ip[INET_ADDRSTRLEN];

        inet_ntop(AF_INET, &client_addr.sin_addr,
                  client_ip, sizeof(client_ip));

        int client_port = ntohs(client_addr.sin_port);

        cout << "\nMessage received from "
             << client_ip << ":" << client_port << endl;

        cout << "Received message: " << buffer << endl;

        // Step 6: Prefix message with sender's IP and port
        string response = string(client_ip) + ":" +
                          to_string(client_port) + " " +
                          string(buffer, n);

        // Step 7: Send response back to client
        int sent = sendto(fd, response.c_str(), response.size(), 0,
                          (struct sockaddr *)&client_addr, addr_len);

        if (sent == -1)
        {
            cout << "Error sending response!" << endl;
        }
        else
        {
            cout << "Echo response sent: " << response << endl;
        }
    }

    // Step 8: Close socket
    close(fd);

    return 0;
}
