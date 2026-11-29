/* Nectar: tablas de las DLL propias. Cada entrada: nombre, funcion de 64 bits (ms_abi), version de 32 bits si hace
   falta (argumentos de 64 bits o double), casillas de 4 bytes que ocupan los argumentos en 32 bits y marcas. */
#include "nx.h"

#define S(n, k) {#n, (void *)k_##n, 0, k, 0, 0}
#define SA(n, f, k) {#n, (void *)f, 0, k, 0, 0}
#define SW(n, k, w, fl) {#n, (void *)k_##n, w, k, fl, 0}
#define C(n, k) {#n, (void *)c_##n, 0, k, F_CDECL, 0}
#define CA(n, f, k) {#n, (void *)f, 0, k, F_CDECL, 0}
#define CR(n, k) {#n, (void *)c_##n, 0, k, F_CDECL | F_R64, 0}
#define CV(n, k) {#n, (void *)c_##n, w_##n, k, F_CDECL, 0}
#define CF(n, k) {#n, (void *)c_##n, w_##n, k, F_CDECL | F_RF, 0}
#define D(n, p) {#n, (void *)(p), 0, 0, F_DATA, 0}
#define U(n, k) {#n, (void *)u_##n, 0, k, 0, 0}
#define UC(n, k) {#n, (void *)u_##n, 0, k, F_CDECL, 0}
#define G(n, k) {#n, (void *)gd_##n, 0, k, 0, 0}
#define AD(n, k) {#n, (void *)a_##n, 0, k, 0, 0}

extern char nx_setjmp64[], nx_longjmp64[], nx_setjmp32[], nx_longjmp32[], nx_CIsqrt[], nx_CIsin[], nx_CIcos[], nx_CItan[], nx_CIatan[], nx_CIatan2[], nx_CIlog[], nx_CIlog10[], nx_CIexp[], nx_CIpow[], nx_CIfmod[], nx_CIasin[], nx_CIacos[], nx_ftol[], nx_ftol2[];
#define J(n, a, b) {#n, (void *)a, (u64 (*)(u32 *))(void *)b, 0, F_DATA | F_ARCH, 0}
static u64 w_VerSetConditionMask(u32 *a) { return (u64)a[1] << 32 | a[0]; }
static u64 WINAPI k_RtlPcToFileHeader(u64 pc, u64 *base) { nx_mod *m = nx_modbyaddr(pc); nx_putp(base, m ? m->base : 0); return m ? m->base : 0; }
static void WINAPI k_RtlZeroMemory(void *d, u64 n) { memset(d, 0, nx_is32 ? (u32)n : n); }
static void WINAPI k_RtlMoveMemory(void *d, const void *s, u64 n) { memmove(d, s, nx_is32 ? (u32)n : n); }
static void WINAPI k_RtlFillMemory(void *d, u64 n, u8 v) { memset(d, v, nx_is32 ? (u32)n : n); }
static u64 WINAPI k_RtlCompareMemory(const u8 *a, const u8 *b, u64 n) { if (nx_is32) n = (u32)n; u64 i = 0; while (i < n && a[i] == b[i]) i++; return i; }
static void WINAPI k_RtlCaptureContext(u8 *c) { memset(c, 0, nx_is32 ? 716 : 1232); }
static u32 WINAPI k_RtlNtStatusToDosError(u32 s) { return s ? 317 : 0; }
static u32 WINAPI k_GetCurrentPackageId(u32 *n, void *b) { return 15700; }
static BOOL WINAPI k_GetProcessTimes(HANDLE h, u64 *a, u64 *b, u64 *c, u64 *d) { u64 t = nx_now_ft(); if (a) *a = t; if (b) *b = 0; if (c) *c = 0; if (d) *d = z_ms() * 10000; return 1; }
static u32 WINAPI k_GetProcessId(HANDLE h) { return 0x40; }
static HANDLE WINAPI k_inv(void) { nx_setlast(120); return (HANDLE)-1; }

static const nx_fn K32[] = {
    S(GetStdHandle, 1), S(SetStdHandle, 2), S(WriteFile, 5), S(ReadFile, 5), S(WriteConsoleA, 5), S(WriteConsoleW, 5), S(ReadConsoleA, 5), S(ReadConsoleW, 5),
    S(CreateFileA, 7), S(CreateFileW, 7), S(CloseHandle, 1), S(DuplicateHandle, 7), S(SetFilePointer, 4), SW(SetFilePointerEx, 5, w_SetFilePointerEx, 0),
    S(GetFileSize, 2), S(GetFileSizeEx, 2), S(SetEndOfFile, 1), S(FlushFileBuffers, 1), S(GetFileType, 1), S(GetFileTime, 4), S(SetFileTime, 4),
    S(GetFileInformationByHandle, 2), S(GetFileAttributesA, 1), S(GetFileAttributesW, 1), S(GetFileAttributesExA, 3), S(GetFileAttributesExW, 3),
    S(SetFileAttributesA, 2), SA(SetFileAttributesW, k_SetFileAttributesA, 2), S(DeleteFileA, 1), S(DeleteFileW, 1), S(CreateDirectoryA, 2), S(CreateDirectoryW, 2),
    S(RemoveDirectoryA, 1), S(RemoveDirectoryW, 1), S(MoveFileA, 2), S(MoveFileW, 2), S(MoveFileExA, 3), S(MoveFileExW, 3), S(CopyFileA, 3), S(CopyFileW, 3),
    S(FindFirstFileA, 2), S(FindFirstFileW, 2), S(FindFirstFileExA, 6), S(FindFirstFileExW, 6), S(FindNextFileA, 2), S(FindNextFileW, 2), S(FindClose, 1),
    S(GetCurrentDirectoryA, 2), S(GetCurrentDirectoryW, 2), S(SetCurrentDirectoryA, 1), S(SetCurrentDirectoryW, 1), S(GetFullPathNameA, 4), S(GetFullPathNameW, 4),
    S(GetLongPathNameA, 3), S(GetLongPathNameW, 3), SA(GetShortPathNameA, k_GetLongPathNameA, 3), SA(GetShortPathNameW, k_GetLongPathNameW, 3),
    S(GetTempPathA, 2), S(GetTempPathW, 2), S(GetTempFileNameA, 4), S(GetTempFileNameW, 4), S(GetWindowsDirectoryA, 2), S(GetWindowsDirectoryW, 2),
    S(GetSystemDirectoryA, 2), S(GetSystemDirectoryW, 2), SA(GetSystemWindowsDirectoryA, k_GetWindowsDirectoryA, 2), SA(GetSystemWindowsDirectoryW, k_GetWindowsDirectoryW, 2),
    S(GetDriveTypeA, 1), S(GetDriveTypeW, 1), S(GetLogicalDrives, 0), S(GetLogicalDriveStringsA, 2), S(GetDiskFreeSpaceA, 5), SA(GetDiskFreeSpaceW, k_GetDiskFreeSpaceA, 5),
    S(GetDiskFreeSpaceExA, 4), SA(GetDiskFreeSpaceExW, k_GetDiskFreeSpaceExA, 4), S(GetVolumeInformationA, 8), S(GetVolumeInformationW, 8),
    S(GetConsoleMode, 2), S(SetConsoleMode, 2), S(SetConsoleTitleA, 1), S(SetConsoleTitleW, 1), S(GetConsoleTitleA, 2), S(GetConsoleTitleW, 2),
    S(SetConsoleTextAttribute, 2), S(SetConsoleCursorPosition, 2), S(GetConsoleScreenBufferInfo, 2), S(GetConsoleScreenBufferInfoEx, 2),
    S(FillConsoleOutputCharacterA, 5), S(FillConsoleOutputCharacterW, 5), S(FillConsoleOutputAttribute, 5), S(WriteConsoleOutputA, 5), S(WriteConsoleOutputW, 5),
    S(ReadConsoleOutputA, 5), SA(ReadConsoleOutputW, k_ReadConsoleOutputA, 5), S(WriteConsoleOutputCharacterA, 5), S(WriteConsoleOutputCharacterW, 5), S(WriteConsoleOutputAttribute, 5),
    S(GetConsoleCursorInfo, 2), S(SetConsoleCursorInfo, 2), S(AllocConsole, 0), S(FreeConsole, 0), S(AttachConsole, 1), S(GetConsoleCP, 0), S(GetConsoleOutputCP, 0),
    S(SetConsoleCP, 1), S(SetConsoleOutputCP, 1), S(SetConsoleCtrlHandler, 2), S(FlushConsoleInputBuffer, 1), S(ReadConsoleInputA, 4), S(ReadConsoleInputW, 4),
    S(PeekConsoleInputA, 4), S(PeekConsoleInputW, 4), S(GetNumberOfConsoleInputEvents, 2), S(GetConsoleWindow, 0), S(SetConsoleScreenBufferSize, 2), S(SetConsoleWindowInfo, 3),
    S(GetLargestConsoleWindowSize, 1), S(ScrollConsoleScreenBufferA, 5), SA(ScrollConsoleScreenBufferW, k_ScrollConsoleScreenBufferA, 5), SA(SetConsoleActiveScreenBuffer, k_true, 1),
    S(CreateEventA, 4), S(CreateEventW, 4), SA(CreateEventExA, k_CreateEventExW, 4), S(CreateEventExW, 4), S(SetEvent, 1), S(ResetEvent, 1), S(PulseEvent, 1),
    S(CreateMutexA, 3), S(CreateMutexW, 3), S(ReleaseMutex, 1), S(CreateSemaphoreA, 4), S(CreateSemaphoreW, 4), S(ReleaseSemaphore, 3),
    S(OpenEventA, 3), S(OpenEventW, 3), S(OpenMutexA, 3), S(OpenMutexW, 3), S(WaitForSingleObject, 2), S(WaitForSingleObjectEx, 3),
    S(WaitForMultipleObjects, 4), S(WaitForMultipleObjectsEx, 5), S(SignalObjectAndWait, 4), S(Sleep, 1), S(SleepEx, 2),
    S(InitializeCriticalSection, 1), S(InitializeCriticalSectionAndSpinCount, 2), S(InitializeCriticalSectionEx, 3), S(EnterCriticalSection, 1),
    S(TryEnterCriticalSection, 1), S(LeaveCriticalSection, 1), S(DeleteCriticalSection, 1), S(SetCriticalSectionSpinCount, 2),
    S(InitializeSRWLock, 1), S(AcquireSRWLockExclusive, 1), S(AcquireSRWLockShared, 1), S(ReleaseSRWLockExclusive, 1), S(ReleaseSRWLockShared, 1),
    S(TryAcquireSRWLockExclusive, 1), S(TryAcquireSRWLockShared, 1), S(InitializeConditionVariable, 1), S(WakeConditionVariable, 1), SA(WakeAllConditionVariable, k_WakeConditionVariable, 1),
    S(SleepConditionVariableCS, 3), S(SleepConditionVariableSRW, 4), S(InitOnceBeginInitialize, 4), S(InitOnceComplete, 3), S(InitOnceExecuteOnce, 4), S(InitOnceInitialize, 1),
    S(InterlockedIncrement, 1), S(InterlockedDecrement, 1), S(InterlockedExchange, 2), S(InterlockedExchangeAdd, 2), S(InterlockedCompareExchange, 3),
    {"InterlockedCompareExchange64", (void *)k_InterlockedCompareExchange, w_InterlockedCompareExchange64, 5, F_R64, 0},
    S(InitializeSListHead, 1), S(InterlockedPushEntrySList, 2), S(InterlockedPopEntrySList, 1), S(InterlockedFlushSList, 1), S(QueryDepthSList, 1),
    S(GetTickCount, 0), SW(GetTickCount64, 0, 0, F_R64), S(QueryPerformanceFrequency, 1), S(QueryPerformanceCounter, 1), S(GetLocalTime, 1), S(GetSystemTime, 1),
    S(GetSystemTimeAsFileTime, 1), SA(GetSystemTimePreciseAsFileTime, k_GetSystemTimeAsFileTime, 1), S(FileTimeToSystemTime, 2), S(SystemTimeToFileTime, 2),
    S(FileTimeToLocalFileTime, 2), S(LocalFileTimeToFileTime, 2), S(SystemTimeToTzSpecificLocalTime, 3), S(CompareFileTime, 2), S(GetTimeZoneInformation, 1),
    S(FileTimeToDosDateTime, 3), S(DosDateTimeToFileTime, 3),
    S(lstrlenA, 1), S(lstrlenW, 1), S(lstrcpyA, 2), S(lstrcpyW, 2), S(lstrcpynA, 3), S(lstrcpynW, 3), S(lstrcatA, 2), S(lstrcatW, 2),
    S(lstrcmpA, 2), S(lstrcmpW, 2), S(lstrcmpiA, 2), S(lstrcmpiW, 2), SA(lstrlen, k_lstrlenA, 1), SA(lstrcpy, k_lstrcpyA, 2), SA(lstrcat, k_lstrcatA, 2), SA(lstrcmpi, k_lstrcmpiA, 2), SA(lstrcmp, k_lstrcmpA, 2), SA(lstrcpyn, k_lstrcpynA, 3),
    S(CompareStringA, 6), S(CompareStringW, 6), S(CompareStringEx, 9), S(CompareStringOrdinal, 5), S(MultiByteToWideChar, 6), S(WideCharToMultiByte, 8),
    S(GetACP, 0), S(GetOEMCP, 0), S(IsValidCodePage, 1), S(GetCPInfo, 2), S(GetCPInfoExA, 3), S(GetCPInfoExW, 3), S(IsDBCSLeadByte, 1), S(IsDBCSLeadByteEx, 2),
    S(GetStringTypeW, 4), S(GetStringTypeA, 5), S(GetStringTypeExA, 5), S(GetStringTypeExW, 5), S(LCMapStringA, 6), S(LCMapStringW, 6), S(LCMapStringEx, 9),
    S(GetUserDefaultLCID, 0), SA(GetSystemDefaultLCID, k_GetUserDefaultLCID, 0), SA(GetThreadLocale, k_GetUserDefaultLCID, 0), S(GetUserDefaultLangID, 0),
    SA(GetSystemDefaultLangID, k_GetUserDefaultLangID, 0), SA(GetUserDefaultUILanguage, k_GetUserDefaultLangID, 0), SA(GetSystemDefaultUILanguage, k_GetUserDefaultLangID, 0),
    S(SetThreadLocale, 1), S(IsValidLocale, 2), S(GetLocaleInfoA, 4), S(GetLocaleInfoW, 4), S(GetLocaleInfoEx, 4), S(GetUserDefaultLocaleName, 2),
    SA(GetSystemDefaultLocaleName, k_GetUserDefaultLocaleName, 2), S(LocaleNameToLCID, 2), S(LCIDToLocaleName, 4), S(IsValidLocaleName, 1),
    S(GetDateFormatA, 6), S(GetDateFormatW, 6), S(GetTimeFormatA, 6), S(GetTimeFormatW, 6), S(GetNumberFormatA, 6), S(GetNumberFormatW, 6),
    S(FormatMessageA, 7), S(FormatMessageW, 7), S(GetComputerNameA, 2), S(GetComputerNameW, 2), S(GetComputerNameExW, 3),
    S(GetPrivateProfileStringA, 6), S(GetPrivateProfileStringW, 6), S(GetProfileStringA, 5), S(GetPrivateProfileIntA, 4), S(GetPrivateProfileIntW, 4), S(GetProfileIntA, 3),
    S(WritePrivateProfileStringA, 4), S(WritePrivateProfileStringW, 4), S(WriteProfileStringA, 3), S(GetPrivateProfileSectionA, 4),
    S(GetCommandLineA, 0), S(GetCommandLineW, 0), S(GetEnvironmentVariableA, 3), S(GetEnvironmentVariableW, 3), S(SetEnvironmentVariableA, 2), S(SetEnvironmentVariableW, 2),
    SA(GetEnvironmentStrings, k_GetEnvironmentStringsA, 0), S(GetEnvironmentStringsA, 0), S(GetEnvironmentStringsW, 0), S(FreeEnvironmentStringsA, 1), SA(FreeEnvironmentStringsW, k_FreeEnvironmentStringsA, 1),
    S(ExpandEnvironmentStringsA, 3), S(ExpandEnvironmentStringsW, 3), S(GetStartupInfoA, 1), S(GetStartupInfoW, 1),
    S(ExitProcess, 1), S(TerminateProcess, 2), S(GetCurrentProcess, 0), S(GetCurrentProcessId, 0), S(GetCurrentThread, 0), S(GetCurrentThreadId, 0), S(GetExitCodeProcess, 2),
    SA(CreateProcessA, k_CreateProcessA, 10), SA(CreateProcessW, k_CreateProcessA, 10), S(WinExec, 2), SA(OpenProcess, k_zero, 3), S(GetProcessTimes, 5), SA(GetThreadTimes, k_GetProcessTimes, 5), S(GetProcessId, 1),
    S(GetVersion, 0), S(GetVersionExA, 1), S(GetVersionExW, 1), SA(VerifyVersionInfoA, k_VerifyVersionInfoW, 4), S(VerifyVersionInfoW, 4), SW(VerSetConditionMask, 4, w_VerSetConditionMask, F_R64),
    S(GetSystemInfo, 1), SA(GetNativeSystemInfo, k_GetSystemInfo, 1), S(IsWow64Process, 2), S(GlobalMemoryStatus, 1), S(GlobalMemoryStatusEx, 1), S(IsProcessorFeaturePresent, 1),
    S(GetLastError, 0), S(SetLastError, 1), S(SetErrorMode, 1), SA(GetErrorMode, k_zero, 0), S(IsDebuggerPresent, 0), S(DebugBreak, 0), S(OutputDebugStringA, 1), S(OutputDebugStringW, 1),
    S(RaiseException, 4), S(SetUnhandledExceptionFilter, 1), S(UnhandledExceptionFilter, 1), S(EncodePointer, 1), S(DecodePointer, 1),
    SA(EncodeSystemPointer, k_EncodePointer, 1), SA(DecodeSystemPointer, k_DecodePointer, 1), S(Beep, 2), S(SetHandleCount, 1), S(GetPriorityClass, 1), S(SetPriorityClass, 2),
    S(GetProcessAffinityMask, 3), S(SetProcessAffinityMask, 2), S(VirtualAlloc, 4), S(VirtualFree, 3), S(VirtualProtect, 4), S(VirtualQuery, 3), S(FlushInstructionCache, 3),
    SA(VirtualAllocEx, k_zero, 5), S(GetProcessHeap, 0), S(GetProcessHeaps, 2), S(HeapCreate, 3), S(HeapDestroy, 1), S(HeapAlloc, 3), S(HeapFree, 3), S(HeapReAlloc, 4),
    S(HeapSize, 3), S(HeapValidate, 3), S(HeapCompact, 2), S(HeapSetInformation, 4), S(HeapQueryInformation, 5), SA(HeapLock, k_true, 1), SA(HeapUnlock, k_true, 1), SA(HeapWalk, k_fail, 2),
    S(GlobalAlloc, 2), S(GlobalReAlloc, 3), S(GlobalFree, 1), S(GlobalLock, 1), S(GlobalUnlock, 1), S(GlobalSize, 1), S(GlobalHandle, 1), S(GlobalFlags, 1),
    SA(LocalAlloc, k_GlobalAlloc, 2), SA(LocalReAlloc, k_GlobalReAlloc, 3), SA(LocalFree, k_GlobalFree, 1), SA(LocalLock, k_GlobalLock, 1), SA(LocalUnlock, k_GlobalUnlock, 1),
    SA(LocalSize, k_GlobalSize, 1), SA(LocalHandle, k_GlobalHandle, 1), SA(LocalFlags, k_GlobalFlags, 1),
    S(GetModuleHandleA, 1), S(GetModuleHandleW, 1), S(GetModuleHandleExA, 3), S(GetModuleHandleExW, 3), S(GetModuleFileNameA, 3), S(GetModuleFileNameW, 3),
    S(LoadLibraryA, 1), S(LoadLibraryW, 1), S(LoadLibraryExA, 3), S(LoadLibraryExW, 3), S(FreeLibrary, 1), S(GetProcAddress, 2), S(DisableThreadLibraryCalls, 1),
    S(FindResourceA, 3), S(FindResourceW, 3), S(FindResourceExA, 4), S(FindResourceExW, 4), S(LoadResource, 2), S(LockResource, 1), S(SizeofResource, 2), S(FreeResource, 1),
    S(CreateThread, 6), S(ExitThread, 1), S(GetExitCodeThread, 2), S(ResumeThread, 1), S(SuspendThread, 1), S(TerminateThread, 2), S(SetThreadPriority, 2),
    S(GetThreadPriority, 1), S(SwitchToThread, 0), S(GetThreadId, 1), S(TlsAlloc, 0), S(TlsGetValue, 1), S(TlsSetValue, 2), S(TlsFree, 1),
    S(FlsAlloc, 1), SA(FlsGetValue, k_TlsGetValue, 1), SA(FlsSetValue, k_TlsSetValue, 2), SA(FlsFree, k_TlsFree, 1),
    SA(AreFileApisANSI, k_true, 0), SA(SetFileApisToANSI, k_true, 0), SA(SetFileApisToOEM, k_true, 0), S(GetCurrentPackageId, 2),
    SA(IsBadReadPtr, k_zero, 2), SA(IsBadWritePtr, k_zero, 2), SA(IsBadCodePtr, k_zero, 1), SA(IsBadStringPtrA, k_zero, 2), SA(IsBadStringPtrW, k_zero, 2),
    SA(RtlUnwind, k_zero, 4), SA(RtlUnwindEx, k_zero, 6), S(RtlCaptureContext, 1), SA(RtlLookupFunctionEntry, k_zero, 3), SA(RtlVirtualUnwind, k_zero, 8), S(RtlPcToFileHeader, 2),
    S(RtlZeroMemory, 2), S(RtlMoveMemory, 3), S(RtlFillMemory, 3), SA(CreateFileMappingA, k_zero, 6), SA(CreateFileMappingW, k_zero, 6), SA(MapViewOfFile, k_zero, 5), SA(UnmapViewOfFile, k_true, 1),
    SA(Wow64DisableWow64FsRedirection, k_true, 1), SA(Wow64RevertWow64FsRedirection, k_true, 1), SA(CreateToolhelp32Snapshot, k_inv, 2), SA(Process32First, k_fail, 2), SA(Process32Next, k_fail, 2),
    SA(GetLogicalProcessorInformation, k_fail, 2), SA(SetThreadAffinityMask, k_true, 2), SA(SetThreadStackGuarantee, k_true, 1), SA(SetProcessDEPPolicy, k_true, 1),
    S(CreateMutexExW, 4), SA(CreateMutexExA, k_CreateMutexExW, 4), S(CreateSemaphoreExW, 6), S(CreateFile2, 5), S(EnumSystemLocalesW, 2), SA(EnumSystemLocalesA, k_EnumSystemLocalesW, 2),
    SA(EnumSystemLocalesEx, k_EnumSystemLocalesW, 4), S(GetCurrentProcessorNumber, 0), SA(GetSystemTimes, k_fail, 3), SA(QueueUserAPC, k_fail, 3), SA(SetThreadDescription, k_zero, 2), SA(GetThreadDescription, k_fail, 2),
};
static const nx_fn NTDLL[] = {
    S(RtlZeroMemory, 2), S(RtlMoveMemory, 3), S(RtlFillMemory, 3), S(RtlCompareMemory, 3), S(RtlNtStatusToDosError, 1), S(RtlGetVersion, 1),
    SA(RtlGetLastWin32Error, k_GetLastError, 0), SA(RtlSetLastWin32Error, k_SetLastError, 1), SA(NtClose, k_CloseHandle, 1), SA(NtYieldExecution, k_zero, 0),
    SA(RtlAllocateHeap, k_HeapAlloc, 3), SA(RtlFreeHeap, k_HeapFree, 3), SA(RtlReAllocateHeap, k_HeapReAlloc, 4), SA(RtlSizeHeap, k_HeapSize, 3),
    SA(NtQueryInformationProcess, k_fail, 5), SA(NtQuerySystemInformation, k_fail, 4), SA(NtSetInformationThread, k_zero, 4),
};
static const nx_fn CRT[] = {
    D(_iob, iob), C(__iob_func, 0), C(__acrt_iob_func, 1), D(__argc, &c_argc_v), D(__argv, &c_argv_v), D(__wargv, &c_wargv_v), D(_environ, &c_environ_v), D(_wenviron, &c_wenviron_v),
    D(__initenv, &c_initenv_v), D(_acmdln, &c_acmdln_v), D(_wcmdln, &c_wcmdln_v), D(_fmode, &c_fmode_v), D(_commode, &c_commode_v), D(__mb_cur_max, &c_mbcurmax_v),
    D(_pctype, &c_pctype_v), D(_pwctype, &c_pwctype_v), D(_adjust_fdiv, &c_adjust_fdiv_v), D(_osver, &c_osver_v), D(_winver, &c_winver_v), D(_winmajor, &c_winmajor_v), D(_winminor, &c_winminor_v), D(_HUGE, &c_huge_v),
    C(_errno, 0), C(__doserrno, 0), C(_set_errno, 1), C(_get_errno, 1), C(__p__fmode, 0), C(__p__commode, 0), C(__p___argc, 0), C(__p___argv, 0), C(__p___wargv, 0),
    C(__p__environ, 0), C(__p__wenviron, 0), C(__p__acmdln, 0), C(__p__wcmdln, 0), C(__p___initenv, 0), C(__p___mb_cur_max, 0), C(___mb_cur_max_func, 0), C(__pctype_func, 0), C(__pwctype_func, 0), C(___lc_codepage_func, 0), C(___lc_handle_func, 0),
    C(_open, 3), C(_wopen, 3), C(_sopen, 4), C(_wsopen, 4), C(_sopen_s, 5), C(_wsopen_s, 5), C(_creat, 2), C(_close, 1), C(_read, 3), C(_write, 3), C(_lseek, 3), CV(_lseeki64, 4), C(_tell, 1),
    {"_telli64", (void *)c__telli64, 0, 1, F_CDECL | F_R64, 0}, C(_eof, 1), C(_filelength, 1), {"_filelengthi64", (void *)c__filelengthi64, 0, 1, F_CDECL | F_R64, 0}, C(_isatty, 1), C(_setmode, 2),
    C(_get_osfhandle, 1), C(_open_osfhandle, 2), C(_dup, 1), C(_dup2, 2), C(_commit, 1), C(_chsize, 2), C(_locking, 3),
    C(fopen, 2), C(_wfopen, 2), C(fopen_s, 3), C(_wfopen_s, 3), C(_fsopen, 3), C(_wfsopen, 3), C(_fdopen, 2), C(freopen, 3), C(fclose, 1), C(_fcloseall, 0), C(fflush, 1), C(_flushall, 0),
    C(fread, 4), C(fwrite, 4), C(fgetc, 1), C(getc, 1), C(_fgetc_nolock, 1), CA(_getc_nolock, c_getc, 1), C(getchar, 0), C(ungetc, 2), C(fputc, 2), CA(putc, c_fputc, 2), CA(_fputc_nolock, c_fputc, 2), CA(_putc_nolock, c_fputc, 2),
    C(putchar, 1), C(_filbuf, 1), C(_flsbuf, 2), C(fputs, 2), C(puts, 1), C(fgets, 3), C(gets, 1), C(gets_s, 2), C(fseek, 3), CV(_fseeki64, 4),
    C(ftell, 1), {"_ftelli64", (void *)c__ftelli64, 0, 1, F_CDECL | F_R64, 0}, C(rewind, 1), C(fgetpos, 2), C(fsetpos, 2), C(feof, 1), C(ferror, 1), C(clearerr, 1), C(_fileno, 1), CA(fileno, c__fileno, 1),
    C(setvbuf, 4), C(setbuf, 2), C(_lock_file, 1), CA(_unlock_file, c__lock_file, 1), C(tmpfile, 0), C(tmpnam, 1), C(_getw, 1), C(_putw, 2), C(fputwc, 2), CA(putwc, c_fputwc, 2), C(putwchar, 1), C(fputws, 2), C(_putws, 1),
    C(fgetwc, 1), CA(getwc, c_fgetwc, 1), C(getwchar, 0), C(fgetws, 3), C(ungetwc, 2),
    CV(printf, 0), CV(wprintf, 0), CV(fprintf, 0), CV(fwprintf, 0), CV(sprintf, 0), CV(swprintf, 0), {"_swprintf", (void *)c__swprintf, w_swprintf, 0, F_CDECL, 0}, CV(_snprintf, 0), CV(snprintf, 0),
    CV(_snwprintf, 0), CV(sprintf_s, 0), CV(swprintf_s, 0), CV(_snprintf_s, 0), CV(_scprintf, 0), {"_scwprintf", (void *)c__scwprintf, 0, 0, F_CDECL, 0},
    CV(vprintf, 0), CV(vwprintf, 0), CV(vfprintf, 0), CV(vfwprintf, 0), CV(vsprintf, 0), CV(vswprintf, 0), CV(_vsnprintf, 0), CV(vsnprintf, 0), CV(_vsnwprintf, 0), CV(vsprintf_s, 0), CV(_vscprintf, 0),
    CV(__stdio_common_vfprintf, 0), CV(__stdio_common_vfwprintf, 0), CV(__stdio_common_vsprintf, 0), CV(__stdio_common_vswprintf, 0), CV(__stdio_common_vsprintf_s, 0), CV(__stdio_common_vsnprintf_s, 0),
    CV(sscanf, 0), CV(scanf, 0), CV(fscanf, 0), CV(vsscanf, 0), CV(__stdio_common_vsscanf, 0), CV(__stdio_common_vfscanf, 0),
    {"sscanf_s", (void *)c_sscanf, w_sscanf, 0, F_CDECL, 0}, {"scanf_s", (void *)c_scanf, w_scanf, 0, F_CDECL, 0}, {"fscanf_s", (void *)c_fscanf, w_fscanf, 0, F_CDECL, 0},
    C(malloc, 1), C(calloc, 2), C(realloc, 2), C(free, 1), C(_msize, 1), C(_recalloc, 3), C(_expand, 2), C(_aligned_malloc, 2), C(_aligned_free, 1), C(_aligned_realloc, 3),
    C(_heapchk, 0), C(_heapmin, 0), C(_set_new_mode, 1), C(_query_new_mode, 0), C(_get_heap_handle, 0), CA(_callnewh, k_zero, 1),
    {"??2@YAPAXI@Z", (void *)c_malloc, 0, 1, F_CDECL, 0}, {"??3@YAXPAX@Z", (void *)c_free, 0, 1, F_CDECL, 0}, {"??_U@YAPAXI@Z", (void *)c_malloc, 0, 1, F_CDECL, 0},
    {"??_V@YAXPAX@Z", (void *)c_free, 0, 1, F_CDECL, 0}, {"??2@YAPEAX_K@Z", (void *)c_malloc, 0, 1, F_CDECL, 0}, {"??3@YAXPEAX@Z", (void *)c_free, 0, 1, F_CDECL, 0},
    {"??_U@YAPEAX_K@Z", (void *)c_malloc, 0, 1, F_CDECL, 0}, {"??_V@YAXPEAX@Z", (void *)c_free, 0, 1, F_CDECL, 0}, {"??3@YAXPEAX_K@Z", (void *)c_free, 0, 2, F_CDECL, 0}, {"??3@YAXPAXI@Z", (void *)c_free, 0, 2, F_CDECL, 0},
    C(memcpy, 3), C(memmove, 3), C(memset, 3), C(memcmp, 3), C(memchr, 3), C(_memicmp, 3), C(_memccpy, 4), C(memcpy_s, 4), C(memmove_s, 4),
    C(strlen, 1), C(strnlen, 2), C(strcpy, 2), C(strncpy, 3), C(strcat, 2), C(strncat, 3), C(strcmp, 2), C(strncmp, 3), C(_stricmp, 2), CA(_strcmpi, c__stricmp, 2), CA(stricmp, c__stricmp, 2), CA(_stricoll, c__stricmp, 2),
    C(_strnicmp, 3), CA(strnicmp, c__strnicmp, 3), CA(_strncoll, c_strncmp, 3), CA(_strnicoll, c__strnicmp, 3), C(strcoll, 2), C(strxfrm, 3), C(strchr, 2), C(strrchr, 2), C(strstr, 2), C(strspn, 2), C(strcspn, 2), C(strpbrk, 2),
    C(strtok, 2), C(strtok_s, 3), C(_strdup, 1), CA(strdup, c__strdup, 1), C(_strlwr, 1), C(_strupr, 1), CA(strlwr, c__strlwr, 1), CA(strupr, c__strupr, 1), C(_strrev, 1), C(_strset, 2),
    C(strcpy_s, 3), C(strcat_s, 3), C(strncpy_s, 4), C(strncat_s, 4), C(strerror, 1), C(_strerror, 1), C(strerror_s, 3), C(perror, 1),
    C(wcslen, 1), C(wcsnlen, 2), C(wcscpy, 2), C(wcsncpy, 3), C(wcscat, 2), C(wcsncat, 3), C(wcscmp, 2), C(wcsncmp, 3), C(_wcsicmp, 2), C(_wcsnicmp, 3), CA(_wcsicoll, c__wcsicmp, 2),
    C(wcschr, 2), C(wcsrchr, 2), C(wcsstr, 2), C(wcsspn, 2), C(wcscspn, 2), C(wcspbrk, 2), C(_wcsdup, 1), C(_wcslwr, 1), C(_wcsupr, 1), C(wcstok, 3), CA(wcstok_s, c_wcstok, 3),
    C(wcscpy_s, 3), C(wcscat_s, 3), C(wcsncpy_s, 4), C(wcscoll, 2), C(wmemcpy, 3), CA(wmemmove, c_wmemcpy, 3), C(wmemset, 3),
    C(isalpha, 1), C(isdigit, 1), C(isalnum, 1), C(isspace, 1), C(isupper, 1), C(islower, 1), C(isxdigit, 1), C(ispunct, 1), C(isprint, 1), C(isgraph, 1), C(iscntrl, 1), C(isblank, 1),
    C(toupper, 1), C(tolower, 1), CA(_toupper, c_toupper, 1), CA(_tolower, c_tolower, 1), C(_isctype, 2), C(__isascii, 1), CA(isascii, c___isascii, 1), C(__toascii, 1),
    C(iswctype, 2), CA(is_wctype, c_iswctype, 2), C(iswalpha, 1), C(iswdigit, 1), C(iswalnum, 1), C(iswspace, 1), C(iswupper, 1), C(iswlower, 1), C(iswpunct, 1), C(iswxdigit, 1), C(iswprint, 1), C(iswcntrl, 1),
    C(towupper, 1), C(towlower, 1),
    C(atoi, 1), C(atol, 1), CR(_atoi64, 1), CA(atoll, c__atoi64, 1), CF(atof, 1), C(strtol, 3), C(strtoul, 3), CR(_strtoi64, 3), {"_strtoui64", (void *)c__strtoi64, 0, 3, F_CDECL | F_R64, 0},
    {"strtoll", (void *)c__strtoi64, 0, 3, F_CDECL | F_R64, 0}, {"strtoull", (void *)c__strtoi64, 0, 3, F_CDECL | F_R64, 0}, CF(strtod, 2), {"strtof", (void *)c_strtof, w_strtod, 2, F_CDECL | F_RF, 0},
    C(wcstol, 3), C(wcstoul, 3), CR(_wcstoi64, 3), CF(wcstod, 2), C(_wtoi, 1), CA(_wtol, c__wtoi, 1), CR(_wtoi64, 1), {"_wtof", (void *)c__wtof, 0, 1, F_CDECL, 0},
    C(_itoa, 3), CA(itoa, c__itoa, 3), C(_ltoa, 3), CA(ltoa, c__ltoa, 3), C(_ultoa, 3), CV(_i64toa, 4), CV(_ui64toa, 4), C(_itoa_s, 4), C(_itow, 3), C(_ltow, 3), C(_gcvt, 4),
    C(abs, 1), C(labs, 1), CR(_abs64, 2), CR(llabs, 2), CR(div, 2), CA(ldiv, c_div, 2), C(srand, 1), C(rand, 0), C(rand_s, 1), C(qsort, 4), C(bsearch, 5),
    C(getenv, 1), C(_wgetenv, 1), C(getenv_s, 4), C(_putenv, 1), C(_putenv_s, 2), C(system, 1), C(atexit, 1), C(_onexit, 1), C(__dllonexit, 3), C(_crt_atexit, 1), CA(_crt_at_quick_exit, c_atexit, 1), CA(at_quick_exit, c_atexit, 1),
    C(exit, 1), C(_exit, 1), CA(_Exit, c__exit, 1), CA(quick_exit, c__exit, 1), C(_cexit, 0), C(_c_exit, 0), C(abort, 0), C(_amsg_exit, 1), C(_purecall, 0), C(terminate, 0), {"?terminate@@YAXXZ", (void *)c_terminate, 0, 0, F_CDECL, 0},
    CA(__std_terminate, c_terminate, 0), C(_CxxThrowException, 2), C(_invalid_parameter_noinfo_noreturn, 0), C(_invalid_parameter_noinfo, 0), C(_set_invalid_parameter_handler, 1),
    CA(_set_thread_local_invalid_parameter_handler, c__set_invalid_parameter_handler, 1), CA(_invalid_parameter, c__invalid_parameter_noinfo, 5),
    C(_initialize_onexit_table, 1), C(_register_onexit_function, 2), C(_execute_onexit_table, 1), C(_initterm, 2), C(_initterm_e, 2),
    C(__getmainargs, 5), C(__wgetmainargs, 5), C(_configure_narrow_argv, 1), CA(_configure_wide_argv, c__configure_narrow_argv, 1), C(_initialize_narrow_environment, 0),
    CA(_initialize_wide_environment, c__initialize_narrow_environment, 0), C(_get_initial_narrow_environment, 0), C(_get_initial_wide_environment, 0),
    C(__set_app_type, 1), CA(_set_app_type, c___set_app_type, 1), C(_set_fmode, 1), C(_get_fmode, 1), C(__setusermatherr, 1), CA(_set_new_handler, k_zero, 1), C(_configthreadlocale, 1),
    C(_seh_filter_exe, 2), CA(_seh_filter_dll, c__seh_filter_exe, 2), C(_XcptFilter, 2), CA(__CppXcptFilter, c__XcptFilter, 2),
    CA(_except_handler2, c__except_handler, 4), CA(_except_handler3, c__except_handler, 4), CA(_except_handler4_common, c__except_handler, 6), CA(__CxxFrameHandler, c__except_handler, 4),
    CA(__CxxFrameHandler2, c__except_handler, 4), CA(__CxxFrameHandler3, c__except_handler, 4), CA(__CxxFrameHandler4, c__except_handler, 4), CA(__C_specific_handler, c__except_handler, 4),
    CA(__GSHandlerCheck, c__except_handler, 4), CA(__GSHandlerCheck_SEH, c__except_handler, 4), CA(_local_unwind, k_zero, 2), CA(_local_unwind2, k_zero, 2), CA(_global_unwind2, k_zero, 1),
    C(_controlfp, 2), C(_controlfp_s, 3), CA(_control87, c__controlfp, 2), CA(__control87_2, k_zero, 4), C(_clearfp, 0), CA(_statusfp, c__clearfp, 0), C(_fpreset, 0), C(__fpecode, 0),
    C(__current_exception, 0), CA(__current_exception_context, c___current_exception, 0), CA(__processing_throw, c___current_exception, 0),
    C(__std_exception_copy, 2), C(__std_exception_destroy, 1), C(__std_type_info_destroy_list, 1), C(__std_type_info_compare, 2), C(__uncaught_exception, 0), CA(__uncaught_exceptions, c___uncaught_exception, 0),
    C(signal, 2), C(raise, 1), C(_beginthreadex, 6), C(_beginthread, 3), C(_endthreadex, 1), C(_endthread, 0), C(_lock, 1), CA(_unlock, c__lock, 1), C(_getpid, 0), C(_sleep, 1),
    J(_setjmp, nx_setjmp64, nx_setjmp32), J(_setjmp3, nx_setjmp64, nx_setjmp32), J(setjmp, nx_setjmp64, nx_setjmp32), J(_setjmpex, nx_setjmp64, nx_setjmp32),
    J(longjmp, nx_longjmp64, nx_longjmp32), J(_longjmpex, nx_longjmp64, nx_longjmp32),
    D(_CIsqrt, nx_CIsqrt), D(_CIsin, nx_CIsin), D(_CIcos, nx_CIcos), D(_CItan, nx_CItan), D(_CIatan, nx_CIatan), D(_CIatan2, nx_CIatan2), D(_CIlog, nx_CIlog), D(_CIlog10, nx_CIlog10),
    D(_CIexp, nx_CIexp), D(_CIpow, nx_CIpow), D(_CIfmod, nx_CIfmod), D(_CIasin, nx_CIasin), D(_CIacos, nx_CIacos), D(_ftol, nx_ftol), D(_ftol2, nx_ftol2), D(_ftol2_sse, nx_ftol2),
    CF(sqrt, 2), CF(sin, 2), CF(cos, 2), CF(tan, 2), CF(atan, 2), CF(asin, 2), CF(acos, 2), CF(log, 2), CF(log10, 2), CF(log2, 2), CF(exp, 2), CF(exp2, 2), CF(floor, 2), CF(ceil, 2),
    CF(fabs, 2), CF(sinh, 2), CF(cosh, 2), CF(tanh, 2), CF(trunc, 2), CF(round, 2), CF(cbrt, 2), CF(atan2, 4), CF(pow, 4), CF(fmod, 4), CF(hypot, 4), {"_hypot", (void *)c_hypot, w_hypot, 4, F_CDECL | F_RF, 0},
    CF(sqrtf, 1), CF(sinf, 1), CF(cosf, 1), CF(tanf, 1), CF(atanf, 1), CF(asinf, 1), CF(acosf, 1), CF(logf, 1), CF(log10f, 1), CF(expf, 1), CF(floorf, 1), CF(ceilf, 1), CF(fabsf, 1), CF(roundf, 1),
    CF(atan2f, 2), CF(powf, 2), CF(fmodf, 2), CF(ldexp, 3), CF(frexp, 3), CF(modf, 3), {"_isnan", (void *)c__isnan, w__isnan, 2, F_CDECL, 0}, {"_finite", (void *)c__finite, w__finite, 2, F_CDECL, 0},
    {"_copysign", (void *)c__copysign, 0, 4, F_CDECL, 0}, {"lround", (void *)c_lround, w_lround, 2, F_CDECL, 0}, {"llround", (void *)c_llround, 0, 2, F_CDECL | F_R64, 0},
    CR(_time64, 1), C(_time32, 1), {"time", (void *)c_time, 0, 1, F_CDECL, 0}, C(_localtime64, 1), C(_localtime32, 1), C(localtime, 1), C(_localtime64_s, 2), C(_localtime32_s, 2),
    CA(_gmtime64, c__localtime64, 1), CA(_gmtime32, c__localtime32, 1), CA(gmtime, c_localtime, 1), CA(_gmtime64_s, c__localtime64_s, 2), CA(_gmtime32_s, c__localtime32_s, 2),
    {"_mktime64", (void *)c__mktime64, 0, 1, F_CDECL | F_R64, 0}, C(_mktime32, 1), {"mktime", (void *)c_mktime, 0, 1, F_CDECL, 0}, C(asctime, 1), C(ctime, 1), C(_ctime64, 1), C(_ctime32, 1),
    {"_difftime64", (void *)c__difftime64, w__difftime64, 4, F_CDECL | F_RF, 0}, {"_difftime32", (void *)c__difftime64, w__difftime32, 2, F_CDECL | F_RF, 0}, {"difftime", (void *)c__difftime64, w__difftime32, 2, F_CDECL | F_RF, 0},
    C(clock, 0), C(strftime, 4), C(wcsftime, 4), C(_strdate, 1), C(_strtime, 1), C(_tzset, 0), CA(tzset, c__tzset, 0), C(_ftime, 1), C(_ftime64, 1), CA(_ftime32, c__ftime, 1),
    C(_stat, 2), C(_stat32, 2), C(_stat64, 2), C(_stat64i32, 2), C(_stati64, 2), C(_wstat, 2), C(_wstat64, 2), CA(stat, c__stat, 2), C(_fstat, 2), C(_fstat32, 2), C(_fstat64, 2), C(_fstat64i32, 2), C(_fstati64, 2),
    C(_access, 2), C(_waccess, 2), CA(access, c__access, 2), C(_access_s, 2), C(_mkdir, 1), C(_wmkdir, 1), CA(mkdir, c__mkdir, 1), C(_rmdir, 1), CA(rmdir, c__rmdir, 1), C(_chdir, 1), C(_wchdir, 1), CA(chdir, c__chdir, 1),
    C(_getcwd, 2), C(_wgetcwd, 2), CA(getcwd, c__getcwd, 2), C(_getdcwd, 3), C(_getdrive, 0), C(remove, 1), C(_wremove, 1), C(_unlink, 1), C(_wunlink, 1), CA(unlink, c__unlink, 1), C(rename, 2), C(_wrename, 2),
    C(_chmod, 2), C(_fullpath, 3), C(_splitpath, 5), C(_makepath, 5), C(_findfirst, 2), C(_findfirst32, 2), C(_findfirst64i32, 2), C(_findnext, 2), C(_findnext32, 2), C(_findnext64i32, 2), C(_findclose, 1),
    C(setlocale, 2), C(_wsetlocale, 2), C(localeconv, 0), C(_create_locale, 2), C(_free_locale, 1), C(_get_current_locale, 0), C(mblen, 2), C(mbtowc, 3), C(wctomb, 2), C(mbstowcs, 3), C(wcstombs, 3),
    C(btowc, 1), C(wcrtomb, 3), C(mbrtowc, 4), C(_ismbblead, 1), C(_getch, 0), C(_getche, 0), C(_kbhit, 0), CA(getch, c__getch, 0), CA(kbhit, c__kbhit, 0), CA(getche, c__getche, 0),
    C(_putch, 1), CA(putch, c__putch, 1), C(_assert, 3), C(_wassert, 3), C(__lconv_init, 0), C(_register_thread_local_exe_atexit_callback, 1), C(_crt_debugger_hook, 1), D(__winitenv, &c_wenviron_v), C(_getwch, 0), C(_cputs, 1), CV(_cprintf, 0), C(_beep, 2),
};
static u64 WINAPI a_RegOpenKeyExA(u64 k, const char *s, u32 o, u32 sam, u64 *r) { nx_log("RegOpenKeyEx %s: no esta", s ? s : ""); return 2; }
static u64 WINAPI a_RegOpenKeyA(u64 k, const char *s, u64 *r) { return 2; }
static u64 WINAPI a_RegCreateKeyExA(u64 k, const char *s, u32 res, void *cls, u32 o, u32 sam, void *sa, u64 *r, u32 *disp) { nx_putp(r, 0x80001234); if (disp) *disp = 1; return 0; }
static u64 WINAPI a_RegCreateKeyA(u64 k, const char *s, u64 *r) { nx_putp(r, 0x80001234); return 0; }
static u64 WINAPI a_RegQueryValueExA(u64 k, const char *n, u32 *r, u32 *t, u8 *d, u32 *sz) { return 2; }
static u64 WINAPI a_RegSetValueExA(u64 k, const char *n, u32 r, u32 t, const u8 *d, u32 sz) { return 0; }
static u64 WINAPI a_RegCloseKey(u64 k) { return 0; }
static u64 WINAPI a_RegDeleteKeyA(u64 k, const char *s) { return 0; }
static u64 WINAPI a_RegDeleteValueA(u64 k, const char *s) { return 0; }
static u64 WINAPI a_RegEnumKeyExA(u64 k, u32 i, char *n, u32 *nn, u32 *r, char *c, u32 *cn, u64 *ft) { return 259; }
static u64 WINAPI a_RegEnumValueA(u64 k, u32 i, char *n, u32 *nn, u32 *r, u32 *t, u8 *d, u32 *dn) { return 259; }
static u64 WINAPI a_RegQueryInfoKeyA(void) { return 2; }
static u64 WINAPI a_RegFlushKey(u64 k) { return 0; }
static BOOL WINAPI a_CryptAcquireContextA(u64 *h, void *a, void *b, u32 t, u32 f) { nx_putp(h, 0x5A5A); return 1; }
static BOOL WINAPI a_CryptGenRandom(u64 h, u32 n, u8 *b) { for (u32 i = 0; i < n; i++) b[i] = (u8)(rnd() ^ (z_cycles() >> (i & 7))); return 1; }
static BOOL WINAPI a_CryptReleaseContext(u64 h, u32 f) { return 1; }
static BOOL WINAPI a_SystemFunction036(u8 *b, u32 n) { return a_CryptGenRandom(0, n, b); }
static BOOL WINAPI a_OpenProcessToken(HANDLE p, u32 a, u64 *t) { nx_setlast(5); return 0; }
static const nx_fn ADV[] = {
    AD(RegOpenKeyExA, 5), SA(RegOpenKeyExW, a_RegOpenKeyExA, 5), AD(RegOpenKeyA, 3), SA(RegOpenKeyW, a_RegOpenKeyA, 3), AD(RegCreateKeyExA, 9), SA(RegCreateKeyExW, a_RegCreateKeyExA, 9),
    AD(RegCreateKeyA, 3), SA(RegCreateKeyW, a_RegCreateKeyA, 3), AD(RegQueryValueExA, 6), SA(RegQueryValueExW, a_RegQueryValueExA, 6), AD(RegSetValueExA, 6), SA(RegSetValueExW, a_RegSetValueExA, 6),
    AD(RegCloseKey, 1), AD(RegDeleteKeyA, 2), SA(RegDeleteKeyW, a_RegDeleteKeyA, 2), AD(RegDeleteValueA, 2), SA(RegDeleteValueW, a_RegDeleteValueA, 2),
    AD(RegEnumKeyExA, 8), SA(RegEnumKeyExW, a_RegEnumKeyExA, 8), AD(RegEnumValueA, 8), SA(RegEnumValueW, a_RegEnumValueA, 8), SA(RegQueryInfoKeyA, a_RegQueryInfoKeyA, 12), SA(RegQueryInfoKeyW, a_RegQueryInfoKeyA, 12),
    AD(RegFlushKey, 1), SA(RegGetValueA, a_RegQueryInfoKeyA, 7), SA(RegGetValueW, a_RegQueryInfoKeyA, 7),
    AD(CryptAcquireContextA, 5), SA(CryptAcquireContextW, a_CryptAcquireContextA, 5), AD(CryptGenRandom, 3), AD(CryptReleaseContext, 2), AD(SystemFunction036, 2), AD(OpenProcessToken, 3),
    SA(GetUserNameA, k_GetUserNameA, 2), SA(GetUserNameW, k_GetUserNameW, 2), SA(InitializeSecurityDescriptor, k_true, 2), SA(SetSecurityDescriptorDacl, k_true, 4),
    SA(GetTokenInformation, k_fail, 5), SA(AllocateAndInitializeSid, k_fail, 11), SA(FreeSid, k_zero, 1), SA(EventRegister, k_zero, 4), SA(EventUnregister, k_zero, 2), SA(EventWriteTransfer, k_zero, 6), SA(EventSetInformation, k_zero, 5),
};
#define M(n, k) {#n, (void *)m_##n, 0, k, 0, 0}
#define MA(n, f, k) {#n, (void *)f, 0, k, 0, 0}
static u32 WINAPI u_ret96(void) { return 96; }
static u32 WINAPI u_ret530(void) { return 530; }
static const nx_fn U32[] = {
    U(MessageBoxA, 4), U(MessageBoxW, 4), U(MessageBoxExA, 5), U(MessageBoxExW, 5), U(MessageBeep, 1),
    U(RegisterClassA, 1), U(RegisterClassW, 1), U(RegisterClassExA, 1), U(RegisterClassExW, 1), U(UnregisterClassA, 2), SA(UnregisterClassW, u_UnregisterClassA, 2),
    U(GetClassInfoA, 3), U(GetClassInfoW, 3), U(GetClassInfoExA, 3), U(GetClassInfoExW, 3), U(CreateWindowExA, 12), U(CreateWindowExW, 12), U(DestroyWindow, 1),
    U(ShowWindow, 2), U(ShowWindowAsync, 2), U(MoveWindow, 6), U(SetWindowPos, 7), U(BeginDeferWindowPos, 1), U(DeferWindowPos, 8), U(EndDeferWindowPos, 1),
    U(GetClientRect, 2), U(GetWindowRect, 2), U(ClientToScreen, 2), U(ScreenToClient, 2), U(MapWindowPoints, 4), U(AdjustWindowRect, 3), U(AdjustWindowRectEx, 4), U(AdjustWindowRectExForDpi, 5),
    U(IsWindow, 1), U(IsWindowVisible, 1), U(IsWindowEnabled, 1), U(EnableWindow, 2), U(IsIconic, 1), U(IsZoomed, 1), U(IsChild, 2), U(GetParent, 1), U(GetAncestor, 2), U(SetParent, 2),
    U(GetDesktopWindow, 0), U(GetForegroundWindow, 0), U(GetActiveWindow, 0), U(SetForegroundWindow, 1), U(SetActiveWindow, 1), U(BringWindowToTop, 1), U(GetWindow, 2), U(GetTopWindow, 1),
    U(GetDlgItem, 2), U(GetDlgCtrlID, 1), U(EnumWindows, 2), U(EnumChildWindows, 3), U(EnumThreadWindows, 3), U(FindWindowA, 2), U(FindWindowW, 2), U(FindWindowExA, 4), U(FindWindowExW, 4),
    U(GetClassNameA, 3), U(GetClassNameW, 3), SA(RealGetWindowClassA, u_GetClassNameA, 3), SA(RealGetWindowClassW, u_GetClassNameW, 3), U(GetWindowThreadProcessId, 2),
    U(GetWindowLongA, 2), U(GetWindowLongW, 2), U(SetWindowLongA, 3), U(SetWindowLongW, 3), U(GetWindowLongPtrA, 2), SA(GetWindowLongPtrW, u_GetWindowLongPtrA, 2),
    U(SetWindowLongPtrA, 3), SA(SetWindowLongPtrW, u_SetWindowLongPtrA, 3), U(GetClassLongA, 2), SA(GetClassLongW, u_GetClassLongA, 2), U(GetClassLongPtrA, 2), SA(GetClassLongPtrW, u_GetClassLongPtrA, 2),
    SA(SetClassLongA, u_SetClassLongPtrA, 3), SA(SetClassLongW, u_SetClassLongPtrA, 3), U(SetClassLongPtrA, 3), SA(SetClassLongPtrW, u_SetClassLongPtrA, 3),
    U(SetPropA, 3), U(SetPropW, 3), U(GetPropA, 2), U(GetPropW, 2), U(RemovePropA, 2), U(RemovePropW, 2),
    U(SendMessageA, 4), U(SendMessageW, 4), U(SendMessageTimeoutA, 7), SA(SendMessageTimeoutW, u_SendMessageTimeoutA, 7), SA(SendNotifyMessageA, u_SendMessageA, 4), SA(SendNotifyMessageW, u_SendMessageW, 4),
    U(SendDlgItemMessageA, 5), U(SendDlgItemMessageW, 5), U(PostMessageA, 4), SA(PostMessageW, u_PostMessageA, 4), U(PostThreadMessageA, 4), SA(PostThreadMessageW, u_PostThreadMessageA, 4), U(PostQuitMessage, 1),
    U(SetWindowTextA, 2), U(SetWindowTextW, 2), U(GetWindowTextA, 3), U(GetWindowTextW, 3), U(GetWindowTextLengthA, 1), U(GetWindowTextLengthW, 1),
    U(SetDlgItemTextA, 3), U(SetDlgItemTextW, 3), U(GetDlgItemTextA, 4), U(GetDlgItemTextW, 4), U(SetDlgItemInt, 4), U(GetDlgItemInt, 4), U(CheckDlgButton, 3), U(IsDlgButtonChecked, 2), U(CheckRadioButton, 4),
    U(SetFocus, 1), U(GetFocus, 0), U(SetCapture, 1), U(ReleaseCapture, 0), U(GetCapture, 0), U(GetKeyState, 1), U(GetAsyncKeyState, 1), U(GetKeyboardState, 1), U(SetKeyboardState, 1),
    U(MapVirtualKeyA, 2), SA(MapVirtualKeyW, u_MapVirtualKeyA, 2), U(VkKeyScanA, 1), SA(VkKeyScanW, u_VkKeyScanA, 1), U(GetKeyboardLayout, 1), U(ToAscii, 5), U(TranslateMessage, 1),
    U(GetCursorPos, 1), U(SetCursorPos, 2), U(SetCursor, 1), U(GetCursor, 0), U(ShowCursor, 1), U(LoadCursorA, 2), SA(LoadCursorW, u_LoadCursorA, 2), U(LoadIconA, 2), SA(LoadIconW, u_LoadIconA, 2),
    SA(LoadCursorFromFileA, u_GetCursor, 1), SA(LoadCursorFromFileW, u_GetCursor, 1), U(GetDoubleClickTime, 0), {"WindowFromPoint", (void *)u_WindowFromPoint, w_WindowFromPoint, 2, 0, 0},
    {"ChildWindowFromPoint", (void *)u_ChildWindowFromPoint, w_ChildWindowFromPoint, 3, 0, 0}, {"ChildWindowFromPointEx", (void *)u_ChildWindowFromPoint, w_ChildWindowFromPoint, 4, 0, 0},
    U(GetMessageA, 4), SA(GetMessageW, u_GetMessageA, 4), U(PeekMessageA, 5), SA(PeekMessageW, u_PeekMessageA, 5), U(WaitMessage, 0), U(MsgWaitForMultipleObjects, 5), U(MsgWaitForMultipleObjectsEx, 5),
    U(DispatchMessageA, 1), SA(DispatchMessageW, u_DispatchMessageA, 1), U(GetMessageTime, 0), U(GetMessagePos, 0), U(GetQueueStatus, 1), U(InSendMessage, 0),
    U(RegisterWindowMessageA, 1), SA(RegisterWindowMessageW, u_RegisterWindowMessageA, 1), U(CallWindowProcA, 5), SA(CallWindowProcW, u_CallWindowProcA, 5),
    U(DefWindowProcA, 4), U(DefWindowProcW, 4), U(BeginPaint, 2), U(EndPaint, 2), U(GetDC, 1), U(GetWindowDC, 1), U(GetDCEx, 3), U(ReleaseDC, 2),
    U(InvalidateRect, 3), U(InvalidateRgn, 3), U(ValidateRect, 2), SA(ValidateRgn, u_ValidateRect, 2), U(GetUpdateRect, 3), U(UpdateWindow, 1), U(RedrawWindow, 4), U(SetTimer, 4), U(KillTimer, 2),
    U(DrawTextA, 5), U(DrawTextW, 5), U(DrawTextExA, 6), U(DrawTextExW, 6), U(FillRect, 3), U(FrameRect, 3), U(InvertRect, 2), U(DrawEdge, 4), U(DrawFocusRect, 2), U(DrawFrameControl, 4),
    U(DrawIcon, 4), U(DrawIconEx, 9), U(TabbedTextOutA, 8), U(GetTabbedTextExtentA, 5), SA(GetSysColor, gd_GetSysColor, 1), SA(GetSysColorBrush, gd_GetSysColorBrush, 1),
    U(DialogBoxParamA, 5), U(DialogBoxParamW, 5), U(DialogBoxIndirectParamA, 5), U(DialogBoxIndirectParamW, 5), U(CreateDialogParamA, 5), U(CreateDialogParamW, 5),
    U(CreateDialogIndirectParamA, 5), U(CreateDialogIndirectParamW, 5), U(EndDialog, 2), U(DefDlgProcA, 4), SA(DefDlgProcW, u_DefDlgProcA, 4), U(IsDialogMessageA, 2), SA(IsDialogMessageW, u_IsDialogMessageA, 2),
    SA(IsDialogMessage, u_IsDialogMessageA, 2), U(MapDialogRect, 2), U(GetDialogBaseUnits, 0), U(GetNextDlgTabItem, 3), SA(GetNextDlgGroupItem, u_GetNextDlgTabItem, 3),
    U(CreateMenu, 0), U(CreatePopupMenu, 0), U(AppendMenuA, 4), U(AppendMenuW, 4), U(InsertMenuA, 5), U(InsertMenuW, 5), U(ModifyMenuA, 5), U(ModifyMenuW, 5), U(RemoveMenu, 3), U(DeleteMenu, 3), U(DestroyMenu, 1),
    U(GetSubMenu, 2), U(GetMenuItemCount, 1), U(GetMenuItemID, 2), U(GetMenuState, 3), U(CheckMenuItem, 3), U(EnableMenuItem, 3), U(CheckMenuRadioItem, 5), U(GetMenuStringA, 5), U(GetMenuStringW, 5),
    U(GetMenuItemInfoA, 4), U(GetMenuItemInfoW, 4), U(SetMenuItemInfoA, 4), U(SetMenuItemInfoW, 4), U(InsertMenuItemA, 4), U(InsertMenuItemW, 4), U(SetMenu, 2), U(GetMenu, 1), U(DrawMenuBar, 1),
    U(GetSystemMenu, 2), U(TrackPopupMenu, 7), U(TrackPopupMenuEx, 6), U(LoadMenuA, 2), U(LoadMenuW, 2), U(LoadMenuIndirectA, 1), SA(LoadMenuIndirectW, u_LoadMenuIndirectA, 1),
    U(LoadAcceleratorsA, 2), U(LoadAcceleratorsW, 2), U(CreateAcceleratorTableA, 2), SA(CreateAcceleratorTableW, u_CreateAcceleratorTableA, 2), U(DestroyAcceleratorTable, 1),
    U(TranslateAcceleratorA, 3), SA(TranslateAcceleratorW, u_TranslateAcceleratorA, 3), SA(TranslateAccelerator, u_TranslateAcceleratorA, 3),
    U(LoadStringA, 4), U(LoadStringW, 4), U(LoadBitmapA, 2), U(LoadBitmapW, 2), U(LoadImageA, 6), U(LoadImageW, 6), U(CopyImage, 5), SA(DestroyIcon, k_true, 1), SA(DestroyCursor, k_true, 1),
    SA(CreateIconIndirect, u_LoadIconA, 1), SA(CreateIcon, u_LoadIconA, 7), SA(GetIconInfo, k_fail, 2), SA(CopyIcon, u_LoadIconA, 1), SA(LoadImage, u_LoadImageA, 6),
    SA(OpenClipboard, k_true, 1), SA(CloseClipboard, k_true, 0), SA(EmptyClipboard, k_true, 0), U(SetClipboardData, 2), U(GetClipboardData, 1), U(IsClipboardFormatAvailable, 1),
    U(EnumClipboardFormats, 1), U(CountClipboardFormats, 0), SA(RegisterClipboardFormatA, u_RegisterWindowMessageA, 1), SA(RegisterClipboardFormatW, u_RegisterWindowMessageA, 1), SA(GetClipboardOwner, k_zero, 0),
    U(GetSystemMetrics, 1), U(GetSystemMetricsForDpi, 2), U(SystemParametersInfoA, 4), SA(SystemParametersInfoW, u_SystemParametersInfoA, 4),
    U(SetRect, 5), U(SetRectEmpty, 1), U(CopyRect, 2), U(InflateRect, 3), U(OffsetRect, 3), U(IsRectEmpty, 1), U(IntersectRect, 3), U(UnionRect, 3), U(EqualRect, 2), U(SubtractRect, 3),
    {"PtInRect", (void *)u_PtInRect, w_PtInRect, 3, 0, 0}, U(MonitorFromWindow, 2), SA(MonitorFromRect, u_MonitorFromWindow, 2), {"MonitorFromPoint", (void *)u_MonitorFromWindow, w_MonitorFromPoint, 3, 0, 0},
    U(GetMonitorInfoA, 2), SA(GetMonitorInfoW, u_GetMonitorInfoA, 2), U(EnumDisplaySettingsA, 3), U(EnumDisplaySettingsW, 3), U(ChangeDisplaySettingsA, 2), SA(ChangeDisplaySettingsW, u_ChangeDisplaySettingsA, 2),
    SA(EnumDisplayMonitors, k_true, 4), U(CharUpperA, 1), U(CharUpperW, 1), U(CharLowerA, 1), U(CharLowerW, 1), U(CharUpperBuffA, 2), U(CharUpperBuffW, 2), U(CharLowerBuffA, 2), U(CharLowerBuffW, 2),
    U(CharNextA, 1), U(CharNextW, 1), U(CharPrevA, 2), U(CharPrevW, 2), U(IsCharAlphaA, 1), U(IsCharAlphaW, 1), U(IsCharAlphaNumericA, 1), U(IsCharAlphaNumericW, 1),
    U(IsCharUpperA, 1), U(IsCharUpperW, 1), U(IsCharLowerA, 1), U(IsCharLowerW, 1), U(CharToOemA, 2), U(OemToCharA, 2), U(CharToOemBuffA, 3), U(OemToCharBuffA, 3),
    {"wsprintfA", (void *)u_wsprintfA, w_wsprintfA, 0, F_CDECL, 0}, {"wsprintfW", (void *)u_wsprintfW, w_wsprintfW, 0, F_CDECL, 0}, {"wvsprintfA", (void *)u_wvsprintfA, w_wvsprintfA, 3, 0, 0}, {"wvsprintfW", (void *)u_wvsprintfW, w_wvsprintfW, 3, 0, 0},
    U(SetScrollInfo, 4), U(GetScrollInfo, 3), U(SetScrollPos, 4), U(GetScrollPos, 2), U(SetScrollRange, 5), U(GetScrollRange, 4), SA(ShowScrollBar, k_true, 3), SA(EnableScrollBar, k_true, 3),
    U(ScrollWindow, 5), U(ScrollWindowEx, 8), SA(ScrollDC, k_true, 7), U(GetWindowPlacement, 2), U(SetWindowPlacement, 2), U(IsWindowUnicode, 1), U(FlashWindow, 2), SA(FlashWindowEx, k_true, 1),
    SA(CreateCaret, k_true, 4), SA(DestroyCaret, k_true, 0), SA(ShowCaret, k_true, 1), SA(HideCaret, k_true, 1), SA(SetCaretPos, k_true, 2), SA(GetCaretPos, k_true, 1), SA(SetCaretBlinkTime, k_true, 1), SA(GetCaretBlinkTime, u_ret530, 0),
    SA(SetWindowsHookExA, k_true, 4), SA(SetWindowsHookExW, k_true, 4), SA(UnhookWindowsHookEx, k_true, 1), SA(CallNextHookEx, k_zero, 4), SA(RegisterHotKey, k_true, 4), SA(UnregisterHotKey, k_true, 2),
    SA(SetProcessDPIAware, k_true, 0), SA(IsProcessDPIAware, k_true, 0), SA(SetProcessDpiAwarenessContext, k_true, 1), SA(SetThreadDpiAwarenessContext, k_zero, 1), SA(GetDpiForWindow, u_ret96, 1), SA(GetDpiForSystem, u_ret96, 0),
    SA(GetGUIThreadInfo, k_fail, 2), SA(AllowSetForegroundWindow, k_true, 1), SA(LockSetForegroundWindow, k_true, 1), SA(SetLayeredWindowAttributes, k_true, 4), SA(UpdateLayeredWindow, k_true, 9),
    SA(SetWindowRgn, k_true, 3), SA(GetWindowRgn, k_zero, 2), SA(LockWindowUpdate, k_true, 1), SA(ExitWindowsEx, k_fail, 2), SA(CloseWindow, k_true, 1), SA(OpenIcon, k_true, 1), SA(SetWindowContextHelpId, k_true, 2),
    SA(GetWindowInfo, k_fail, 2), SA(IsHungAppWindow, k_zero, 1), SA(AnimateWindow, k_true, 3), SA(ShowOwnedPopups, k_true, 2), SA(DrawStateA, k_true, 10), SA(GrayStringA, k_true, 9), SA(GetKBCodePage, k_GetOEMCP, 0),
    SA(GetUserObjectInformationA, k_fail, 5), SA(GetUserObjectInformationW, k_fail, 5), SA(GetProcessWindowStation, k_zero, 0), SA(LoadKeyboardLayoutA, k_zero, 2), SA(ActivateKeyboardLayout, k_zero, 2),
    SA(TrackMouseEvent, k_true, 1), SA(SetWindowDisplayAffinity, k_true, 2), SA(ChangeWindowMessageFilter, k_true, 2), SA(ChangeWindowMessageFilterEx, k_true, 4), SA(RegisterDeviceNotificationA, k_true, 3), SA(RegisterDeviceNotificationW, k_true, 3),
    SA(GetMenuItemRect, k_fail, 4), SA(HiliteMenuItem, k_true, 4), SA(SetMenuDefaultItem, k_true, 3), SA(GetMenuDefaultItem, k_zero, 3), SA(SetMenuInfo, k_true, 2), SA(GetMenuInfo, k_fail, 2), SA(IsMenu, k_true, 1),
};

static const nx_fn GDI[] = {
    G(GetStockObject, 1), G(CreatePen, 3), G(CreatePenIndirect, 1), G(ExtCreatePen, 5), G(CreateSolidBrush, 1), G(CreateHatchBrush, 2), G(CreatePatternBrush, 1), G(CreateBrushIndirect, 1),
    G(CreateFontIndirectA, 1), G(CreateFontIndirectW, 1), SA(CreateFontIndirectExA, gd_CreateFontIndirectA, 1), SA(CreateFontIndirectExW, gd_CreateFontIndirectW, 1), G(CreateFontA, 14), G(CreateFontW, 14),
    G(CreateCompatibleBitmap, 3), G(CreateDiscardableBitmap, 3), G(CreateBitmap, 5), G(CreateBitmapIndirect, 1), G(CreateDIBSection, 6), G(CreateDIBitmap, 6), G(SetDIBits, 7), G(GetDIBits, 7),
    G(CreateRectRgn, 4), G(CreateRectRgnIndirect, 1), G(CreateEllipticRgn, 4), SA(CreateEllipticRgnIndirect, gd_CreateRectRgnIndirect, 1), G(CreateRoundRectRgn, 6), SA(CreatePolygonRgn, k_zero, 3),
    G(CombineRgn, 4), G(GetRgnBox, 2), G(PtInRegion, 3), G(SetRectRgn, 5), G(OffsetRgn, 3), G(CreatePalette, 1), G(SelectPalette, 3), G(RealizePalette, 1), SA(GetSystemPaletteEntries, k_zero, 4),
    SA(GetPaletteEntries, k_zero, 4), SA(SetPaletteEntries, k_zero, 4), SA(AnimatePalette, k_true, 4), SA(GetNearestColor, gd_GetTextColor, 2), SA(UnrealizeObject, k_true, 1), G(DeleteObject, 1),
    G(CreateCompatibleDC, 1), G(CreateDCA, 4), SA(CreateDCW, gd_CreateDCA, 4), SA(CreateICA, gd_CreateDCA, 4), G(DeleteDC, 1), G(SelectObject, 2), G(GetCurrentObject, 2),
    G(GetObjectA, 3), G(GetObjectW, 3), G(GetObjectType, 1), G(SetTextColor, 2), G(GetTextColor, 1), G(SetBkColor, 2), G(GetBkColor, 1), G(SetBkMode, 2), G(GetBkMode, 1),
    G(SetROP2, 2), G(GetROP2, 1), G(SetTextAlign, 2), G(GetTextAlign, 1), G(SetDCBrushColor, 2), G(SetDCPenColor, 2), G(SetMapMode, 2), G(GetMapMode, 1), G(SetStretchBltMode, 2),
    G(SetPolyFillMode, 2), G(SetGraphicsMode, 2), G(SetBrushOrgEx, 4), G(SetViewportOrgEx, 4), G(SetWindowOrgEx, 4), G(OffsetViewportOrgEx, 4), G(GetViewportOrgEx, 2), G(GetWindowOrgEx, 2),
    SA(SetViewportExtEx, k_true, 4), SA(SetWindowExtEx, k_true, 4), SA(ScaleViewportExtEx, k_true, 6), G(GetCurrentPositionEx, 2), G(SaveDC, 1), G(RestoreDC, 2), G(SelectClipRgn, 2),
    SA(ExtSelectClipRgn, gd_SelectClipRgn, 3), G(IntersectClipRect, 5), G(ExcludeClipRect, 5), G(GetClipBox, 2), G(GetDeviceCaps, 2), SA(LPtoDP, k_true, 3), SA(DPtoLP, k_true, 3),
    G(MoveToEx, 4), G(LineTo, 3), G(Polyline, 3), G(PolylineTo, 3), G(Polygon, 3), G(PolyPolygon, 4), G(Rectangle, 5), G(Ellipse, 5), G(RoundRect, 7), G(Arc, 9), G(Pie, 9), G(Chord, 9),
    G(SetPixel, 4), G(SetPixelV, 4), G(GetPixel, 3), G(PatBlt, 6), G(TextOutA, 5), G(TextOutW, 5), G(ExtTextOutA, 8), G(ExtTextOutW, 8),
    G(GetTextExtentPoint32A, 4), G(GetTextExtentPoint32W, 4), SA(GetTextExtentPointA, gd_GetTextExtentPoint32A, 4), SA(GetTextExtentPointW, gd_GetTextExtentPoint32W, 4),
    G(GetTextExtentExPointW, 7), SA(GetTextExtentExPointA, gd_GetTextExtentExPointW, 7), G(GetTextMetricsA, 2), G(GetTextMetricsW, 2), G(GetCharWidth32A, 4), SA(GetCharWidth32W, gd_GetCharWidth32A, 4),
    SA(GetCharWidthA, gd_GetCharWidth32A, 4), SA(GetCharWidthW, gd_GetCharWidth32A, 4), G(GetTextFaceA, 3), G(GetTextFaceW, 3), G(SetTextCharacterExtra, 2), G(AddFontResourceA, 1),
    SA(AddFontResourceW, gd_AddFontResourceA, 1), SA(AddFontResourceExA, gd_AddFontResourceA, 3), SA(AddFontResourceExW, gd_AddFontResourceA, 3), SA(RemoveFontResourceA, k_true, 1), G(EnumFontFamiliesExA, 5),
    SA(EnumFontFamiliesExW, gd_EnumFontFamiliesExA, 5), SA(EnumFontFamiliesA, k_true, 4), SA(EnumFontFamiliesW, k_true, 4), SA(EnumFontsA, k_true, 4), SA(EnumFontsW, k_true, 4),
    G(BitBlt, 9), G(StretchBlt, 11), G(TransparentBlt, 11), G(MaskBlt, 12), G(StretchDIBits, 13), G(SetDIBitsToDevice, 12), G(GdiFlush, 0), G(FillRgn, 3), G(PaintRgn, 2), G(GradientFill, 6),
    SA(GdiTransparentBlt, gd_TransparentBlt, 11), SA(GdiGradientFill, gd_GradientFill, 6), SA(AlphaBlend, gd_StretchBlt, 11), SA(GdiAlphaBlend, gd_StretchBlt, 11), SA(SetLayout, k_zero, 2), SA(GetLayout, k_zero, 1),
    SA(StartDocA, k_fail, 2), SA(StartDocW, k_fail, 2), SA(EndDoc, k_fail, 1), SA(StartPage, k_fail, 1), SA(EndPage, k_fail, 1), SA(AbortDoc, k_fail, 1), SA(SetAbortProc, k_true, 2), SA(SwapBuffers, k_true, 1),
    SA(ChoosePixelFormat, k_zero, 2), SA(SetPixelFormat, k_fail, 3), SA(DescribePixelFormat, k_zero, 4),
};

static const nx_fn MISC[] = {
    M(InitCommonControls, 0), M(InitCommonControlsEx, 1), M(timeGetTime, 0), M(timeBeginPeriod, 1), MA(timeEndPeriod, m_timeBeginPeriod, 1), M(timeGetDevCaps, 2),
    M(PlaySoundA, 3), MA(PlaySoundW, m_PlaySoundA, 3), MA(sndPlaySoundA, k_true, 2), MA(sndPlaySoundW, k_true, 2), M(waveOutGetNumDevs, 0), MA(waveOutOpen, m_mmfail, 6), MA(midiOutOpen, m_mmfail, 5), MA(mciSendStringA, m_mmfail, 4), MA(mciSendStringW, m_mmfail, 4),
    MA(timeSetEvent, k_zero, 5), MA(timeKillEvent, k_zero, 1), MA(joyGetNumDevs, k_zero, 0), MA(joyGetPosEx, m_mmfail, 2), MA(joyGetDevCapsA, m_mmfail, 3),
    M(CoInitialize, 1), M(CoInitializeEx, 2), M(CoUninitialize, 0), M(CoCreateInstance, 5), M(CoTaskMemAlloc, 1), M(CoTaskMemFree, 1), M(OleInitialize, 1), MA(OleUninitialize, m_CoUninitialize, 0),
    M(SysAllocString, 1), M(SysAllocStringLen, 2), M(SysFreeString, 1), M(SysStringLen, 1),
    M(GetFileVersionInfoSizeA, 2), MA(GetFileVersionInfoSizeW, m_GetFileVersionInfoSizeA, 2), MA(GetFileVersionInfoA, k_fail, 4), MA(GetFileVersionInfoW, k_fail, 4), MA(VerQueryValueA, k_fail, 4), MA(VerQueryValueW, k_fail, 4),
    M(SHGetFolderPathA, 5), M(SHGetFolderPathW, 5), M(SHGetSpecialFolderPathA, 4), M(SHGetSpecialFolderPathW, 4), M(ShellExecuteA, 6), MA(ShellExecuteW, m_ShellExecuteA, 6),
    M(CommandLineToArgvW, 2), M(SHGetPathFromIDListA, 2), MA(SHGetPathFromIDListW, m_SHGetPathFromIDListA, 2), M(DragQueryFileA, 4), MA(DragQueryFileW, m_DragQueryFileA, 4), MA(DragAcceptFiles, k_zero, 2), MA(DragFinish, k_zero, 1),
    M(PathFileExistsA, 1), M(PathFileExistsW, 1), M(ImmGetContext, 1), MA(ImmReleaseContext, k_true, 2), MA(ImmAssociateContext, k_zero, 2),
    MA(SetWindowTheme, m_E_FAIL, 3), MA(IsThemeActive, k_zero, 0), MA(DwmIsCompositionEnabled, m_E_FAIL, 1), MA(DwmSetWindowAttribute, m_E_FAIL, 4), MA(DwmGetWindowAttribute, m_E_FAIL, 4),
    M(GetOpenFileNameA, 1), M(GetOpenFileNameW, 1), M(GetSaveFileNameA, 1), M(GetSaveFileNameW, 1), M(CommDlgExtendedError, 0), MA(ChooseColorA, k_zero, 1), MA(ChooseColorW, k_zero, 1),
    MA(ChooseFontA, k_zero, 1), MA(ChooseFontW, k_zero, 1), MA(PrintDlgA, k_zero, 1), MA(PrintDlgW, k_zero, 1), MA(GetFileTitleA, k_fail, 3),
    MA(EnumPrintersA, k_fail, 7), MA(EnumPrintersW, k_fail, 7), MA(GetDefaultPrinterA, k_fail, 2), MA(GetDefaultPrinterW, k_fail, 2),
};
#define N(t) (int)(sizeof t / sizeof t[0])
const nx_dll nx_dlls[] = {
    {"kernel32", K32, N(K32), "ntdll"}, {"kernelbase", K32, N(K32), "ntdll"}, {"ntdll", NTDLL, N(NTDLL), "kernel32"},
    {"api-ms-win-crt-*", CRT, N(CRT), 0}, {"api-ms-win-core-*", K32, N(K32), "ntdll"}, {"api-ms-win-eventing-*", ADV, N(ADV), 0}, {"api-ms-win-security-*", ADV, N(ADV), 0},
    {"msvcrt", CRT, N(CRT), 0}, {"msvcr*", CRT, N(CRT), 0}, {"crtdll", CRT, N(CRT), 0}, {"ucrtbase", CRT, N(CRT), 0}, {"ucrtbased", CRT, N(CRT), 0}, {"vcruntime*", CRT, N(CRT), 0},
    {"advapi32", ADV, N(ADV), "kernel32"}, {"cryptbase", ADV, N(ADV), 0}, {"bcrypt", ADV, N(ADV), 0},
    {"user32", U32, N(U32), 0}, {"gdi32", GDI, N(GDI), 0}, {"shell32", MISC, N(MISC), 0}, {"shlwapi", MISC, N(MISC), 0}, {"ole32", MISC, N(MISC), 0}, {"oleaut32", MISC, N(MISC), 0},
    {"comctl32", MISC, N(MISC), 0}, {"comdlg32", MISC, N(MISC), 0}, {"winmm", MISC, N(MISC), 0}, {"version", MISC, N(MISC), 0}, {"imm32", MISC, N(MISC), 0}, {"uxtheme", MISC, N(MISC), 0},
    {"dwmapi", MISC, N(MISC), 0}, {"msimg32", GDI, N(GDI), 0}, {"winspool.drv", MISC, N(MISC), 0}, {"winspool", MISC, N(MISC), 0},
};
const int nx_ndlls = N(nx_dlls);
