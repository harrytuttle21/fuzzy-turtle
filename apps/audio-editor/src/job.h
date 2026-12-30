// Fuzzy Quick Audio Editor — un travail long a la fois (ouvrir, mesurer, exporter), hors de la fenetre. Licence : GPLv3.
#pragma once
#include <QObject>
#include <QThread>

#include <atomic>
#include <functional>
#include <memory>
#include <string>

class Job : public QObject
{
    Q_OBJECT
public:
    using GoOn = std::function<bool (double)>;
    using QObject::QObject;
    ~Job() override { stop(); }
    bool running() const { return thread != nullptr; }
    double progress() const { return now; }
    // `work` tourne a part et rend l'erreur ; `done` revient dans la fenetre (jamais apres stop)
    void start (std::function<std::string (const GoOn&)> work, std::function<void (QString)> done)
    {
        stop();
        now = 0;
        cancelled = std::make_shared<std::atomic<bool>> (false);
        auto error = std::make_shared<std::string>();
        thread = QThread::create ([this, work = std::move (work), error, off = cancelled]
        {
            *error = work ([this, &off] (double p) { now = p; return ! off->load(); });
        });
        connect (thread, &QThread::finished, this, [this, error, off = cancelled, done = std::move (done)]
        {
            if (off->load() || thread == nullptr) return;
            thread->deleteLater();
            thread = nullptr;
            emit changed();
            done (QString::fromStdString (*error));
        });
        thread->start();
        emit changed();
    }
    void stop()
    {
        if (thread == nullptr) return;
        cancelled->store (true);
        thread->wait();
        thread->deleteLater();
        thread = nullptr;
        emit changed();
    }

signals:
    void changed();

private:
    QThread* thread = nullptr;
    std::shared_ptr<std::atomic<bool>> cancelled;
    std::atomic<double> now { 0 };
};
