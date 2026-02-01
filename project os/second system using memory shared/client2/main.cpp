#include <windows.h>
#include <string>
#include <vector>
#include <thread>

#define SHARED_MEMORY_NAME "Global\\UniqueChatMemory"
#define MUTEX_LOCK_NAME "Global\\UniqueChatMutex"
#define EVENT_SIGNAL_NAME "Global\\UniqueChatEvent"

#define MAX_MSG_COUNT 32
#define MAX_MSG_LENGTH 256

struct SharedMemoryData
{
    unsigned long long sequenceNumber;
    char messageArray[MAX_MSG_COUNT][MAX_MSG_LENGTH];
};

HWND inputField, messageList, sendButton, clearButton, changeNameButton;
HANDLE memoryHandle, mutexHandle, eventHandle;
SharedMemoryData* sharedMemory;
unsigned long long lastSequence = 0;
bool isRunning = true;
std::string userName;

HWND nameInputField;
bool nameEntered = false;

LRESULT CALLBACK NameInputWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
        case WM_COMMAND:
            if (LOWORD(wParam) == 1)
            {
                char buffer[64];
                GetWindowTextA(nameInputField, buffer, 64);
                userName = buffer;
                if (userName.empty()) userName = "Anonymous";
                nameEntered = true;
                DestroyWindow(hwnd);
            }
            break;
        case WM_CLOSE:
            if (!nameEntered) userName = "Anonymous";
            nameEntered = true;
            DestroyWindow(hwnd);
            break;
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

void NameInputThread(HINSTANCE appInstance)
{
    WNDCLASSA windowClass = {0};
    windowClass.lpfnWndProc = NameInputWindowProc;
    windowClass.hInstance = appInstance;
    windowClass.lpszClassName = "NameInputWindow";
    RegisterClassA(&windowClass);

    HWND nameWindow = CreateWindowA("NameInputWindow", "Set Your Username",
        WS_OVERLAPPEDWINDOW, 500, 300, 320, 140, NULL, NULL, appInstance, NULL);

    nameInputField = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER,
        20, 20, 260, 25, nameWindow, NULL, appInstance, NULL);

    CreateWindowA("BUTTON", "Confirm", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
        100, 60, 100, 25, nameWindow, (HMENU)1, appInstance, NULL);

    ShowWindow(nameWindow, SW_SHOW);

    MSG eventMsg;
    while (!nameEntered)
    {
        while (PeekMessage(&eventMsg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&eventMsg);
            DispatchMessage(&eventMsg);
        }
        Sleep(10);
    }
}

void AppendMessageToList(const char* message)
{
    SendMessageA(messageList, LB_ADDSTRING, 0, (LPARAM)message);
}

DWORD WINAPI MessageReceiver(LPVOID param)
{
    while (isRunning)
    {
        WaitForSingleObject(eventHandle, INFINITE);
        WaitForSingleObject(mutexHandle, INFINITE);

        while (lastSequence < sharedMemory->sequenceNumber)
        {
            lastSequence++;
            unsigned int msgIndex = lastSequence % MAX_MSG_COUNT;
            AppendMessageToList(sharedMemory->messageArray[msgIndex]);
        }

        ReleaseMutex(mutexHandle);
    }
    return 0;
}

void DispatchUserMessage()
{
    char messageText[MAX_MSG_LENGTH];
    GetWindowTextA(inputField, messageText, MAX_MSG_LENGTH);
    if (strlen(messageText) == 0) return;

    WaitForSingleObject(mutexHandle, INFINITE);

    sharedMemory->sequenceNumber++;
    unsigned int msgIndex = sharedMemory->sequenceNumber % MAX_MSG_COUNT;

    std::string fullMessage = userName + ": " + messageText;
    size_t messageLen = fullMessage.size();
    if (messageLen >= MAX_MSG_LENGTH) messageLen = MAX_MSG_LENGTH - 1;

    memcpy(sharedMemory->messageArray[msgIndex], fullMessage.c_str(), messageLen);
    sharedMemory->messageArray[msgIndex][messageLen] = '\0';

    ReleaseMutex(mutexHandle);
    SetEvent(eventHandle);

    SetWindowTextA(inputField, "");
}

void ChangeUserName(HWND mainWindow)
{
    if (MessageBoxA(mainWindow, "Enter new username:", "Change Name", MB_OKCANCEL) == IDOK)
    {
        char buffer[64];
        GetWindowTextA(inputField, buffer, 64);
        userName = buffer;
        if (userName.empty()) userName = "Anonymous";

        std::string title = "Unique Shared Memory Client - " + userName;
        SetWindowTextA(mainWindow, title.c_str());
    }
}

LRESULT CALLBACK MainWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
        case WM_COMMAND:
            if (LOWORD(wParam) == 1) DispatchUserMessage();
            else if (LOWORD(wParam) == 2) SendMessageA(messageList, LB_RESETCONTENT, 0, 0);
            else if (LOWORD(wParam) == 3) ChangeUserName(hwnd);
            break;

        case WM_CTLCOLORLISTBOX:
            if ((HWND)lParam == messageList)
            {
                HDC deviceContext = (HDC)wParam;
                SetBkColor(deviceContext, RGB(240, 240, 240));
                return (LRESULT)CreateSolidBrush(RGB(240, 240, 240));
            }
            break;

        case WM_DESTROY:
            isRunning = false;
            UnmapViewOfFile(sharedMemory);
            CloseHandle(memoryHandle);
            CloseHandle(mutexHandle);
            CloseHandle(eventHandle);
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int APIENTRY WinMain(HINSTANCE appInstance, HINSTANCE, LPSTR, int showCmd)
{
    std::thread nameThread(NameInputThread, appInstance);
    while (!nameEntered) Sleep(10);
    nameThread.join();

    memoryHandle = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0,
        sizeof(SharedMemoryData), SHARED_MEMORY_NAME);
    sharedMemory = (SharedMemoryData*)MapViewOfFile(memoryHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedMemoryData));
    mutexHandle = CreateMutexA(NULL, FALSE, MUTEX_LOCK_NAME);
    eventHandle = CreateEventA(NULL, TRUE, FALSE, EVENT_SIGNAL_NAME);

    WNDCLASSA windowClass = {0};
    windowClass.lpfnWndProc = MainWindowProc;
    windowClass.hInstance = appInstance;
    windowClass.lpszClassName = "UniqueChatClientWindow";
    RegisterClassA(&windowClass);

    std::string windowTitle = "Unique Shared Memory Client - " + userName;
    HWND mainWindow = CreateWindowA("UniqueChatClientWindow", windowTitle.c_str(),
        WS_OVERLAPPEDWINDOW, 200, 200, 550, 450, NULL, NULL, appInstance, NULL);

    CreateWindowA("STATIC", "Type your message:", WS_CHILD | WS_VISIBLE, 20, 10, 120, 20, mainWindow, NULL, appInstance, NULL);
    inputField = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 20, 30, 350, 25, mainWindow, NULL, appInstance, NULL);
    sendButton = CreateWindowA("BUTTON", "Send Message", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 380, 30, 120, 25, mainWindow, (HMENU)1, appInstance, NULL);
    changeNameButton = CreateWindowA("BUTTON", "Change Name", WS_CHILD | WS_VISIBLE, 20, 70, 100, 25, mainWindow, (HMENU)3, appInstance, NULL);
    clearButton = CreateWindowA("BUTTON", "Clear Messages", WS_CHILD | WS_VISIBLE, 130, 70, 120, 25, mainWindow, (HMENU)2, appInstance, NULL);
    CreateWindowA("STATIC", "Chat Messages:", WS_CHILD | WS_VISIBLE, 20, 110, 100, 20, mainWindow, NULL, appInstance, NULL);
    messageList = CreateWindowA("LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_BORDER | LBS_NOTIFY | WS_VSCROLL, 20, 130, 480, 250, mainWindow, NULL, appInstance, NULL);

    ShowWindow(mainWindow, showCmd);
    AppendMessageToList("Welcome to the unique chat client!");
    CreateThread(NULL, 0, MessageReceiver, NULL, 0, NULL);

    MSG eventMessage;
    while (GetMessage(&eventMessage, NULL, 0, 0))
    {
        TranslateMessage(&eventMessage);
        DispatchMessage(&eventMessage);
    }

    isRunning = false;
    return 0;
}
