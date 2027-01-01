/* Start the installed executable by its full name. Inherit the profile
   lock and standard streams. Keep the pipe writer in the controller. */
#include "files.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../win_long.h"
#include <stdio.h>
#include <wchar.h>

int SpEnv(const char *name, const char *value)
{
    wchar_t key[SP_PATH], text[SP_PATH];
    if (!SpWide(key, name) || !SpWide(text, value ? value : "")) return 0;
    return SetEnvironmentVariableW(key, value ? text : NULL) ||
           (!value && GetLastError() == ERROR_ENVVAR_NOT_FOUND);
}

static HANDLE Output(DWORD stream)
{
    HANDLE copy, process = GetCurrentProcess();
    if (DuplicateHandle(process, GetStdHandle(stream), process, &copy, 0, TRUE, DUPLICATE_SAME_ACCESS))
        return copy;
    SECURITY_ATTRIBUTES attr = {sizeof(attr), NULL, TRUE};
    return CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &attr,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

int SpRun(const char *client, const char *game, const char *home, const SpBuffer *input)
{
    wchar_t exe[SP_PATH], data[SP_PATH], dir[SP_PATH], command[4*SP_PATH + 8];
    if (input->failed || !SpDiskPath(exe, SP_PATH, client) || !SpWide(data, game) ||
        !SpFolderPath(dir, SP_PATH, home) ||
        wcschr(exe, L'"') || wcschr(data, L'"')) return 2;
    /* A trailing backslash inside quotes needs a second backslash,
       including for a drive root such as D:\. */
    int count = swprintf(command, 4*SP_PATH + 8, L"\"%ls\" \"%ls", exe, data);
    if (count < 0) return 2;
    for (size_t i = wcslen(data); i && data[i-1] == L'\\'; --i) command[count++] = L'\\';
    command[count++] = L'"';
    command[count] = 0;

    SECURITY_ATTRIBUTES attr = {sizeof(attr), NULL, TRUE};
    STARTUPINFOW start = {.cb = sizeof(start), .dwFlags = STARTF_USESTDHANDLES};
    PROCESS_INFORMATION process = {0};
    HANDLE writer;
    if (!CreatePipe(&start.hStdInput, &writer, &attr, 0)) return 2;
    start.hStdOutput = Output(STD_OUTPUT_HANDLE);
    start.hStdError = Output(STD_ERROR_HANDLE);
    /* CreateProcess limits the initial working directory even for
       extended paths. The client enters its private home at startup. */
    const wchar_t *initial = wcslen(dir) < MAX_PATH ? dir : NULL;
    int ok = start.hStdOutput != INVALID_HANDLE_VALUE && start.hStdError != INVALID_HANDLE_VALUE &&
             SetHandleInformation(writer, HANDLE_FLAG_INHERIT, 0) &&
             CreateProcessW(exe, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, initial, &start, &process);
    CloseHandle(start.hStdInput);
    if (start.hStdOutput != INVALID_HANDLE_VALUE) CloseHandle(start.hStdOutput);
    if (start.hStdError != INVALID_HANDLE_VALUE) CloseHandle(start.hStdError);
    if (!ok) { CloseHandle(writer); return 2; }
    CloseHandle(process.hThread);
    size_t sent = 0;
    while (sent < input->size) {
        DWORD n;
        if (!WriteFile(writer, input->data+sent, (DWORD)(input->size-sent), &n, NULL) || !n) break;
        sent += n;
    }
    CloseHandle(writer);
    DWORD code;
    ok = WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
         GetExitCodeProcess(process.hProcess, &code) && code <= 255 && (code || sent == input->size);
    CloseHandle(process.hProcess);
    return ok ? (int)code : 2;
}
