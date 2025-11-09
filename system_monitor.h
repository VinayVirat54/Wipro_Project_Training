#pragma once

#include <string>
#include <vector>

struct ProcInfo {
    unsigned long pid = 0;
    std::string name;
    double cpuPercent = 0.0;
    size_t memBytes = 0;
    double memPercent = 0.0;
};

class SystemMonitor {
public:
    explicit SystemMonitor(int refreshMs = 2000);
    ~SystemMonitor();

    // collect a fresh snapshot, returns true on success
    bool update();

    const std::vector<ProcInfo>& getProcesses() const;
    double getTotalCpuPercent() const;
    double getTotalMemPercent() const;

    void sortByCpu();
    void sortByMemory();

    bool killProcess(unsigned long pid) const;

private:
    struct Impl;
    Impl* impl;
};
