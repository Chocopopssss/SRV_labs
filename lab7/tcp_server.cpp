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

    WSADATA wsData;
    WORD ver = MAKEWORD(2, 2);
    int wsOk = WSAStartup(ver, &wsData);
    if (wsOk != 0)
    {
        std::cerr << "Can't Initialize winsock! Quitting" << std::endl;
        return 1;
    }

    SOCKET listening = socket(AF_INET, SOCK_STREAM, 0);
    if (listening == INVALID_SOCKET)
    {
        std::cerr << "Can't create a socket! Quitting" << std::endl;
        WSACleanup();
        return 1;
    }

    sockaddr_in hint;
    ZeroMemory(&hint, sizeof(hint));
    hint.sin_family = AF_INET;
    hint.sin_port = htons(54000);
    hint.sin_addr.S_un.S_addr = INADDR_ANY;

    if (bind(listening, (sockaddr*)&hint, sizeof(hint)) == SOCKET_ERROR)
    {
        std::cerr << "Can't bind socket! Err #" << WSAGetLastError() << std::endl;
        closesocket(listening);
        WSACleanup();
        return 1;
    }

    if (listen(listening, SOMAXCONN) == SOCKET_ERROR)
    {
        std::cerr << "Can't listen! Err #" << WSAGetLastError() << std::endl;
        closesocket(listening);
        WSACleanup();
        return 1;
    }

    std::cout << "TCP сервер ожидает подключение на порту 54000 (таймаут простоя: 30 с, команда выхода: /exit)..." << std::endl;

    sockaddr_in client;
    int clientSize = sizeof(client);
    SOCKET clientSocket = accept(listening, (sockaddr*)&client, &clientSize);
    if (clientSocket == INVALID_SOCKET)
    {
        std::cerr << "accept() failed! Err #" << WSAGetLastError() << std::endl;
        closesocket(listening);
        WSACleanup();
        return 1;
    }

    char host[NI_MAXHOST];
    char service[NI_MAXSERV];
    ZeroMemory(host, NI_MAXHOST);
    ZeroMemory(service, NI_MAXSERV);

    if (getnameinfo((sockaddr*)&client, sizeof(client), host, NI_MAXHOST, service, NI_MAXSERV, 0) == 0)
    {
        std::cout << host << " connected on port " << service << std::endl;
    }
    else
    {
        inet_ntop(AF_INET, &client.sin_addr, host, NI_MAXHOST);
        std::cout << host << " connected on port " << ntohs(client.sin_port) << std::endl;
    }

    closesocket(listening);

    char buf[4096];
    auto start_time = std::chrono::steady_clock::now();
    constexpr int MAX_IDLE_SECONDS = 30;

    while (true)
    {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - start_time).count();
        if (elapsed >= MAX_IDLE_SECONDS)
        {
            std::cout << "Истекло время ожидания (30 с). Завершение работы сервера." << std::endl;
            break;
        }

        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(clientSocket, &readSet);

        timeval tv{};
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int ready = select(0, &readSet, nullptr, nullptr, &tv);
        if (ready == SOCKET_ERROR)
        {
            std::cerr << "Error in select(). Quitting" << std::endl;
            break;
        }
        if (ready == 0)
        {
            continue; // проверяем истечение таймера
        }

        ZeroMemory(buf, sizeof(buf));
        int bytesReceived = recv(clientSocket, buf, sizeof(buf) - 1, 0);
        if (bytesReceived == SOCKET_ERROR)
        {
            std::cerr << "Error in recv(). Quitting" << std::endl;
            break;
        }
        if (bytesReceived == 0)
        {
            std::cout << "Client disconnected" << std::endl;
            break;
        }

        std::string msg(buf, 0, bytesReceived);
        std::cout << "CLIENT> " << msg << std::endl;

        if (msg == "/exit")
        {
            std::string bye = "Сервер завершает работу по команде /exit";
            send(clientSocket, bye.c_str(), static_cast<int>(bye.size()), 0);
            break;
        }

        start_time = std::chrono::steady_clock::now(); // обновляем таймер активности
        send(clientSocket, msg.c_str(), static_cast<int>(msg.size()), 0);
    }

    closesocket(clientSocket);
    WSACleanup();
    return 0;
}