#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>

#pragma comment(lib, "ws2_32.lib")

SOCKET sockClient = INVALID_SOCKET;
bool isConnected = false;

HWND ipField, portField, msgField, btnConnect, btnSend, logDisplay;

HWND CreateLabel(HWND parent, const char* text, int x, int y, int w, int h)
{
    return CreateWindow("STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, h, parent, NULL, NULL, NULL);
}

void AppendToLog(const char* message)
{
    int textLen = GetWindowTextLength(logDisplay);
    SendMessage(logDisplay, EM_SETSEL, textLen, textLen);
    SendMessage(logDisplay, EM_REPLACESEL, 0, (LPARAM)message);
    SendMessage(logDisplay, EM_REPLACESEL, 0, (LPARAM)"\r\n");
}

DWORD WINAPI ReceiveMessages(LPVOID param)
{
    char recvBuffer[512];
    while (isConnected)
    {
        int recvBytes = recv(sockClient, recvBuffer, sizeof(recvBuffer) - 1, 0);
        if (recvBytes <= 0)
        {
            AppendToLog("Disconnected from server.");
            isConnected = false;
            break;
        }
        recvBuffer[recvBytes] = '\0';
        AppendToLog(recvBuffer);
    }
    return 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
        case WM_CREATE:
        {
            logDisplay = CreateWindow("EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                20, 200, 500, 200, hwnd, NULL, NULL, NULL);

            CreateWindow("STATIC", "", WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
                10, 180, 520, 2, hwnd, NULL, NULL, NULL);

            CreateWindow("BUTTON", "Chat Section", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                10, 100, 520, 80, hwnd, NULL, NULL, NULL);

            CreateLabel(hwnd, "Your Message:", 20, 120, 80, 20);
            msgField = CreateWindow("EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 120, 300, 25, hwnd, NULL, NULL, NULL);

            btnSend = CreateWindow("BUTTON", "Send Message",
                WS_CHILD | WS_VISIBLE, 420, 120, 100, 25, hwnd, (HMENU)2, NULL, NULL);

            CreateWindow("BUTTON", "Connection Setup", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                10, 10, 520, 80, hwnd, NULL, NULL, NULL);

            CreateLabel(hwnd, "Server IP:", 20, 30, 70, 20);
            ipField = CreateWindow("EDIT", "127.0.0.1",
                WS_CHILD | WS_VISIBLE | WS_BORDER,
                90, 30, 120, 25, hwnd, NULL, NULL, NULL);

            CreateLabel(hwnd, "Port Number:", 230, 30, 90, 20);
            portField = CreateWindow("EDIT", "3049",
                WS_CHILD | WS_VISIBLE | WS_BORDER,
                320, 30, 80, 25, hwnd, NULL, NULL, NULL);

            btnConnect = CreateWindow("BUTTON", "Establish Connection",
                WS_CHILD | WS_VISIBLE, 420, 30, 100, 25, hwnd, (HMENU)1, NULL, NULL);
            break;
        }

        case WM_CTLCOLORSTATIC:
        {
            if ((HWND)lParam == logDisplay)
            {
                HDC hdc = (HDC)wParam;
                SetBkColor(hdc, RGB(220, 240, 255));
                return (LRESULT)CreateSolidBrush(RGB(220, 240, 255));
            }
            break;
        }

        case WM_COMMAND:
        {
            if (LOWORD(wParam) == 1 && !isConnected)
            {
                char ipAddr[32], portText[16];
                GetWindowText(ipField, ipAddr, sizeof(ipAddr));
                GetWindowText(portField, portText, sizeof(portText));

                if (strlen(ipAddr) == 0 || strlen(portText) == 0)
                {
                    AppendToLog("Error: IP and Port cannot be empty!");
                    break;
                }

                int portNum = atoi(portText);
                WSADATA wsaData;
                WSAStartup(MAKEWORD(2, 2), &wsaData);

                sockClient = socket(AF_INET, SOCK_STREAM, 0);
                sockaddr_in serverInfo;
                serverInfo.sin_family = AF_INET;
                serverInfo.sin_port = htons(portNum);
                inet_pton(AF_INET, ipAddr, &serverInfo.sin_addr);

                AppendToLog("Attempting to connect...");
                if (connect(sockClient, (sockaddr*)&serverInfo, sizeof(serverInfo)) == SOCKET_ERROR)
                {
                    AppendToLog("Connection failed! Check IP/Port.");
                    closesocket(sockClient);
                }
                else
                {
                    isConnected = true;
                    AppendToLog("Successfully connected!");
                    CreateThread(NULL, 0, ReceiveMessages, NULL, 0, NULL);
                }
            }

            if (LOWORD(wParam) == 2 && isConnected)
            {
                char userMsg[256];
                GetWindowText(msgField, userMsg, sizeof(userMsg));
                if (strlen(userMsg) > 0)
                {
                    send(sockClient, userMsg, strlen(userMsg), 0);
                    AppendToLog((std::string("You said: ") + userMsg).c_str());
                    SetWindowText(msgField, "");
                }
            }
            break;
        }

        case WM_DESTROY:
        {
            isConnected = false;
            closesocket(sockClient);
            WSACleanup();
            PostQuitMessage(0);
            break;
        }
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "ChatAppGUI";
    RegisterClass(&wc);

    HWND mainWindow = CreateWindow(
        "ChatAppGUI", "Advanced Chat Client",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        550, 450,
        NULL, NULL, hInstance, NULL);

    ShowWindow(mainWindow, nCmdShow);

    MSG messageLoop;
    while (GetMessage(&messageLoop, NULL, 0, 0))
    {
        TranslateMessage(&messageLoop);
        DispatchMessage(&messageLoop);
    }
    return 0;
}
