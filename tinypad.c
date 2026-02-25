/*
 * tinypad.c — A minimal text editor for Windows
 * Smaller and faster than Notepad. No fluff.
 *
 * Build:
 *   gcc -O2 -s -o tinypad.exe tinypad.c -mwindows -lcomdlg32 -lshell32 -fno-ident
 */

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

/* ── IDs ─────────────────────────────────────── */
#define ID_EDIT   1
#define ID_NEW    101
#define ID_OPEN   102
#define ID_SAVE   103
#define ID_EXIT   105
#define ID_UNDO   201
#define ID_CUT    202
#define ID_COPY   203
#define ID_PASTE  204
#define ID_SELALL 205

/* ── Globals ─────────────────────────────────── */
static HWND  g_hEdit  = NULL;
static HWND  g_hWnd   = NULL;
static TCHAR g_szFile[MAX_PATH] = TEXT("");
static HFONT g_hFont  = NULL;

static const TCHAR APP_NAME[] = TEXT("TinyPad");
static const TCHAR FILTER[]   = TEXT("Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0");

/* ── Helpers ─────────────────────────────────── */
static void SetTitle(void) {
    TCHAR buf[MAX_PATH + 16];
    const TCHAR *name = g_szFile[0] ? g_szFile : TEXT("Untitled");
    const TCHAR *p = name;
    for (const TCHAR *q = name; *q; q++)
        if (*q == TEXT('\\') || *q == TEXT('/')) p = q + 1;
    wsprintf(buf, TEXT("%s — TinyPad"), p);
    SetWindowText(g_hWnd, buf);
}

static void DoNew(void) {
    SetWindowText(g_hEdit, TEXT(""));
    g_szFile[0] = TEXT('\0');
    SetTitle();
}

static void LoadFile(const TCHAR *path) {
    HANDLE hFile = CreateFile(path, GENERIC_READ, FILE_SHARE_READ,
                              NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        MessageBox(g_hWnd, TEXT("Cannot open file."), APP_NAME, MB_ICONERROR);
        return;
    }
    DWORD size = GetFileSize(hFile, NULL);
    char *buf = (char *)GlobalAlloc(GMEM_FIXED, size + 1);
    if (!buf) { CloseHandle(hFile); return; }
    DWORD read;
    ReadFile(hFile, buf, size, &read, NULL);
    CloseHandle(hFile);
    buf[read] = 0;

    int wlen = MultiByteToWideChar(CP_UTF8, 0, buf, -1, NULL, 0);
    WCHAR *wbuf = (WCHAR *)GlobalAlloc(GMEM_FIXED, wlen * sizeof(WCHAR));
    MultiByteToWideChar(CP_UTF8, 0, buf, -1, wbuf, wlen);
    GlobalFree(buf);
    SetWindowTextW(g_hEdit, wbuf);
    GlobalFree(wbuf);

    lstrcpy(g_szFile, path);
    SetTitle();
}

static void SaveFile(void) {
    if (!g_szFile[0]) {
        /* No file yet — prompt */
        OPENFILENAME ofn = {0};
        TCHAR path[MAX_PATH] = TEXT("");
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner   = g_hWnd;
        ofn.lpstrFilter = FILTER;
        ofn.lpstrFile   = path;
        ofn.nMaxFile    = MAX_PATH;
        ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY;
        ofn.lpstrDefExt = TEXT("txt");
        if (!GetSaveFileName(&ofn)) return;
        lstrcpy(g_szFile, path);
    }

    int wlen = GetWindowTextLength(g_hEdit) + 1;
    WCHAR *wbuf = (WCHAR *)GlobalAlloc(GMEM_FIXED, wlen * sizeof(WCHAR));
    GetWindowTextW(g_hEdit, wbuf, wlen);

    int utf8len = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, NULL, 0, NULL, NULL);
    char *buf = (char *)GlobalAlloc(GMEM_FIXED, utf8len);
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, buf, utf8len, NULL, NULL);
    GlobalFree(wbuf);

    HANDLE hFile = CreateFile(g_szFile, GENERIC_WRITE, 0,
                              NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        GlobalFree(buf);
        MessageBox(g_hWnd, TEXT("Cannot save file."), APP_NAME, MB_ICONERROR);
        return;
    }
    DWORD written;
    WriteFile(hFile, buf, utf8len - 1, &written, NULL);
    CloseHandle(hFile);
    GlobalFree(buf);
    SetTitle();
}

static void DoOpen(void) {
    OPENFILENAME ofn = {0};
    TCHAR path[MAX_PATH] = TEXT("");
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hWnd;
    ofn.lpstrFilter = FILTER;
    ofn.lpstrFile   = path;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrDefExt = TEXT("txt");
    if (GetOpenFileName(&ofn)) LoadFile(path);
}

/* ── Window Procedure ────────────────────────── */
static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_CREATE: {
        g_hWnd = hWnd;
        RECT rc; GetClientRect(hWnd, &rc);

        g_hEdit = CreateWindowEx(0, TEXT("EDIT"), NULL,
            WS_CHILD | WS_VISIBLE | WS_VSCROLL |
            ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL,
            0, 0, rc.right, rc.bottom,
            hWnd, (HMENU)ID_EDIT,
            ((LPCREATESTRUCT)lParam)->hInstance, NULL);

        /* Font: Consolas 11pt */
        LOGFONT lf = {0};
        lf.lfHeight  = -MulDiv(11, GetDeviceCaps(GetDC(NULL), LOGPIXELSY), 72);
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfQuality = CLEARTYPE_QUALITY;
        lstrcpy(lf.lfFaceName, TEXT("Consolas"));
        g_hFont = CreateFontIndirect(&lf);
        SendMessage(g_hEdit, WM_SETFONT, (WPARAM)g_hFont, FALSE);

        /* Menu: File + Edit only */
        HMENU hMenu = CreateMenu();

        HMENU hFile = CreatePopupMenu();
        AppendMenu(hFile, MF_STRING, ID_NEW,  TEXT("New\tCtrl+N"));
        AppendMenu(hFile, MF_STRING, ID_OPEN, TEXT("Open...\tCtrl+O"));
        AppendMenu(hFile, MF_STRING, ID_SAVE, TEXT("Save\tCtrl+S"));
        AppendMenu(hFile, MF_SEPARATOR, 0, NULL);
        AppendMenu(hFile, MF_STRING, ID_EXIT, TEXT("Exit\tEsc"));
        AppendMenu(hMenu, MF_POPUP, (UINT_PTR)hFile, TEXT("File"));

        HMENU hEdit = CreatePopupMenu();
        AppendMenu(hEdit, MF_STRING, ID_UNDO,   TEXT("Undo\tCtrl+Z"));
        AppendMenu(hEdit, MF_SEPARATOR, 0, NULL);
        AppendMenu(hEdit, MF_STRING, ID_CUT,    TEXT("Cut\tCtrl+X"));
        AppendMenu(hEdit, MF_STRING, ID_COPY,   TEXT("Copy\tCtrl+C"));
        AppendMenu(hEdit, MF_STRING, ID_PASTE,  TEXT("Paste\tCtrl+V"));
        AppendMenu(hEdit, MF_SEPARATOR, 0, NULL);
        AppendMenu(hEdit, MF_STRING, ID_SELALL, TEXT("Select All\tCtrl+A"));
        AppendMenu(hMenu, MF_POPUP, (UINT_PTR)hEdit, TEXT("Edit"));

        SetMenu(hWnd, hMenu);
        SetTitle();
        return 0;
    }

    case WM_SIZE:
        MoveWindow(g_hEdit, 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
        return 0;

    case WM_SETFOCUS:
        SetFocus(g_hEdit);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
            case ID_NEW:    DoNew(); break;
            case ID_OPEN:   DoOpen(); break;
            case ID_SAVE:   SaveFile(); break;
            case ID_EXIT:   DestroyWindow(hWnd); break;
            case ID_UNDO:   SendMessage(g_hEdit, EM_UNDO,   0, 0); break;
            case ID_CUT:    SendMessage(g_hEdit, WM_CUT,    0, 0); break;
            case ID_COPY:   SendMessage(g_hEdit, WM_COPY,   0, 0); break;
            case ID_PASTE:  SendMessage(g_hEdit, WM_PASTE,  0, 0); break;
            case ID_SELALL: SendMessage(g_hEdit, EM_SETSEL, 0, -1); break;
        }
        return 0;

    case WM_DESTROY:
        if (g_hFont) DeleteObject(g_hFont);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

/* ── Entry Point ─────────────────────────────── */
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd;

    WNDCLASSEX wc    = {0};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = APP_NAME;
    wc.hIcon         = LoadIcon(NULL, IDI_APPLICATION);
    wc.hIconSm       = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassEx(&wc);

    HWND hWnd = CreateWindowEx(0, APP_NAME, APP_NAME,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 600,
        NULL, NULL, hInst, NULL);

    LPWSTR *argv; int argc;
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc > 1) LoadFile(argv[1]);
    LocalFree(argv);

    ACCEL accel[] = {
        { FCONTROL | FVIRTKEY, 'N', ID_NEW  },
        { FCONTROL | FVIRTKEY, 'O', ID_OPEN },
        { FCONTROL | FVIRTKEY, 'S', ID_SAVE },
        { FVIRTKEY, VK_ESCAPE, ID_EXIT      },
    };
    HACCEL hAccel = CreateAcceleratorTable(accel, 4);

    ShowWindow(hWnd, nShow);
    UpdateWindow(hWnd);
    SetFocus(g_hEdit);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        if (!TranslateAccelerator(hWnd, hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    DestroyAcceleratorTable(hAccel);
    return (int)msg.wParam;
}
