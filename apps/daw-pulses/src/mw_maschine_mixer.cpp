// Fuzzy John DAW Pulses — fenetre principale : mode MIXER de la Maschine (RC5a), comme le pilote (draw_mixer) :
// 8 voies sur les 2 ecrans, chacune sous son encodeur (volume, ou pan avec 4 PAN) ; 7 SOUNDS / GROUPS ;
// < > : page 1 ou 2 ; 3 TRACKER : l'onglet Tracker de l'ordinateur. La vue de l'appli suit (Mixer ou Mix Sounds).
// Licence : GPLv3.
#include "maschine_draw.h"

#include "mixer_view.h"

using namespace maschinedraw;

namespace
{
QString plainText (const QString& text)
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += '?';
    return out;
}
}

bool MainWindow::mixerGroups() const
{
    // Comme le pilote : groupes en Keyboard / Chords, sons en Pad mode, tant que 7 n'a pas servi
    return mixShowGroups < 0 ? padKeyboard.load() : mixShowGroups == 1;
}

void MainWindow::mixerPressed()
{
    if (maschineMode == ModeMixer)
    {
        setMaschineMode (ModeNone);
        return;
    }
    setMaschineMode (ModeMixer);
}

void MainWindow::mixerShowView()
{
    // La vue de l'ordinateur suit : Mixer (groupes) ou Mix Sounds (sons) ; RC5e : sauf reglage No
    if (! viewFollowsMaschine())
        return;
    QDockWidget* dock = mixerGroups() ? mixerDock : soundMixDock;
    dock->show();
    dock->raise();
}

std::atomic<int>* MainWindow::mixerValue (int channel)
{
    // channel 0-7 sur la page ; nullptr : pas de voie
    const int n = mixPage * 8 + channel;
    if (channel < 0 || channel > 7 || n > 15)
        return nullptr;
    if (mixMaster && channel == 4)                   // RC5d : 5 MASTER : l'encodeur 5 regle le master
        return &state.masterVolume;
    if (mixerGroups())
        return mixPan ? &state.groupPan[(size_t) n] : &state.groupVolume[(size_t) n];
    const size_t i = (size_t) state.index (state.group, n + 1);
    return mixPan ? &state.soundPan[i] : &state.soundVolume[i];
}

bool MainWindow::mixerKnob (int index, int delta)
{
    if (maschineMode != ModeMixer)
        return false;
    if (mixFx)                                       // RC5b : vue FX
        return fxKnob (index, delta);
    if (auto* v = mixerValue (index))
    {
        const int units = mixerKnobUnits (index, delta);   // Drums 1b : un tour = toute la plage (A1 : inchange, choix du 20/12)
        if (! units)
            return true;
        *v = std::clamp (v->load() + units, 0, 127);
        emit mixer->volumeChanged();                 // le Mixer de l'ordinateur suit (et garde les volumes)
        emit soundMixer->volumeChanged();
        mixer->update();
        soundMixer->update();
        refreshMaschine();
    }
    return true;
}

void MainWindow::masterTurn (int delta)
{
    // RC5d : volume master (4D en MIXER, VOLUME tenu + 4D) ; le Mixer de l'ordinateur suit et le garde
    state.masterVolume = std::clamp (state.masterVolume.load() + delta, 0, 127);
    emit mixer->volumeChanged();
    mixer->update();
    toast (QString ("MASTER %1").arg (state.masterVolume.load()));
    refreshMaschine();
}

bool MainWindow::mixerModeButton (const QString& name)
{
    if (name == "mixer")
    {
        mixFx = mixFxList = false;                   // RC5b : la prochaine fois, les volumes
        setMaschineMode (ModeNone);
        return true;
    }
    if (mixFx && fxModeButton (name))               // RC5b : vue FX
        return true;
    if (name == "screen_5" && ! mixFx)               // RC5d : 5 MASTER : l'encodeur 5 regle le master
    {
        mixMaster = ! mixMaster;
        const int n = mixPage * 8 + 4;
        toast (mixMaster ? QString ("ENCODER 5: MASTER") : mixerGroups() ? "ENCODER 5: GROUP " + groupTitle (state, n)
                                                         : QString ("ENCODER 5: SOUND %1").arg (n + 1));
        refreshMaschine();
        return true;
    }
    if (name == "screen_2" && ! mixFx)               // RC5b : 2 FX
    {
        fxSetView (true);
        refreshMaschine();
        return true;
    }
    if (name == "nav_prev" || name == "nav_next")
    {
        mixPage = std::clamp (mixPage + (name == "nav_next" ? 1 : -1), 0, mixFx ? 2 : 1);   // RC5b : page 3 = MASTER (FX)
        toast (mixPage == 2 ? "MASTER" : mixerGroups() ? (mixPage ? "GROUPS A2-H2" : "GROUPS A-H") : (mixPage ? "SOUNDS 9-16" : "SOUNDS 1-8"));
        if (mixFx)
            fxSel = QPoint (fxChainOf (0), 0);
    }
    else if (name == "screen_3")                     // RC5t : 3 TRACKER : la vue tracker de la Maschine
    {
        setMaschineMode (ModeTracker);
        return true;
    }
    else if (name == "screen_4")
    {
        if (mixFx)                                   // RC5b : depuis la vue FX : les pans
        {
            mixFx = false;
            mixPan = true;
            if (mixPage > 1)
                mixPage = 0;
        }
        else
            mixPan = ! mixPan;
        toast (mixPan ? "PAN" : "VOLUME");
    }
    else if (name == "screen_7")
    {
        mixShowGroups = mixerGroups() ? 0 : 1;
        mixerShowView();
        if (mixFx)
            fxSel = QPoint (fxChainOf (0), 0);
        toast (mixerGroups() ? "MIXER GROUPS" : "MIXER SOUNDS");
    }
    else if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    refreshMaschine();
    return true;
}

void MainWindow::paintMixerLights (fc::Mk3Lights& l) const
{
    if (mixFx)                                       // RC5b
    {
        l.setButton ("mixer", fc::Shade::Bright);
        l.setButton ("screen_3", fc::Shade::Dim);
        paintFxLights (l);
        return;
    }
    l.setButton ("screen_2", fc::Shade::Dim);        // RC5b : 2 FX
    l.setButton ("mixer", fc::Shade::Bright);
    l.setButton ("screen_3", fc::Shade::Dim);
    l.setButton ("screen_4", mixPan ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_7", fc::Shade::Dim);
    l.setButton ("screen_5", mixMaster ? fc::Shade::Bright : fc::Shade::Dim);   // RC5d : MASTER
    l.setButton ("nav_prev", mixPage == 1 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_next", mixPage == 0 ? fc::Shade::Dim : fc::Shade::Off);
}

void MainWindow::paintMixerHalf (fc::Canvas& c, const QColor& acc, int half) const
{
    if (mixFx)                                       // RC5b
    {
        paintFxHalf (c, acc, half);
        return;
    }
    const bool groups = mixerGroups();
    const QColor band = groups ? QColor (58, 58, 66) : acc;   // groupes : chaque voie a sa couleur
    if (half == 0)
    {
        bar (c, QString ("%1 %2").arg (mixPan ? "PAN" : "MIXER", groups ? QString ("GROUPS") : "Group " + groupTitle (state, state.group)), "",
             { "", "FX", "TRACKER", "PAN" }, mixPan ? 8 : 0, band);   // RC5a1 : legendes dans le bandeau ; RC5b : 2 FX
    }
    else
    {
        bar (c, "", QString ("page %1/2 < >").arg (mixPage + 1),
             { QString ("MASTER %1").arg (state.masterVolume.load()), "", groups ? "SOUNDS" : "GROUPS", "" }, mixMaster ? 1 : 0, band);   // RC5d : 5 MASTER
        paintMeter (c, 6, 23, 3, 9, 16);             // RC5f : vumetre du master, sous sa legende, toujours la
    }
    for (int k = 0; k < 4; ++k)
    {
        const int ch = half * 4 + k, n = mixPage * 8 + ch, x = k * 120;
        auto* value = const_cast<MainWindow*> (this)->mixerValue (ch);
        if (! value)
            continue;
        QString name;
        QColor col = acc;
        bool off = false;
        char tag = 0;
        const bool master = mixMaster && ch == 4;    // RC5d : la voie 5 devient le master (blanc)
        const bool pan = mixPan && ! master;
        if (master)
        {
            name = "MASTER";
            col = QColor (235, 235, 240);
        }
        else if (groups)
        {
            name = groupTitle (state, n);
            col = groupColor (n);
            off = ! state.groupAudible (n);
            tag = state.groupMute[(size_t) n] ? 'M' : state.groupSolo[(size_t) n] ? 'S' : 0;
        }
        else
        {
            name = QString ("%1 %2").arg (n + 1, 2, 10, QChar ('0')).arg (padName (state.group, n + 1));
            off = ! state.soundAudible (state.group, n + 1);
            const size_t i = (size_t) state.index (state.group, n + 1);
            tag = state.soundMute[i] ? 'M' : state.soundSolo[i] ? 'S' : 0;
        }
        name = plainText (name).simplified();
        if (name.size() > 13)
            name = name.left (12) + ".";
        centered (c, x, 120, 32, name, off ? kGrey : fc::kWhite);
        paintMeter (c, x + 12, 50, 6, 8, meterSource (ch));   // RC5f : vumetre sous le nom (memes lignes pour les 4 voies)
        // RC5f : le fader commence 6 px plus bas (place du vumetre) : 154 px de haut au lieu de 160
        c.frameRect (x + 40, 58, 40, 154, fc::Rgb { 70, 70, 80 }, 1);
        const int v = value->load();
        const fc::Rgb fill = off ? fc::Rgb { 90, 90, 90 } : rgb (col);
        if (pan)                                     // PAN : gauche en haut, droite en bas (comme le pilote)
        {
            const int mid = 60 + 150 * 64 / 127, pos = 60 + 150 * v / 127;
            c.fillRect (x + 43, std::min (mid, pos), 34, std::abs (pos - mid) + 1, fill);
            c.fillRect (x + 36, mid, 48, 1, fc::Rgb { 220, 220, 220 });
            c.text (x + 26, 60, "L", kSoft);
            c.text (x + 26, 194, "R", kSoft);
            const QString t = v == 64 ? QString ("C") : v < 64 ? QString ("L%1").arg (64 - v) : QString ("R%1").arg (v - 64);
            centered (c, x, 120, 218, t, fc::kWhite);
        }
        else
        {
            const int h = 150 * v / 127;
            if (h)
                c.fillRect (x + 43, 210 - h, 34, h, fill);
            c.fillRect (x + 36, 210 - 150 * 100 / 127, 48, 1, fc::Rgb { 220, 220, 220 });   // repere du niveau normal (100)
            centered (c, x, 120, 218, QString::number (v), fc::kWhite);
        }
        if (tag)
            c.text (x + 88, 60, std::string (1, tag), tag == 'M' ? fc::Rgb { 220, 70, 70 } : fc::Rgb { 240, 200, 40 });
    }
    if (half == 1 && QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s : en bas (place gagnee)
    {
        c.fillRect (0, 246, 480, 26, fc::Rgb { 30, 30, 38 });
        c.text (8, 251, toastText.left (58).toStdString(), rgb (acc));
    }
}
