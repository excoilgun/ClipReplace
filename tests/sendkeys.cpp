#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <cstdlib>

static void SendKeyCombo(WORD mod, WORD key) {
    INPUT in[4]{};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = mod;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = key;
    in[2].type = INPUT_KEYBOARD;
    in[2].ki.wVk = key;
    in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD;
    in[3].ki.wVk = mod;
    in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

int wmain(int argc, wchar_t** argv) {
    const int count = argc > 1 ? _wtoi(argv[1]) : 3;
    const int gap = argc > 2 ? _wtoi(argv[2]) : 100;
    if (HWND h = FindWindowW(L"ClipReplaceTestSource", nullptr)) {
        SetForegroundWindow(h);
        Sleep(150);
    }
    SendKeyCombo(VK_CONTROL, 'A');
    Sleep(150);
    for (int i = 0; i < count; ++i) {
        SendKeyCombo(VK_CONTROL, 'C');
        Sleep(gap);
    }
    return 0;
}
