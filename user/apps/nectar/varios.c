/* Nectar: funciones de shell32, comctl32, comdlg32, winmm, ole32, version y otras DLL pequenas */
#include "nx.h"

static void WINAPI m_InitCommonControls(void) { }
static BOOL WINAPI m_InitCommonControlsEx(void *p) { return 1; }
static u32 WINAPI m_timeGetTime(void) { return (u32)z_ms(); }
static u32 WINAPI m_timeBeginPeriod(u32 p) { return 0; }
static u32 WINAPI m_timeGetDevCaps(u32 *c, u32 n) { if (n >= 8) { c[0] = 1; c[1] = 1000000; } return 0; }
static BOOL WINAPI m_PlaySoundA(const void *s, u64 h, u32 f) { return 1; }
static u32 WINAPI m_waveOutGetNumDevs(void) { return 0; }
static u32 WINAPI m_mmfail(void) { return 2; }   /* MMSYSERR_BADDEVICEID / ERROR */
static u32 WINAPI m_CoInitialize(void *p) { return 0; }
static u32 WINAPI m_CoInitializeEx(void *p, u32 f) { return 0; }
static void WINAPI m_CoUninitialize(void) { }
static u32 WINAPI m_CoCreateInstance(void *a, void *b, u32 c, void *d, u64 *o) { if (o) nx_putp(o, 0); return 0x80040154; }   /* REGDB_E_CLASSNOTREG */
static u64 WINAPI m_CoTaskMemAlloc(u64 n) { return (u64)nx_alloc(nx_is32 ? (u32)n : n); }
static void WINAPI m_CoTaskMemFree(void *p) { nx_free(p); }
static u32 WINAPI m_OleInitialize(void *p) { return 0; }
static u64 WINAPI m_SysAllocString(const WCHAR *s) { int n = wlen(s); u8 *b = nx_alloc(n * 2 + 6); *(u32 *)b = n * 2; memcpy(b + 4, s, n * 2 + 2); return (u64)(b + 4); }
static u64 WINAPI m_SysAllocStringLen(const WCHAR *s, u32 n) { u8 *b = nx_calloc(n * 2 + 6); *(u32 *)b = n * 2; if (s) memcpy(b + 4, s, n * 2); return (u64)(b + 4); }
static void WINAPI m_SysFreeString(u8 *s) { if (s) nx_free(s - 4); }
static u32 WINAPI m_SysStringLen(const u8 *s) { return s ? *(u32 *)(s - 4) / 2 : 0; }
static u32 WINAPI m_GetFileVersionInfoSizeA(const char *f, u32 *h) { if (h) *h = 0; nx_setlast(1813); return 0; }
static u32 shfolder(int csidl, void *o, int wide) {
    const char *p; switch (csidl & 0xFF) { case 0x1A: p = "C:\\users\\zunzun\\AppData\\Roaming"; break; case 0x1C: p = "C:\\users\\zunzun\\AppData\\Local"; break; case 0x05: case 0x0C: p = "C:\\users\\zunzun\\Documents"; break;
        case 0x10: case 0x00: p = "C:\\users\\zunzun\\Desktop"; break; case 0x24: p = "C:\\windows"; break; case 0x25: case 0x29: p = "C:\\windows\\system32"; break; case 0x26: case 0x2A: p = "C:\\Program Files"; break;
        case 0x23: p = "C:\\ProgramData"; break; case 0x28: p = "C:\\users\\zunzun"; break; default: p = "C:\\users\\zunzun"; }
    ensure_dir(p); if (wide) nx_u2w(p, o, 260); else nx_u2a(p, o, 260); return 0;
}
static u32 WINAPI m_SHGetFolderPathA(u64 h, int c, u64 t, u32 f, char *o) { return shfolder(c, o, 0); }
static u32 WINAPI m_SHGetFolderPathW(u64 h, int c, u64 t, u32 f, WCHAR *o) { return shfolder(c, o, 1); }
static BOOL WINAPI m_SHGetSpecialFolderPathA(u64 h, char *o, int c, BOOL cr) { return !shfolder(c, o, 0); }
static BOOL WINAPI m_SHGetSpecialFolderPathW(u64 h, WCHAR *o, int c, BOOL cr) { return !shfolder(c, o, 1); }
static u64 WINAPI m_ShellExecuteA(u64 h, const char *op, const char *f, const char *p, const char *d, int s) { nx_note("nectar: ShellExecute no esta disponible"); return 2; }
static u64 WINAPI m_CommandLineToArgvW(const WCHAR *cl, int *n) {
    char u[3000], *argv[128]; nx_w2u(cl, -1, u, 3000); int c = 0; char *p = u, buf[3000]; int k = 0;
    while (*p && c < 127) { while (*p == ' ' || *p == '\t') p++; if (!*p) break; argv[c++] = buf + k; int q = 0;
        for (; *p && (q || (*p != ' ' && *p != '\t')); p++) { if (*p == '"') { q = !q; continue; } buf[k++] = *p; } buf[k++] = 0; }
    u8 *blk = nx_calloc((c + 1) * 8 + k * 2 + 16); WCHAR *w = (WCHAR *)(blk + (c + 1) * 8);
    for (int i = 0; i < c; i++) { nx_putp(blk + i * PSZ, (u64)w); w += nx_u2w(argv[i], w, 3000) + 1; }
    *n = c; return (u64)blk;
}
static BOOL WINAPI m_SHGetPathFromIDListA(void *p, char *o) { return 0; }
static u32 WINAPI m_DragQueryFileA(u64 h, u32 i, char *b, u32 n) { return 0; }
static BOOL WINAPI m_PathFileExistsA(const char *p) { return k_GetFileAttributesA(p) != 0xFFFFFFFF; }
static BOOL WINAPI m_PathFileExistsW(const WCHAR *p) { return k_GetFileAttributesW(p) != 0xFFFFFFFF; }
static u32 WINAPI m_ImmGetContext(u64 h) { return 0; }
static u32 WINAPI m_E_FAIL(void) { return 0x80004005; }
