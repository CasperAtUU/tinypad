/*
 * tinypad_fixed.c — minimal Notepad replacement (Windows)
 * - UTF-8 load/save (fallback to ANSI on decode failure)
 * - No prompts, no tabs, no status bar
 *
 * Build:
 *   gcc -O2 -s -o tinypad.exe tinypad_fixed.c -mwindows -lcomdlg32 -lshell32 -fno-ident
 */

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

enum { ID_EDIT=1, ID_NEW=101, ID_OPEN, ID_SAVE, ID_EXIT, ID_UNDO=201, ID_CUT, ID_COPY, ID_PASTE, ID_SELALL };

static HWND  gEdit, gWnd;
static WCHAR gFile[MAX_PATH];
static HFONT gFont;

static const WCHAR APP[]   = L"TinyPad";
static const WCHAR FILTER[]= L"Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";

static void SetTitle(void){
    const WCHAR *name = gFile[0] ? gFile : L"Untitled";
    const WCHAR *p = name;
    for (const WCHAR *q=name; *q; ++q) if (*q==L'\\' || *q==L'/') p=q+1;
    WCHAR buf[MAX_PATH+16];
    wsprintfW(buf, L"%s — TinyPad", p);
    SetWindowTextW(gWnd, buf);
}

static void DoNew(void){ SetWindowTextW(gEdit, L""); gFile[0]=0; SetTitle(); }

static int Utf8ToWideFallback(const char* in, int inBytes, WCHAR** outW){
    // Strip UTF-8 BOM if present
    if (inBytes >= 3 && (unsigned char)in[0]==0xEF && (unsigned char)in[1]==0xBB && (unsigned char)in[2]==0xBF){
        in += 3; inBytes -= 3;
    }

    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in, inBytes, NULL, 0);
    UINT cp = CP_UTF8;
    if (wlen == 0) {
        cp = CP_ACP;
        wlen = MultiByteToWideChar(cp, 0, in, inBytes, NULL, 0);
        if (wlen == 0) return 0;
    }
    *outW = (WCHAR*)GlobalAlloc(GMEM_FIXED, (wlen+1) * sizeof(WCHAR));
    if (!*outW) return 0;
    MultiByteToWideChar(cp, 0, in, inBytes, *outW, wlen);
    (*outW)[wlen] = 0;
    return 1;
}

static void LoadFile(const WCHAR* path){
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE){ MessageBoxW(gWnd, L"Cannot open file.", APP, MB_ICONERROR); return; }

    DWORD hi=0; DWORD lo = GetFileSize(h, &hi);
    if (lo == INVALID_FILE_SIZE && GetLastError()!=NO_ERROR){ CloseHandle(h); MessageBoxW(gWnd, L"Cannot read file.", APP, MB_ICONERROR); return; }
    if (hi){ CloseHandle(h); MessageBoxW(gWnd, L"File too large.", APP, MB_ICONERROR); return; }

    DWORD size = lo;
    char* buf = (char*)GlobalAlloc(GMEM_FIXED, size ? (size+1) : 1);
    if (!buf){ CloseHandle(h); return; }

    DWORD rd=0;
    if (size && !ReadFile(h, buf, size, &rd, NULL)){ GlobalFree(buf); CloseHandle(h); MessageBoxW(gWnd, L"Cannot read file.", APP, MB_ICONERROR); return; }
    CloseHandle(h);
    buf[rd] = 0;

    WCHAR* w = NULL;
    if (!Utf8ToWideFallback(buf, (int)rd, &w)){ GlobalFree(buf); MessageBoxW(gWnd, L"Cannot decode file.", APP, MB_ICONERROR); return; }
    GlobalFree(buf);

    SetWindowTextW(gEdit, w);
    GlobalFree(w);

    lstrcpynW(gFile, path, MAX_PATH);
    SetTitle();
}

static void SaveFile(void){
    if (!gFile[0]){
        OPENFILENAMEW ofn; ZeroMemory(&ofn, sizeof(ofn));
        WCHAR path[MAX_PATH]=L"";
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner   = gWnd;
        ofn.lpstrFilter = FILTER;
        ofn.lpstrFile   = path;
        ofn.nMaxFile    = MAX_PATH;
        ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY;
        ofn.lpstrDefExt = L"txt";
        if (!GetSaveFileNameW(&ofn)) return;
        lstrcpynW(gFile, path, MAX_PATH);
    }

    int wlen = GetWindowTextLengthW(gEdit) + 1;
    WCHAR* wbuf = (WCHAR*)GlobalAlloc(GMEM_FIXED, (SIZE_T)wlen * sizeof(WCHAR));
    if (!wbuf) return;
    GetWindowTextW(gEdit, wbuf, wlen);

    int ulen = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, NULL, 0, NULL, NULL);
    char* ubuf = (char*)GlobalAlloc(GMEM_FIXED, (SIZE_T)ulen);
    if (!ubuf){ GlobalFree(wbuf); return; }
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, ubuf, ulen, NULL, NULL);
    GlobalFree(wbuf);

    HANDLE h = CreateFileW(gFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE){ GlobalFree(ubuf); MessageBoxW(gWnd, L"Cannot save file.", APP, MB_ICONERROR); return; }

    DWORD wr=0;
    WriteFile(h, ubuf, (DWORD)(ulen-1), &wr, NULL); // omit NUL
    CloseHandle(h);
    GlobalFree(ubuf);
    SetTitle();
}

static void DoOpen(void){
    OPENFILENAMEW ofn; ZeroMemory(&ofn, sizeof(ofn));
    WCHAR path[MAX_PATH]=L"";
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = gWnd;
    ofn.lpstrFilter = FILTER;
    ofn.lpstrFile   = path;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrDefExt = L"txt";
    if (GetOpenFileNameW(&ofn)) LoadFile(path);
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam){
    switch (msg){
    case WM_CREATE: {
        gWnd = hWnd;
        RECT rc; GetClientRect(hWnd, &rc);
        gEdit = CreateWindowExW(0, L"EDIT", NULL,
            WS_CHILD|WS_VISIBLE|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOHIDESEL,
            0,0, rc.right, rc.bottom, hWnd, (HMENU)ID_EDIT, ((LPCREATESTRUCT)lParam)->hInstance, NULL);

        HDC hdc = GetDC(NULL);
        int height = -MulDiv(11, GetDeviceCaps(hdc, LOGPIXELSY), 72);
        ReleaseDC(NULL, hdc);
        gFont = CreateFontW(height,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
        SendMessageW(gEdit, WM_SETFONT, (WPARAM)gFont, FALSE);

        HMENU m = CreateMenu();
        HMENU f = CreatePopupMenu();
        AppendMenuW(f, MF_STRING, ID_NEW,  L"New\tCtrl+N");
        AppendMenuW(f, MF_STRING, ID_OPEN, L"Open...\tCtrl+O");
        AppendMenuW(f, MF_STRING, ID_SAVE, L"Save\tCtrl+S");
        AppendMenuW(f, MF_SEPARATOR, 0, NULL);
        AppendMenuW(f, MF_STRING, ID_EXIT, L"Exit\tEsc");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)f, L"File");

        HMENU e = CreatePopupMenu();
        AppendMenuW(e, MF_STRING, ID_UNDO,   L"Undo\tCtrl+Z");
        AppendMenuW(e, MF_SEPARATOR, 0, NULL);
        AppendMenuW(e, MF_STRING, ID_CUT,    L"Cut\tCtrl+X");
        AppendMenuW(e, MF_STRING, ID_COPY,   L"Copy\tCtrl+C");
        AppendMenuW(e, MF_STRING, ID_PASTE,  L"Paste\tCtrl+V");
        AppendMenuW(e, MF_SEPARATOR, 0, NULL);
        AppendMenuW(e, MF_STRING, ID_SELALL, L"Select All\tCtrl+A");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)e, L"Edit");
        SetMenu(hWnd, m);

        SetTitle();
        return 0;
    }
    case WM_SIZE:
        MoveWindow(gEdit, 0,0, LOWORD(lParam), HIWORD(lParam), TRUE);
        return 0;
    case WM_SETFOCUS:
        SetFocus(gEdit);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam)){
            case ID_NEW:    DoNew(); break;
            case ID_OPEN:   DoOpen(); break;
            case ID_SAVE:   SaveFile(); break;
            case ID_EXIT:   DestroyWindow(hWnd); break;
            case ID_UNDO:   SendMessageW(gEdit, EM_UNDO, 0, 0); break;
            case ID_CUT:    SendMessageW(gEdit, WM_CUT, 0, 0); break;
            case ID_COPY:   SendMessageW(gEdit, WM_COPY, 0, 0); break;
            case ID_PASTE:  SendMessageW(gEdit, WM_PASTE, 0, 0); break;
            case ID_SELALL: SendMessageW(gEdit, EM_SETSEL, 0, -1); break;
        }
        return 0;
    case WM_DESTROY:
        if (gFont) DeleteObject(gFont);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow){
    (void)hPrev; (void)lpCmd;

    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW|CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.lpszClassName = APP;
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    HWND hWnd = CreateWindowExW(0, APP, APP, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, NULL, NULL, hInst, NULL);

    LPWSTR* argv; int argc;
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc > 1) LoadFile(argv[1]);
    LocalFree(argv);

    ACCEL a[] = {
        { FCONTROL|FVIRTKEY, 'N', ID_NEW },
        { FCONTROL|FVIRTKEY, 'O', ID_OPEN },
        { FCONTROL|FVIRTKEY, 'S', ID_SAVE },
        { FVIRTKEY, VK_ESCAPE, ID_EXIT },
    };
    HACCEL hAccel = CreateAcceleratorTableW(a, 4);

    ShowWindow(hWnd, nShow);
    UpdateWindow(hWnd);
    SetFocus(gEdit);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)){
        if (!TranslateAcceleratorW(hWnd, hAccel, &msg)){
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    DestroyAcceleratorTable(hAccel);
    return (int)msg.wParam;
}
