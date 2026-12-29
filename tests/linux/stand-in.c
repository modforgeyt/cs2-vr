/* Three small stand-ins for a test under Wine, one source:
 *   -DSTEAM  steam.exe: Proton's own first program. Starts what it is told to, and waits.
 *   -DGAME   cs2.exe: writes down how it was started, and ends when it is told to.
 *   -DHOOK   AfxHookSource2.dll: says that it is in the game, and listens on the mod's pipe.
 * Nothing here is Valve's. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

#ifndef STEAM
static void Note(const wchar_t * name, const wchar_t * text) {
    wchar_t path[MAX_PATH];
    GetEnvironmentVariableW(L"CS2VR_TEST_OUT", path, MAX_PATH);
    wcscat(path, L"\\"); wcscat(path, name);
    FILE * f = _wfopen(path, L"ab");
    if (f) { char utf8[8192]; WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), 0, 0); fprintf(f, "%s\n", utf8); fclose(f); }
}
#endif

#ifdef STEAM
int wmain(int argc, wchar_t ** argv) {
    wchar_t line[8192] = L"";
    for (int i = 1; i < argc; i++) { wcscat(line, i > 1 ? L" \"" : L"\""); wcscat(line, argv[i]); wcscat(line, L"\""); }
    STARTUPINFOW s = { sizeof(s) }; PROCESS_INFORMATION p;
    if (argc < 2 || !CreateProcessW(0, line, 0, 0, TRUE, 0, 0, 0, &s, &p)) { printf("steam.exe: error %lu\n", GetLastError()); return 9; }
    FreeConsole();
    WaitForSingleObject(p.hProcess, INFINITE);
    DWORD code = 9; GetExitCodeProcess(p.hProcess, &code);
    return (int)code;
}
#endif

#ifdef GAME
int wmain(void) {
    static const wchar_t * const names[] = { L"XR_RUNTIME_JSON", L"USRLOCALCSGO", L"AFXVR_MATCH", L"AFXVR_MENU_ROOM", L"CS2VR_PASSWORD", L"CS2VR_STEAM", L"SDL_VIDEODRIVER", L"AFXVR_RANGE" };
    wchar_t text[8192], value[4096];
    Note(L"command.txt", GetCommandLineW());
    for (int i = 0; i < 8; i++) {
        value[0] = 0; GetEnvironmentVariableW(names[i], value, 4096);
        wsprintfW(text, L"%s=", names[i]); wcscat(text, value);
        Note(L"environment.txt", text);
    }
    Note(L"hooked.txt", GetModuleHandleW(L"AfxHookSource2.dll") ? L"yes" : L"no");
    /* What the hook says goes to console.log, and the game runs in game\bin\win64. */
    FILE * f = fopen("..\\..\\csgo\\console.log", "wb");
    if (f) fprintf(f, "AFXVR: runtime \"SteamVR/OpenXR\"\r\nAFXVR: submitting frames to the headset.\r\nAFXVR: speed: 88 of 90 frames a second. | game 5.0 ms\r\nsomebody at 192.168.1.9 joined\r\n");
    if (f) fclose(f);
    wchar_t end[MAX_PATH]; GetEnvironmentVariableW(L"CS2VR_TEST_OUT", end, MAX_PATH); wcscat(end, L"\\end");
    for (int i = 0; i < 1200 && GetFileAttributesW(end) == INVALID_FILE_ATTRIBUTES; i++) Sleep(100);
    /* What is in that file is what the game ends with: nothing, or the number of a crash. */
    unsigned code = 0;
    f = _wfopen(end, L"rb");
    if (f) { if (1 != fscanf(f, "%x", &code)) code = 0; fclose(f); }
    ExitProcess(code);
}
#endif

#ifdef HOOK
static DWORD WINAPI Pipe(void * unused) {
    (void)unused;
    for (;;) {
        HANDLE p = CreateNamedPipeW(L"\\\\.\\pipe\\cs2vr", PIPE_ACCESS_INBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 512, 512, 0, 0);
        if (p == INVALID_HANDLE_VALUE) return 1;
        if (ConnectNamedPipe(p, 0) || GetLastError() == ERROR_PIPE_CONNECTED) {
            char text[512]; DWORD n = 0; wchar_t wide[512];
            if (ReadFile(p, text, 511, &n, 0)) { text[n] = 0; for (DWORD i = 0; i < n; i++) if (text[i] == '\n') text[i] = 0; MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, 512); Note(L"orders.txt", wide); }
        }
        CloseHandle(p);
    }
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, void * unused) {
    (void)self; (void)unused;
    if (why == DLL_PROCESS_ATTACH) CreateThread(0, 0, Pipe, 0, 0, 0);
    return TRUE;
}
#endif
