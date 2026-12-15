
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
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(9000);

    inet_aton("127.0.0.1", &server_addr.sin_addr);

    // Send 100 numbered messages
    for (int i = 1; i <= 100; i++)
    {
        string message = "Message " + to_string(i);

        int n = sendto(fd, message.c_str(), message.length(), 0,
                       (struct sockaddr *)&server_addr,
                       sizeof(server_addr));

        if (n == -1)
        {
            cout << "Error sending message " << i << endl;
        }
        else
        {
            cout << "Sent: " << message << endl;
        }
    }

    cout << "\nAll 100 messages attempted." << endl;

    close(fd);

    return 0;
}
