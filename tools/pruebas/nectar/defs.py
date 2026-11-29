#!/usr/bin/env python3
"""Escribe los .def de las DLL que usan los programas de prueba de Nectar (32 bits con decoracion stdcall @N)."""
import os, sys
out = sys.argv[1]
K32 = dict(ExitProcess=4, GetStdHandle=4, WriteFile=20, GetLocalTime=4, GetTickCount=0, Sleep=4, CreateThread=24, WaitForSingleObject=8, GetExitCodeThread=8,
           CloseHandle=4, GetModuleFileNameA=12, GetModuleHandleA=4, GetCommandLineA=0, GetProcAddress=8, LoadLibraryA=4, GetLastError=0, VirtualAlloc=16, VirtualFree=12,
           GetPrivateProfileStringA=24, WritePrivateProfileStringA=16, TlsAlloc=0, TlsSetValue=8, TlsGetValue=4, InitializeCriticalSection=4, EnterCriticalSection=4,
           LeaveCriticalSection=4, MultiByteToWideChar=24, SetConsoleTextAttribute=8, OutputDebugStringA=4)
U32 = dict(MessageBoxA=16, RegisterClassA=4, CreateWindowExA=48, ShowWindow=8, UpdateWindow=4, GetMessageA=16, TranslateMessage=4, DispatchMessageA=4, DefWindowProcA=16,
           PostQuitMessage=4, BeginPaint=8, EndPaint=8, InvalidateRect=12, SetTimer=16, KillTimer=8, LoadCursorA=8, LoadIconA=8, GetClientRect=8, FillRect=12, DrawTextA=20,
           SendMessageA=16, SetWindowTextA=8, GetWindowTextA=12, DestroyWindow=4, PostMessageA=16, GetDC=4, ReleaseDC=8, CreateMenu=0, CreatePopupMenu=0, AppendMenuA=16, SetMenu=8,
           GetDlgItem=8, SetDlgItemTextA=12, GetDlgItemTextA=16, MoveWindow=24, PeekMessageA=20, GetSystemMetrics=4, AdjustWindowRect=12, GetKeyState=4, wsprintfA=-1, DialogBoxParamA=20, EndDialog=8, LoadStringA=16, LoadMenuA=8, SetFocus=4)
GDI = dict(TextOutA=20, Rectangle=20, Ellipse=20, MoveToEx=16, LineTo=12, CreateSolidBrush=4, CreatePen=12, SelectObject=8, DeleteObject=4, SetTextColor=8, SetBkMode=8,
           SetBkColor=8, GetStockObject=4, CreateCompatibleDC=4, CreateCompatibleBitmap=12, BitBlt=36, DeleteDC=4, SetPixel=16, GetPixel=12, CreateFontA=56, Polygon=12,
           GetTextExtentPoint32A=16, RoundRect=28, StretchDIBits=52, PatBlt=24)
MS = ['printf', 'sprintf', 'fprintf', 'sscanf', '_snprintf', 'vsprintf', '__iob_func', 'fopen', 'fclose', 'fgets', 'fputs', 'fwrite', 'fread', 'fflush', 'fseek', 'ftell', 'malloc',
      'free', 'realloc', 'strlen', 'strcmp', 'strcpy', 'strcat', 'memset', 'memcpy', 'qsort', 'getenv', 'atoi', 'atof', 'strtod', 'strtol', 'rand', 'srand', 'sqrt', 'sin', 'cos',
      'pow', 'floor', 'atan2', 'log', 'exp', 'fmod', 'exit', '_setjmp', 'longjmp', '_kbhit', '_getch', '_time64', 'atexit', '__getmainargs', '__set_app_type']
def w(name, dll, funcs, std):
    for b in (32, 64):
        with open(os.path.join(out, f'{name}{b}.def'), 'w') as f:
            f.write(f'LIBRARY {dll}\nEXPORTS\n')
            for k, v in (funcs.items() if isinstance(funcs, dict) else [(x, -1) for x in funcs]):
                f.write(f'{k}@{v}\n' if b == 32 and std and v >= 0 else f'{k}\n')
w('kernel32', 'kernel32.dll', K32, 1); w('user32', 'user32.dll', U32, 1); w('gdi32', 'gdi32.dll', GDI, 1); w('msvcrt', 'msvcrt.dll', MS, 0)
w('ucrtrt', 'api-ms-win-crt-runtime-l1-1-0.dll', ['_configure_narrow_argv', '__p___argc', '__p___argv', '_initialize_narrow_environment', '_set_app_type', '_crt_atexit', '_initterm_e', 'exit'], 0)
w('ucrtio', 'api-ms-win-crt-stdio-l1-1-0.dll', ['__stdio_common_vfprintf', '__stdio_common_vsprintf', '__acrt_iob_func'], 0)
w('ucrtstr', 'api-ms-win-crt-string-l1-1-0.dll', ['strcmp', 'strlen'], 0)
