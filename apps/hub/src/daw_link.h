// Fuzzy Hub — demander a DAW Pulses d'ouvrir un projet (HUB2) : /fuzzy/open sur son port, reponse /fuzzy/opened
// (specification « format .fuzzy et protocole OSC »). Sur cet ordinateur seulement. Licence : GPLv3.
#pragma once

#include <QObject>
#include <QTimer>

#include <functional>

class DawLink : public QObject
{
public:
    enum Answer { Accepted, Refused, Silent };
    explicit DawLink (QObject* parent);
    // Une demande a la fois ; done : la reponse, et la raison d'un refus
    void open (const QString& project, std::function<void (Answer, const QString& why)> done);
    bool waiting() const { return done != nullptr; }
    static constexpr int kWait = 2000;               // ms (specification)

private:
    void send();
    void finish (Answer a, const QString& why);
    class QUdpSocket* socket;
    QTimer again, limit;                             // le meme message, repete : un message perdu ne compte pas
    QString id, file;
    std::function<void (Answer, const QString&)> done;
};
