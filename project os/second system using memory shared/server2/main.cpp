#include <windows.h>
#include <string>
#include <cstdio>
#include <cstring>
#include <commctrl.h>

#pragma comment(lib, "comctl32.lib")

#define SHARED_MEMORY_NAME "Global\\UniqueChatMemory"
#define MUTEX_LOCK_NAME    "Global\\UniqueChatMutex"
#define EVENT_SIGNAL_NAME  "Global\\UniqueChatEvent"

#define MAX_MSG_COUNT  32
#define MAX_MSG_LENGTH 256

struct SharedChatData
{
    unsigned long long sequenceNumber;
    char messageArray[MAX_MSG_COUNT][MAX_MSG_LENGTH];
};

HWND messageInput = NULL, chatList = NULL;
HWND broadcastButton = NULL, clearButton = NULL, resetButton = NULL;
HWND statusBar = NULL;

HANDLE memoryHandle = NULL, mutexHandle = NULL, eventHandle = NULL;
HANDLE listenerThread = NULL;

SharedChatData* sharedMemory = nullptr;
unsigned long long lastSequence = 0;
bool isActive = true;

HWND CreateStaticText(HWND parent, const char* text, int x, int y, int w, int h)
{
    return CreateWindowA("STATIC", text,
        WS_CHILD | WS_VISIBLE,
        x, y, w, h,
        parent, NULL, GetModuleHandle(NULL), NULL);
}

void UpdateStatusBar()
{
    if (!chatList || !statusBar) return;

    int count = SendMessageA(chatList, LB_GETCOUNT, 0, 0);
    char buf[100];
    sprintf(buf, "Messages: %d | SHM Active", count);
    SendMessageA(statusBar, SB_SETTEXT, 0, (LPARAM)buf);
}

void DisplayMessage(const char* message)
{
    if (!chatList) return;

    SendMessageA(chatList, LB_ADDSTRING, 0, (LPARAM)message);
    UpdateStatusBar();
}

DWORD WINAPI MessageListener(LPVOID)
{
    while (isActive)
    {
        WaitForSingleObject(eventHandle, INFINITE);
        WaitForSingleObject(mutexHandle, INFINITE);

        while (lastSequence < sharedMemory->sequenceNumber)
        {
            lastSequence++;
            unsigned int idx = (unsigned int)(lastSequence % MAX_MSG_COUNT);
            DisplayMessage(sharedMemory->messageArray[idx]);
        }

        ReleaseMutex(mutexHandle);
        ResetEvent(eventHandle);
    }
    return 0;
}

void BroadcastFromServer()
{
    char text[MAX_MSG_LENGTH] = {};
    GetWindowTextA(messageInput, text, MAX_MSG_LENGTH);

    if (strlen(text) == 0) return;

    WaitForSingleObject(mutexHandle, INFINITE);

    sharedMemory->sequenceNumber++;
    unsigned int idx = (unsigned int)(sharedMemory->sequenceNumber % MAX_MSG_COUNT);

    std::string msg = "Server Broadcast: ";
    msg += text;

    strncpy(sharedMemory->messageArray[idx], msg.c_str(), MAX_MSG_LENGTH - 1);
    sharedMemory->messageArray[idx][MAX_MSG_LENGTH - 1] = '\0';

    ReleaseMutex(mutexHandle);
    SetEvent(eventHandle);

    SetWindowTextA(messageInput, "");
}

void ClearAllMessages()
{
    if (MessageBoxA(NULL, "Clear all messages?", "Confirm", MB_YESNO) == IDYES)
    {
        SendMessageA(chatList, LB_RESETCONTENT, 0, 0);
        UpdateStatusBar();
    }
}

void ResetSharedMemory()
{
    if (MessageBoxA(NULL, "Reset SHM?", "Confirm", MB_YESNO) != IDYES) return;

    WaitForSingleObject(mutexHandle, INFINITE);

    sharedMemory->sequenceNumber = 0;
    for (int i = 0; i < MAX_MSG_COUNT; i++)
        sharedMemory->messageArray[i][0] = '\0';

    ReleaseMutex(mutexHandle);

    SendMessageA(chatList, LB_RESETCONTENT, 0, 0);
    DisplayMessage("SHM Reset Complete!");
}

void ProcessMenu(HWND hwnd, WPARAM wParam)
{
    switch (LOWORD(wParam))
    {
    case 101: PostMessage(hwnd, WM_CLOSE, 0, 0); break;
    case 102: MessageBoxA(hwnd, "Shared Memory Chat Server\nVersion 3.0", "About", MB_OK); break;
    case 103: ClearAllMessages(); break;
    case 104: ResetSharedMemory(); break;
    }
}

LRESULT CALLBACK MainWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        HMENU mainMenu = CreateMenu();
        HMENU fileMenu = CreatePopupMenu();
        HMENU toolsMenu = CreatePopupMenu();

        AppendMenuA(fileMenu, MF_STRING, 101, "Exit");
        AppendMenuA(fileMenu, MF_STRING, 102, "About");
        AppendMenuA(toolsMenu, MF_STRING, 103, "Clear Messages");
        AppendMenuA(toolsMenu, MF_STRING, 104, "Reset SHM");

        AppendMenuA(mainMenu, MF_POPUP, (UINT_PTR)fileMenu, "File");
        AppendMenuA(mainMenu, MF_POPUP, (UINT_PTR)toolsMenu, "Tools");
        SetMenu(hwnd, mainMenu);

        statusBar = CreateWindowExA(
            0, STATUSCLASSNAMEA, "",
            WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0, 0, 0, 0,
            hwnd, (HMENU)0, GetModuleHandle(NULL), NULL);

        CreateStaticText(hwnd, "Broadcast Message:", 20, 10, 150, 20);

        messageInput = CreateWindowA("EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER,
            20, 30, 350, 25,
            hwnd, NULL, GetModuleHandle(NULL), NULL);

        broadcastButton = CreateWindowA("BUTTON", "Broadcast",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            380, 30, 100, 25,
            hwnd, (HMENU)1, GetModuleHandle(NULL), NULL);

        clearButton = CreateWindowA("BUTTON", "Clear All",
            WS_CHILD | WS_VISIBLE,
            20, 70, 100, 25,
            hwnd, (HMENU)2, GetModuleHandle(NULL), NULL);

        resetButton = CreateWindowA("BUTTON", "Reset SHM",
            WS_CHILD | WS_VISIBLE,
            130, 70, 100, 25,
            hwnd, (HMENU)3, GetModuleHandle(NULL), NULL);

        CreateStaticText(hwnd, "Received Messages:", 20, 110, 200, 20);

        chatList = CreateWindowA("LISTBOX", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL,
            20, 130, 500, 250,
            hwnd, NULL, GetModuleHandle(NULL), NULL);

        UpdateStatusBar();
        DisplayMessage("Server Started! Ready for broadcasts.");
        break;
    }

    case WM_COMMAND:
        if (LOWORD(wParam) == 1) BroadcastFromServer();
        else if (LOWORD(wParam) == 2) ClearAllMessages();
        else if (LOWORD(wParam) == 3) ResetSharedMemory();
        else ProcessMenu(hwnd, wParam);
        break;

    case WM_SIZE:
        SendMessageA(statusBar, WM_SIZE, 0, 0);
        break;

    case WM_DESTROY:
        isActive = false;
        if (listenerThread) WaitForSingleObject(listenerThread, 500);

        if (sharedMemory) UnmapViewOfFile(sharedMemory);
        if (memoryHandle) CloseHandle(memoryHandle);
        if (mutexHandle) CloseHandle(mutexHandle);
        if (eventHandle) CloseHandle(eventHandle);

        PostQuitMessage(0);
        break;

    default:
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int APIENTRY WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow)
{
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    memoryHandle = CreateFileMappingA(
        INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
        0, sizeof(SharedChatData), SHARED_MEMORY_NAME);

    sharedMemory = (SharedChatData*)MapViewOfFile(
        memoryHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedChatData));

    if (GetLastError() != ERROR_ALREADY_EXISTS)
    {
        sharedMemory->sequenceNumber = 0;
        ZeroMemory(sharedMemory->messageArray, sizeof(sharedMemory->messageArray));
    }

    mutexHandle = CreateMutexA(NULL, FALSE, MUTEX_LOCK_NAME);
    eventHandle = CreateEventA(NULL, TRUE, FALSE, EVENT_SIGNAL_NAME);

    WNDCLASSA wc = {};
    wc.lpfnWndProc = MainWindowProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "ChatServerWnd";

    RegisterClassA(&wc);

    HWND hwnd = CreateWindowA(
        "ChatServerWnd", "Shared Memory Chat Server",
        WS_OVERLAPPEDWINDOW,
        200, 200, 600, 500,
        NULL, NULL, hInst, NULL);

    ShowWindow(hwnd, nCmdShow);

    listenerThread = CreateThread(NULL, 0, MessageListener, NULL, 0, NULL);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}
