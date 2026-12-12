#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QtGlobal>
#include <memory>
#include <optional>

struct SystemUsage {
    struct Rates { double first = 0, second = 0; };
    struct Memory { quint64 used = 0, total = 0; };
    std::optional<double> cpuPercent;
    int logicalCores = 0;
    std::optional<Memory> memory;
    std::optional<Rates> disk, network;
};

class SystemUsageSampler {
public:
    SystemUsageSampler();
    ~SystemUsageSampler();
    SystemUsage sample();
private:
    struct State;
    std::unique_ptr<State> state;
};
