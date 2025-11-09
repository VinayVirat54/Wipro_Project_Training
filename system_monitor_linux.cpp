#include "system_monitor.h"

#ifndef _WIN32

#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <algorithm>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <iostream>

struct SystemMonitor::Impl {
    int refreshMs = 2000;
    std::vector<ProcInfo> procs;
    unsigned long long prevTotalJiffies = 0;
    std::unordered_map<unsigned long, unsigned long long> prevProcJiffies;
    size_t totalMem = 0;
    double lastTotalCpuPercent = 0.0;
    double lastTotalMemPercent = 0.0;
};

static unsigned long long parseProcStatJiffies(const std::string &line) {
    // first token is 'cpu' then series of numbers
    std::istringstream iss(line);
    std::string cpu; iss >> cpu;
    unsigned long long total = 0, v;
    while (iss >> v) total += v;
    return total;
}

static bool readFileFirstLine(const std::string &path, std::string &out) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    std::getline(f, out);
    return true;
}

SystemMonitor::SystemMonitor(int refreshMs) { impl = new Impl(); impl->refreshMs = refreshMs; 
    // read total mem
    std::string line; if (readFileFirstLine("/proc/meminfo", line)) {
        std::istringstream iss(line); std::string key; size_t kb; iss >> key >> kb; impl->totalMem = kb * 1024; }
}

SystemMonitor::~SystemMonitor() { delete impl; }

bool SystemMonitor::update() {
    impl->procs.clear();

    // read total jiffies
    std::string cpuLine;
    if (!readFileFirstLine("/proc/stat", cpuLine)) return false;
    unsigned long long totalJ = parseProcStatJiffies(cpuLine);
    unsigned long long deltaTotal = 0;
    if (impl->prevTotalJiffies != 0) deltaTotal = totalJ - impl->prevTotalJiffies;
    impl->prevTotalJiffies = totalJ;

    // memory
    std::string memLine;
    if (readFileFirstLine("/proc/meminfo", memLine)) {
        std::istringstream iss(memLine); std::string k; unsigned long kb; iss >> k >> kb; impl->totalMem = kb * 1024; }

    DIR *d = opendir("/proc"); if (!d) return false;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_type != DT_DIR) continue;
        char *endp; unsigned long pid = strtoul(ent->d_name, &endp, 10); if (*endp != '\0') continue;

        ProcInfo pi; pi.pid = pid;
        // read /proc/[pid]/stat
        std::string statPath = std::string("/proc/") + ent->d_name + "/stat";
        std::string statLine;
        if (!readFileFirstLine(statPath, statLine)) continue;
        // parse: pid (comm) state ... utime stime ... rss
        std::istringstream iss(statLine);
        std::string comm; char c; iss >> pi.pid >> comm;
        // strip parentheses from comm
        if (comm.size() >= 2 && comm.front() == '(' && comm.back() == ')') comm = comm.substr(1, comm.size()-2);
        pi.name = comm;
        // fast parse to utime(14) and stime(15) and rss(24)
        unsigned long long utime=0, stime=0; long rss=0; 
        for (int i=0;i<11;i++){ unsigned long long tmp; iss >> tmp; }
        iss >> utime >> stime;
        for (int i=0;i<7;i++){ unsigned long long tmp; iss >> tmp; }
        iss >> rss; // pages

        unsigned long long procJ = utime + stime;
        unsigned long long prev = 0; auto it = impl->prevProcJiffies.find(pi.pid); if (it!=impl->prevProcJiffies.end()) prev = it->second;
        if (prev != 0 && deltaTotal != 0) { unsigned long long delta = procJ - prev; pi.cpuPercent = (double)delta / (double)deltaTotal * 100.0; }
        impl->prevProcJiffies[pi.pid] = procJ;

        // memory: rss * page_size
        long page_sz = sysconf(_SC_PAGESIZE);
        if (rss > 0) { pi.memBytes = (size_t)rss * page_sz; if (impl->totalMem) pi.memPercent = 100.0 * (double)pi.memBytes / (double)impl->totalMem; }

        impl->procs.push_back(pi);
    }
    closedir(d);

    double totalCpu = 0; for (auto &p: impl->procs) totalCpu += p.cpuPercent; impl->lastTotalCpuPercent = totalCpu;
    impl->lastTotalMemPercent = 0.0; if (impl->totalMem) {
        size_t used = 0; for (auto &p: impl->procs) used += p.memBytes; impl->lastTotalMemPercent = 100.0 * (double)used / (double)impl->totalMem;
    }
    return true;
}

const std::vector<ProcInfo>& SystemMonitor::getProcesses() const { return impl->procs; }
double SystemMonitor::getTotalCpuPercent() const { return impl->lastTotalCpuPercent; }
double SystemMonitor::getTotalMemPercent() const { return impl->lastTotalMemPercent; }
void SystemMonitor::sortByCpu() { std::sort(impl->procs.begin(), impl->procs.end(), [](auto &a, auto &b){ return a.cpuPercent > b.cpuPercent; }); }
void SystemMonitor::sortByMemory() { std::sort(impl->procs.begin(), impl->procs.end(), [](auto &a, auto &b){ return a.memBytes > b.memBytes; }); }
bool SystemMonitor::killProcess(unsigned long pid) const { int res = kill((pid_t)pid, SIGTERM); return res == 0; }

#endif
