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
    struct sockaddr_in server_addr;    
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);

    inet_aton("127.0.0.1", &server_addr.sin_addr);

    // Step 3: Take message from user
    char buffer[1024];

    while (1)
    {
    
    cout << "Enter message to send: ";
    cin.getline(buffer, sizeof(buffer));

    // Step 4: Send message to server
    int n = sendto(fd, buffer, strlen(buffer), 0,
                   (struct sockaddr *)&server_addr,
                   sizeof(server_addr));

    if (n == -1)
    {
        cout << "Error sending message!" << endl;
        close(fd);
        return 1;
    }

    cout << "Message sent to server successfully." << endl;

    // Step 5: Receive response from server
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);

    char response[1025];

    n = recvfrom(fd, response, sizeof(response) - 1, 0,
                 (struct sockaddr *)&client_addr, &addr_len);

    if (n == -1)
    {
        cout << "Error receiving response!" << endl;
        close(fd);
        return 1;
    }

    response[n] = '\0';

    // Step 6: Display server response
    cout << "Response from server: " << response << endl;
    }
    
    // Step 7: Close socket
    close(fd);

    return 0;
}
