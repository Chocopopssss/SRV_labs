#include <iostream>
#include <string>
#include <chrono>
#include <WS2tcpip.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    std::string ipAddress = "127.0.0.1";
    int port = 54000;

    WSAData data;
    WORD ver = MAKEWORD(2, 2);
    int wsResult = WSAStartup(ver, &data);
    if (wsResult != 0)
    {
        std::cerr << "Can't start Winsock, Err #" << wsResult << std::endl;
        return 1;
    }

    SOCKET sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET)
    {
        std::cerr << "Can't create socket, Err #" << WSAGetLastError() << std::endl;
        WSACleanup();
        return 1;
    }

    sockaddr_in hint;
    ZeroMemory(&hint, sizeof(hint));
    hint.sin_family = AF_INET;
    hint.sin_port = htons(port);
    inet_pton(AF_INET, ipAddress.c_str(), &hint.sin_addr);

    int connResult = connect(sock, (sockaddr*)&hint, sizeof(hint));
    if (connResult == SOCKET_ERROR)
    {
        std::cerr << "Can't connect to server, Err #" << WSAGetLastError() << std::endl;
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    std::cout << "Подключено к TCP серверу. Введите /exit для выхода (лимит сессии: 45 с)." << std::endl;

    char buf[4096];
    std::string userInput;
    auto session_start = std::chrono::steady_clock::now();
    constexpr int MAX_SESSION_SECONDS = 45;

    while (true)
    {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - session_start).count();
        if (elapsed >= MAX_SESSION_SECONDS)
        {
            std::cout << "\nИстекло время сессии (45 с). Отключение клиента." << std::endl;
            break;
        }

        std::cout << "> ";
        if (!std::getline(std::cin, userInput))
            break;

        if (userInput.empty())
            continue;

        int sendResult = send(sock, userInput.c_str(), static_cast<int>(userInput.size()), 0);
        if (sendResult == SOCKET_ERROR)
        {
            std::cerr << "Send failed, Err #" << WSAGetLastError() << std::endl;
            break;
        }

        ZeroMemory(buf, sizeof(buf));
        int bytesReceived = recv(sock, buf, sizeof(buf) - 1, 0);
        if (bytesReceived > 0)
        {
            std::cout << "SERVER> " << std::string(buf, 0, bytesReceived) << std::endl;
        }
        else if (bytesReceived == 0)
        {
            std::cout << "Сервер закрыл соединение." << std::endl;
            break;
        }

        if (userInput == "/exit")
            break;
    }

    closesocket(sock);
    WSACleanup();
    system("pause");
    return 0;
}