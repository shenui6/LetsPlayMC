#include "systemusage.h"

#include <QFile>
#include <QFileInfo>
#include <QThread>
#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CFNumber.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <sys/socket.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/route.h>
#include <sys/sysctl.h>
#include <vector>
#endif

namespace {
struct Pair { quint64 first, second; };
using Counters = QHash<QByteArray, Pair>;

std::optional<SystemUsage::Rates> measure(const Counters &now, std::optional<Counters> &last, double seconds) {
    SystemUsage::Rates result;
    int measured = 0;
    if (last && seconds > 0 && seconds < 10) {
        for (auto it = now.cbegin(); it != now.cend(); ++it) {
            const auto old = last->constFind(it.key());
            if (old == last->cend() || it->first < old->first || it->second < old->second) continue;
            result.first += (it->first - old->first) / seconds;
            result.second += (it->second - old->second) / seconds;
            ++measured;
        }
    }
    last = now;
    return measured ? std::optional(result) : std::nullopt;
}

#ifdef Q_OS_WIN
quint64 ticks(FILETIME t) { return (quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime; }
#elif defined(Q_OS_LINUX)
QList<QByteArray> lines(const char *path) {
    QFile file(QString::fromLatin1(path));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll().split('\n');
}
#elif defined(Q_OS_MACOS)
quint64 number(CFDictionaryRef dict, CFStringRef key) {
    auto value = CFDictionaryGetValue(dict, key);
    qint64 n = 0;
    if (value && CFGetTypeID(value) == CFNumberGetTypeID()) CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt64Type, &n);
    return n > 0 ? quint64(n) : 0;
}
#endif
}

struct SystemUsageSampler::State {
    QElapsedTimer clock;
    std::optional<Pair> cpu;
    std::optional<Counters> disk, network;
#ifdef Q_OS_WIN
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER read = nullptr, write = nullptr;
    bool primed = false;
    State() {
        if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS) {
            PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", 0, &read);
            PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", 0, &write);
        }
    }
    ~State() { if (query) PdhCloseQuery(query); }
#endif
};

SystemUsageSampler::SystemUsageSampler() : state(std::make_unique<State>()) { state->clock.start(); }
SystemUsageSampler::~SystemUsageSampler() = default;

SystemUsage SystemUsageSampler::sample() {
    SystemUsage result;
    result.logicalCores = qMax(1, QThread::idealThreadCount());
    const double seconds = state->clock.restart() / 1000.0;
    std::optional<Pair> cpu;
    Counters disk, network;
#ifdef Q_OS_WIN
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) cpu = Pair{ticks(idle), ticks(kernel) + ticks(user)};
    MEMORYSTATUSEX memory{}; memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys >= memory.ullAvailPhys && memory.ullTotalPhys)
        result.memory = SystemUsage::Memory{memory.ullTotalPhys - memory.ullAvailPhys, memory.ullTotalPhys};
    if (state->query && state->read && state->write) {
        if (PdhCollectQueryData(state->query) == ERROR_SUCCESS) {
            PDH_FMT_COUNTERVALUE r{}, w{};
            const auto valid = [](DWORD status) { return status == PDH_CSTATUS_VALID_DATA || status == PDH_CSTATUS_NEW_DATA; };
            if (state->primed && seconds < 10 && PdhGetFormattedCounterValue(state->read, PDH_FMT_DOUBLE, nullptr, &r) == ERROR_SUCCESS &&
                PdhGetFormattedCounterValue(state->write, PDH_FMT_DOUBLE, nullptr, &w) == ERROR_SUCCESS && valid(r.CStatus) && valid(w.CStatus))
                result.disk = SystemUsage::Rates{qMax(0.0, r.doubleValue), qMax(0.0, w.doubleValue)};
            state->primed = true;
        } else state->primed = false;
    }
    MIB_IF_TABLE2 *table = nullptr;
    if (GetIfTable2(&table) == NO_ERROR) {
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const auto &p = table->Table[i];
            if (p.Type == IF_TYPE_SOFTWARE_LOOPBACK || p.Type == IF_TYPE_TUNNEL || !p.InterfaceAndOperStatusFlags.HardwareInterface) continue;
            network.insert(QByteArray::number(p.InterfaceLuid.Value), {p.OutOctets, p.InOctets});
        }
        FreeMibTable(table);
    }
#elif defined(Q_OS_LINUX)
    const auto stat = lines("/proc/stat");
    if (!stat.isEmpty()) {
        const auto fields = stat.front().simplified().split(' ');
        if (fields.size() >= 5 && fields[0] == "cpu") {
            quint64 total = 0;
            for (int i = 1; i < qMin(9, int(fields.size())); ++i) total += fields[i].toULongLong();
            cpu = Pair{fields[4].toULongLong() + fields.value(5).toULongLong(), total};
        }
    }
    quint64 total = 0, available = 0;
    bool haveAvailable = false;
    for (const auto &line : lines("/proc/meminfo")) {
        if (line.startsWith("MemTotal:")) total = line.simplified().split(' ').value(1).toULongLong() * 1024;
        if (line.startsWith("MemAvailable:")) { available = line.simplified().split(' ').value(1).toULongLong() * 1024; haveAvailable = true; }
    }
    if (total && haveAvailable && available <= total) result.memory = SystemUsage::Memory{total - available, total};
    for (const auto &line : lines("/proc/diskstats")) {
        const auto f = line.simplified().split(' ');
        if (f.size() < 10) continue;
        const QString path = "/sys/class/block/" + QString::fromUtf8(f[2]);
        const auto target = QFileInfo(path).canonicalFilePath();
        if (target.isEmpty() || target.contains("/virtual/") || QFileInfo::exists(path + "/partition")) continue;
        disk.insert(f[2], {f[5].toULongLong() * 512, f[9].toULongLong() * 512});
    }
    for (const auto &line : lines("/proc/net/dev")) {
        const auto colon = line.indexOf(':');
        if (colon < 0) continue;
        const auto name = line.left(colon).trimmed();
        if (name == "lo" || QFileInfo("/sys/class/net/" + QString::fromUtf8(name)).canonicalFilePath().contains("/virtual/")) continue;
        const auto f = line.mid(colon + 1).simplified().split(' ');
        if (f.size() >= 9) network.insert(name, {f[8].toULongLong(), f[0].toULongLong()});
    }
#elif defined(Q_OS_MACOS)
    const auto host = mach_host_self();
    host_cpu_load_info_data_t load{};
    mach_msg_type_number_t loadCount = HOST_CPU_LOAD_INFO_COUNT;
    if (host_statistics(host, HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&load), &loadCount) == KERN_SUCCESS) {
        quint64 total = 0;
        for (auto n : load.cpu_ticks) total += n;
        cpu = Pair{load.cpu_ticks[CPU_STATE_IDLE], total};
    }
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t vmCount = HOST_VM_INFO64_COUNT;
    vm_size_t pageSize = 0;
    quint64 totalBytes = 0;
    size_t totalSize = sizeof(totalBytes);
    if (sysctlbyname("hw.memsize", &totalBytes, &totalSize, nullptr, 0) == 0 && totalBytes && host_page_size(host, &pageSize) == KERN_SUCCESS &&
        host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &vmCount) == KERN_SUCCESS) {
        const auto usedPages = quint64(vm.active_count) + vm.wire_count + vm.compressor_page_count;
        result.memory = SystemUsage::Memory{qMin(totalBytes, usedPages * pageSize), totalBytes};
    }
    mach_port_deallocate(mach_task_self(), host);
    io_iterator_t drives = 0;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, IOServiceMatching("IOBlockStorageDriver"), &drives) == KERN_SUCCESS) {
        while (auto drive = IOIteratorNext(drives)) {
            CFTypeRef stats = IORegistryEntryCreateCFProperty(drive, CFSTR("Statistics"), kCFAllocatorDefault, 0);
            uint64_t id = 0;
            if (stats && CFGetTypeID(stats) == CFDictionaryGetTypeID() && IORegistryEntryGetRegistryEntryID(drive, &id) == KERN_SUCCESS) {
                const auto dict = static_cast<CFDictionaryRef>(stats);
                disk.insert(QByteArray::number(quint64(id)), {number(dict, CFSTR("Bytes (Read)")), number(dict, CFSTR("Bytes (Write)"))});
            }
            if (stats) CFRelease(stats);
            IOObjectRelease(drive);
        }
        IOObjectRelease(drives);
    }
    int mib[] = {CTL_NET, PF_ROUTE, 0, 0, NET_RT_IFLIST2, 0};
    size_t size = 0;
    if (sysctl(mib, 6, nullptr, &size, nullptr, 0) == 0 && size) {
        std::vector<char> entries(size);
        if (sysctl(mib, 6, entries.data(), &size, nullptr, 0) == 0) {
            for (size_t offset = 0; offset + sizeof(if_msghdr) <= size;) {
                const auto *msg = reinterpret_cast<const if_msghdr *>(entries.data() + offset);
                if (!msg->ifm_msglen || msg->ifm_msglen > size - offset) break;
                if (msg->ifm_type == RTM_IFINFO2 && msg->ifm_msglen >= sizeof(if_msghdr2) + sizeof(sockaddr_dl)) {
                    const auto *info = reinterpret_cast<const if_msghdr2 *>(msg);
                    const auto *address = reinterpret_cast<const sockaddr_dl *>(info + 1);
                    const QByteArray name(address->sdl_data, qMin(int(address->sdl_nlen), int(sizeof(address->sdl_data))));
                    if (name.startsWith("en") && !(info->ifm_flags & IFF_LOOPBACK)) network.insert(name, {info->ifm_data.ifi_obytes, info->ifm_data.ifi_ibytes});
                }
                offset += msg->ifm_msglen;
            }
        }
    }
#endif
    if (cpu && state->cpu && cpu->second > state->cpu->second && cpu->first >= state->cpu->first && seconds < 10) {
        const auto interval = cpu->second - state->cpu->second;
        result.cpuPercent = 100.0 * (interval - qMin(interval, cpu->first - state->cpu->first)) / interval;
    }
    state->cpu = cpu;
#ifndef Q_OS_WIN
    result.disk = measure(disk, state->disk, seconds);
#endif
    result.network = measure(network, state->network, seconds);
    return result;
}
