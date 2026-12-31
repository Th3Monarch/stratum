#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef __APPLE__
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <mach/mach.h>

int32_t stratum_hal_cpu_pct(void) { return 0; }

int64_t stratum_hal_mem_total_mb(void) {
    int64_t mem = 0;
    size_t len = sizeof(mem);
    if (sysctlbyname("hw.memsize", &mem, &len, NULL, 0) == 0) {
        return mem / (1024LL * 1024LL);
    }
    return 0;
}

int64_t stratum_hal_mem_used_mb(void) {
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    vm_statistics64_data_t vm;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &count) == KERN_SUCCESS) {
        uint64_t pages = (uint64_t)vm.active_count + (uint64_t)vm.wire_count + (uint64_t)vm.compressor_page_count;
        long page_sz = sysconf(_SC_PAGESIZE);
        if (page_sz <= 0) page_sz = 4096;
        return (int64_t)((pages * (uint64_t)page_sz) / (1024ULL * 1024ULL));
    }
    return 0;
}

int64_t stratum_hal_uptime_secs(void) {
    struct timeval boottime;
    size_t len = sizeof(boottime);
    int mib[2] = { CTL_KERN, KERN_BOOTTIME };
    if (sysctl(mib, 2, &boottime, &len, NULL, 0) == 0) {
        return (int64_t)(time(NULL) - boottime.tv_sec);
    }
    return 0;
}

int32_t stratum_hal_list_procs(uint8_t *buf, int32_t cap) {
    if (!buf || cap <= 16) return 0;
    int n = snprintf((char *)buf, (size_t)cap, "%d\t0\tstratum\n", (int)getpid());
    return n > 0 ? n : 0;
}

#else
#include <dirent.h>
#include <ctype.h>
#include <pthread.h>

static pthread_mutex_t g_cpu_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t g_prev_idle = 0;
static uint64_t g_prev_total = 0;

int32_t stratum_hal_cpu_pct(void) {
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return 0;
    uint64_t user = 0, nice = 0, sys = 0, idle = 0, iowait = 0, irq = 0, softirq = 0;
    int ok = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu",
                    (unsigned long long *)&user, (unsigned long long *)&nice,
                    (unsigned long long *)&sys, (unsigned long long *)&idle,
                    (unsigned long long *)&iowait, (unsigned long long *)&irq,
                    (unsigned long long *)&softirq);
    fclose(f);
    if (ok < 4) return 0;
    uint64_t idle_all = idle + iowait;
    uint64_t total = user + nice + sys + idle + iowait + irq + softirq;
    pthread_mutex_lock(&g_cpu_lock);
    if (g_prev_total == 0) {
        g_prev_idle = idle_all;
        g_prev_total = total;
        pthread_mutex_unlock(&g_cpu_lock);
        return 0;
    }
    uint64_t d_idle = idle_all >= g_prev_idle ? idle_all - g_prev_idle : 0;
    uint64_t d_total = total >= g_prev_total ? total - g_prev_total : 0;
    g_prev_idle = idle_all;
    g_prev_total = total;
    pthread_mutex_unlock(&g_cpu_lock);
    if (d_total == 0) return 0;
    int32_t pct = (int32_t)(((d_total - d_idle) * 100ULL) / d_total);
    return pct < 0 ? 0 : (pct > 100 ? 100 : pct);
}

static int64_t read_meminfo_kb(const char *key) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    char line[256];
    size_t klen = strlen(key);
    int64_t val = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, key, klen) == 0) {
            sscanf(line + klen, " %lld", (long long *)&val);
            break;
        }
    }
    fclose(f);
    return val;
}

int64_t stratum_hal_mem_total_mb(void) {
    return read_meminfo_kb("MemTotal:") / 1024;
}

int64_t stratum_hal_mem_used_mb(void) {
    int64_t total = read_meminfo_kb("MemTotal:");
    int64_t avail = read_meminfo_kb("MemAvailable:");
    return total > avail ? (total - avail) / 1024 : 0;
}

int64_t stratum_hal_uptime_secs(void) {
    FILE *f = fopen("/proc/uptime", "r");
    if (!f) return 0;
    double up = 0.0;
    if (fscanf(f, "%lf", &up) != 1) up = 0.0;
    fclose(f);
    return (int64_t)up;
}

int32_t stratum_hal_list_procs(uint8_t *buf, int32_t cap) {
    if (!buf || cap <= 16) return 0;
    DIR *d = opendir("/proc");
    if (!d) return 0;
    int pos = 0, count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && count < 24) {
        if (!isdigit((unsigned char)ent->d_name[0])) continue;
        char path[128], name[64] = {0};
        snprintf(path, sizeof(path), "/proc/%s/comm", ent->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        if (!fgets(name, sizeof(name), f)) { fclose(f); continue; }
        fclose(f);
        size_t l = strlen(name);
        if (l > 0 && name[l - 1] == '\n') name[l - 1] = '\0';
        int rem = cap - pos - 1;
        if (rem <= 8) break;
        int n = snprintf((char *)buf + pos, (size_t)rem, "%s\t0\t%s\n", ent->d_name, name);
        if (n <= 0 || n >= rem) break;
        pos += n;
        count++;
    }
    closedir(d);
    buf[pos] = '\0';
    return (int32_t)pos;
}
#endif

int32_t stratum_hal_time_hhmm(uint8_t *buf, int32_t cap) {
    if (!buf || cap < 9) return 0;
    time_t now = time(NULL);
    struct tm tm_buf;
    localtime_r(&now, &tm_buf);
    int n = snprintf((char *)buf, (size_t)cap, "%02d:%02d:%02d", tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
    return n > 0 ? (int32_t)n : 0;
}

int32_t stratum_hal_launch(const uint8_t *cmd, int32_t len) {
    if (!cmd || len <= 0) return 0;
    char buf[512];
    int n = len < 511 ? len : 511;
    memcpy(buf, cmd, (size_t)n);
    buf[n] = '\0';
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execlp(buf, buf, (char *)NULL);
        _exit(127);
    }
    return pid > 0 ? 1 : 0;
}

int32_t stratum_hal_power(int32_t action) {
    if (action != 1 && action != 2) return 0;
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        if (action == 1) {
            execlp("systemctl", "systemctl", "reboot", (char *)NULL);
            execlp("reboot", "reboot", (char *)NULL);
        } else {
            execlp("systemctl", "systemctl", "poweroff", (char *)NULL);
            execlp("poweroff", "poweroff", (char *)NULL);
        }
        _exit(127);
    }
    return pid > 0 ? 1 : 0;
}
