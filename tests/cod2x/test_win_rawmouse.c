/* Build with MinGW and the Windows client's SDL headers. This test opens no window. */
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <assert.h>
#include <stdio.h>

static RAWINPUT nextRecord;
static BOOL readFails;

static UINT WINAPI TestGetRawInputData(HRAWINPUT input, UINT command, LPVOID data, PUINT size, UINT headerSize)
{
    assert(input == (HRAWINPUT)&nextRecord);
    assert(command == RID_INPUT && *size == sizeof(nextRecord) && headerSize == sizeof(RAWINPUTHEADER));
    if (readFails)
        return (UINT)-1;
    *(RAWINPUT *)data = nextRecord;
    return sizeof(nextRecord);
}

static HWND gameWindow, registeredWindow;
static int registrations;

static BOOL WINAPI TestRegisterRawInputDevices(const RAWINPUTDEVICE *devices, UINT count, UINT size)
{
    assert(count == 1 && size == sizeof(*devices));
    assert(devices->usUsagePage == 1 && devices->usUsage == 2);
    assert(devices->dwFlags == 0);
    registeredWindow = devices->hwndTarget;
    ++registrations;
    return TRUE;
}

#define RegisterRawInputDevices TestRegisterRawInputDevices
#define GetRawInputData TestGetRawInputData
#include "../../src/win32/win_rawmouse.c"
#undef GetRawInputData
#undef RegisterRawInputDevices

void *Win_GameWindow(void)
{
    return gameWindow;
}

static void Feed(DWORD type, USHORT flags, LONG x, LONG y)
{
    nextRecord.header.dwType = type;
    nextRecord.data.mouse.usFlags = flags;
    nextRecord.data.mouse.lLastX = x;
    nextRecord.data.mouse.lLastY = y;
    Win_RawMouseInput((LPARAM)&nextRecord);
}

static void ExpectMotion(int x, int y, uint64_t count)
{
    int dx, dy;
    int moved = MacRawMouse_Read(&dx, &dy);
    assert(dx == x && dy == y && moved == (x != 0 || y != 0));
    assert(MacRawMouse_EventCount() == count);
}

int main(void)
{
    InitializeCriticalSection(&mouseLock);
    lockReady = 1;
    MacRawMouse_SetActive(1);

    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_RELATIVE, -7, 5);
    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_ABSOLUTE, 30000, 20000);
    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 60000, 45000);
    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_RELATIVE | MOUSE_ATTRIBUTES_CHANGED, 4, -3);
    ExpectMotion(-3, 2, 2);

    Feed(RIM_TYPEKEYBOARD, MOUSE_MOVE_RELATIVE, 100, 100);
    readFails = TRUE;
    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_RELATIVE, 100, 100);
    readFails = FALSE;
    ExpectMotion(0, 0, 2);

    MacRawMouse_SetActive(0);
    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_RELATIVE, 10, 10);
    ExpectMotion(0, 0, 3);
    MacRawMouse_SetActive(1);
    Feed(RIM_TYPEMOUSE, MOUSE_MOVE_RELATIVE, 12, -9);
    ExpectMotion(12, -9, 4);

    /* The main-window hook must forget motion queued before focus was
       lost, ignore background movement and resume on the first new report. */
    mode = 2;
    gameWindow = (HWND)(UINT_PTR)1;
    MacRawMouse_SetActive(1);
    assert(registrations == 1 && registeredWindow == gameWindow);
    Win_RawMouseHook(NULL, gameWindow, WM_INPUT, 0, (Sint64)(UINT_PTR)&nextRecord);
    MacRawMouse_SetActive(0);
    Win_RawMouseHook(NULL, gameWindow, WM_INPUT, 0, (Sint64)(UINT_PTR)&nextRecord);
    ExpectMotion(0, 0, 6);
    MacRawMouse_SetActive(1);
    assert(registrations == 1);
    Win_RawMouseHook(NULL, gameWindow, WM_INPUT, 0, (Sint64)(UINT_PTR)&nextRecord);
    ExpectMotion(12, -9, 7);

    MacRawMouse_SetActive(0);
    gameWindow = (HWND)(UINT_PTR)2;
    MacRawMouse_SetActive(1);
    assert(registrations == 2 && registeredWindow == gameWindow);
    Win_RawMouseHook(NULL, gameWindow, WM_INPUT, 0, (Sint64)(UINT_PTR)&nextRecord);
    ExpectMotion(12, -9, 8);

    DeleteCriticalSection(&mouseLock);
    puts("PASS raw mouse records");
    return 0;
}
