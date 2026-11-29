#pragma once
#include <QObject>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QTimer>
#include <QJsonObject>
struct ServerStatus {
    bool online=false,completePlayers=false;
    QString motd,version,error,software,playerSource;
    int onlinePlayers=0,maxPlayers=0;
    QStringList players;
    QByteArray iconPng;
};
class ServerQuery final:public QObject {
    Q_OBJECT
public:
    explicit ServerQuery(QObject *parent=nullptr);
    void query(const QString &host,quint16 port);
    bool busy()const;
    static QByteArray varInt(qint32 value);
    static ServerStatus parseStatus(const QJsonObject &);
    static QString chatText(const QJsonValue &);
signals:
    void finished(ServerStatus status);
private:
    QTcpSocket m_tcp;QUdpSocket m_udp;QTimer m_deadline;
    QByteArray m_buffer,m_session;
    QString m_host;quint16 m_port=0;bool m_busy=false,m_tcpDone=false,m_queryDone=false,m_challenged=false;
    ServerStatus m_status;
    void finish();void readTcp();void readUdp();
};
Q_DECLARE_METATYPE(ServerStatus)
