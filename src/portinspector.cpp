#include "portinspector.h"
#include <QTcpServer>
#include <QUdpSocket>
#include <QHostAddress>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSet>
#ifdef Q_OS_WIN
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#elif defined(Q_OS_LINUX)
#include <unistd.h>
#endif

namespace {
QStringList owners(quint16 port) {
    QStringList result;
#ifdef Q_OS_WIN
    QSet<DWORD> pids;
    for(ULONG family:{ULONG(AF_INET),ULONG(AF_INET6)}) {
        ULONG size=0;
        GetExtendedTcpTable(nullptr,&size,FALSE,family,TCP_TABLE_OWNER_PID_LISTENER,0);
        QByteArray data(int(size),Qt::Uninitialized);
        if(GetExtendedTcpTable(data.data(),&size,FALSE,family,TCP_TABLE_OWNER_PID_LISTENER,0)!=NO_ERROR)continue;
        if(family==AF_INET){auto *table=reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(data.data());for(DWORD i=0;i<table->dwNumEntries;++i)if(ntohs(u_short(table->table[i].dwLocalPort))==port)pids.insert(table->table[i].dwOwningPid);}
        else {auto *table=reinterpret_cast<MIB_TCP6TABLE_OWNER_PID*>(data.data());for(DWORD i=0;i<table->dwNumEntries;++i)if(ntohs(u_short(table->table[i].dwLocalPort))==port)pids.insert(table->table[i].dwOwningPid);}
        size=0;
        GetExtendedUdpTable(nullptr,&size,FALSE,family,UDP_TABLE_OWNER_PID,0);
        data.resize(int(size));
        if(GetExtendedUdpTable(data.data(),&size,FALSE,family,UDP_TABLE_OWNER_PID,0)==NO_ERROR){
            if(family==AF_INET){auto *table=reinterpret_cast<MIB_UDPTABLE_OWNER_PID*>(data.data());for(DWORD i=0;i<table->dwNumEntries;++i)if(ntohs(u_short(table->table[i].dwLocalPort))==port)pids.insert(table->table[i].dwOwningPid);}
            else{auto *table=reinterpret_cast<MIB_UDP6TABLE_OWNER_PID*>(data.data());for(DWORD i=0;i<table->dwNumEntries;++i)if(ntohs(u_short(table->table[i].dwLocalPort))==port)pids.insert(table->table[i].dwOwningPid);}
        }
    }
    for(DWORD pid:pids){QString name;HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(process){wchar_t path[32768];DWORD length=32768;if(QueryFullProcessImageNameW(process,0,path,&length))name=QFileInfo(QString::fromWCharArray(path,int(length))).fileName();CloseHandle(process);}if(name.isEmpty())name=pid==4?"System":"未知进程";result<<QString("%1 (PID %2)").arg(name).arg(pid);}
#elif defined(Q_OS_LINUX)
    QSet<QByteArray> inodes;
    for(const QString &path:{QString("/proc/net/tcp"),QString("/proc/net/tcp6"),QString("/proc/net/udp"),QString("/proc/net/udp6")}){QFile table(path);if(!table.open(QIODevice::ReadOnly))continue;for(const auto &line:table.readAll().split('\n')){const auto fields=line.simplified().split(' ');if(fields.size()>9&&(path.contains("udp")||fields[3]=="0A")&&fields[1].split(':').last().toUInt(nullptr,16)==port)inodes.insert(fields[9]);}}
    for(const auto &pid:QDir("/proc").entryList(QDir::Dirs|QDir::NoDotAndDotDot)){bool valid;pid.toLongLong(&valid);if(!valid)continue;QDir fd("/proc/"+pid+"/fd");bool found=false;for(const auto &file:fd.entryList(QDir::AllEntries|QDir::System|QDir::NoDotAndDotDot)){char value[512];const QByteArray path=QFile::encodeName(fd.filePath(file));const auto n=readlink(path.constData(),value,sizeof(value));if(n>0){const QByteArray link(value,n);if(link.startsWith("socket:[")&&inodes.contains(link.mid(8,link.size()-9))){found=true;break;}}}if(found){QFile comm("/proc/"+pid+"/comm");QString name="未知进程";if(comm.open(QIODevice::ReadOnly))name=QString::fromUtf8(comm.readAll()).trimmed();result<<name+" (PID "+pid+")";}}
#else
    for(const QString &protocol:{QString("TCP"),QString("UDP")}){QProcess process;QStringList args{"-nP","-i"+protocol+":"+QString::number(port),"-Fpc"};if(protocol=="TCP")args<<"-sTCP:LISTEN";process.start("/usr/sbin/lsof",args);if(process.waitForFinished(2500)){QString pid;for(const auto &line:QString::fromUtf8(process.readAllStandardOutput()).split('\n')){if(line.startsWith('p'))pid=line.mid(1);if(line.startsWith('c'))result<<line.mid(1)+" (PID "+pid+")";}}}
#endif
    result.removeDuplicates();return result;
}
}
PortStatus PortInspector::check(quint16 port) {
    PortStatus status;status.port=port;
    if(port==0){status.message="端口必须大于 0";return status;}
    QTcpServer ipv4,ipv6;QUdpSocket udp4,udp6;
    const bool v4=ipv4.listen(QHostAddress::AnyIPv4,port);
    if(v4)ipv4.close();
    const bool v6=ipv6.listen(QHostAddress::AnyIPv6,port);
    if(v6)ipv6.close();
    const bool u4=udp4.bind(QHostAddress::AnyIPv4,port,QUdpSocket::DontShareAddress);
    if(u4)udp4.close();
    const bool u6=udp6.bind(QHostAddress::AnyIPv6,port,QUdpSocket::DontShareAddress);
    if(u6)udp6.close();
    const bool addressInUse=(!v4&&ipv4.serverError()==QAbstractSocket::AddressInUseError)||(!v6&&ipv6.serverError()==QAbstractSocket::AddressInUseError)||(!u4&&udp4.error()==QAbstractSocket::AddressInUseError)||(!u6&&udp6.error()==QAbstractSocket::AddressInUseError);
#ifdef Q_OS_WIN
    // Winsock may allow a second bind on a port held by a dual-stack TCP
    // listener. Check the owner table after closing our probe sockets.
    const auto names=owners(port);
#else
    const auto names=(!v4||!v6||!u4||!u6)?owners(port):QStringList();
#endif
    if(!names.isEmpty()||addressInUse){status.state=PortStatus::Occupied;status.owner=names.isEmpty()?"未知进程（无权限读取进程信息）":names.join("、");status.message="端口已被 "+status.owner+" 占用";}
    else if(v4&&u4&&(v6||ipv6.serverError()==QAbstractSocket::UnsupportedSocketOperationError)&&(u6||udp6.error()==QAbstractSocket::UnsupportedSocketOperationError)){status.state=PortStatus::Available;status.message="端口可被使用";}
    else {status.message="端口无法使用："+(!v4?ipv4.errorString():!u4?udp4.errorString():!v6?ipv6.errorString():udp6.errorString());}
    return status;
}
