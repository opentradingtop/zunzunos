/* Cabecera minima propia para compilar los programas de prueba de Nectar (no es la de Microsoft). */
#pragma once
#define WINAPI __stdcall
#define IMP __declspec(dllimport)
typedef unsigned int DWORD, UINT; typedef int BOOL, LONG_; typedef unsigned short WORD; typedef unsigned char BYTE; typedef void *HANDLE, *HWND, *HDC, *HINSTANCE, *HBRUSH, *HPEN, *HFONT, *HGDIOBJ, *HMENU, *HICON, *HCURSOR, *HBITMAP;
typedef __SIZE_TYPE__ size_t; typedef long long i64; typedef __PTRDIFF_TYPE__ LPARAM, LRESULT; typedef __SIZE_TYPE__ WPARAM, UINT_PTR; typedef unsigned short WCHAR;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct { int left, top, right, bottom; } RECT; typedef struct { int x, y; } POINT;
typedef struct _FILE FILE;
typedef __builtin_va_list va_list;
#define va_start __builtin_va_start
#define va_end __builtin_va_end
#define NULL ((void *)0)
#define INFINITE 0xFFFFFFFF
IMP void WINAPI ExitProcess(UINT); IMP HANDLE WINAPI GetStdHandle(DWORD); IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP void WINAPI GetLocalTime(SYSTEMTIME *); IMP DWORD WINAPI GetTickCount(void); IMP void WINAPI Sleep(DWORD);
IMP HANDLE WINAPI CreateThread(void *, size_t, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *); IMP DWORD WINAPI WaitForSingleObject(HANDLE, DWORD); IMP BOOL WINAPI GetExitCodeThread(HANDLE, DWORD *);
IMP BOOL WINAPI CloseHandle(HANDLE); IMP DWORD WINAPI GetModuleFileNameA(HINSTANCE, char *, DWORD); IMP HINSTANCE WINAPI GetModuleHandleA(const char *); IMP char *WINAPI GetCommandLineA(void);
IMP void *WINAPI GetProcAddress(HINSTANCE, const char *); IMP HINSTANCE WINAPI LoadLibraryA(const char *); IMP DWORD WINAPI GetLastError(void);
IMP void *WINAPI VirtualAlloc(void *, size_t, DWORD, DWORD); IMP BOOL WINAPI VirtualFree(void *, size_t, DWORD);
IMP DWORD WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *); IMP BOOL WINAPI WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
IMP DWORD WINAPI TlsAlloc(void); IMP BOOL WINAPI TlsSetValue(DWORD, void *); IMP void *WINAPI TlsGetValue(DWORD);
IMP void WINAPI InitializeCriticalSection(void *); IMP void WINAPI EnterCriticalSection(void *); IMP void WINAPI LeaveCriticalSection(void *);
IMP int WINAPI MultiByteToWideChar(UINT, DWORD, const char *, int, WCHAR *, int); IMP BOOL WINAPI SetConsoleTextAttribute(HANDLE, WORD);
IMP int WINAPI MessageBoxA(HWND, const char *, const char *, UINT);
#ifndef NX_UCRT
IMP int __cdecl printf(const char *, ...); IMP int __cdecl sprintf(char *, const char *, ...); IMP int __cdecl fprintf(FILE *, const char *, ...); IMP int __cdecl sscanf(const char *, const char *, ...);
IMP int __cdecl _snprintf(char *, size_t, const char *, ...); IMP int __cdecl vsprintf(char *, const char *, va_list);
IMP FILE *__cdecl __iob_func(void);
#define stdin ((FILE *)((char *)__iob_func() + 0 * sizeof(FILE_)))
#define stdout ((FILE *)((char *)__iob_func() + 1 * sizeof(FILE_)))
#define stderr ((FILE *)((char *)__iob_func() + 2 * sizeof(FILE_)))
typedef struct { char *a; int b; char *c; int d, e, f, g; char *h; } FILE_;
#endif
IMP FILE *__cdecl fopen(const char *, const char *); IMP int __cdecl fclose(FILE *); IMP char *__cdecl fgets(char *, int, FILE *); IMP int __cdecl fputs(const char *, FILE *);
IMP size_t __cdecl fwrite(const void *, size_t, size_t, FILE *); IMP size_t __cdecl fread(void *, size_t, size_t, FILE *); IMP int __cdecl fflush(FILE *); IMP int __cdecl fseek(FILE *, long, int); IMP long __cdecl ftell(FILE *);
IMP void *__cdecl malloc(size_t); IMP void __cdecl free(void *); IMP void *__cdecl realloc(void *, size_t); IMP size_t __cdecl strlen(const char *); IMP int __cdecl strcmp(const char *, const char *);
IMP char *__cdecl strcpy(char *, const char *); IMP char *__cdecl strcat(char *, const char *); IMP void *__cdecl memset(void *, int, size_t); IMP void *__cdecl memcpy(void *, const void *, size_t);
IMP void __cdecl qsort(void *, size_t, size_t, int (__cdecl *)(const void *, const void *)); IMP char *__cdecl getenv(const char *); IMP int __cdecl atoi(const char *); IMP double __cdecl atof(const char *);
IMP double __cdecl strtod(const char *, char **); IMP long __cdecl strtol(const char *, char **, int); IMP int __cdecl rand(void); IMP void __cdecl srand(unsigned);
IMP double __cdecl sqrt(double); IMP double __cdecl sin(double); IMP double __cdecl cos(double); IMP double __cdecl pow(double, double); IMP double __cdecl floor(double); IMP double __cdecl atan2(double, double);
IMP double __cdecl log(double); IMP double __cdecl exp(double); IMP double __cdecl fmod(double, double);
IMP void __cdecl exit(int); IMP int __cdecl _setjmp(void *); IMP void __cdecl longjmp(void *, int);
IMP int __cdecl _kbhit(void); IMP int __cdecl _getch(void); IMP long long __cdecl _time64(long long *); IMP int __cdecl atexit(void (__cdecl *)(void));
/* ventanas y GDI */
typedef LRESULT (WINAPI *WNDPROC)(HWND, UINT, WPARAM, LPARAM); typedef __PTRDIFF_TYPE__ (WINAPI *DLGPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { UINT style; WNDPROC proc; int cbc, cbw; HINSTANCE inst; HICON icon; HCURSOR cur; HBRUSH bg; const char *menu, *cls; } WNDCLASSA;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG;
typedef struct { HDC hdc; BOOL erase; RECT rc; BOOL restore, inc; BYTE res[32]; } PAINTSTRUCT;
typedef struct { DWORD size; int w, h; WORD planes, bpp; DWORD comp, img, xp, yp, used, imp; } BITMAPINFOHEADER;
IMP WORD WINAPI RegisterClassA(const WNDCLASSA *); IMP HWND WINAPI CreateWindowExA(DWORD, const char *, const char *, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *);
IMP BOOL WINAPI ShowWindow(HWND, int); IMP BOOL WINAPI UpdateWindow(HWND); IMP BOOL WINAPI GetMessageA(MSG *, HWND, UINT, UINT); IMP BOOL WINAPI TranslateMessage(const MSG *);
IMP LRESULT WINAPI DispatchMessageA(const MSG *); IMP LRESULT WINAPI DefWindowProcA(HWND, UINT, WPARAM, LPARAM); IMP void WINAPI PostQuitMessage(int);
IMP HDC WINAPI BeginPaint(HWND, PAINTSTRUCT *); IMP BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT *); IMP BOOL WINAPI InvalidateRect(HWND, const RECT *, BOOL);
IMP UINT_PTR WINAPI SetTimer(HWND, UINT_PTR, UINT, void *); IMP BOOL WINAPI KillTimer(HWND, UINT_PTR); IMP HCURSOR WINAPI LoadCursorA(HINSTANCE, const char *); IMP HICON WINAPI LoadIconA(HINSTANCE, const char *);
IMP BOOL WINAPI GetClientRect(HWND, RECT *); IMP int WINAPI FillRect(HDC, const RECT *, HBRUSH); IMP int WINAPI DrawTextA(HDC, const char *, int, RECT *, UINT);
IMP LRESULT WINAPI SendMessageA(HWND, UINT, WPARAM, LPARAM); IMP BOOL WINAPI SetWindowTextA(HWND, const char *); IMP int WINAPI GetWindowTextA(HWND, char *, int); IMP BOOL WINAPI DestroyWindow(HWND);
IMP BOOL WINAPI PostMessageA(HWND, UINT, WPARAM, LPARAM); IMP HDC WINAPI GetDC(HWND); IMP int WINAPI ReleaseDC(HWND, HDC); IMP HMENU WINAPI CreateMenu(void); IMP HMENU WINAPI CreatePopupMenu(void);
IMP BOOL WINAPI AppendMenuA(HMENU, UINT, UINT_PTR, const char *); IMP BOOL WINAPI SetMenu(HWND, HMENU); IMP HWND WINAPI GetDlgItem(HWND, int); IMP BOOL WINAPI SetDlgItemTextA(HWND, int, const char *);
IMP UINT WINAPI GetDlgItemTextA(HWND, int, char *, int); IMP BOOL WINAPI MoveWindow(HWND, int, int, int, int, BOOL); IMP int WINAPI GetSystemMetrics(int); IMP BOOL WINAPI AdjustWindowRect(RECT *, DWORD, BOOL);
IMP short WINAPI GetKeyState(int); IMP int __cdecl wsprintfA(char *, const char *, ...); IMP __PTRDIFF_TYPE__ WINAPI DialogBoxParamA(HINSTANCE, const char *, HWND, DLGPROC, LPARAM);
IMP BOOL WINAPI EndDialog(HWND, __PTRDIFF_TYPE__); IMP int WINAPI LoadStringA(HINSTANCE, UINT, char *, int); IMP HMENU WINAPI LoadMenuA(HINSTANCE, const char *); IMP HWND WINAPI SetFocus(HWND);
IMP HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ); IMP BOOL WINAPI DeleteObject(HGDIOBJ); IMP HBRUSH WINAPI CreateSolidBrush(DWORD); IMP HPEN WINAPI CreatePen(int, int, DWORD); IMP HGDIOBJ WINAPI GetStockObject(int);
IMP BOOL WINAPI Rectangle(HDC, int, int, int, int); IMP BOOL WINAPI Ellipse(HDC, int, int, int, int); IMP BOOL WINAPI MoveToEx(HDC, int, int, POINT *); IMP BOOL WINAPI LineTo(HDC, int, int);
IMP BOOL WINAPI TextOutA(HDC, int, int, const char *, int); IMP DWORD WINAPI SetTextColor(HDC, DWORD); IMP int WINAPI SetBkMode(HDC, int); IMP HDC WINAPI CreateCompatibleDC(HDC);
IMP HBITMAP WINAPI CreateCompatibleBitmap(HDC, int, int); IMP BOOL WINAPI BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD); IMP BOOL WINAPI DeleteDC(HDC); IMP DWORD WINAPI SetPixel(HDC, int, int, DWORD);
IMP DWORD WINAPI GetPixel(HDC, int, int); IMP HFONT WINAPI CreateFontA(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const char *); IMP BOOL WINAPI Polygon(HDC, const POINT *, int);
IMP BOOL WINAPI GetTextExtentPoint32A(HDC, const char *, int, int *); IMP BOOL WINAPI RoundRect(HDC, int, int, int, int, int, int); IMP int WINAPI StretchDIBits(HDC, int, int, int, int, int, int, int, int, const void *, const void *, UINT, DWORD);
