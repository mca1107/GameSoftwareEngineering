#include "stdafx.h"
#include "MonitoringServer.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <atomic>
#include <thread>
#include <mutex>
#include <fstream>
#include <iterator>
#include <iostream>
#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Shell32.lib")

struct MonitoringServer::Impl
{
    SOCKET listener = INVALID_SOCKET;
    std::atomic<bool> running{false};
    std::thread worker;
    std::mutex mutex;
    std::string snapshot = "{}";
    std::string html;
    unsigned short port = 0;
    bool winsock = false;

    void Respond(SOCKET client)
    {
        DWORD timeout = 500;
        setsockopt(client,
                   SOL_SOCKET,
                   SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&timeout),
                   sizeof(timeout));
        setsockopt(client,
                   SOL_SOCKET,
                   SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&timeout),
                   sizeof(timeout));
        std::string request;
        char buffer[2048];
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 8192 && running)
        {
            int count = recv(client, buffer, sizeof(buffer), 0);
            if (count <= 0)
            {
                return;
            }
            request.append(buffer, count);
        }
        if (!running)
        {
            return;
        }
        std::string body, type = "text/plain; charset=utf-8", status = "404 Not Found";
        const std::string host = "\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\n";
        if (request.find("\r\n\r\n") == std::string::npos ||
            request.find(host) == std::string::npos)
        {
            status = "400 Bad Request";
            body = "Invalid request";
        }
        else if (request.compare(0, 4, "GET ") != 0)
        {
            status = "405 Method Not Allowed";
            body = "GET only";
        }
        else if (request.find("GET /api/state HTTP/1.1\r\n") == 0)
        {
            std::lock_guard<std::mutex> lock(mutex);
            body = snapshot;
            type = "application/json; charset=utf-8";
            status = "200 OK";
        }
        else if (request.find("GET / HTTP/1.1\r\n") == 0 ||
                 request.find("GET /index.html HTTP/1.1\r\n") == 0)
        {
            body = html;
            type = "text/html; charset=utf-8";
            status = "200 OK";
        }
        else
        {
            body = "Not found";
        }
        std::string response =
            "HTTP/1.1 " + status + "\r\nContent-Type: " + type +
            "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
            "Content-Security-Policy: default-src 'self'; script-src 'unsafe-inline'; "
            "style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'\r\n"
            "Connection: close\r\nContent-Length: " +
            std::to_string(body.size()) + "\r\n\r\n" + body;
        size_t sent = 0;
        while (sent < response.size() && running)
        {
            int count = send(client, response.data() + sent, int(response.size() - sent), 0);
            if (count <= 0)
            {
                break;
            }
            sent += count;
        }
    }

    void Serve()
    {
        while (running)
        {
            fd_set readable;
            FD_ZERO(&readable);
            FD_SET(listener, &readable);
            timeval timeout{0, 200000};
            int ready = select(0, &readable, nullptr, nullptr, &timeout);
            if (ready == SOCKET_ERROR)
            {
                break;
            }
            if (ready == 0)
            {
                continue;
            }
            SOCKET client = accept(listener, nullptr, nullptr);
            if (client == INVALID_SOCKET)
            {
                continue;
            }
            Respond(client);
            closesocket(client);
        }
    }

    void OpenBrowser()
    {
        std::wstring url = L"http://127.0.0.1:" + std::to_wstring(port) + L"/";
        // Prefer an explicit separate browser window instead of reusing a game/tool panel.
        for (const wchar_t* browser : {L"msedge.exe", L"chrome.exe", L"firefox.exe"})
        {
            std::wstring key = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\";
            key += browser;
            for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
            {
                wchar_t path[32768]{};
                DWORD bytes = sizeof(path);
                if (RegGetValueW(
                        root, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, path, &bytes) !=
                    ERROR_SUCCESS)
                {
                    continue;
                }
                std::wstring args = L"--new-window " + url;
                if (reinterpret_cast<INT_PTR>(ShellExecuteW(
                        nullptr, L"open", path, args.c_str(), nullptr, SW_SHOWNORMAL)) > 32)
                {
                    return;
                }
            }
        }
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
};

MonitoringServer::MonitoringServer() : m_Impl(new Impl())
{
}

MonitoringServer::~MonitoringServer()
{
    Stop();
}

bool MonitoringServer::Start()
{
    auto& s = *m_Impl;
    if (s.running)
    {
        return true;
    }
    wchar_t executable[32768]{};
    DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768)
    {
        return false;
    }
    std::wstring path(executable, length);
    path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"Monitoring\\index.html";
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file)
    {
        std::cerr << "Monitoring: missing Monitoring/index.html\n";
        return false;
    }
    s.html.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
    {
        return false;
    }
    s.winsock = true;
    s.listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    BOOL exclusive = TRUE;
    setsockopt(s.listener,
               SOL_SOCKET,
               SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char*>(&exclusive),
               sizeof(exclusive));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0; // OS chooses an unused local port, including parallel game sessions.
    if (s.listener == INVALID_SOCKET ||
        bind(s.listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR ||
        listen(s.listener, SOMAXCONN) == SOCKET_ERROR)
    {
        Stop();
        std::cerr << "Monitoring: local server could not start\n";
        return false;
    }
    int addressSize = sizeof(address);
    if (getsockname(s.listener, reinterpret_cast<sockaddr*>(&address), &addressSize) ==
        SOCKET_ERROR)
    {
        Stop();
        return false;
    }
    s.port = ntohs(address.sin_port);
    s.running = true;
    try
    {
        s.worker = std::thread(
            [&s]()
            {
                s.Serve();
            });
    }
    catch (...)
    {
        Stop();
        std::cerr << "Monitoring: worker could not start\n";
        return false;
    }
    std::cout << "Monitoring: http://127.0.0.1:" << s.port << "/\n";
    s.OpenBrowser();
    return true;
}

void MonitoringServer::Publish(std::string json)
{
    std::lock_guard<std::mutex> lock(m_Impl->mutex);
    m_Impl->snapshot = std::move(json);
}

void MonitoringServer::Stop()
{
    auto& s = *m_Impl;
    s.running = false;
    if (s.worker.joinable())
    {
        s.worker.join();
    }
    if (s.listener != INVALID_SOCKET)
    {
        closesocket(s.listener);
        s.listener = INVALID_SOCKET;
    }
    if (s.winsock)
    {
        WSACleanup();
        s.winsock = false;
    }
}
