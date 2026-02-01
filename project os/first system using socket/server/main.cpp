#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <thread>
#include <vector>
#include <mutex>
#include <algorithm>
#include <string>

#pragma comment(lib, "ws2_32.lib")

SOCKET listeningSocket = INVALID_SOCKET;
std::vector<SOCKET> connectedClients;
std::mutex clientListMutex;
bool isServerActive = false;

HWND portEntry, startServerBtn, stopServerBtn, clearLogBtn, logArea, clientCountLabel;

HWND MakeLabel(HWND parent, const char* text, int x, int y, int w, int h)
{
    return CreateWindow("STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, h, parent, NULL, NULL, NULL);
}

void UpdateLogDisplay(const char* message)
{
    int currentLen = GetWindowTextLength(logArea);
    SendMessage(logArea, EM_SETSEL, currentLen, currentLen);
    SendMessage(logArea, EM_REPLACESEL, FALSE, (LPARAM)message);
    SendMessage(logArea, EM_REPLACESEL, FALSE, (LPARAM)"\r\n");
}

void RefreshClientCount()
{
    char countText[50];
    sprintf(countText, "Connected Clients: %d", (int)connectedClients.size());
    SetWindowText(clientCountLabel, countText);
}

void SendToAll(const std::string& message, SOCKET senderToSkip = INVALID_SOCKET)
{
    std::lock_guard<std::mutex> guard(clientListMutex);
    for (SOCKET client : connectedClients)
    {
        if (client != senderToSkip)
        {
            send(client, message.c_str(), (int)message.size(), 0);
        }
    }
}

void HandleClientMessages(SOCKET clientSocket)
{
    char incomingBuffer[512];
    UpdateLogDisplay("A new user joined the chat!");

    while (true)
    {
        int receivedBytes = recv(clientSocket, incomingBuffer, sizeof(incomingBuffer) - 1, 0);
        if (receivedBytes <= 0)
        {
            break;
        }
        incomingBuffer[receivedBytes] = '\0';
        std::string fullMessage = std::string("User: ") + incomingBuffer;
        UpdateLogDisplay(fullMessage.c_str());
        SendToAll(fullMessage, clientSocket);
    }

    {
        std::lock_guard<std::mutex> guard(clientListMutex);
        connectedClients.erase(std::remove(connectedClients.begin(), connectedClients.end(), clientSocket), connectedClients.end());
    }
    closesocket(clientSocket);
    UpdateLogDisplay("A user left the chat!");
    RefreshClientCount();
}

void AcceptNewClients()
{
    UpdateLogDisplay("Server is now listening for connections...");
    while (isServerActive)
    {
        SOCKET newClient = accept(listeningSocket, NULL, NULL);
        if (newClient == INVALID_SOCKET)
        {
            continue;
        }
        {
            std::lock_guard<std::mutex> guard(clientListMutex);
            connectedClients.push_back(newClient);
        }
        RefreshClientCount();
        std::thread clientHandler(HandleClientMessages, newClient);
        clientHandler.detach();
    }
}

LRESULT CALLBACK MainWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
        case WM_CREATE:
        {
            CreateWindow("BUTTON", "Server Configuration", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                10, 10, 420, 80, hwnd, NULL, NULL, NULL);

            MakeLabel(hwnd, "Port:", 20, 30, 40, 20);
            portEntry = CreateWindow("EDIT", "3049",
                WS_CHILD | WS_VISIBLE | WS_BORDER,
                60, 30, 80, 25, hwnd, NULL, NULL, NULL);

            startServerBtn = CreateWindow("BUTTON", "Launch Server",
                WS_CHILD | WS_VISIBLE, 160, 30, 100, 25, hwnd, (HMENU)1, NULL, NULL);
            stopServerBtn = CreateWindow("BUTTON", "Shutdown Server",
                WS_CHILD | WS_VISIBLE, 280, 30, 120, 25, hwnd, (HMENU)2, NULL, NULL);

            CreateWindow("STATIC", "", WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
                10, 100, 420, 2, hwnd, NULL, NULL, NULL);

            clientCountLabel = MakeLabel(hwnd, "Connected Clients: 0", 20, 110, 150, 20);

            clearLogBtn = CreateWindow("BUTTON", "Clear Chat Log",
                WS_CHILD | WS_VISIBLE, 300, 110, 120, 25, hwnd, (HMENU)3, NULL, NULL);

            logArea = CreateWindow("EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                20, 140, 400, 200, hwnd, NULL, NULL, NULL);
            break;
        }

        case WM_CTLCOLORSTATIC:
        {
            if ((HWND)lParam == logArea)
            {
                HDC deviceContext = (HDC)wParam;
                SetBkColor(deviceContext, RGB(220, 255, 220));
                return (LRESULT)CreateSolidBrush(RGB(220, 255, 220));
            }
            break;
        }

        case WM_COMMAND:
        {
            if (LOWORD(wParam) == 1 && !isServerActive)
            {
                char portBuffer[16];
                GetWindowText(portEntry, portBuffer, sizeof(portBuffer));
                if (strlen(portBuffer) == 0)
                {
                    UpdateLogDisplay("Error: Please enter a valid port!");
                    break;
                }
                int selectedPort = atoi(portBuffer);

                WSADATA winsockData;
                WSAStartup(MAKEWORD(2, 2), &winsockData);

                listeningSocket = socket(AF_INET, SOCK_STREAM, 0);
                sockaddr_in serverDetails;
                serverDetails.sin_family = AF_INET;
                serverDetails.sin_port = htons(selectedPort);
                serverDetails.sin_addr.s_addr = INADDR_ANY;

                if (bind(listeningSocket, (sockaddr*)&serverDetails, sizeof(serverDetails)) == SOCKET_ERROR ||
                    listen(listeningSocket, SOMAXCONN) == SOCKET_ERROR)
                {
                    UpdateLogDisplay("Failed to initialize server! Port might be in use.");
                    closesocket(listeningSocket);
                }
                else
                {
                    isServerActive = true;
                    std::thread acceptorThread(AcceptNewClients);
                    acceptorThread.detach();
                    UpdateLogDisplay("Server is up and running!");
                }
            }
            else if (LOWORD(wParam) == 2 && isServerActive)
            {
                isServerActive = false;
                {
                    std::lock_guard<std::mutex> guard(clientListMutex);
                    for (SOCKET client : connectedClients)
                    {
                        closesocket(client);
                    }
                    connectedClients.clear();
                }
                closesocket(listeningSocket);
                listeningSocket = INVALID_SOCKET;
                UpdateLogDisplay("Server has been stopped.");
                RefreshClientCount();
            }
            else if (LOWORD(wParam) == 3)
            {
                SetWindowText(logArea, "");
            }
            break;
        }

        case WM_DESTROY:
        {
            isServerActive = false;
            closesocket(listeningSocket);
            WSACleanup();
            PostQuitMessage(0);
            break;
        }
    }
    return DefWindowProc(hwnd, message, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE appInstance, HINSTANCE, LPSTR, int showCmd)
{
    WNDCLASS windowClass = { 0 };
    windowClass.lpfnWndProc = MainWindowProc;
    windowClass.hInstance = appInstance;
    windowClass.lpszClassName = "UniqueChatServerGUI";
    RegisterClass(&windowClass);

    HWND mainWindow = CreateWindow(
        "UniqueChatServerGUI", "Unique Chat Server",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        450, 380,
        NULL, NULL, appInstance, NULL);

    ShowWindow(mainWindow, showCmd);

    MSG eventMessage;
    while (GetMessage(&eventMessage, NULL, 0, 0))
    {
        TranslateMessage(&eventMessage);
        DispatchMessage(&eventMessage);
    }
    return 0;
}
