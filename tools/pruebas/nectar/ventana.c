/* Prueba de ventanas para Nectar: clase propia, menu y dialogo desde recursos, controles, GDI, mapa de bits en
   memoria, temporizador, raton, teclado y MessageBox. Escribe "OK ..." con OutputDebugStringA. */
#include "sdk.h"
IMP void WINAPI OutputDebugStringA(const char *);
#define WM_CREATE 1
#define WM_DESTROY 2
#define WM_PAINT 15
#define WM_CLOSE 16
#define WM_COMMAND 0x111
#define WM_TIMER 0x113
#define WM_CHAR 0x102
#define WM_KEYDOWN 0x100
#define WM_LBUTTONDOWN 0x201
#define WM_INITDIALOG 0x110
#define WS_OVERLAPPEDWINDOW 0x00CF0000
#define WS_CHILD 0x40000000
#define WS_VISIBLE 0x10000000
#define WS_BORDER 0x00800000
static HINSTANCE inst; static HWND hbtn, hedit, hlist, hstat; static int ticks, painted, keys_n; static char keys[64];
static void ok(const char *f, ...) { char b[300]; va_list a; va_start(a, f); extern IMP int __cdecl vsprintf(char *, const char *, va_list); b[0] = 'O'; b[1] = 'K'; b[2] = ' '; vsprintf(b + 3, f, a); va_end(a); OutputDebugStringA(b); }
static __PTRDIFF_TYPE__ WINAPI acerca(HWND d, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) { SetDlgItemTextA(d, 301, ""); ok("dialogo abierto"); return 1; }
    if (m == WM_COMMAND && (w & 0xFFFF) == 1) { char n[64]; GetDlgItemTextA(d, 301, n, 64); ok("dialogo aceptado: %s", n); EndDialog(d, 7); return 1; }
    if (m == WM_COMMAND && (w & 0xFFFF) == 2) { EndDialog(d, 2); return 1; }
    return 0;
}
static LRESULT WINAPI proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        hstat = CreateWindowExA(0, "STATIC", "Etiqueta:", WS_CHILD | WS_VISIBLE, 10, 10, 90, 20, h, (HMENU)10, inst, 0);
        hedit = CreateWindowExA(0x200, "EDIT", "texto", WS_CHILD | WS_VISIBLE | 0x80, 100, 8, 200, 24, h, (HMENU)11, inst, 0);
        hbtn = CreateWindowExA(0, "BUTTON", "Saludar", WS_CHILD | WS_VISIBLE | 0x10000, 310, 8, 100, 26, h, (HMENU)12, inst, 0);
        hlist = CreateWindowExA(0x200, "LISTBOX", 0, WS_CHILD | WS_VISIBLE | 1, 420, 8, 150, 80, h, (HMENU)13, inst, 0);
        SendMessageA(hlist, 0x180, 0, (LPARAM)"uno"); SendMessageA(hlist, 0x180, 0, (LPARAM)"dos"); SendMessageA(hlist, 0x180, 0, (LPARAM)"tres"); SendMessageA(hlist, 0x186, 1, 0);
        CreateWindowExA(0, "BUTTON", "Casilla", WS_CHILD | WS_VISIBLE | 3, 10, 40, 100, 20, h, (HMENU)14, inst, 0);
        SetTimer(h, 1, 100, 0);
        { char t[100]; int n = LoadStringA(inst, 2, t, 100); if (n > 10) ok("cadena %s", t); }
        { char t[64]; GetWindowTextA(hedit, t, 64); if (!strcmp(t, "texto") && SendMessageA(hlist, 0x18B, 0, 0) == 3 && SendMessageA(hlist, 0x188, 0, 0) == 1) ok("controles creados"); }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HBRUSH b = CreateSolidBrush(0x00D4A017); HGDIOBJ ob = SelectObject(dc, b); Rectangle(dc, 20, 100, 200, 200); SelectObject(dc, ob); DeleteObject(b);
        HBRUSH b2 = CreateSolidBrush(0x002020E0); ob = SelectObject(dc, b2); HPEN p = CreatePen(0, 3, 0x00006000); HGDIOBJ op = SelectObject(dc, p); Ellipse(dc, 220, 100, 360, 200); SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(b2); DeleteObject(p);
        POINT tri[3] = {{380, 200}, {450, 100}, {520, 200}}; ob = SelectObject(dc, GetStockObject(4)); Polygon(dc, tri, 3); SelectObject(dc, ob);
        MoveToEx(dc, 20, 220, 0); LineTo(dc, 600, 220); SetBkMode(dc, 1); SetTextColor(dc, 0x00800000);
        TextOutA(dc, 20, 230, "Hola desde una ventana de Windows", 33);
        HFONT f = CreateFontA(-32, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, "Arial"); ob = SelectObject(dc, f); TextOutA(dc, 20, 255, "Grande", 6); SelectObject(dc, ob); DeleteObject(f);
        HDC m = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, 40, 40); ob = SelectObject(m, bm); for (int y = 0; y < 40; y++) for (int x = 0; x < 40; x++) SetPixel(m, x, y, ((x / 8 + y / 8) & 1) ? 0x000000FF : 0x0000FF00);
        BitBlt(dc, 540, 100, 40, 40, m, 0, 0, 0xCC0020); SelectObject(m, ob); DeleteObject(bm); DeleteDC(m);
        unsigned px[16 * 16]; for (int i = 0; i < 256; i++) px[i] = (i & 16) ? 0xFFFF00 : 0x00FFFF; BITMAPINFOHEADER bi = {40, 16, -16, 1, 32, 0, 0, 0, 0, 0, 0}; StretchDIBits(dc, 540, 150, 32, 32, 0, 0, 16, 16, px, &bi, 0, 0xCC0020);
        int ok_px = GetPixel(dc, 100, 150) == 0x00D4A017 && GetPixel(dc, 290, 150) == 0x002020E0;
        EndPaint(h, &ps);
        if (!painted++) ok("pintado %s", ok_px ? "con los colores correctos" : "PERO MAL");
        return 0; }
    case WM_TIMER: if (++ticks == 5) { KillTimer(h, 1); ok("temporizador 5 ticks"); } return 0;
    case WM_LBUTTONDOWN: ok("raton %d,%d", (short)l, (short)(l >> 16)); SetFocus(h); return 0;
    case WM_CHAR: if (keys_n < 60) { keys[keys_n++] = (char)w; keys[keys_n] = 0; } if (keys_n == 3) ok("teclado %s", keys); return 0;
    case WM_COMMAND:
        if ((w & 0xFFFF) == 12) { int r = MessageBoxA(h, "Hola desde N\xe9" "ctar", "Saludo", 0x40 | 1); ok("messagebox %d", r); }
        if ((w & 0xFFFF) == 201) { __PTRDIFF_TYPE__ r = DialogBoxParamA(inst, (const char *)300, h, acerca, 0); ok("dialogo devolvio %d", (int)r); }
        if ((w & 0xFFFF) == 102) InvalidateRect(h, 0, 1);
        if ((w & 0xFFFF) == 101) DestroyWindow(h);
        return 0;
    case WM_DESTROY: ok("destruida"); PostQuitMessage(5); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
int _fltused;
void WinMainCRTStartup(void) {
    inst = GetModuleHandleA(0);
    WNDCLASSA wc = {3, proc, 0, 0, inst, LoadIconA(0, (const char *)32512), LoadCursorA(0, (const char *)32512), (HBRUSH)(5 + 1), 0, "PruebaNectar"};
    if (!RegisterClassA(&wc)) ExitProcess(1);
    char title[64]; LoadStringA(inst, 1, title, 64);
    RECT r = {0, 0, 600, 300}; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, 1);
    HWND h = CreateWindowExA(0, "PruebaNectar", title, WS_OVERLAPPEDWINDOW, 100, 80, r.right - r.left, r.bottom - r.top, 0, LoadMenuA(inst, (const char *)1), inst, 0);
    if (!h) ExitProcess(2);
    ShowWindow(h, 1); UpdateWindow(h); ok("ventana creada");
    MSG m; while (GetMessageA(&m, 0, 0, 0)) { TranslateMessage(&m); DispatchMessageA(&m); }
    ok("fin del bucle %d", (int)m.wParam);
    ExitProcess((UINT)m.wParam);
}
