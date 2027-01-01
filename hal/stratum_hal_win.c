#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t ft_to_u64(FILETIME ft) {
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (uint64_t)u.QuadPart;
}

static SRWLOCK g_cpu_lock = SRWLOCK_INIT;
static uint64_t g_prev_idle = 0;
static uint64_t g_prev_kernel = 0;
static uint64_t g_prev_user = 0;

int32_t stratum_hal_cpu_pct(void) {
    FILETIME idle_ft, kernel_ft, user_ft;
    if (!GetSystemTimes(&idle_ft, &kernel_ft, &user_ft)) return 0;
    uint64_t idle = ft_to_u64(idle_ft);
    uint64_t kernel = ft_to_u64(kernel_ft);
    uint64_t user = ft_to_u64(user_ft);
    AcquireSRWLockExclusive(&g_cpu_lock);
    if (g_prev_kernel == 0 && g_prev_user == 0) {
        g_prev_idle = idle;
        g_prev_kernel = kernel;
        g_prev_user = user;
        ReleaseSRWLockExclusive(&g_cpu_lock);
        return 0;
    }
    uint64_t d_idle = idle >= g_prev_idle ? idle - g_prev_idle : 0;
    uint64_t d_total = (kernel >= g_prev_kernel ? kernel - g_prev_kernel : 0)
                     + (user >= g_prev_user ? user - g_prev_user : 0);
    g_prev_idle = idle;
    g_prev_kernel = kernel;
    g_prev_user = user;
    ReleaseSRWLockExclusive(&g_cpu_lock);
    if (d_total == 0) return 0;
    uint64_t busy = d_total >= d_idle ? d_total - d_idle : 0;
    int32_t pct = (int32_t)((busy * 100ULL) / d_total);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

int64_t stratum_hal_mem_used_mb(void) {
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return 0;
    return (int64_t)((ms.ullTotalPhys - ms.ullAvailPhys) / (1024ULL * 1024ULL));
}

int64_t stratum_hal_mem_total_mb(void) {
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return 0;
    return (int64_t)(ms.ullTotalPhys / (1024ULL * 1024ULL));
}

int64_t stratum_hal_uptime_secs(void) {
    return (int64_t)(GetTickCount64() / 1000ULL);
}

int32_t stratum_hal_time_hhmm(uint8_t *buf, int32_t cap) {
    if (!buf || cap < 9) return 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    int n = snprintf((char *)buf, (size_t)cap, "%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    return n > 0 ? (int32_t)n : 0;
}

int32_t stratum_hal_date_ymd(uint8_t *buf, int32_t cap) {
    if (!buf || cap < 11) return 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    int n = snprintf((char *)buf, (size_t)cap, "%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    return n > 0 ? (int32_t)n : 0;
}

typedef struct {
    int64_t pid;
    int64_t mem_mb;
    char name[64];
} HalProc;

static int cmp_proc_desc(const void *a, const void *b) {
    const HalProc *pa = (const HalProc *)a;
    const HalProc *pb = (const HalProc *)b;
    if (pb->mem_mb > pa->mem_mb) return 1;
    if (pb->mem_mb < pa->mem_mb) return -1;
    return 0;
}

int32_t stratum_hal_list_procs(uint8_t *buf, int32_t cap) {
    if (!buf || cap <= 16) return 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;

    enum { MAX_PROCS = 256 };
    HalProc list[MAX_PROCS];
    int count = 0;

    PROCESSENTRY32 pe;
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do {
            if (count >= MAX_PROCS) break;
            if (pe.th32ProcessID == 0) continue;
            int64_t mem_mb = 0;
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
            if (h) {
                PROCESS_MEMORY_COUNTERS pmc;
                if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc))) {
                    mem_mb = (int64_t)(pmc.WorkingSetSize / (1024ULL * 1024ULL));
                }
                CloseHandle(h);
            }
            list[count].pid = (int64_t)pe.th32ProcessID;
            list[count].mem_mb = mem_mb;
            strncpy_s(list[count].name, sizeof(list[count].name), pe.szExeFile, _TRUNCATE);
            count++;
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);

    qsort(list, (size_t)count, sizeof(HalProc), cmp_proc_desc);
    int limit = count < 24 ? count : 24;
    int pos = 0;
    for (int i = 0; i < limit; i++) {
        int rem = cap - pos - 1;
        if (rem <= 8) break;
        int n = snprintf((char *)buf + pos, (size_t)rem, "%lld\t%lld\t%s\n",
                         (long long)list[i].pid, (long long)list[i].mem_mb, list[i].name);
        if (n <= 0 || n >= rem) break;
        pos += n;
    }
    buf[pos] = '\0';
    return (int32_t)pos;
}

int32_t stratum_hal_launch(const uint8_t *cmd, int32_t len) {
    if (!cmd || len <= 0) return 0;
    char buf[512];
    int n = len < 511 ? len : 511;
    memcpy(buf, cmd, (size_t)n);
    buf[n] = '\0';
    HINSTANCE r = ShellExecuteA(NULL, "open", buf, NULL, NULL, SW_SHOWNORMAL);
    return ((intptr_t)r > 32) ? 1 : 0;
}

int32_t stratum_hal_power(int32_t action) {
    const char *args = NULL;
    if (action == 1) args = "/r /t 0";
    else if (action == 2) args = "/s /t 0";
    else return 0;
    HINSTANCE r = ShellExecuteA(NULL, "open", "shutdown.exe", args, NULL, SW_HIDE);
    return ((intptr_t)r > 32) ? 1 : 0;
}
