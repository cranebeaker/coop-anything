#ifndef WIN_MIN_H
#define WIN_MIN_H

typedef unsigned long DWORD;
typedef unsigned short WORD;
typedef unsigned char BYTE;
typedef unsigned int UINT;
typedef int BOOL;
typedef long HRESULT;
typedef void* HANDLE;
typedef void* HMODULE;
typedef void* HINSTANCE;
typedef void* LPVOID;
typedef const void* LPCVOID;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef unsigned __int64 uintptr_t;
typedef unsigned __int64 size_t;

#define NULL ((void*)0)
#define TRUE 1
#define FALSE 0
#define S_OK ((HRESULT)0L)
#define E_FAIL ((HRESULT)0x80004005L)

#define INVALID_HANDLE_VALUE ((HANDLE)(long long)-1)
#define GENERIC_READ    (0x80000000L)
#define GENERIC_WRITE   (0x40000000L)
#define FILE_APPEND_DATA 0x0004
#define FILE_SHARE_READ 0x00000001
#define FILE_SHARE_WRITE 0x00000002
#define CREATE_ALWAYS   2
#define OPEN_EXISTING   3
#define OPEN_ALWAYS     4
#define ERROR_FILE_NOT_FOUND 2
#define FILE_ATTRIBUTE_NORMAL 0x00000080
#define FILE_END        2

#define PAGE_READWRITE 0x04
#define PAGE_EXECUTE_READ 0x20
#define PAGE_EXECUTE_READWRITE 0x40
#define PAGE_ANY_READ 0xEE  /* READONLY, READWRITE, WRITECOPY and their EXECUTE forms */
#define PAGE_GUARD  0x100
#define MEM_COMMIT  0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000

#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0

typedef struct _SYSTEMTIME {
    WORD wYear;
    WORD wMonth;
    WORD wDayOfWeek;
    WORD wDay;
    WORD wHour;
    WORD wMinute;
    WORD wSecond;
    WORD wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;

typedef struct _MEMORY_BASIC_INFORMATION {
    void*  BaseAddress;
    void*  AllocationBase;
    DWORD  AllocationProtect;
    DWORD  __alignment1;
    size_t RegionSize;
    DWORD  State;
    DWORD  Protect;
    DWORD  Type;
    DWORD  __alignment2;
} MEMORY_BASIC_INFORMATION;

typedef struct _GUID {
    unsigned long  Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char  Data4[8];
} GUID;
typedef const GUID *REFIID;

#define WINAPI __stdcall

#ifdef __cplusplus
extern "C" {
#endif

__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(LPCSTR lpModuleName);
__declspec(dllimport) void* WINAPI GetProcAddress(HMODULE hModule, LPCSTR lpProcName);
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(LPCSTR lpLibFileName);
__declspec(dllimport) DWORD WINAPI GetSystemDirectoryA(LPSTR lpBuffer, DWORD uSize);
__declspec(dllimport) DWORD WINAPI GetModuleFileNameA(HMODULE hModule, LPSTR lpFilename, DWORD nSize);
__declspec(dllimport) DWORD WINAPI GetCurrentProcessId(void);
__declspec(dllimport) void WINAPI Sleep(DWORD dwMilliseconds);
__declspec(dllimport) BOOL WINAPI DisableThreadLibraryCalls(HMODULE hLibModule);
__declspec(dllimport) HANDLE WINAPI CreateThread(void* lpThreadAttributes, size_t dwStackSize, DWORD (WINAPI *lpStartAddress)(LPVOID), LPVOID lpParameter, DWORD dwCreationFlags, DWORD* lpThreadId);
__declspec(dllimport) HANDLE WINAPI CreateFileA(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, void* lpSecurityAttributes, DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);
__declspec(dllimport) DWORD WINAPI GetLastError(void);
__declspec(dllimport) BOOL WINAPI ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead, DWORD* lpNumberOfBytesRead, void* lpOverlapped);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD nNumberOfBytesToWrite, DWORD* lpNumberOfBytesWritten, void* lpOverlapped);
__declspec(dllimport) DWORD WINAPI SetFilePointer(HANDLE hFile, long lDistanceToMove, long* lpDistanceToMoveHigh, DWORD dwMoveMethod);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE hObject);
__declspec(dllimport) void WINAPI GetLocalTime(LPSYSTEMTIME lpSystemTime);
__declspec(dllimport) BOOL WINAPI VirtualProtect(LPVOID lpAddress, size_t dwSize, DWORD flNewProtect, DWORD* lpflOldProtect);
__declspec(dllimport) LPVOID WINAPI VirtualAlloc(LPVOID lpAddress, size_t dwSize, DWORD flAllocationType, DWORD flProtect);
__declspec(dllimport) BOOL WINAPI VirtualFree(LPVOID lpAddress, size_t dwSize, DWORD dwFreeType);
__declspec(dllimport) size_t WINAPI VirtualQuery(LPCVOID lpAddress, MEMORY_BASIC_INFORMATION* lpBuffer, size_t dwLength);
__declspec(dllimport) BOOL WINAPI FlushInstructionCache(HANDLE hProcess, LPCVOID lpBaseAddress, size_t dwSize);
__declspec(dllimport) DWORD WINAPI GetTickCount(void);
__declspec(dllimport) DWORD WINAPI GetEnvironmentVariableA(LPCSTR lpName, LPSTR lpBuffer, DWORD nSize);
__declspec(dllimport) BOOL WINAPI SetEnvironmentVariableA(LPCSTR lpName, LPCSTR lpValue);
__declspec(dllimport) HANDLE WINAPI GetStdHandle(DWORD nStdHandle);
__declspec(dllimport) void WINAPI ExitProcess(UINT uExitCode);

__declspec(dllimport) HANDLE WINAPI GlobalAlloc(UINT uFlags, size_t dwBytes);
__declspec(dllimport) HANDLE WINAPI GlobalFree(HANDLE hMem);
__declspec(dllimport) LPVOID WINAPI GlobalLock(HANDLE hMem);
__declspec(dllimport) BOOL WINAPI GlobalUnlock(HANDLE hMem);
__declspec(dllimport) size_t WINAPI GlobalSize(HANDLE hMem);
__declspec(dllimport) BOOL WINAPI OpenClipboard(HANDLE hWndNewOwner);
__declspec(dllimport) BOOL WINAPI CloseClipboard(void);
__declspec(dllimport) BOOL WINAPI EmptyClipboard(void);
__declspec(dllimport) HANDLE WINAPI SetClipboardData(UINT uFormat, HANDLE hMem);
__declspec(dllimport) HANDLE WINAPI GetClipboardData(UINT uFormat);
__declspec(dllimport) HANDLE WINAPI GetActiveWindow(void);
__declspec(dllimport) BOOL WINAPI PostMessageA(HANDLE hWnd, UINT Msg, unsigned long long wParam, long long lParam);
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define VK_BACK 0x08
#define VK_RETURN 0x0D
#define VK_ESCAPE 0x1B
#define VK_LEFT 0x25
#define VK_DOWN 0x28
#define GMEM_MOVEABLE 0x0002
#define CF_TEXT 1
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE  ((DWORD)-12)

#ifdef __cplusplus
}
#endif

#endif // WIN_MIN_H
