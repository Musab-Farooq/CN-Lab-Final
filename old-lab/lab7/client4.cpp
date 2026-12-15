#include <iostream>
#include <string>
#include <cstring>
#include <algorithm>
#include <iomanip>
#include <chrono>
#include <thread>

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

using namespace std;
using namespace chrono;

int main()
{
    // Step 1: Create UDP socket
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd == -1)
    {
        perror("socket");
        return 1;
    }

    // Step 2: Configure server address
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(9000);

    inet_aton("127.0.0.1", &server_addr.sin_addr);

    // Step 3: Set receive timeout (1 second)
    struct timeval timeout;
    timeout.tv_sec = 1;
    timeout.tv_usec = 0;

    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
               &timeout, sizeof(timeout));

    // Step 4: Initialize RTT statistics
    double minRTT = 1e9;
    double maxRTT = 0;
    double totalRTT = 0;

    int receivedCount = 0;
    int lostCount = 0;

    cout << "Starting UDP RTT experiment..." << endl;
    cout << "Sending 20 datagrams to server.\n" << endl;

    // Step 5: Send 20 numbered datagrams
    for (int i = 1; i <= 20; i++)
    {

        this_thread::sleep_for(chrono::milliseconds(500));

        string message = "Message " + to_string(i);

        // Record sending time
        auto startTime = steady_clock::now();

        // Send datagram
        int sent = sendto(fd, message.c_str(), message.size(), 0,
                          (struct sockaddr *)&server_addr,
                          sizeof(server_addr));

        if (sent == -1)
        {
            perror("sendto");
            lostCount++;
            continue;
        }

        // Receive server response
        char buffer[1024];

        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);

        int n = recvfrom(fd, buffer, sizeof(buffer), 0,
                         (struct sockaddr *)&client_addr, &addr_len);

        // Record receiving time
        auto endTime = steady_clock::now();

        if (n == -1)
        {
            cout << "Message " << i << ": Lost (Timeout)" << endl;
            lostCount++;
            continue;
        }

        string response(buffer, n);

        // Verify that the response belongs to this message
        if (response.find(message) == string::npos)
        {
            cout << "Message " << i << ": Unexpected response" << endl;
            lostCount++;
            continue;
        }

        // Calculate RTT in milliseconds
        double rtt = duration<double, milli>(
            endTime - startTime
        ).count();

        receivedCount++;

        totalRTT += rtt;

        minRTT = min(minRTT, rtt);
        maxRTT = max(maxRTT, rtt);

        cout << "Message " << i
             << " | RTT: " << fixed << setprecision(3)
             << rtt << " ms" << endl;
    }

    // Step 6: Display final statistics
    cout << "\nUDP RTT:" << endl;

    cout << "Total datagrams sent:     20" << endl;
    cout << "Datagrams received:       " << receivedCount << endl;
    cout << "Datagrams lost:           " << lostCount << endl;

    if (receivedCount > 0)
    {
        cout << fixed << setprecision(3);

        cout << "Minimum RTT:              "
             << minRTT << " ms" << endl;

        cout << "Maximum RTT:              "
             << maxRTT << " ms" << endl;

        cout << "Average RTT:              "
             << totalRTT / receivedCount << " ms" << endl;
    }
    else
    {
        cout << "No successful responses received." << endl;
    }

    cout << endl;

    // Step 7: Close socket
    close(fd);

    return 0;
}