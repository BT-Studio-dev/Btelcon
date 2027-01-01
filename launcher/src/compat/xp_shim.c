/* Windows XP, and 2000 (32-bit). The drawing libraries are made to import "fxkrnl32.dll" in place of kernel32 (src/ui/xp.cpp changes the name in the
 * copy it loads): everything is passed on to kernel32 (xp_shim.def), except the four functions XP does not have, written here. */
#include <windows.h>

/* One thread runs the function, the others wait. The word holds 0 (not yet), 1 (running) or the result's context with bit 1 set. */
BOOL WINAPI xpInitOnceExecuteOnce(PVOID* once, BOOL(WINAPI* run)(PVOID, PVOID, PVOID*), PVOID parameter, PVOID* context) {
    for (;;) {
        ULONG_PTR state = (ULONG_PTR)InterlockedCompareExchangePointer(once, (PVOID)1, NULL);
        if (state == 0) {
            PVOID value = NULL;
            if (!run(once, parameter, &value)) {
                InterlockedExchangePointer(once, NULL);
                return FALSE;
            }
            InterlockedExchangePointer(once, (PVOID)((ULONG_PTR)value | 2));
            if (context != NULL) *context = value;
            return TRUE;
        }
        if (state != 1) {
            if (context != NULL) *context = (PVOID)(state & ~(ULONG_PTR)3);
            return TRUE;
        }
        Sleep(0);
    }
}

void WINAPI xpAcquireSRWLockExclusive(PVOID* lock) {
    while (InterlockedCompareExchangePointer(lock, (PVOID)1, NULL) != NULL) Sleep(0);
}

void WINAPI xpReleaseSRWLockExclusive(PVOID* lock) { InterlockedExchangePointer(lock, NULL); }

BOOL WINAPI xpInitializeCriticalSectionEx(LPCRITICAL_SECTION section, DWORD spin, DWORD flags) {
    (void)flags;
    return InitializeCriticalSectionAndSpinCount(section, spin);
}

#ifndef _WIN64
/* What 32-bit Windows 2000 (and XP before SP2) lacks besides. The system's function is used where there is one, except for the fiber-local
 * slots, which are thread slots here: the libraries never switch fibers, and a slot's callback at thread exit only frees memory. */
static FARPROC system32(const char* name) { return GetProcAddress(GetModuleHandleW(L"kernel32.dll"), name); }

PVOID WINAPI xpEncodePointer(PVOID value) { return value; }
PVOID WINAPI xpDecodePointer(PVOID value) { return value; }

void WINAPI xpInitializeSListHead(PSLIST_HEADER head) { ZeroMemory(head, sizeof(*head)); }
/* (the lists are never pushed to here: the C runtime only empties its own at exit) */
PSLIST_ENTRY WINAPI xpInterlockedFlushSList(PSLIST_HEADER head) {
    ZeroMemory(head, sizeof(*head));
    return NULL;
}

BOOL WINAPI xpTryAcquireSRWLockExclusive(PVOID* lock) { return InterlockedCompareExchangePointer(lock, (PVOID)1, NULL) == NULL; }

BOOL WINAPI xpGetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE* module) {
    typedef BOOL(WINAPI * Fn)(DWORD, LPCWSTR, HMODULE*);
    Fn real = (Fn)(void*)system32("GetModuleHandleExW");
    MEMORY_BASIC_INFORMATION at;
    if (real != NULL) return real(flags, name, module);
    if ((flags & 4 /* from an address */) != 0) {
        *module = VirtualQuery(name, &at, sizeof(at)) != 0 ? (HMODULE)at.AllocationBase : NULL;
    } else {
        *module = GetModuleHandleW(name);
    }
    return *module != NULL;
}

DWORD WINAPI xpFlsAlloc(PVOID callback) {
    (void)callback;
    return TlsAlloc();
}
BOOL WINAPI xpFlsFree(DWORD slot) { return TlsFree(slot); }
PVOID WINAPI xpFlsGetValue(DWORD slot) { return TlsGetValue(slot); }
BOOL WINAPI xpFlsSetValue(DWORD slot, PVOID value) { return TlsSetValue(slot, value); }

void WINAPI xpGetSystemTimePreciseAsFileTime(LPFILETIME time) { GetSystemTimeAsFileTime(time); }
#endif
