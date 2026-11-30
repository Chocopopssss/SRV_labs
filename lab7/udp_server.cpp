#include <iostream>
#include <WS2tcpip.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    WSADATA data;
    WORD version = MAKEWORD(2, 2);
    int wsOk = WSAStartup(version, &data);
    if (wsOk != 0)
    {
        std::cout << "Can't start Winsock! " << wsOk << std::endl;
        return 1;
    }

    SOCKET in = socket(AF_INET, SOCK_DGRAM, 0);
    if (in == INVALID_SOCKET)
    {
        std::cout << "Can't create socket! " << WSAGetLastError() << std::endl;
        WSACleanup();
        return 1;
    }

    sockaddr_in serverHint;
    ZeroMemory(&serverHint, sizeof(serverHint));
    serverHint.sin_addr.S_un.S_addr = ADDR_ANY;
    serverHint.sin_family = AF_INET;
    serverHint.sin_port = htons(54000);

    if (bind(in, (sockaddr*)&serverHint, sizeof(serverHint)) == SOCKET_ERROR)
    {
        std::cout << "Can't bind socket! " << WSAGetLastError() << std::endl;
        closesocket(in);
        WSACleanup();
        return 1;
    }

    sockaddr_in client;
    int clientLength = sizeof(client);
    char buf[1024];

    std::cout << "UDP сервер запущен на порту 54000..." << std::endl;

    while (true)
    {
        ZeroMemory(&client, clientLength);
        ZeroMemory(buf, sizeof(buf));

        int bytesIn = recvfrom(in, buf, sizeof(buf) - 1, 0, (sockaddr*)&client, &clientLength);
        if (bytesIn == SOCKET_ERROR)
        {
            std::cout << "Error receiving from client " << WSAGetLastError() << std::endl;
            continue;
        }

        buf[bytesIn] = '\0';

        char clientIp[256];
        ZeroMemory(clientIp, sizeof(clientIp));
        inet_ntop(AF_INET, &client.sin_addr, clientIp, sizeof(clientIp));

        std::cout << "Message recv from " << clientIp << ":" << ntohs(client.sin_port)
            << " : " << buf << std::endl;
    }

    closesocket(in);
    WSACleanup();
    return 0;
}