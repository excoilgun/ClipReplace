#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <cstring>

int wmain(int argc, wchar_t** argv) {
    HWND h = FindWindowW(L"ClipReplaceHiddenWindow", nullptr);
    if (!h) return 2;
    const bool dbl = argc > 1 && wcscmp(argv[1], L"dbl") == 0;
    PostMessageW(h, WM_APP + 1, 1, dbl ? WM_LBUTTONDBLCLK : WM_RBUTTONUP);
    return 0;
}
