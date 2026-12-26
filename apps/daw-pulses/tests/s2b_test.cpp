// S2b (26/12) : caler finement : onde detaillee demandee au moteur par morceaux, zoom plus fort, temps et doubles croches,
// notes des patterns en petits traits.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#include "multi_view.h"
#include "wave_loader.h"
#undef private
#include "harness.h"
#include "audio_blocks.h"
#include "transport.h"

#include <QtEndian>
#include <QElapsedTimer>

namespace
{
void pad4 (QByteArray& b) { while (b.size() % 4) b.append ('\0'); }
void text (QByteArray& b, const QByteArray& s) { b += s; b.append ('\0'); pad4 (b); }
void number (QByteArray& b, qint32 v) { char c[4]; qToBigEndian (v, c); b.append (c, 4); }
QByteArray answer (int slot, const QString& file, int first, int total, const QByteArray& part)   // comme le moteur (JUCE)
{
    QByteArray b;
    text (b, "/fuzzy/proto/clip/wave");
    text (b, ",isiib");
    number (b, slot);
    text (b, file.toUtf8());
    number (b, first);
    number (b, total);
    number (b, (qint32) part.size());
    b += part;
    pad4 (b);
    return b;
}
}

FT_TEST_MAIN ("s2b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 900);
    w->songShowColumns (false);
    w->transport->setBpm (120);
    auto& st = w->state;
    SongView* v = w->songView;
    MultiView* m = w->multiView;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };

    // une batterie : un coup toutes les 500 ms, qui s'eteint en 120 ms ; 20 s
    QByteArray wave (20000, '\0');
    for (int i = 0; i < wave.size(); ++i)
        wave[i] = (char) (unsigned char) (i % 500 < 120 ? 255 - i % 500 * 2 : 3);
    QVector<float> coarse (256, 0.9f);
    const auto clip = [&] (const QString& file, double start, int slot)
    {
        session::Clip c;
        c.file = file;
        c.start = start;
        c.length = 20;
        c.slot = slot;
        c.peaks = coarse;
        return c;
    };

    ft::section ("1. L'onde arrive par morceaux, meme si un morceau se perd");
    QUdpSocket out;
    QStringList asked;
    int lose = 1;                                    // le 2e morceau est perdu la premiere fois
    const auto serve = [&] (int ms, bool answering = true)
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms)
        {
            fake.read();
            for (const auto& q : fake.messages)
                if (q.address == "/fuzzy/proto/clip/wave")
                {
                    const int slot = q.args[0].toInt(), first = q.args[1].toInt();
                    asked << QString ("%1:%2").arg (slot).arg (first);
                    if (! answering || (first == 7500 && lose-- > 0))
                        continue;
                    out.writeDatagram (answer (slot, "/x/loop.wav", first, (int) wave.size(), wave.mid (first, 7500)), QHostAddress::LocalHost, EngineLink::kReplyPort);
                }
            fake.messages.clear();
            ft::wait (5);
        }
    };
    st.multi.append (session::MultiTrack());
    st.multi[0].name = "Drums";
    st.multi[0].clips.append (clip ("/x/loop.wav", 0, 3));
    st.multi[0].clips.append (clip ("/x/loop.wav", 24, 4));
    ft::check (audio::level (st.multi[0].clips[0], 0.2, 0.21) > 0.85, "avant : l'onde grossiere");
    fake.clear();
    w->fillWaves();
    serve (900);
    ft::check (st.multi[0].clips[0].wave == wave, "les 3 morceaux sont la, celui perdu a ete redemande : " + asked.join (" "));
    ft::check (st.multi[0].clips[1].wave == wave && ! asked.contains ("4:0"), "le meme fichier ailleurs : pas relu");
    ft::check (st.multi[0].clips[0].wave.constData() == st.multi[0].clips[1].wave.constData(), "et pas de memoire en plus");
    ft::check (audio::level (st.multi[0].clips[0], 0.2, 0.21) < 0.02 && audio::level (st.multi[0].clips[0], 0.5, 0.501) > 0.99, "le creux et le coup se voient");
    ft::check (audio::level (st.multi[0].clips[0], 0.45, 0.55) > 0.99, "dezoome : le plus fort du morceau");

    ft::section ("2. Fichier remplace, moteur muet, Cmd+Z");
    asked.clear();
    emit w->engine->clipLoaded (3, "/x/loop.wav", 20, "", coarse);
    serve (60);
    ft::check (! st.multi[0].clips[0].wave.isEmpty() && asked.isEmpty(), "recharge a l'identique : l'onde reste, rien n'est redemande");
    QVector<float> other (256, 0.4f);
    emit w->engine->clipLoaded (3, "/x/loop.wav", 20, "", other);
    serve (120);
    ft::check (asked.contains ("3:0") && ! st.multi[0].clips[0].wave.isEmpty(), "autre contenu : relu");
    st.multi[0].clips.append (clip ("/x/muet.wav", 50, 7));
    st.multi[0].clips.back().peaks = other;
    asked.clear();
    w->fillWaves();
    w->waves->timer.setInterval (20);
    serve (400, false);
    const int tries = (int) asked.size();
    w->fillWaves();
    serve (100, false);
    ft::check (tries >= 3 && tries <= WaveLoader::kTries && asked.size() == tries && w->waves->jobs.isEmpty(), QString ("sans reponse : %1 essais, puis plus rien").arg (tries));
    ft::check (audio::level (st.multi[0].clips.back(), 1, 1.01) > 0.39, "l'onde grossiere reste");
    w->waves->received (9, "/x/rien.wav", 0, 100, QByteArray (100, 'a'));
    ft::check (w->waves->jobs.isEmpty(), "un morceau pas demande : ignore");
    st.multi[0].clips.removeLast();
    st.multi[0].clips[0].wave.clear();
    w->fillWaves();
    ft::check (st.multi[0].clips[0].wave.isEmpty() || st.multi[0].clips[0].peaks == st.multi[0].clips[1].peaks, "contenus differents : pas melanges");
    st.multi[0].clips[0].peaks = coarse;
    w->fillWaves();
    ft::check (st.multi[0].clips[0].wave == wave, "un bloc revenu sans son onde la retrouve");
    QVariantList args;
    QString address;
    QByteArray cut = answer (1, "/x/a.wav", 0, 100, QByteArray (100, 'a'));
    ft::check (fuzzy::osc::parse (cut, address, args) && args.size() == 5 && args[4].toByteArray().size() == 100, "message lu");
    ft::check (! fuzzy::osc::parse (cut.left (cut.size() - 40), address, args), "message coupe : refuse");

    ft::section ("3. Les notes des patterns");
    seq::Pattern p;
    p.length = 16;
    for (int r = 0; r < 16; r += 4)
        p.rows[(size_t) r][0].note = 36;
    p.rows[4][1].note = 38;
    p.rows[4][1].velocity = 120;
    p.rows[7][2].note = 42;
    p.rows[7][2].velocity = 40;
    p.rows[7][2].offset = 6;
    p.rows[20][0].note = 36;                         // apres la fin du pattern
    w->sequencer.setPatternAt (0, 0, p);
    const auto ticks = w->sequencer.patternTicks (0, 0);
    ft::check (ticks.size() == 5 && ticks[1].velocity == 120 && std::abs (ticks[2].row - 7.25f) < 1e-4 && ticks[2].velocity == 40, "un trait par ligne : la note la plus forte, avec son decalage");
    ft::check (w->sequencer.patternTicks (0, 9).empty() && w->sequencer.patternTicks (0, -1).empty(), "pattern vide : rien");
    seq::Scene sc;
    sc.used = true;
    sc.name = "Intro";
    sc.pattern[0] = 0;
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 4 }, { 0, 1, 4 } });
    w->songDock->raise();
    w->refreshAll();
    ft::wait (60);
    v->clearAudioPick();
    // le dessin : la colonne d'une note est plus claire, en bas de sa case, que la colonne d'a cote
    v->setBarWidth (320);
    v->scrollPx = 0;
    const auto light = [&] (const QImage& img, double x, double y) { return QColor (img.pixel ((int) (x * img.devicePixelRatio()), (int) (y * img.devicePixelRatio()))).lightness(); };
    {
        const QImage img = v->grab().toImage();
        const double y = v->lanesTop() + v->laneH - 5, note = v->xOfRow (8), none = v->xOfRow (10);
        ft::check (light (img, note + 0.6, y) > light (img, none + 0.6, y) + 30, QString ("un trait sous la note (%1 contre %2)").arg (light (img, note + 0.6, y)).arg (light (img, none + 0.6, y)));
    }
    shot ("s2b-320.png", w->songDock);
    v->setBarWidth (40);
    {
        const QImage img = v->grab().toImage();
        const double y = v->lanesTop() + v->laneH - 5;
        ft::check (std::abs (light (img, v->xOfRow (24) + 0.6, y) - light (img, v->xOfRow (26) + 0.6, y)) < 12, "tres dezoome : pas de traits");
    }

    ft::section ("4. Zoom : plus fort, et on garde l'endroit regarde");
    v->setBarWidth (5000);
    ft::check (v->barWidth() == 1280, "1280 points par mesure au plus (320 avant)");
    v->setBarWidth (64);
    v->scrollPx = 0;
    const double x = v->xOfSec (4);
    v->zoom (1, x);
    v->zoom (1, x);
    v->zoom (1, x);
    ft::check (std::abs (v->xOfSec (4) - x) < 0.01, "molette : le point sous la souris ne bouge pas");
    v->setBarWidth (64);
    v->scrollPx = 0;
    v->audioTrack = 0;
    v->audioClip = 1;
    st.multi[0].clips[1].start = 6;
    const double cx = v->xOfSec (6);
    auto sliders = w->songDock->findChildren<QSlider*>();
    QSlider* zoomH = nullptr;
    for (auto* s : sliders)
        if (s->toolTip().contains ("Horizontal"))
            zoomH = s;
    ft::check (zoomH != nullptr && zoomH->maximum() == 1000, "curseur Zoom H");
    zoomH->setValue (1000);
    ft::check (v->barWidth() == 1280 && std::abs (v->xOfSec (6) - cx) < 0.01, "curseur : le bloc audio choisi reste en place");
    zoomH->setValue (0);
    ft::check (v->barWidth() == 16 && v->scrollPx >= 0, "curseur a gauche : 16");
    v->zoom (1);
    ft::check (v->barWidth() == 20 && zoomH->value() > 0 && zoomH->value() < 80, "Cmd + molette : le curseur suit");
    w->songShowColumns (true);
    ft::check (zoomH->minimum() == SongView::kColMin && zoomH->maximum() == 320 && zoomH->value() == v->columnWidth(), "Columns : comme avant");
    w->songShowColumns (false);
    v->setBarWidth (640);
    v->scrollPx = 0;
    st.multi[0].clips[1].start = 24;
    st.multi[0].clips[0].start = 0.03;
    v->setAudioOpen (true);
    v->clearAudioPick();
    shot ("s2b-640.png", w->songDock);
    v->setAudioOpen (false);

    ft::section ("5. Temps de dessin");
    {
        const auto cost = [&] (QWidget* what)
        {
            QPixmap to (what->size());
            QElapsedTimer t;
            t.start();
            for (int i = 0; i < 20; ++i)
                what->render (&to);
            return t.nsecsElapsed() / 20e6;
        };
        QByteArray big (300000, '\x40');             // 16 pistes de 5 minutes
        for (int t = 0; t < 16; ++t)
        {
            session::MultiTrack track;
            session::Clip c = clip (QString ("/x/%1.wav").arg (t), 0, 10 + t);
            c.length = 300;
            c.wave = big;
            track.clips.append (c);
            st.multi.append (track);
        }
        for (int g = 0; g < 8; ++g)
            for (int k = 0; k < 8; ++k)
            {
                seq::Pattern full;
                full.length = 64;
                for (int r = 0; r < 64; ++r)
                    full.rows[(size_t) r][(size_t) (r % 16)].note = 60;
                w->sequencer.setPatternAt (g, k, full);
            }
        std::vector<seq::SongEntry> song;
        for (int k = 0; k < 8; ++k)
        {
            sc.pattern.fill (k);
            w->sequencer.setScene (k, sc);
            for (int i = 0; i < 4; ++i)
                song.push_back ({ k, 1, 4 });
        }
        w->sequencer.setSong (song);
        QStringList seen;
        double worst = 0;
        for (const int px : { 16, 64, 320, 1280 })
        {
            v->setBarWidth (px);
            v->scrollPx = 0;
            const double ms = cost (v);
            worst = std::max (worst, ms);
            seen << QString ("%1 px : %2 ms").arg (px).arg (ms, 0, 'f', 1);
        }
        m->setZoom (4);
        const double mv = cost (m);
        ft::check (worst < 40 && mv < 60, seen.join (", ") + QString (" ; Multi Audio : %1 ms").arg (mv, 0, 'f', 1));
    }
})
