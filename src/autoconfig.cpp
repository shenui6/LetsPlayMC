#include "autoconfig.h"
#include "javadiscovery.h"
#include <QThread>
#include <QFile>
#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <sys/sysctl.h>
#include <mach/mach.h>
#endif
HardwareInfo AutoConfig::hardware(){HardwareInfo h;h.threads=qMax(1,QThread::idealThreadCount());
#ifdef Q_OS_WIN
    MEMORYSTATUSEX status{};status.dwLength=sizeof(status);if(GlobalMemoryStatusEx(&status)){h.totalMb=qint64(status.ullTotalPhys/1048576);h.availableMb=qint64(status.ullAvailPhys/1048576);}
#elif defined(Q_OS_MACOS)
    uint64_t total=0;size_t length=sizeof(total);if(sysctlbyname("hw.memsize",&total,&length,nullptr,0)==0)h.totalMb=qint64(total/1048576);
    vm_statistics64_data_t stats{};mach_msg_type_number_t count=HOST_VM_INFO64_COUNT;vm_size_t page=0;host_page_size(mach_host_self(),&page);if(host_statistics64(mach_host_self(),HOST_VM_INFO64,reinterpret_cast<host_info64_t>(&stats),&count)==KERN_SUCCESS)h.availableMb=qint64((uint64_t(stats.free_count)+stats.inactive_count+stats.purgeable_count)*page/1048576);
#else
    QFile file("/proc/meminfo");if(file.open(QIODevice::ReadOnly)){for(const auto &line:file.readAll().split('\n')){const auto parts=line.simplified().split(' ');if(parts.size()<2)continue;if(parts[0]=="MemTotal:")h.totalMb=parts[1].toLongLong()/1024;if(parts[0]=="MemAvailable:")h.availableMb=parts[1].toLongLong()/1024;}}
#endif
    return h;
}
ConfigRecommendation AutoConfig::recommend(const HardwareInfo &h,const QString &core,const QString &game,int mods){ConfigRecommendation r;const bool modded=core=="forge"||core=="neoforge"||core=="fabric";int desired=JavaDiscovery::requiredMajor(game)>=21?3072:2048;if(core=="forge"||core=="neoforge")desired+=1024;desired+=qMin(8192,qMax(0,mods)*40);const qint64 reserve=qMax<qint64>(1536,h.totalMb/4);const int budget=int(qMax<qint64>(512,qMin(h.totalMb*60/100,h.availableMb-reserve)));r.memoryMb=qBound(512,qMin(desired,budget)/256*256,16384);r.constrained=h.totalMb==0||h.availableMb==0||r.memoryMb<desired;r.maxPlayers=qBound(2,qMin(h.threads*3,r.memoryMb/(modded?384:192)),40);r.viewDistance=h.threads<=4||r.memoryMb<2048?6:h.threads<=8||r.memoryMb<4096?8:10;r.simulationDistance=qMin(r.viewDistance,h.threads<=4?4:6);r.explanation=QString("检测到 %1 个 CPU 线程、物理内存 %2 GB、当前可用 %3 GB。结合 %4、Minecraft %5 与 %6 个 Mod，建议内存 %7 MB、人数 %8、视距 %9、模拟距离 %10。预留至少 %11 MB 给系统和其他应用。%12").arg(h.threads).arg(h.totalMb/1024.0,0,'f',1).arg(h.availableMb/1024.0,0,'f',1).arg(core,game).arg(mods).arg(r.memoryMb).arg(r.maxPlayers).arg(r.viewDistance).arg(r.simulationDistance).arg(reserve).arg(r.constrained?"当前资源不足以达到估算需求，请减少模组或人数。":"这是基于资源的初始建议，实际负载仍取决于地图、玩家行为与模组。");return r;}
