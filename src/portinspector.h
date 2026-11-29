#pragma once
#include <QString>
#include <QtGlobal>

struct PortStatus {
    enum State { Available, Occupied, Unavailable } state = Unavailable;
    quint16 port = 0;
    QString owner, message;
};
class PortInspector {
public:
    // Call off the GUI thread: finding a process may require OS queries.
    static PortStatus check(quint16 port);
};
