#pragma once
#include <QLocalSocket>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>

// Лише локальний Discord IPC за вказаним користувачем Application ID.
class Presence : public QObject {
    QLocalSocket channel;
    QByteArray input;
    QString client;
    bool playing=false;
    void writeFrame(quint32 op,const QByteArray& data) {
        char header[8];
        qToLittleEndian<quint32>(op,header);
        qToLittleEndian<quint32>(quint32(data.size()),header+4);
        channel.write(header,8);
        channel.write(data);
    }
    void send(quint32 op,const QJsonObject& obj) {
        writeFrame(op,QJsonDocument(obj).toJson(QJsonDocument::Compact));
    }
public:
    explicit Presence(QObject* parent):QObject(parent) {
        connect(&channel,&QLocalSocket::connected,this,[this]{ send(0,{{"v",1},{"client_id",client}}); });
        connect(&channel,&QLocalSocket::readyRead,this,[this]{
            input+=channel.readAll();
            while (input.size()>=8) {
                const auto op=qFromLittleEndian<quint32>(input.constData());
                const auto size=qFromLittleEndian<quint32>(input.constData()+4);
                if (size>1024*1024) { channel.abort(); return; }
                if (input.size()<qint64(8+size)) return;
                const auto body=input.mid(8,size);
                input.remove(0,8+size);
                if (op==3) writeFrame(4,body);
                if (op!=1 || QJsonDocument::fromJson(body).object().value("evt").toString()!="READY") continue;
                QJsonObject activity{{"details","Minecraft Java Edition"},{"state","CyberLauncher"},
                    {"timestamps",QJsonObject{{"start",QDateTime::currentSecsSinceEpoch()}}}};
                send(1,{{"cmd","SET_ACTIVITY"},{"nonce",QString::number(QDateTime::currentMSecsSinceEpoch())},
                    {"args",QJsonObject{{"pid",QCoreApplication::applicationPid()},{"activity",activity}}}});
            }
        });
    }
    void sync(bool game,const QString& id) {
        if (game==playing && client==id) return;
        playing=game;
        client=id;
        channel.abort();
        input.clear();
        if (!game || id.isEmpty()) return;
#ifdef Q_OS_WIN
        channel.connectToServer("discord-ipc-0");
#else
        auto base=qEnvironmentVariable("XDG_RUNTIME_DIR",QDir::tempPath());
        channel.connectToServer(QDir(base).filePath("discord-ipc-0"));
#endif
    }
};
