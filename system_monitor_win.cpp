#include "system_monitor.h"

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <tchar.h>
#include <unordered_map>
#include <algorithm>
#include <vector>
#include <iostream>

#include <chrono>
using namespace std::literals::chrono_literals;

struct SystemMonitor::Impl {
    int refreshMs = 2000;
    std::vector<ProcInfo> procs;
    unsigned long long prevSystemTotal = 0;
    std::unordered_map<unsigned long, unsigned long long> prevProcTotal;
    SIZE_T totalPhys = 0;
    double lastTotalCpuPercent = 0.0;
    double lastTotalMemPercent = 0.0;
};

static unsigned long long filetimeToULL(const FILETIME &ft) {
    ULARGE_INTEGER li; li.LowPart = ft.dwLowDateTime; li.HighPart = ft.dwHighDateTime; return li.QuadPart;
}

SystemMonitor::SystemMonitor(int refreshMs) {
    impl = new Impl();
    impl->refreshMs = refreshMs;
    MEMORYSTATUSEX m; m.dwLength = sizeof(m); if (GlobalMemoryStatusEx(&m)) impl->totalPhys = m.ullTotalPhys;
}

SystemMonitor::~SystemMonitor() { delete impl; }

bool SystemMonitor::update() {
    impl->procs.clear();

    typedef BOOL (WINAPI *GetSystemTimes_t)(LPFILETIME, LPFILETIME, LPFILETIME);
    GetSystemTimes_t pGetSystemTimes = (GetSystemTimes_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetSystemTimes");
    if (!pGetSystemTimes) return false;

    FILETIME idleTime, kernelTime, userTime;
    if (!pGetSystemTimes(&idleTime, &kernelTime, &userTime)) return false;

    unsigned long long sysUser = filetimeToULL(userTime);
    unsigned long long sysKernel = filetimeToULL(kernelTime);
    unsigned long long systemTotal = sysUser + sysKernel;
    unsigned long long systemDelta = 0;
    if (impl->prevSystemTotal != 0) systemDelta = systemTotal - impl->prevSystemTotal;
    impl->prevSystemTotal = systemTotal;

    MEMORYSTATUSEX memSt; memSt.dwLength = sizeof(memSt); GlobalMemoryStatusEx(&memSt);
    impl->lastTotalMemPercent = (memSt.ullTotalPhys == 0) ? 0.0 : (100.0 * (double)(memSt.ullTotalPhys - memSt.ullAvailPhys) / (double)memSt.ullTotalPhys);
    impl->totalPhys = memSt.ullTotalPhys;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32 pe; pe.dwSize = sizeof(pe);
    if (!Process32First(snap, &pe)) { CloseHandle(snap); return false; }

    do {
        ProcInfo pi; pi.pid = pe.th32ProcessID;
        TCHAR *nameT = pe.szExeFile;
#ifdef UNICODE
        std::wstring ws(nameT);
        int size_needed = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, NULL, 0, NULL, NULL);
        if (size_needed > 0) { std::string s(size_needed, 0); WideCharToMultiByte(CP_UTF8,0,ws.c_str(),-1,&s[0],size_needed,NULL,NULL); if(!s.empty()&&s.back()=='\0') s.pop_back(); pi.name = s; }
        else pi.name = "";
#else
        pi.name = std::string(nameT);
#endif

        pi.cpuPercent = 0.0; pi.memBytes = 0; pi.memPercent = 0.0;

        HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pi.pid);
        if (hProc) {
            PROCESS_MEMORY_COUNTERS pmc; if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) { pi.memBytes = pmc.WorkingSetSize; if (impl->totalPhys) pi.memPercent = 100.0 * (double)pi.memBytes / (double)impl->totalPhys; }
            FILETIME ftCreation, ftExit, ftKernel, ftUser; if (GetProcessTimes(hProc, &ftCreation, &ftExit, &ftKernel, &ftUser)) {
                unsigned long long procTotal = filetimeToULL(ftKernel) + filetimeToULL(ftUser);
                unsigned long long prev = 0; auto it = impl->prevProcTotal.find(pi.pid); if (it != impl->prevProcTotal.end()) prev = it->second;
                if (prev != 0 && systemDelta != 0) { unsigned long long delta = procTotal - prev; pi.cpuPercent = (double)delta / (double)systemDelta * 100.0; }
                impl->prevProcTotal[pi.pid] = procTotal;
            }
            CloseHandle(hProc);
        }

        impl->procs.push_back(pi);
    } while (Process32Next(snap, &pe));

    CloseHandle(snap);

    double totalCpu = 0; for (auto &p: impl->procs) totalCpu += p.cpuPercent; impl->lastTotalCpuPercent = totalCpu;
    return true;
}

const std::vector<ProcInfo>& SystemMonitor::getProcesses() const { return impl->procs; }
double SystemMonitor::getTotalCpuPercent() const { return impl->lastTotalCpuPercent; }
double SystemMonitor::getTotalMemPercent() const { return impl->lastTotalMemPercent; }
void SystemMonitor::sortByCpu() { std::sort(impl->procs.begin(), impl->procs.end(), [](auto &a, auto &b){ return a.cpuPercent > b.cpuPercent; }); }
void SystemMonitor::sortByMemory() { std::sort(impl->procs.begin(), impl->procs.end(), [](auto &a, auto &b){ return a.memBytes > b.memBytes; }); }
bool SystemMonitor::killProcess(unsigned long pid) const { HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid); if (!h) return false; BOOL ok = TerminateProcess(h, 1); CloseHandle(h); return ok == TRUE; }

#endif
