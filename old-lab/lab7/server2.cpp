
#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>
#include <string>

using namespace std;

int main()
{
    // Create UDP socket
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd == -1)
    {
        cout << "Socket creation failed!" << endl;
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
        cout << "Binding failed!" << endl;
        close(fd);
        return 1;
    }

    cout << "UDP Server listening on port 9000..." << endl;

    int receivedCount = 0;

    // Receive numbered messages
    while (true)
    {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);

        char buffer[1024];

        int n = recvfrom(fd, buffer, sizeof(buffer) - 1, 0,
                         (struct sockaddr *)&client_addr, &addr_len);

        if (n == -1)
        {
            cout << "Error receiving datagram!" << endl;
            continue;
        }

        buffer[n] = '\0';

        receivedCount++;

        cout << "Received message #" << receivedCount
             << ": " << buffer << endl;
    }

    close(fd);
    return 0;
}
