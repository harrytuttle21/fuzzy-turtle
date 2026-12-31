// Fuzzy VJing Player — la fenetre et l'essai de 2 heures : le lancer, le faire jouer tout seul, montrer son resume. Licence : GPLv3.
#include "effect_names.h"
#include "vj_window.h"
#include "version.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>

void VjWindow::testOrStop()
{
    if (endurance.isRunning()) return endTest();
    if (locked()) return;
    if (bank.isEmpty()) return say (tr ("Add clips first: the test plays them"), true);
    const int n = choose (tr ("The test lasts 2 hours. Every 10 seconds it writes the pictures per second, the memory, the processor and the heat.\n\n“Play by itself” changes the clips and the effects every 8 seconds, never the strobe. "
                              "You can go on using the app.\n\nFor a real test: plug the power cable in, and turn the output on."), { tr ("Play by itself"), tr ("Only measure"), tr ("Cancel") });
    if (n == 0 || n == 1) startTest (n == 0);
}
void VjWindow::startTest (bool alone)
{
    static const char* const powers[3] { "720p, 30", "1080p, 30", "1080p, 60" };
    const QString mode = powers[std::clamp (QSettings().value ("output/power", 0).toInt(), 0, 2)];
    if (! endurance.start (tr ("App %1, %2, %3; %4 pictures per second; %5").arg (vjVersion(), QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(), mode, alone ? tr ("played by itself") : tr ("played by hand")))) return say (tr ("The test cannot write its file"), true);
#if defined(__APPLE__)
    testAwake.start ("/usr/bin/caffeinate", { "-d", "-i", "-w", QString::number (QCoreApplication::applicationPid()) });
#endif
    if (alone) { testBank = bank.current(); testStep = 0; selfPlay->start(); playAlone(); }
    testAction->setText (tr ("Stop the 2-hour test"));
    say (tr ("The test has started: 2 hours. To stop it: Output menu."));
}
void VjWindow::endTest()
{
    const bool done = endurance.isOver(), alone = selfPlay->isActive();
    selfPlay->stop();
    glide->stop();
    testAwake.terminate();
    const QString result = endurance.finish();
    testAction->setText (tr ("2-hour test…"));
    fps->setToolTip ({});
    if (alone)
    {
        for (int l = 0; l < 2; ++l) effectsOff (l);
        topOff();
        showBank (testBank);
    }
    if (! result.isEmpty()) lastTest = result;
    if (done) { say (tr ("The 2-hour test is over. To see it: Output menu, Test result")); messageTimer->stop(); }      // personne ne regarde peut-etre : rien ne s'ouvre, et le message reste
    else showTest();
}
void VjWindow::showTest()
{
    if (lastTest.isEmpty())                           // celui d'un autre jour
    {
        const auto l = QDir (Endurance::folder()).entryList ({ "*.txt" }, QDir::Files, QDir::Name);
        if (QFile f (l.isEmpty() ? QString() : Endurance::folder() + "/" + l.back()); ! l.isEmpty() && f.open (QIODevice::ReadOnly)) lastTest = QString::fromUtf8 (f.readAll());
    }
    if (lastTest.isEmpty()) return say (tr ("No test yet: Output menu, 2-hour test"));
    auto* m = new QMessageBox (QMessageBox::NoIcon, tr ("Test result"), lastTest.toHtmlEscaped().replace ("\n", "<br>"), QMessageBox::Close, this);
    m->setObjectName ("testResult");
    m->setTextInteractionFlags (Qt::TextSelectableByMouse);
    auto* files = m->addButton (tr ("Show the files"), QMessageBox::ActionRole);
    QObject::disconnect (files, &QAbstractButton::clicked, nullptr, nullptr);          // il ne ferme pas la fenetre
    connect (files, &QPushButton::clicked, this, [] { QDesktopServices::openUrl (QUrl::fromLocalFile (Endurance::folder())); });
    m->setAttribute (Qt::WA_DeleteOnClose);
    m->setModal (false);                              // on continue a jouer
    m->show();
}
void VjWindow::testSecond (double f, bool late)       // a chaque mesure du moteur, une fois par seconde
{
    if (! endurance.isRunning()) return;
    endurance.second (f, Engine::rateOf ((Engine::Power) QSettings().value ("output/power", 0).toInt()), stats.cpuPercent(), stats.appMB(), Endurance::heatNow(), output.isOpen(), late);
    const int s = endurance.elapsed();
    fps->setText (tr ("%1 fps\ntest %2:%3").arg (qRound (f)).arg (s / 3600).arg (s / 60 % 60, 2, 10, QChar ('0')));
    if (endurance.isOver()) endTest();
}
void VjWindow::playAlone()                            // toutes les 8 secondes : un autre clip, un fondu de 2 secondes, un effet ; parfois une forme ou un texte, une autre banque
{
    ++testStep;
    if (testStep % 12 == 0 && bank.count() > 1) { int b = (bank.current() + 1) % bank.count(); while (bank.isEmpty (b)) b = (b + 1) % bank.count(); showBank (b); }
    QList<int> clips, tops;
    for (int i = 0; i < Bank::kSlots; ++i)
    {
        const Slot& s = bank.at (i);
        if (s.own()) tops << i;
        else if (s.state == Slot::Ready && s.id != playingId[0] && s.id != playingId[1] && (! s.camera || cameras.isLive (s.camera->id) || camera::system().access() == camera::Access::Granted)) clips << i;
    }
    const auto any = [&] (int n) { return std::uniform_int_distribution<int> (0, n - 1) (dice); };
    const int l = layerFor (Auto);
    if (! clips.isEmpty())
    {
        const int i = clips[any ((int) clips.size())];
        effectsOff (l);
        if (testStep % 3 != 0) setOn (QString ("%1.%2.on").arg (l == 0 ? "A" : "B", kEffectList[any (Engine::kEffects)].id), true);
        if (bank.at (i).camera) playCamera (i, l); else launch (i, l);
    }
    if (testStep % 4 == 0 && ! tops.isEmpty()) toggleTop (tops[any ((int) tops.size())]);
    else if (testStep % 4 == 2) topOff();
    glideTo = l == 0 ? 0 : 100;
    glide->start();
}
void VjWindow::buildTest (QMenu* m)
{
    selfPlay = new QTimer (this);
    selfPlay->setInterval (8000);
    connect (selfPlay, &QTimer::timeout, this, &VjWindow::playAlone);
    glide = new QTimer (this);
    glide->setInterval (40);
    connect (glide, &QTimer::timeout, this, [this]
    {
        const int now = fader->value();
        setFade (now + std::clamp (glideTo - now, -2, 2));
        if (fader->value() == glideTo) glide->stop();
    });
    testAction = m->addAction (tr ("2-hour test…"));
    connect (testAction, &QAction::triggered, this, &VjWindow::testOrStop);
    connect (m->addAction (tr ("Test result")), &QAction::triggered, this, &VjWindow::showTest);
}
