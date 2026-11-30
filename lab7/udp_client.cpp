#include <iostream>
#include <string>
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

    sockaddr_in server;
    ZeroMemory(&server, sizeof(server));
    server.sin_family = AF_INET;
    server.sin_port = htons(54000);
    inet_pton(AF_INET, "127.0.0.1", &server.sin_addr);

    SOCKET out = socket(AF_INET, SOCK_DGRAM, 0);
    if (out == INVALID_SOCKET)
    {
        std::cout << "Can't create socket! " << WSAGetLastError() << std::endl;
        WSACleanup();
        return 1;
    }

    std::cout << "UDP клиент готов. Введите сообщение и нажмите Enter:" << std::endl;

    std::string msg;
    while (true)
    {
        msg.clear();
        std::cout << "> ";
        if (!(std::cin >> msg))
            break;

        int sendOk = sendto(out, msg.c_str(), static_cast<int>(msg.size()), 0,
            (sockaddr*)&server, sizeof(server));
        if (sendOk == SOCKET_ERROR)
        {
            std::cout << "That didn't work! " << WSAGetLastError() << std::endl;
        }
    }

    closesocket(out);
    WSACleanup();
    return 0;
}