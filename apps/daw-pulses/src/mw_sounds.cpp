// Fuzzy John DAW Pulses — fenetre principale : sons : samples, onglet Sound, copier / coller de sons et groupes, Export / Import Group, instruments, plugins.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"

// 08/12 (option B) : volume de chaque son (son x groupe x master) envoye au moteur, qui l'applique
// au son produit. Appele toutes les 40 ms : n'envoie que ce qui a change ; tout, au (re)demarrage
// du moteur (seulement les sons qui ne sont pas a 1000 : le moteur demarre a 1000).
void MainWindow::syncSoundVolumes()
{
    const bool running = engine->running();
    if (! running || ! soundVolumeEngineUp)
        sentSoundVolume.fill (1000);
    soundVolumeEngineUp = running;
    if (! running)
        return;
    if (state.masterVolume.load() != multiMasterSent || state.audioVolume.load() != audioMainSent)   // RC5d1 : le master agit aussi sur les pistes du Multi
        syncMultiTimeline();
    for (int g = 0; g < kGroups; ++g)
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) session::State::index (g, s);
            const int v = state.soundOutVolume (g, s);
            if (v != sentSoundVolume[i])
            {
                engine->setSoundVolume (g, s, v);
                sentSoundVolume[i] = v;
            }
        }
}

// V6a3 : bouton « Plugin » des vues Pads, Sound et Keyboard.
// Il ouvre la fenetre du plugin charge sur le son choisi (openPluginWindow fait tous les controles) ;
// il reste grise quand le son n'a pas de plugin, et son info-bulle le dit.
QPushButton* MainWindow::makePluginButton (int slot, bool compact)
{
    auto* b = new QPushButton (tr ("Plugin"));
    b->setObjectName (compact ? "pluginSmall" : "pluginBtn");
    b->setFocusPolicy (Qt::NoFocus);
    b->setEnabled (false);
    connect (b, &QPushButton::clicked, this, [this] { openPluginWindow (state.group, state.sound); });
    pluginButtons[(size_t) slot] = b;
    return b;
}

// P2 (choix 3a) : bouton Sync : ces plugins (fichiers de reglages) suivent, ou non, le tempo et la lecture du morceau
void MainWindow::setPluginSync (const QStringList& files, bool on)
{
    QStringList names;
    for (const QString& f : files)
        if (plugins::isPluginSound (f))
        {
            plugins::setSyncOn (f, on);
            names << plugins::nameOf (f);
        }
    if (names.isEmpty())
        return;
    syncSamples();                                   // instruments et effets : seulement ce qui change
    refreshPluginButtons();
    names.removeDuplicates();
    statusBar()->showMessage (on ? tr ("%1: follows the tempo and Play").arg (names.join (", "))
                                 : tr ("%1: no longer follows the tempo and Play").arg (names.join (", ")), 3000);
    refreshMaschine();
}

QPushButton* MainWindow::makeSyncButton()
{
    pluginSyncButton = new QPushButton (tr ("Sync"));
    pluginSyncButton->setObjectName ("pluginBtn");
    pluginSyncButton->setFocusPolicy (Qt::NoFocus);
    pluginSyncButton->setCheckable (true);
    pluginSyncButton->setEnabled (false);
    connect (pluginSyncButton, &QPushButton::clicked, this, [this] (bool on)
    {
        setPluginSync ({ state.samples[(size_t) session::State::index (state.group, state.sound)] }, on);
    });
    return pluginSyncButton;
}

void MainWindow::refreshPluginButtons()
{
    const QString path = state.samples[(size_t) session::State::index (state.group, state.sound)];
    const bool on = plugins::isPluginSound (path);
    const QString name = on ? plugins::nameOf (path) : QString();
    const QString tip = on ? tr ("Plugin: open the window of %1 (sound %2)")
                                 .arg (name.isEmpty() ? tr ("the plugin") : name).arg (state.sound.load(), 2, 10, QChar ('0'))
                           : tr ("Plugin: no plugin on this sound (load one with Load plugin..., right-click on the pad)");
    for (QPushButton* b : pluginButtons)
        if (b)
        {
            b->setEnabled (on);
            b->setToolTip (tip);
        }
    if (pluginSyncButton)                            // P2
    {
        pluginSyncButton->setEnabled (on);
        pluginSyncButton->setChecked (on && plugins::syncOn (path));
        pluginSyncButton->setToolTip (on ? tr ("Sync: this plugin follows the tempo, Play and the position of the song (arpeggios, delays, LFOs). "
                                               "Off: it plays on its own")
                                         : tr ("Sync: no plugin on this sound"));
    }
}

QString MainWindow::padName (int group, int sound) const
{
    const QString& label = state.soundLabel[(size_t) (group * 16 + sound - 1)];
    if (! label.isEmpty())                            // V6r : nom donne au son
        return label;
    const QString& path = state.sourceFile ((size_t) (group * 16 + sound - 1));   // ED1 : « Kick », pas « Kick_edit »
    if (plugins::isPluginSound (path))                // plugin VST3 / AU
    {
        const QString name = plugins::nameOf (path);
        return name.isEmpty() ? tr ("Plugin") : name;
    }
    if (session::isInstrumentPath (path))             // instrument (kit : + la note)
    {
        const int key = fzinst::instrumentKey (path.toStdString());
        QString name = QFileInfo (session::instrumentFile (path)).completeBaseName();
        if (path.contains ("#preset="))               // SoundFont : le nom du preset
        {
            const QString file = path.section ("#key=", 0, 0);
            if (! instrumentNames.contains (file))
                instrumentNames.insert (file, QString::fromStdString (fzinst::load (file.toStdString()).name));
            if (! instrumentNames.value (file).isEmpty())
                name = instrumentNames.value (file);
        }
        return key >= 0 ? QString ("%1 %2").arg (session::noteName (key), name) : name;
    }
    if (! path.isEmpty())
    {
        const QString name = QFileInfo (path).completeBaseName();
        // Drums 3 : « 06 Rim » au pad 5 d'un kit Fuzzy : son numero n'est pas celui du pad, le role suffit
        if (const QStringList& roles = state.groupPads[(size_t) group].roleNames; roles.size() == 16 && name.size() > 3 && name[2] == ' '
            && name.left (2) != QString ("%1").arg (sound, 2, 10, QChar ('0')) && name.mid (3).compare (roles[sound - 1], Qt::CaseInsensitive) == 0)
            return roles[sound - 1];
        return name;
    }
    static const char* synths[] { "", "Kick", "Snare", "Closed HH", "Open HH", "" };
    const int syn = state.effSynth (group, sound);
    if (syn == 0)
        return tr ("(empty)");                        // son vide
    if (state.synth[(size_t) state.index (group, sound)] >= 1 && syn <= 4)
        return synths[syn];                          // synthe choisi
    if (syn == 5)                                    // V6q : synthe Tone : sa note reelle, sur n'importe quel pad
        return "Note " + session::noteName (state.pitched (group, sound, defaultNote (sound)));
    return soundName (sound);
}

void MainWindow::setPadSample (int group, int sound, const QString& path, bool undoable)
{
    if (undoable)
        rememberSounds ({ { group, sound } }, {}, path.isEmpty() ? QString ("Remove sample") : QString ("Load sample"));
    state.samples[(size_t) (group * 16 + sound - 1)] = path;
    syncSamples();
    refreshAll();
    if (! path.isEmpty())
        statusBar()->showMessage (tr ("Pad %1: %2").arg (sound, 2, 10, QChar ('0')).arg (QFileInfo (path).fileName()), 2000);
}

QString MainWindow::sampleKey (int group, int sound, const QString& path) const
{
    // V5f : ce qu'on a envoye au moteur, c'est le fichier ET la duree permise. En mode Audio elle
    // change, donc le son doit etre recharge.
    if (path.isEmpty())
        return path;
    return path + QString ("|%1").arg (state.isAudio (group, sound) ? session::State::kAudioMaxSeconds : 30);
}

// Qui peut jouer : un son avec un instrument (sample ou synthe), ou dont le groupe est envoye au
// MIDI OUT (V6s1b, 10/12 : comme le pilote, le synthe externe joue meme un son vide). La lecture,
// les pads, le MIDI IN, l'Arp et les sons lies s'en servent.
void MainWindow::refreshInstruments()
{
    for (int i = 0; i < kGroups * 16; ++i)
    {
        const bool own = ! state.samples[(size_t) i].isEmpty() || state.effSynth (i / 16, i % 16 + 1) != 0;
        engine->setAppSound (i, own);                // RC3 : « + App sounds »
        state.hasInstrument[(size_t) i] = own || engine->midiOutChannel (i / 16) > 0;
    }
}

void MainWindow::syncSamples (bool all)
{
    refreshPadArps();                                // V6s4 : repere ARP (coller, deplacer, importer...)
    refreshInstruments();
    // Envoie au moteur les samples qui ont change ("" = retour au son de synthese)
    if (! engine->running())
        return;
    for (int g = 0; g < kGroups; ++g)
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) (g * 16 + s - 1);
            // (plugins suspendus apres des plantages : le son reste dans le projet, mais muet)
            // (RC5e3 : ou ce plugin seul, mis de cote apres 2 plantages a son chargement)
            const QString send = plugins::isPluginSound (state.samples[i]) && pluginOff (state.samples[i]) ? QString() : state.samples[i];
            // V5f : en mode Audio / Audio SP le fichier est lu en entier (sinon 30 s au plus).
            // La duree permise fait partie de ce qu'on a envoye : changer de mode recharge le son.
            const bool audio = state.isAudio (g, s);
            const int maxSec = audio ? session::State::kAudioMaxSeconds : 30;
            const QString sendKey = sampleKey (g, s, send);
            const bool reload = all || sentSamples[i] != sendKey;
            if (reload)
            {
                engine->setSample (g, s, openFileOf (send), defaultNote (s), maxSec);   // P3e : la copie des reglages d'un plugin, si elle est plus recente
                sentSamples[i] = sendKey;
            }
            // P2 : bouton Sync d'un plugin (un plugin tout juste charge suit le tempo)
            const bool syncOff = plugins::isPluginSound (send) && ! plugins::syncOn (send);
            if (reload ? syncOff : syncOff != sentSyncOff[i])
                engine->setPluginSync (0, g, s, ! syncOff);
            sentSyncOff[i] = syncOff;
            if (all || sentAudio[i] != (audio ? 1 : 0))
            {
                engine->setAudioMode (g, s, audio);
                sentAudio[i] = audio ? 1 : 0;
            }
            // A l'envers (Reverse)
            const int rev = state.soundReverse[i] ? 1 : 0;
            if (all || sentReverse[i] != rev)
            {
                engine->setReverse (g, s, rev != 0);
                sentReverse[i] = rev;
            }
            // Boucle (envoyee apres le sample : le moteur garde l'ordre)
            const bool loop = state.playMode[i] == session::State::Loop || state.playMode[i] == session::State::LoopSP;
            const QString key = QString ("%1;%2;%3").arg (loop).arg (state.loopStart[i].load()).arg (state.loopEnd[i].load());
            if (all || sentLoops[i] != key)
            {
                engine->setLoop (g, s, loop, state.loopStart[i], state.loopEnd[i]);
                sentLoops[i] = key;
            }
        }
    syncOutputs (all);                               // E3 : sorties separees
    syncFx (all);                                    // effets en insert (V5b)
}

// lot 2b (08/12) : la boite des samples s'ouvre dans « Samples Folder » (Preferences > General) la
// premiere fois, puis dans le dernier dossier utilise pendant la session ; sans reglage : comme avant
QString MainWindow::sampleStartDir (const char* lastKey) const
{
    if (! sessionSampleDir.isEmpty())
        return sessionSampleDir;
    const QString chosen = QSettings().value ("general/samplesDir").toString();
    if (! chosen.isEmpty() && QDir (chosen).exists())
        return chosen;
    return QSettings().value (lastKey, QSettings().value ("sampleDir")).toString();
}

void MainWindow::loadSampleDialog (int pad)
{
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName (this, tr ("Load Sample on pad %1").arg (pad, 2, 10, QChar ('0')),
                                                       sampleStartDir ("sampleDir"),
                                                       tr ("Audio files and instruments (*.wav *.aif *.aiff *.flac *.ogg *.mp3 *.m4a *.aac *.caf *.sfz *.dspreset *.sf2 *.sf3)"));
    if (path.isEmpty())
        return;
    settings.setValue ("sampleDir", QFileInfo (path).absolutePath());
    sessionSampleDir = QFileInfo (path).absolutePath();   // lot 2b
    if (session::isInstrumentPath (path))
        return importInstrument (path, pad);
    setPadSample (state.group, pad, path);
    selectSound (pad);
}

// --- V6y11 : kits de batterie du pilote : un dossier = un kit, fichiers par ordre de nom ---------
QStringList MainWindow::kitFiles (const QString& folder)
{
    static const QStringList exts { "wav", "aif", "aiff", "flac", "ogg", "mp3", "m4a" };   // comme le pilote
    QStringList out;
    for (const QFileInfo& f : QDir (folder).entryInfoList (QDir::Files))
        if (exts.contains (f.suffix().toLower()) && ! f.fileName().startsWith ('.'))
            out << f.absoluteFilePath();
    std::sort (out.begin(), out.end(), [] (const QString& a, const QString& b)
               { return QFileInfo (a).fileName().toLower() < QFileInfo (b).fileName().toLower(); });
    return out.mid (0, 16);
}

QStringList MainWindow::kitPads (const QString& folder)
{
    // Drums 3 : kit.json donne l'ordre (les fichiers gardent leur nom : les anciens projets retrouvent leurs sons)
    if (const QStringList order = kitOrder (folder); ! order.isEmpty())
    {
        QStringList pads;
        for (const QString& name : order)
            pads << (name.isEmpty() ? QString() : QFileInfo (folder + "/" + name).absoluteFilePath());
        return pads;
    }
    // Drums 2c1 (choix 2a) : tous les fichiers numerotes 01 a 16, chacun un numero different : chaque son sur son pad.
    // Sinon : dans l'ordre des noms, comme avant (et comme le pilote).
    const QStringList files = kitFiles (folder);
    static const QRegularExpression number ("^(0?[1-9]|1[0-6])(?!\\d)");
    QStringList pads (16);
    for (const QString& f : files)
    {
        const auto m = number.match (QFileInfo (f).fileName());
        const int p = m.hasMatch() ? m.captured (1).toInt() : 0;
        if (p == 0 || ! pads[p - 1].isEmpty())
            return files;
        pads[p - 1] = f;
    }
    return files.isEmpty() ? files : pads;
}

QString MainWindow::bundledKitsDir()
{
    const QDir dir (QCoreApplication::applicationDirPath());
    for (const char* inside : { "../Resources/kits", "kits" })
        if (const QString own = QDir::cleanPath (dir.filePath (inside)); QDir (own).exists())
            return own;
    return QStringLiteral ("/nonexistent");
}

// Un kit range dans l'appli est copie une fois dans les donnees de l'utilisateur : les projets y pointent,
// ils ne perdent pas leurs sons si l'appli est deplacee, remplacee ou effacee
QString MainWindow::stableKit (const QString& folder)
{
    const QString own = bundledKitsDir() + "/";
    if (! folder.startsWith (own))
        return folder;
    const QString target = QStandardPaths::writableLocation (QStandardPaths::GenericDataLocation)
                         + "/Fuzzy Turtle Software/kits/" + folder.mid (own.size());
    if (! QDir().mkpath (target))
        return folder;
    for (const QString& f : kitFiles (folder))
        if (const QString copy = target + "/" + QFileInfo (f).fileName(); ! QFile::exists (copy) && ! QFile::copy (f, copy))
            return folder;
    if (const QString roles = target + "/roles.txt"; ! QFile::exists (roles))   // Drums 2c1 : la copie garde ses roles modifies
        QFile::copy (folder + "/roles.txt", roles);
    if (const QString set = target + "/kit.json"; ! QFile::exists (set))   // reglages du kit
        QFile::copy (folder + "/kit.json", set);
    if (kitOrder (target).isEmpty() && ! kitOrder (folder).isEmpty())   // Drums 3 : copie d'avant : elle recoit le nouvel ordre
    {
        QFile f (target + "/kit.json");
        QJsonObject doc = f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
        f.close();
        const QStringList old = drumsReadRoles (target), order = kitOrder (folder);
        QFile g (folder + "/kit.json");
        const QJsonObject own = g.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (g.readAll()).object() : QJsonObject();
        for (const char* key : { "format", "version", "sounds" })
            if (! doc.contains (key) && own.contains (key))
                doc[key] = own[key];
        doc["pads"] = own["pads"];
        if (old.size() == 16)                        // roles modifies a la main : ils suivent leurs sons
        {
            QString text = QString ("# %1 - roles of the pads: number, then name\n").arg (QFileInfo (folder).fileName());
            for (int p = 0; p < 16; ++p)
                if (const int was = order[p].left (2).toInt(); was >= 1 && was <= 16)
                    text += QString ("%1 %2\n").arg (p + 1, 2, 10, QChar ('0')).arg (old[was - 1]);
            drumfile::write (target + "/roles.txt", text.toUtf8());
        }
        drumfile::write (target + "/kit.json", QJsonDocument (doc).toJson (QJsonDocument::Indented));
    }
    QFile::setPermissions (target + "/roles.txt", QFile::permissions (target + "/roles.txt") | QFile::WriteOwner);
    return target;
}

QStringList MainWindow::listKits()
{
    QStringList bases;
    QDir up (QCoreApplication::applicationDirPath());   // l'appli est dans le depot : on remonte
    for (int i = 0; i < 10; ++i)
    {
        if (QDir (up.filePath ("prototypes/kits")).exists())
        {
            bases << QDir::cleanPath (up.filePath ("prototypes/kits"));
            break;
        }
        if (! up.cdUp())
            break;
    }
    if (bases.isEmpty())                             // RC1 : appli hors du depot : le kit range dedans
        bases << bundledKitsDir();
    bases << kitsDir();
    QStringList kits;
    for (const QString& base : bases)
        for (const QFileInfo& d : QDir (base).entryInfoList (QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
            if (! kitFiles (d.absoluteFilePath()).isEmpty())
                kits << d.absoluteFilePath();
    return kits;
}

// --- V6y13 : couleur par pad ---------------------------------------------------------------------
void MainWindow::setPadColors (int g, const QList<int>& targets, const QColor& c)
{
    std::vector<std::pair<int, int>> undoPads;
    for (int p : targets)
        undoPads.push_back ({ g, p });
    rememberSounds (undoPads, {}, tr ("Pad color"));
    for (int p : targets)
        state.soundColor[(size_t) state.index (g, p)] = c;
    refreshAll();
    refreshMaschine();
}

void MainWindow::fillColorMenu (QMenu* menu, const QList<int>& targets)
{
    const int g = state.group;
    const QColor now = state.soundColor[(size_t) state.index (g, targets.first())];
    const auto add = [&] (const QString& text, const QColor& shown, const QColor& value, bool chosen)
    {
        QPixmap pix (16, 16);
        pix.fill (shown);
        auto* a = menu->addAction (QIcon (pix), (chosen ? QStringLiteral ("\u2713 ") : QString()) + text, this,
                                   [this, g, targets, value] { setPadColors (g, targets, value); });
        a->setIconVisibleInMenu (true);              // Mac : les carres de couleur restent visibles
    };
    add (tr ("Group Color"), groupColor (g), QColor(), ! now.isValid());
    menu->addSeparator();
    const QStringList names { tr ("Red"), tr ("Orange"), tr ("Yellow"), tr ("Turquoise"), tr ("Blue"), tr ("Violet"), tr ("Magenta"), tr ("Crimson") };
    bool listed = ! now.isValid();
    for (int k = 0; k < names.size(); ++k)
    {
        const QColor c = kGroupColors[(size_t) k];
        const bool on = now.isValid() && now.rgb() == c.rgb();
        listed |= on;
        add (names[k], c, c, on);
    }
    menu->addSeparator();
    menu->addAction ((listed ? QString() : QStringLiteral ("\u2713 ")) + tr ("Other Color..."), this, [this, g, targets]
    {
        QTimer::singleShot (0, this, [this, g, targets]  // apres la fermeture du menu
        {
            const QColor c = QColorDialog::getColor (state.padColor (g, targets.first()), this, tr ("Pad Color"));
            if (c.isValid())
                setPadColors (g, targets, c);
        });
    });
}

void MainWindow::fillKitMenu (QMenu* menu)
{
    menu->clear();
    const QStringList kits = listKits();
    for (const QString& k : kits)
        menu->addAction (QFileInfo (k).fileName().replace ("&", "&&"), this, [this, k] { loadKit (k); });
    if (kits.isEmpty())
        menu->addAction (tr ("(no kit in %1)").arg (folderShown (kitsDir())))->setEnabled (false);
    menu->addSeparator();
    menu->addAction (tr ("Other Folder..."), this, [this]   // un dossier de samples ailleurs (disque externe)
    {
        QTimer::singleShot (0, this, [this]              // apres la fermeture du menu
        {
            const QString dir = QFileDialog::getExistingDirectory (this, tr ("Load Kit: choose a folder of samples"), sampleStartDir ("sampleDir"));
            if (! dir.isEmpty())
                loadKit (dir);
        });
    });
}

void MainWindow::loadKit (const QString& chosen)
{
    const QString folder = stableKit (chosen);       // RC1
    const QStringList files = kitPads (folder);       // Drums 2c1 : une case par pad (vide : pas de son)
    const QString name = QFileInfo (folder).fileName();
    if (files.isEmpty())
    {
        QMessageBox::information (this, tr ("Load Kit"), tr ("No audio file in this folder:\n%1").arg (folder));
        return;
    }
    const int g = state.group;
    std::vector<std::pair<int, int>> all;
    for (int p = 1; p <= 16; ++p)
        all.push_back ({ g, p });
    const QStringList roles = drumsReadRoles (folder);
    const bool newRoles = roles != state.groupPads[(size_t) g].roleNames;
    // Drums 2c1 : les roles changent : le groupe est garde aussi (ses 16 sons compris), pour que l'annulation les remette
    const std::array<int, 16> to = drumfile::follow (drumsRoles (g), roles.isEmpty() ? fixedRoles() : roles);
    newRoles ? rememberSounds ({}, { g }, tr ("Load kit")) : rememberSounds (all, {}, tr ("Load kit"));
    const QJsonObject kitBefore = kitSettings (drumsKitFolder (g));   // Drums 2c2
    applyKitSettings (g, {}, kitBefore);                 // les reglages du kit d'avant partent
    movePads (g, to);                                    // Drums 3 : les notes suivent leur instrument (Clap reste Clap)
    state.groupPads[(size_t) g].roleNames = roles;
    for (int p = 1; p <= 16; ++p)
    {
        const size_t i = (size_t) session::State::index (g, p);
        const bool filled = p <= files.size() && ! files[p - 1].isEmpty();
        state.samples[i] = filled ? files[p - 1] : QString();
        state.synth[i] = filled ? -1 : 0;                // pad sans fichier : vide (pas de son de synthese)
        state.playMode[i] = session::State::OneShot;     // une batterie joue jusqu'au bout
        state.soundLabel[i].clear();                     // le nom du fichier s'affiche
        if (! filled)
            state.soundColor[i] = QColor();              // V6y13 : pad vide : couleur du groupe
        state.loopStart[i] = 0.0f;                       // zone et sens : ceux de l'ancien sample
        state.loopEnd[i] = 1.0f;
        state.soundReverse[i] = false;
    }
    applyKitSettings (g, kitSettings (folder), {});
    refreshSpLoops();                                    // une boucle SP de ce groupe s'arrete
    syncSamples();
    refreshAll();
    toast (QString ("KIT %1: %2 PADS").arg (name.toUpper()).arg (files.size() - files.count (QString())));
    if (const QString bad = kitSettingsError (folder); ! bad.isEmpty())   // fichier ecrit a la main
        statusBar()->showMessage (tr ("%1: the settings are not used, kit.json cannot be read (%2)").arg (name, bad), 10000);
}

void MainWindow::movePads (int g, const std::array<int, 16>& to)
{
    bool same = true;
    for (int p = 0; p < 16; ++p)
        same = same && to[(size_t) p] == p + 1;
    if (same)
        return;
    std::array<SoundCopy, 16> sounds;
    std::array<bool, 16> mutes {}, solos {};
    for (int p = 1; p <= 16; ++p)
    {
        sounds[(size_t) p - 1] = takeSound (g, p);
        mutes[(size_t) p - 1] = state.soundMute[(size_t) state.index (g, p)];
        solos[(size_t) p - 1] = state.soundSolo[(size_t) state.index (g, p)];
    }
    for (int p = 1; p <= 16; ++p)
    {
        const int q = to[(size_t) p - 1];
        putSound (g, q, sounds[(size_t) p - 1]);
        state.soundMute[(size_t) state.index (g, q)] = mutes[(size_t) p - 1];
        state.soundSolo[(size_t) state.index (g, q)] = solos[(size_t) p - 1];
    }
    for (int i = 0; i < kGroups * 16; ++i)               // liens et coupures vers ces sons
        for (auto* m : { &state.linkMask[(size_t) i], &state.cutMask[(size_t) i] })
        {
            std::array<bool, 16> bits {};
            for (int p = 1; p <= 16; ++p)
                bits[(size_t) p - 1] = session::State::hasBit (*m, state.index (g, p));
            for (int p = 1; p <= 16; ++p)
                session::State::setBit (*m, state.index (g, to[(size_t) p - 1]), bits[(size_t) p - 1]);
        }
    const auto moved = [&] (const seq::Pattern& from)
    {
        seq::Pattern out = from;
        for (size_t r = 0; r < out.rows.size(); ++r)
            for (int p = 1; p <= 16; ++p)
            {
                seq::Cell c = from.rows[r][(size_t) p - 1];
                const int q = to[(size_t) p - 1], shift = session::defaultNote (q) - session::defaultNote (p);
                if (! c.empty())                         // meme hauteur par rapport au pad
                {
                    c.note = std::clamp (c.note + shift, 0, 127);
                    for (int& e : c.extra)
                        if (e >= 0)
                            e = std::clamp (e + shift, 0, 127);
                }
                out.rows[r][(size_t) q - 1] = c;
            }
        return out;
    };
    for (int i = 0; i < seq::kPatternSlots; ++i)
        if (sequencer.hasPattern (g, i))
            sequencer.setPatternAt (g, i, moved (sequencer.patternAt (g, i)));
    for (auto& t : drumTrials[(size_t) g].patterns)      // le style essaye reste un essai non modifie
        t = moved (t);
    for (auto& t : drumTrash)
        if (t.group == g)
            t.pattern = moved (t.pattern);
}

QWidget* MainWindow::buildSoundTab()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto button = [] (const QString& text, const QString& tip)
    {
        auto* b = new QPushButton (text);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        return b;
    };
    // Titre et ecoute
    auto* head = new QHBoxLayout;
    soundUi.title = new QLabel;
    soundUi.title->setObjectName ("section");
    soundUi.title->setToolTip (tr ("Double-click: rename the sound"));   // V6r
    soundUi.title->installEventFilter (this);
    auto* preview = button (tr ("Hold to preview"), tr ("Plays the chosen sound while the button is held"));
    connect (preview, &QPushButton::pressed, this, [this] { playPad (state.sound, 110, true); pads->flash (state.sound, true); });
    connect (preview, &QPushButton::released, this, [this] { playPad (state.sound, 0, false); pads->flash (state.sound, false); });
    head->addWidget (soundUi.title, 1);
    head->addWidget (makePluginButton (1, false));   // V6a3 : a gauche de « Hold to preview »
    head->addWidget (makeSyncButton());              // P2
    head->addWidget (preview);
    col->addLayout (head);

    auto* form = new QGridLayout;
    form->setHorizontalSpacing (10);
    int row = 0;
    auto label = [] (const QString& text)
    {
        auto* l = new QLabel (text);
        l->setObjectName ("hint");
        return l;
    };
    // Source : synthe (comme le pilote) ou sample
    soundUi.synth = new QComboBox;
    soundUi.synth->addItems ({ tr ("Default"), "Kick", "Snare", "Closed HH", "Open HH", "Tone", tr ("None (empty)") });
    soundUi.synth->setFocusPolicy (Qt::ClickFocus);
    soundUi.synth->setToolTip (tr ("Built-in sound (used when there is no sample)"));
    connect (soundUi.synth, &QComboBox::currentIndexChanged, this, [this] (int idx)
    {
        const size_t i = (size_t) state.index (state.group, state.sound);
        state.synth[i] = idx == 0 ? -1 : idx == 6 ? 0 : idx;   // Default / Kick..Tone / None
        syncSamples();
        refreshAll();
    });
    soundUi.sample = new QLabel;
    soundUi.sample->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* load = button (tr ("Load..."), tr ("Load a sample (WAV, AIFF, FLAC, Ogg, MP3...)"));
    soundUi.removeSample = button (tr ("Remove"), tr ("Remove the sample (back to the built-in sound)"));
    connect (load, &QPushButton::clicked, this, [this] { loadSampleDialog (state.sound); });
    connect (soundUi.removeSample, &QPushButton::clicked, this, [this] { setPadSample (state.group, state.sound, {}); });
    auto* source = new QHBoxLayout;
    source->addWidget (soundUi.synth);
    source->addWidget (soundUi.sample, 1);
    source->addWidget (load);
    source->addWidget (soundUi.removeSample);
    form->addWidget (label (tr ("Source")), row, 0);
    form->addLayout (source, row++, 1, 1, 2);

    // Lecture : One-shot / Gate / Loop, boucle, release
    soundUi.mode = new QComboBox;
    soundUi.mode->addItems ({ tr ("One-shot"), tr ("Gate"), tr ("Loop"), tr ("Loop SP"),
                              tr ("Audio"), tr ("Audio SP") });
    soundUi.mode->setItemData (3, tr ("Like a SP-404: press = the loop plays on, press again = stop"), Qt::ToolTipRole);
    soundUi.mode->setItemData (4, tr ("Long file played whole, up to 10 minutes (a track, a stem)"), Qt::ToolTipRole);
    soundUi.mode->setItemData (5, tr ("Long file: press = it plays on, press again = stop"), Qt::ToolTipRole);
    soundUi.mode->setFocusPolicy (Qt::ClickFocus);
    connect (soundUi.mode, &QComboBox::currentIndexChanged, this, [this] (int m)
    {
        const size_t i = (size_t) state.index (state.group, state.sound);
        if (m >= session::State::Loop && state.samples[i].isEmpty())
            m = session::State::Gate;                // boucle : samples seulement
        state.playMode[i] = m;
        syncSamples();
        refreshAll();
        refreshSpLoops();
    });
    soundUi.editSound = button (tr ("Edit Sound..."), tr ("Start and end, normalize, fade in and fade out, on the waveform"));
    reverseBox = new QCheckBox (tr ("Reverse"));
    reverseBox->setFocusPolicy (Qt::NoFocus);
    reverseBox->setToolTip (tr ("Play the sample backwards"));
    connect (reverseBox, &QCheckBox::toggled, this, [this] (bool on)
    {
        state.soundReverse[(size_t) state.index (state.group, state.sound)] = on;
        syncSamples();
    });
    connect (soundUi.editSound, &QPushButton::clicked, this, [this] { editSound (state.sound); });
    soundUi.release = new QSpinBox;
    soundUi.release->setRange (5, 5000);
    soundUi.release->setSuffix (" ms");
    soundUi.release->setFocusPolicy (Qt::ClickFocus);
    soundUi.release->setToolTip (tr ("Fade-out after the release (Gate and Loop)"));
    connect (soundUi.release, &QSpinBox::valueChanged, this, [this] (int ms)
    {
        state.releaseMs[(size_t) state.index (state.group, state.sound)] = ms;
    });
    connect (soundUi.release, &QSpinBox::editingFinished, soundUi.release, [this] { soundUi.release->clearFocus(); });
    auto* play = new QHBoxLayout;
    play->addWidget (soundUi.mode);
    play->addWidget (soundUi.editSound);
    play->addWidget (reverseBox);
    play->addSpacing (10);
    play->addWidget (label (tr ("Release")));
    play->addWidget (soundUi.release);
    play->addSpacing (10);
    // Polyphonie (comme Polyphony de Maschine) : le meme son joue plusieurs fois en meme temps
    polyBox = new QSpinBox;
    polyBox->setRange (1, 16);
    polyBox->setFocusPolicy (Qt::ClickFocus);
    polyBox->setToolTip (tr ("Polyphony: notes of this sound at the same time (1 = mono: a new note stops the previous one)"));
    connect (polyBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        state.soundPoly[(size_t) state.index (state.group, state.sound)] = v;
    });
    connect (polyBox, &QSpinBox::editingFinished, polyBox, [this] { polyBox->clearFocus(); });
    play->addWidget (label (tr ("Polyphony")));
    play->addWidget (polyBox);
    play->addStretch();
    form->addWidget (label (tr ("Play")), row, 0);
    form->addLayout (play, row++, 1, 1, 2);

    // Volume, Pan, Pitch, Cutoff (encodeurs 1 a 4 de la Maschine)
    const QStringList names { tr ("Volume"), tr ("Pan"), tr ("Pitch"), tr ("Cutoff") };
    for (int k = 0; k < 4; ++k)
    {
        auto* slider = new QSlider (Qt::Horizontal);
        slider->setRange (k == 2 ? 40 : 0, k == 2 ? 88 : 127);   // pitch : +/- 24 demi-tons
        slider->setFocusPolicy (Qt::NoFocus);
        auto* value = new QLabel;
        value->setMinimumWidth (56);
        soundUi.sliders[(size_t) k] = slider;
        soundUi.values[(size_t) k] = value;
        form->addWidget (label (names[k] + QString ("  (%1)").arg (k + 1)), row, 0);
        form->addWidget (slider, row, 1);
        form->addWidget (value, row++, 2);
        connect (slider, &QSlider::valueChanged, this, [this, k] (int v)
        {
            const size_t i = (size_t) state.index (state.group, state.sound);
            auto& target = k == 0 ? state.soundVolume[i] : k == 1 ? state.soundPan[i] : k == 2 ? state.soundPitch[i] : state.soundCutoff[i];
            target = v;
            refreshSoundPanel();
        });
        // double-clic sur la valeur : retour au reglage d'origine
    }
    soundUi.sliders[3]->setEnabled (false);
    soundUi.sliders[3]->setToolTip (tr ("Kept in the project; the engine filter comes later"));
    form->setColumnStretch (1, 1);
    col->addLayout (form);
    auto* reset = button (tr ("Reset Volume / Pan / Pitch"), tr ("Back to 100 / center / original pitch"));
    connect (reset, &QPushButton::clicked, this, [this]
    {
        const size_t i = (size_t) state.index (state.group, state.sound);
        state.soundVolume[i] = 100;
        state.soundPan[i] = 64;
        state.soundPitch[i] = 64;
        refreshSoundPanel();
    });
    auto* foot = new QHBoxLayout;
    auto* hint = label (tr ("Maschine: PLUG-IN = plugin, kit, synth and play mode; knobs 1-4 = Volume, Pan, Pitch, Cutoff"));
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    foot->addWidget (hint, 1);
    foot->addWidget (reset);
    col->addLayout (foot);
    col->addStretch();
    return panel;
}

void MainWindow::refreshSoundPanel()
{
    if (! soundUi.title)
        return;
    const int g = state.group, snd = state.sound;
    const size_t i = (size_t) state.index (g, snd);
    soundUi.title->setText (tr ("SND %1 — %2   (group %3)").arg (snd, 2, 10, QChar ('0')).arg (padName (g, snd), groupTitle (state, g)));
    {
        const QSignalBlocker b (soundUi.synth);
        const int syn = state.synth[i];
        soundUi.synth->setCurrentIndex (syn < 0 ? 0 : syn == 0 ? 6 : syn);
    }
    const QString path = state.samples[i];
    soundUi.sample->setText (path.isEmpty() ? tr ("no sample") : QFileInfo (path).fileName());
    soundUi.sample->setToolTip (state.edited (i) ? path + "\n" + tr ("Edited from %1").arg (state.soundEdit[i].original) : path);   // ED1
    soundUi.removeSample->setEnabled (! path.isEmpty());
    {
        const QSignalBlocker b (soundUi.mode);
        soundUi.mode->setCurrentIndex (state.playMode[i]);
    }
    soundUi.editSound->setEnabled (! path.isEmpty());
    {
        const QSignalBlocker b (reverseBox);
        reverseBox->setChecked (state.soundReverse[i]);
        const QSignalBlocker bp (polyBox);
        polyBox->setValue (state.poly (state.group, state.sound));
        reverseBox->setEnabled (! path.isEmpty());   // a l'envers : samples seulement
    }
    {
        const QSignalBlocker b (soundUi.release);
        soundUi.release->setValue (state.releaseMs[i]);
    }
    const std::array<int, 4> vals { state.soundVolume[i].load(), state.soundPan[i].load(),
                                    state.soundPitch[i].load(), state.soundCutoff[i].load() };
    for (int k = 0; k < 4; ++k)
    {
        const QSignalBlocker b (soundUi.sliders[(size_t) k]);
        soundUi.sliders[(size_t) k]->setValue (vals[(size_t) k]);
    }
    const int pan = vals[1] - 64, semis = std::clamp (vals[2] - 64, -24, 24);
    soundUi.values[0]->setText (QString::number (vals[0]));
    soundUi.values[1]->setText (pan == 0 ? "C" : pan < 0 ? QString ("L%1").arg (-pan) : QString ("R%1").arg (pan));
    soundUi.values[2]->setText (semis == 0 ? "0 st" : QString ("%1%2 st").arg (semis > 0 ? "+" : "").arg (semis));
    soundUi.values[3]->setText (QString::number (vals[3]));
}

void MainWindow::soundKnob (int index, int delta)
{
    // Encodeurs de la Maschine, comme le pilote : 1-4 reglages du son choisi,
    // 5 ligne du curseur, 6 note de la case, 7 velocite de la case, 8 longueur du pattern
    // (Shift + 5 : gamme, Shift + 6 : tonique, pour le clavier)
    index -= 1;                                      // la bibliotheque numerote les encodeurs de 1 a 8
    if (knobCountOn && index == 0)                   // A1 : FUZZY_KNOB_COUNT=1 : un tour exact de l'encodeur 1 = son nombre de crans
    {                                                // (l'encodeur 1 ne regle rien ; Shift + encodeur 1 : remise a zero)
        knobCount = maschineShift ? 0 : knobCount + delta;
        toast (QString ("KNOB 1 COUNT: %1").arg (knobCount));
        return;
    }
    if (nameKnob (index, delta) || fileKnob (index, delta) || notesKnob (index, delta) || mixerKnob (index, delta) || gridKnob (index, delta) || trackerKnob (index, delta)
        || browserKnob (index, delta) || pluginKnob (index, delta) || paramsKnob (index, delta) || drumsKnob (index, delta)
        || settingsKnob (index, delta))              // A5a : reglages   // Drums 1a : encodeur 1 ; RC6a : encodeurs 5 et 6 du BROWSER ; RC6b : PLUG-IN   // RC4a : un nom est en cours de reglage ; RC4b2e : FILE
        return;
    if (noteRepeat->menu && nrPage >= 1 && index >= 0 && index < 8)   // V6s : pages ARP et STEPS (son choisi)
    {
        nrStepsKnob (index, delta);
        return;
    }
    if (noteRepeat->menu && index == 0)              // V6o : menu Note Repeat : vitesse du REPEAT
    {
        nrKnob (index, delta);
        return;
    }
    if (keysKnob (index, delta))                     // A4 : KEYBOARD / CHORDS : encodeurs 5-8 = tonalite et accords
        return;                                      // (avant Multi Audio et la vue Song)
    const bool mode = maschineMode != ModeNone;      // RC4a : son ecran ne montre ni le morceau ni Multi Audio
    if (! mode && arrangerMode && index >= 4 && index < 8)     // vue Song, sous l'ecran droit : 5 longueur, 6 bloc, 7 scene, 8 repetitions
    {
        arrangerKnob (index == 4 ? 3 : index - 5, delta);      // RC4b2d (avant : encodeurs 1-4)
        return;
    }
    if (! mode && ! arrangerMode && index >= 0 && index < 8 && multiShown() && ! keysPageOn())   // V6g : Multi a l'ecran : volumes des pistes
                                                     // (A4 : pas en KEYBOARD / CHORDS : l'ecran montre la tonalite)
    {
        multiKnob (index, delta);
        return;
    }
    const int g = state.group, snd = state.sound;
    const size_t i = (size_t) state.index (g, snd);
    if (index < 0 || index > 7)
        return;
    if (index < 4)
    {
        static const char* names[] { "VOLUME", "PAN", "PITCH", "CUTOFF" };
        auto& target = index == 0 ? state.soundVolume[i] : index == 1 ? state.soundPan[i] : index == 2 ? state.soundPitch[i] : state.soundCutoff[i];
        const int units = valueKnobUnits (index, delta, index == 2);   // A1 : ~2 tours = toute la plage (Encoder speed)
        if (! units)
            return;
        target = std::clamp (target + units, index == 2 ? 40 : 0, index == 2 ? 88 : 127);
        refreshSoundPanel();
        toast (QString ("%1  sound %2 : %3").arg (names[index]).arg (snd, 2, 10, QChar ('0')).arg (soundUi.values[(size_t) index]->text()));
        return;
    }
    if (maschineShift && (index == 4 || index == 5))
    {
        // A4 (21/12) : un pas tous les ~50 crans (avant : un pas par cran brut, la gamme et la tonique sautaient)
        const int steps = knobUnits (index, delta, keyStepCounts());
        if (! steps)
            return;
        if (index == 4)
            keySettings.scale = std::clamp (std::max (0, keySettings.scale) + steps, 0, (int) music::scales().size() - 1);
        else
            keySettings.root = ((keySettings.root + steps) % 12 + 12) % 12;
        if (saveKeySettings)
            saveKeySettings();                       // A4 : gardes pour le groupe et dans les reglages (avant : ecran seulement)
        keyboardView->update();
        static const char* roots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        toast (QString ("%1 %2").arg (roots[keySettings.root]).arg (music::scaleLabel (keySettings.scale)));
        return;
    }
    if (index == 4)
    {
        patternView->moveCursor (delta, 0);
        return;
    }
    if (index == 7)
    {
        lengthBox->setValue (std::clamp (lengthBox->value() + delta, 1, seq::kMaxRows));
        toast (QString ("LENGTH %1").arg (lengthBox->value()));
        return;
    }
    // 6 : note, 7 : velocite de la case du curseur (accord compris)
    const int row = patternView->selectedRow(), track = patternView->selectedTrack();
    seq::Cell c = sequencer.pattern (g).rows[(size_t) row][(size_t) track];
    if (c.empty())
        return;
    remember (g);
    if (index == 5)
    {
        QList<int> notes = PianoRollView::notesOf (c);
        for (int& n : notes)
            n = std::clamp (n + delta, 0, 127);
        c = PianoRollView::withNotes (c, notes);
        toast (QString ("NOTE %1").arg (session::noteName (c.note)));
    }
    else
    {
        c.velocity = std::clamp (c.velocity + delta, 1, 127);
        toast (QString ("VELOCITY %1").arg (c.velocity));
    }
    sequencer.setCell (g, row, track, c);
    patternView->update();
}

// V6d : la chaine d'effets d'un son ou d'un groupe, pour la copier avec lui.
MainWindow::FxChainCopy MainWindow::takeChain (int chain) const
{
    FxChainCopy c;
    if (chain < 0 || chain >= session::State::kFxChains)
        return c;
    c.valid = true;
    for (int k = 0; k < session::State::kFxSlots; ++k)
    {
        c.path[(size_t) k] = state.fxPath[(size_t) chain][(size_t) k];
        c.bypass[(size_t) k] = state.fxBypass[(size_t) chain][(size_t) k];
        c.params[(size_t) k] = state.fxParams[(size_t) chain][(size_t) k];   // V6z1
    }
    c.off = state.fxChainOff[(size_t) chain];
    return c;
}

// ownFiles : chaque effet recoit son propre fichier (copie) ; sinon il garde le sien (deplacement)
void MainWindow::putChain (int chain, const FxChainCopy& c, bool ownFiles)
{
    if (! c.valid || chain < 0 || chain >= session::State::kFxChains)
        return;
    for (int k = 0; k < session::State::kFxSlots; ++k)
    {
        state.fxPath[(size_t) chain][(size_t) k] = ownFiles ? plugins::copySound (c.path[(size_t) k])
                                                            : c.path[(size_t) k];
        state.fxBypass[(size_t) chain][(size_t) k] = c.bypass[(size_t) k];
        state.fxParams[(size_t) chain][(size_t) k] = c.params[(size_t) k];   // V6z1
    }
    state.fxChainOff[(size_t) chain] = c.off;
}

// Comme pour les instruments : l'etat du moment de chaque effet est ecrit dans son fichier
// avant qu'on le copie, sinon la copie repartirait des reglages du dernier enregistrement.
void MainWindow::refreshFxFiles (const std::vector<int>& chains)
{
    if (! engine->running())
        return;
    QSet<QString> waiting;
    for (int c : chains)
    {
        if (c < 0 || c >= session::State::kFxChains)
            continue;
        for (int k = 0; k < session::State::kFxSlots; ++k)
        {
            const QString& path = state.fxPath[(size_t) c][(size_t) k];
            if (path.isEmpty() || sentFx[(size_t) c][(size_t) k].isEmpty() || waiting.contains (path))
                continue;                            // vide, ou pas charge dans le moteur
            waiting.insert (path);
            engine->saveFx (c, k, path);
        }
    }
    if (waiting.isEmpty())
        return;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto conn = connect (engine, &EngineLink::fxSaved, &loop, [&] (int, int, const QString& file, bool ok)
    {
        if (ok && waiting.contains (file))
            forgetCopy (file);                       // P3e : son fichier est a jour
        waiting.remove (file);
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (2000);
    loop.exec();
    disconnect (conn);
}

// V6c : les reglages d'un plugin (preset choisi, boutons tournes) vivent dans le plugin charge
// en memoire ; son fichier .fzplugin n'est reecrit qu'a l'enregistrement du projet. Avant de
// deplacer ou copier un son, on demande donc au moteur d'ecrire son etat du moment dans son
// propre fichier : le pad d'arrivee repart alors des bons reglages.
void MainWindow::refreshPluginFiles (const std::vector<std::pair<int, int>>& pads)
{
    if (! engine->running())
        return;
    QSet<QString> waiting;
    for (const auto& [g, p] : pads)
    {
        if (g < 0 || g >= kGroups || p < 1 || p > 16)
            continue;
        const QString& path = state.samples[(size_t) session::State::index (g, p)];
        if (plugins::isPluginSound (path) && ! waiting.contains (path))
        {
            waiting.insert (path);
            engine->savePlugin (g, p, path);
        }
    }
    if (waiting.isEmpty())
        return;                                      // aucun plugin la-dedans : rien a attendre
    QEventLoop loop;                                 // comme a l'enregistrement du projet
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto conn = connect (engine, &EngineLink::pluginSaved, &loop, [&] (int, int, const QString& file, bool ok)
    {
        if (ok && waiting.contains (file))
            forgetCopy (file);                       // P3e : son fichier est a jour
        waiting.remove (file);
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (2000);                            // le moteur ne repond pas : on continue sans
    loop.exec();
    disconnect (conn);
}

MainWindow::SoundCopy MainWindow::withOwnPlugin (SoundCopy s) const
{
    s.sample = plugins::copySound (s.sample);        // un plugin copie recoit son propre fichier
    return s;
}

MainWindow::SoundCopy MainWindow::takeSound (int g, int p) const
{
    const size_t i = (size_t) state.index (g, p);
    SoundCopy s;
    s.valid = true;
    s.sample = state.samples[i];
    s.mode = state.playMode[i];
    s.release = state.releaseMs[i];
    // le synthe « du pad » depend du pad et du groupe : on garde le synthe reel
    s.synth = state.effSynth (g, p);
    s.volume = state.soundVolume[i];
    s.pan = state.soundPan[i];
    s.out = state.soundOut[i];                       // E3
    s.sends = state.soundSend[i];                    // BUS2
    s.pitch = state.soundPitch[i];
    s.cutoff = state.soundCutoff[i];
    s.loopStart = state.loopStart[i];
    s.loopEnd = state.loopEnd[i];
    s.reverse = state.soundReverse[i];
    s.poly = state.poly (g, p);
    for (size_t w = 0; w < 4; ++w)
    {
        s.links[w] = state.linkMask[i][w];
        s.cuts[w] = state.cutMask[i][w];
    }
    s.label = state.soundLabel[i];                   // V6r
    s.color = state.soundColor[i];                   // V6y13
    s.arp = state.soundArp[i];                       // V6s
    s.params = state.soundParams[i];                 // V6z1 : liens PARAMS (suivent le son)
    s.moves = state.soundMoves[i];                   // T1
    s.keepBelow = state.soundKeepBelow[i];
    if (state.edited (i))                            // ED1
        s.edit = state.soundEdit[i];
    return s;
}

void MainWindow::putSound (int g, int p, const SoundCopy& s)
{
    const size_t i = (size_t) state.index (g, p);
    state.samples[i] = s.sample;
    state.playMode[i] = s.mode;
    state.releaseMs[i] = s.release;
    // meme synthe que le pad par defaut : on garde « -1 » (comme le pilote)
    const int padDefault = g >= 8 ? 0 : session::State::defaultSynth (p);
    state.synth[i] = s.synth == padDefault ? -1 : s.synth;
    state.soundVolume[i] = s.volume;
    state.soundPan[i] = s.pan;
    state.soundOut[i] = s.out;                       // E3
    state.soundSend[i] = s.sends;                    // BUS2
    state.soundPitch[i] = s.pitch;
    state.soundCutoff[i] = s.cutoff;
    state.loopStart[i] = s.loopStart;
    state.loopEnd[i] = s.loopEnd;
    state.soundReverse[i] = s.reverse;
    state.soundPoly[i] = s.poly;
    for (size_t w = 0; w < 4; ++w)
    {
        state.linkMask[i][w] = s.links[w];
        state.cutMask[i][w] = s.cuts[w];
    }
    state.soundLabel[i] = s.label;                   // V6r
    state.soundColor[i] = s.color;                   // V6y13 : la couleur suit le son
    state.soundArp[i] = s.arp;                       // V6s : l'Arp suit le son
    state.soundParams[i] = s.params;                 // V6z1
    state.soundMoves[i] = s.moves;                   // T1
    state.soundKeepBelow[i] = s.keepBelow;
    state.soundEdit[i] = s.edit;                     // ED1
    noteRepeat->setArp ((int) i, s.arp);
}

void MainWindow::remapSoundRefs (int from, int to, bool swap)
{
    // Un son deplace (ou echange) : les liens et coupures des autres sons le suivent
    for (int i = 0; i < kGroups * 16; ++i)
        for (auto* m : { &state.linkMask[(size_t) i], &state.cutMask[(size_t) i] })
        {
            const bool a = session::State::hasBit (*m, from), b = session::State::hasBit (*m, to);
            session::State::setBit (*m, to, a);      // deplacer : l'ancien son de la destination disparait
            session::State::setBit (*m, from, swap && b);
        }
}

void MainWindow::emptySound (int g, int p)
{
    const size_t i = (size_t) state.index (g, p);
    state.samples[i].clear();
    state.synth[i] = g >= 8 ? -1 : 0;                // A2-H2 : vide par defaut ; A-H : « None »
    state.playMode[i] = session::State::defaultMode (p);
    state.loopStart[i] = 0.0f;
    state.loopEnd[i] = 1.0f;
    state.releaseMs[i] = 150;
    state.resetSoundSettings (i);
    noteRepeat->setArp ((int) i, {});                 // V6s : plus d'Arp
    session::State::clearMask (state.linkMask[i]);   // ni liens ni coupures
    session::State::clearMask (state.cutMask[i]);
}

bool MainWindow::soundIsEmpty (int g, int p) const
{
    return state.samples[(size_t) state.index (g, p)].isEmpty() && state.effSynth (g, p) == 0;
}

void MainWindow::transferSound (int fg, int fp, int tg, int tp, Transfer how)
{
    if (fg == tg && fp == tp)
        return;
    rememberSounds ({ { fg, fp }, { tg, tp } }, {}, how == Transfer::Copy ? "Copy sound" : how == Transfer::Move ? "Move sound" : "Swap sounds");
    refreshPluginFiles ({ { fg, fp }, { tg, tp } });  // V6c : les reglages des plugins suivent
    const SoundCopy from = retuned (takeSound (fg, fp), fp, tp), to = retuned (takeSound (tg, tp), tp, fp);   // V6q : meme hauteur
    putSound (tg, tp, how == Transfer::Copy ? withOwnPlugin (from) : from);
    if (how == Transfer::Move)
        emptySound (fg, fp);
    else if (how == Transfer::Swap)
        putSound (fg, fp, to);
    if (how != Transfer::Copy)                       // les liens des autres sons suivent
        remapSoundRefs (state.index (fg, fp), state.index (tg, tp), how == Transfer::Swap);
    syncSamples();
    refreshAll();
    const QString a = QString ("%1 %2").arg (groupName (fg)).arg (fp, 2, 10, QChar ('0'));
    const QString b = QString ("%1 %2").arg (groupName (tg)).arg (tp, 2, 10, QChar ('0'));
    toast (QString ("%1 %2 %3 %4").arg (how == Transfer::Copy ? "COPY" : how == Transfer::Move ? "MOVE" : "SWAP")
               .arg (a).arg (how == Transfer::Swap ? "<>" : ">").arg (b));
}

void MainWindow::transferGroup (int from, int to, Transfer how)
{
    // Tout le groupe : ses 16 sons, tous ses patterns, son volume (mute / solo non)
    if (from == to || from < 0 || to < 0)
        return;
    std::array<SoundCopy, 16> a, b;
    {
        std::vector<std::pair<int, int>> pads;        // V6c : les reglages des plugins suivent
        for (int p = 1; p <= 16; ++p)
        {
            pads.push_back ({ from, p });
            pads.push_back ({ to, p });
        }
        refreshPluginFiles (pads);
    }
    for (int p = 1; p <= 16; ++p)
    {
        a[(size_t) p - 1] = takeSound (from, p);
        b[(size_t) p - 1] = takeSound (to, p);
    }
    const seq::GroupPatterns pa = sequencer.groupPatterns (from), pb = sequencer.groupPatterns (to);   // tous les patterns
    const int va = state.groupVolume[(size_t) from], vb = state.groupVolume[(size_t) to];
    const QString la = state.groupLabel[(size_t) from], lb = state.groupLabel[(size_t) to];   // noms des groupes
    const auto ma = state.groupPads[(size_t) from], mb = state.groupPads[(size_t) to];        // RC4b2c : mode des pads
    rememberSounds ({}, how == Transfer::Copy ? std::vector<int> { to } : std::vector<int> { from, to },
                    how == Transfer::Copy ? "Copy group" : how == Transfer::Move ? "Move group" : "Swap groups");
    for (int p = 1; p <= 16; ++p)
        putSound (to, p, how == Transfer::Copy ? withOwnPlugin (a[(size_t) p - 1]) : a[(size_t) p - 1]);
    sequencer.setGroupPatterns (to, pa);
    state.groupVolume[(size_t) to] = va;
    const int oa = state.groupOut[(size_t) from], ob = state.groupOut[(size_t) to];   // E3
    state.groupOut[(size_t) to] = oa;
    const auto xa = state.groupMidi[(size_t) from], xb = state.groupMidi[(size_t) to];   // 31/12 : MIDI OUT de ce projet
    state.groupMidi[(size_t) to] = xa;
    const auto sa = state.groupSend[(size_t) from], sb = state.groupSend[(size_t) to];   // BUS1 : les envois suivent le groupe
    state.groupSend[(size_t) to] = sa;
    state.groupLabel[(size_t) to] = la;
    state.groupPads[(size_t) to] = ma;
    if (how != Transfer::Copy)
    {
        for (int p = 1; p <= 16; ++p)
            how == Transfer::Swap ? putSound (from, p, b[(size_t) p - 1]) : emptySound (from, p);
        if (how == Transfer::Swap)
            sequencer.setGroupPatterns (from, pb);
        else
            sequencer.clearGroupPatterns (from, sequencer.patternLength (from));
        state.groupVolume[(size_t) from] = how == Transfer::Swap ? vb : 100;
        state.groupOut[(size_t) from] = how == Transfer::Swap ? ob : 0;
        state.groupMidi[(size_t) from] = how == Transfer::Swap ? xb : session::State::GroupMidi {};
        state.groupSend[(size_t) from] = how == Transfer::Swap ? sb : decltype (sb) {};
        state.groupLabel[(size_t) from] = how == Transfer::Swap ? lb : QString();
        state.groupPads[(size_t) from] = how == Transfer::Swap ? mb : session::State::GroupPads {};
    }
    applyGroupMidi();
    loadGroupKey();                                  // le mode du groupe choisi a pu changer
    // Liens et coupures : un son du groupe copie qui visait son propre groupe vise le nouveau
    // (B1 joue B5, comme A1 jouait A5) ; deplacer / echanger : ceux des autres sons suivent
    auto inGroup = [this] (int g, int src, int dst)
    {
        for (int p = 1; p <= 16; ++p)
            for (auto* m : { &state.linkMask[(size_t) state.index (g, p)], &state.cutMask[(size_t) state.index (g, p)] })
            {
                std::array<bool, 16> bits {};
                for (int k = 0; k < 16; ++k)
                    bits[(size_t) k] = session::State::hasBit (*m, src * 16 + k);
                for (int k = 0; k < 16; ++k)
                {
                    session::State::setBit (*m, src * 16 + k, false);
                    if (bits[(size_t) k])
                        session::State::setBit (*m, dst * 16 + k, true);
                }
            }
    };
    if (how == Transfer::Swap)
    {
        for (int k = 0; k < 16; ++k)
            remapSoundRefs (from * 16 + k, to * 16 + k, true);
    }
    else
    {
        if (how == Transfer::Move)
            for (int k = 0; k < 16; ++k)
                remapSoundRefs (from * 16 + k, to * 16 + k, false);
        else
            inGroup (to, from, to);
    }
    syncSamples();
    refreshAll();
    showPatternState();
    toast (QString ("%1 GROUP %2 > %3").arg (how == Transfer::Copy ? "COPY" : how == Transfer::Move ? "MOVE" : "SWAP")
               .arg (groupName (from)).arg (groupName (to)));
}

bool MainWindow::confirmGroup (int from, int to, Transfer how)
{
    QMessageBox box (QMessageBox::Question, tr ("Group %1 > %2").arg (groupName (from)).arg (groupName (to)),
                     tr ("%1 group %2 to group %3?\nIts 16 sounds, all its patterns and its volume replace those of group %3.%4")
                         .arg (how == Transfer::Move ? tr ("Move") : tr ("Copy"))
                         .arg (groupName (from)).arg (groupName (to))
                         .arg (how == Transfer::Move ? tr ("\nGroup %1 becomes empty.").arg (groupName (from)) : QString()),
                     QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setDefaultButton (QMessageBox::Cancel);
    return box.exec() == QMessageBox::Yes;
}

void MainWindow::soundDropMenu (int fg, int fp, int tp, const QPoint& at)
{
    if (padKeyboard)                                 // Keyboard / Chords : les pads ne deplacent pas les sons
    {
        if (padChords && keySettings.chordMode == 4 && fg == state.group)
            chordDropMenu (fp, tp, at);              // set User : ranger les accords
        else
            toast (padChords ? "Chords mode: sounds don't move (User sets: drag = chords)" : "Keyboard mode: sounds don't move");
        return;
    }
    // Pad lache sur un autre pad : Copy / Move / Swap (le menu sert de confirmation)
    const int tg = state.group;
    QMenu menu (this);
    const QString from = QString ("%1 %2 (%3)").arg (groupName (fg)).arg (fp, 2, 10, QChar ('0')).arg (padName (fg, fp));
    const QString to = QString ("%1 %2").arg (groupName (tg)).arg (tp, 2, 10, QChar ('0'));
    auto* title = menu.addAction (from + "  >  " + to + (soundIsEmpty (tg, tp) ? QString() : tr ("  (replaces %1)").arg (padName (tg, tp))));
    title->setEnabled (false);
    menu.addSeparator();
    auto* copy = menu.addAction (tr ("Copy here"));
    auto* move = menu.addAction (tr ("Move here"));
    auto* swap = menu.addAction (tr ("Swap"));
    menu.addAction (tr ("Cancel"));
    auto* picked = menu.exec (at);
    if (picked == copy || picked == move || picked == swap)
        transferSound (fg, fp, tg, tp, picked == copy ? Transfer::Copy : picked == move ? Transfer::Move : Transfer::Swap);
}

void MainWindow::groupDropped (int tg, const QMimeData* mime)
{
    if (mime->hasFormat (kGroupMime))                // groupe lache sur un groupe
    {
        const int fg = mime->data (kGroupMime).toInt();
        if (fg == tg)
            return;
        QMenu menu (this);
        auto* title = menu.addAction (tr ("Group %1  >  group %2").arg (groupName (fg)).arg (groupName (tg)));
        title->setEnabled (false);
        menu.addSeparator();
        auto* copy = menu.addAction (tr ("Copy group here..."));
        auto* move = menu.addAction (tr ("Move group here..."));
        menu.addAction (tr ("Cancel"));
        auto* picked = menu.exec (QCursor::pos());
        if ((picked == copy || picked == move) && confirmGroup (fg, tg, picked == move ? Transfer::Move : Transfer::Copy))
            transferGroup (fg, tg, picked == move ? Transfer::Move : Transfer::Copy);
        return;
    }
    const QStringList from = QString::fromLatin1 (mime->data (kSoundMime)).split (':');
    if (from.size() == 2)                            // pad lache sur un groupe : choisir le pad
        pickPadDialog (from[0].toInt(), from[1].toInt(), tg);
}

void MainWindow::pickPadDialog (int fg, int fp, int tg, bool)
{
    // Les 16 pads du groupe vise (comme la Maschine : 1 en bas a gauche) ; choisir puis Copy / Move
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("%1 %2  >  group %3").arg (groupName (fg)).arg (fp, 2, 10, QChar ('0')).arg (groupName (tg)));
    auto* col = new QVBoxLayout (&dialog);
    auto* info = new QLabel (tr ("Choose the pad of group %1 for %2:").arg (groupName (tg)).arg (padName (fg, fp)));
    col->addWidget (info);
    auto* grid = new QGridLayout;
    grid->setSpacing (6);
    const QColor c = groupColor (tg);
    int chosen = 0;
    QList<QPushButton*> buttons;
    auto* warn = new QLabel;
    warn->setObjectName ("hint");
    for (int p = 1; p <= 16; ++p)
    {
        auto* b = new QPushButton (QString ("%1\n%2").arg (p, 2, 10, QChar ('0')).arg (padName (tg, p).left (12)));
        b->setCheckable (true);
        b->setMinimumSize (92, 56);
        const bool empty = soundIsEmpty (tg, p);
        b->setStyleSheet (QString ("QPushButton { color: %1; border: 2px solid %2; background: #17171c; }"
                                   "QPushButton:checked { color: #111; background: %2; }")
                              .arg (empty ? "#777" : css (c)).arg (css (empty ? QColor (70, 70, 78) : c)));
        grid->addWidget (b, 3 - (p - 1) / 4, (p - 1) % 4);
        buttons << b;
        connect (b, &QPushButton::clicked, &dialog, [&, p]
        {
            chosen = p;
            for (int k = 0; k < 16; ++k)
                buttons[k]->setChecked (k == p - 1);
            warn->setText (soundIsEmpty (tg, p) ? tr ("Pad %1 is empty.").arg (p, 2, 10, QChar ('0'))
                                                 : tr ("Replaces %1 on pad %2.").arg (padName (tg, p)).arg (p, 2, 10, QChar ('0')));
        });
    }
    col->addLayout (grid);
    col->addWidget (warn);
    auto* box = new QDialogButtonBox;
    auto* copy = box->addButton (tr ("Copy"), QDialogButtonBox::AcceptRole);
    auto* move = box->addButton (tr ("Move"), QDialogButtonBox::AcceptRole);
    box->addButton (QDialogButtonBox::Cancel);
    copy->setEnabled (false);
    move->setEnabled (false);
    for (auto* b : buttons)
        connect (b, &QPushButton::clicked, &dialog, [&] { copy->setEnabled (! (tg == fg && chosen == fp)); move->setEnabled (copy->isEnabled()); });
    QPushButton* clicked = nullptr;
    connect (box, &QDialogButtonBox::clicked, &dialog, [&] (QAbstractButton* b)
    {
        clicked = qobject_cast<QPushButton*> (b);
        b == copy || b == move ? dialog.accept() : dialog.reject();
    });
    col->addWidget (box);
    if (dialog.exec() == QDialog::Accepted && chosen && (clicked == copy || clicked == move))
        transferSound (fg, fp, tg, chosen, clicked == copy ? Transfer::Copy : Transfer::Move);
}

void MainWindow::copySounds (const QList<int>& list, bool cut, bool withFx, bool withNotes)
{
    soundClips.clear();
    rollClipLast = false;                            // V6q : la derniere copie est un son
    soundClipCells.clear();                          // V6q : les notes du pattern en cours, si demande
    soundClipNotes = withNotes;
    if (withNotes)
    {
        const seq::Pattern pat = sequencer.pattern (state.group);
        for (int p : list)
        {
            std::vector<seq::Cell> cells;
            for (int r = 0; r < pat.length; ++r)
                cells.push_back (pat.rows[(size_t) r][(size_t) (p - 1)]);
            soundClipCells.push_back (cells);
        }
    }
    QStringList names;
    {
        std::vector<std::pair<int, int>> pads;       // V6c : etat des plugins ecrit avant la copie
        for (int p : list)
            pads.push_back ({ state.group, p });
        refreshPluginFiles (pads);
    }
    if (withFx)                                      // V6d : idem pour les effets de chaque son
    {
        std::vector<int> chains;
        for (int p : list)
            chains.push_back (session::State::soundFxChain (state.group, p));
        refreshFxFiles (chains);
    }
    soundClipFx = withFx;
    for (int p : list)
    {
        SoundCopy s = takeSound (state.group, p);
        if (withFx)
            s.fx = takeChain (session::State::soundFxChain (state.group, p));
        soundClips.push_back ({ p, s });
        names << QString ("%1").arg (p, 2, 10, QChar ('0'));
    }
    soundClipGroup = state.group;
    soundClipCut = cut;
    toast (QString ("%1%2 %3 %4").arg (cut ? "CUT" : "COPY").arg (withFx ? " + FX" : withNotes ? " + NOTES" : "")
               .arg (groupName (state.group)).arg (names.join (" ")));
}

void MainWindow::pasteSounds (int pad)
{
    // Les sons gardent leur ecart : le 1er va sur ce pad, les autres a cote (hors 1-16 : ignores)
    if (soundClips.empty())
    {
        toast ("Nothing to paste (Copy Sound first)");
        return;
    }
    const int g = state.group, first = soundClips.front().first;
    std::vector<std::pair<int, SoundCopy>> place;
    QStringList replaced;
    std::vector<std::pair<int, int>> moves;          // V6q : pad d'origine -> pad d'arrivee (hauteur, notes)
    std::vector<size_t> clipIndex;
    for (size_t ci = 0; ci < soundClips.size(); ++ci)
    {
        const auto& [p, s] = soundClips[ci];
        const int to = pad + p - first;
        if (to < 1 || to > 16 || (g == soundClipGroup && to == p && ! soundClipCut))
            continue;
        place.push_back ({ to, retuned (s, p, to) });    // meme hauteur sur le pad d'arrivee
        moves.push_back ({ p, to });
        clipIndex.push_back (ci);
        if (! soundIsEmpty (g, to))
            replaced << QString ("%1 %2").arg (to, 2, 10, QChar ('0')).arg (padName (g, to));
    }
    const Transfer how = soundClipCut ? Transfer::Move : Transfer::Copy;
    if (place.empty() || (! replaced.isEmpty()
        && QMessageBox::question (this, tr ("Paste Sound"), tr ("%1 %2 sound(s)%3 to group %4?\nIt replaces: %5.")
                                      .arg (how == Transfer::Move ? tr ("Move") : tr ("Copy")).arg (place.size())
                                      .arg (soundClipFx ? tr (" with their effects") : QString())
                                      .arg (groupName (g)).arg (replaced.join (", "))) != QMessageBox::Yes))
        return;
    std::vector<std::pair<int, int>> touched;
    for (const auto& [to, s] : place)
        touched.push_back ({ g, to });
    if (how == Transfer::Move)
        for (const auto& [p, s] : soundClips)
            touched.push_back ({ soundClipGroup, p });
    std::vector<int> undoGroups;                     // V6q : avec les notes, les patterns aussi (un seul Cmd+Z)
    if (soundClipNotes)
    {
        undoGroups.push_back (g);
        if (how == Transfer::Move && soundClipGroup != g)
            undoGroups.push_back (soundClipGroup);
    }
    rememberSounds (touched, undoGroups, soundClipNotes ? "Paste sound with notes" : "Paste sound");
    if (how == Transfer::Move)                       // d'abord vider l'origine (les pads peuvent se chevaucher)
        for (const auto& [p, s] : soundClips)
        {
            emptySound (soundClipGroup, p);
            if (s.fx.valid)                          // V6d : deplacement, les effets quittent le depart
                putChain (session::State::soundFxChain (soundClipGroup, p), FxChainCopy { true, {}, {}, false }, false);
        }
    for (const auto& [to, s] : place)
    {
        putSound (g, to, how == Transfer::Copy ? withOwnPlugin (s) : s);
        if (s.fx.valid)                              // V6d : la chaine d'effets suit le son
            putChain (session::State::soundFxChain (g, to), s.fx, how == Transfer::Copy);
    }
    // V6q : les notes suivent (pattern en cours -> pattern en cours du groupe d'arrivee), decalees
    // de l'ecart entre les notes des deux pads : elles sonnent a la meme hauteur
    int lost = 0;
    if (soundClipNotes && soundClipCells.size() == soundClips.size())
    {
        if (how == Transfer::Move)                   // d'abord vider les notes du depart
            for (const auto& [p, s] : soundClips)
                for (int r = 0; r < sequencer.patternLength (soundClipGroup); ++r)
                    sequencer.setCell (soundClipGroup, r, p - 1, {});
        const int len = sequencer.patternLength (g);
        for (size_t k = 0; k < moves.size(); ++k)
        {
            const auto& [p, to] = moves[k];
            const auto& cells = soundClipCells[clipIndex[k]];
            const int shift = noteShift (p, to);
            for (int r = 0; r < len; ++r)
                sequencer.setCell (g, r, to - 1, {});
            for (int r = 0; r < (int) cells.size(); ++r)
            {
                seq::Cell c = cells[(size_t) r];
                if (c.empty())
                    continue;
                if (r >= len)
                {
                    ++lost;
                    continue;
                }
                c.note = std::clamp (c.note + shift, 0, 127);
                for (int& e : c.extra)
                    if (e >= 0)
                        e = std::clamp (e + shift, 0, 127);
                sequencer.setCell (g, r, to - 1, c);
            }
        }
        if (patternView)
            patternView->update();
        if (pianoRoll)
            pianoRoll->update();
    }
    if (how == Transfer::Move)
        soundClips.clear();
    syncSamples();
    if (soundClipFx)
    {
        syncFx();
        updateMixers();
    }
    refreshAll();
    toast (QString ("PASTE %1 sound(s)%2 > %3 %4").arg (place.size()).arg (soundClipNotes ? " + NOTES" : "")
               .arg (groupName (g)).arg (pad, 2, 10, QChar ('0')));
    if (lost > 0)
        statusBar()->showMessage (tr ("%n note(s) not pasted: the pattern of group %1 is shorter", "", lost).arg (groupName (g)), 6000);
}

QList<int> MainWindow::groupTargets (int g) const
{
    if (! groupChosen.contains (g))
        return { g };
    QList<int> out (groupChosen.begin(), groupChosen.end());
    std::sort (out.begin(), out.end());
    return out;
}

void MainWindow::copyGroups (const QList<int>& list, bool cut, bool withFx)
{
    groupClips.assign (list.begin(), list.end());
    groupClipCut = cut;
    groupClipFx = withFx;                            // V6d : les effets du groupe et de ses sons
    QStringList names;
    for (int g : list)
        names << groupName (g);
    toast (QString ("%1%2 GROUP %3").arg (cut ? "CUT" : "COPY").arg (withFx ? " + FX" : "").arg (names.join (" ")));
}

bool MainWindow::deleteGroups (const QList<int>& list, bool ask)
{
    // V6d1 : le groupe redevient vide : 16 sons, tous les patterns, volume, nom, effets du groupe et de ses sons
    std::vector<int> groups;
    for (int g : list)
        if (g >= 0 && g < kGroups)
            groups.push_back (g);
    std::sort (groups.begin(), groups.end());
    groups.erase (std::unique (groups.begin(), groups.end()), groups.end());
    if (groups.empty())
        return false;
    QStringList names;
    for (int g : groups)
        names << groupName (g);
    if (ask)
    {
        QMessageBox box (QMessageBox::Question, tr ("Delete Group"),
                         tr ("Delete %1 %2?\nThe 16 sounds, all the patterns, the volume, the name and the effects are removed.\n"
                             "Undo brings back the sounds and the patterns, not the effects.")
                             .arg (groups.size() > 1 ? tr ("groups") : tr ("group")).arg (names.join (", ")),
                         QMessageBox::Yes | QMessageBox::Cancel, this);
        box.setDefaultButton (QMessageBox::Cancel);
        if (box.exec() != QMessageBox::Yes)
            return false;
    }
    rememberSounds ({}, groups, groups.size() > 1 ? "Delete groups" : "Delete group");
    const FxChainCopy none { true, {}, {}, false };
    for (int g : groups)
    {
        for (int p = 1; p <= 16; ++p)
        {
            emptySound (g, p);
            putChain (session::State::soundFxChain (g, p), none, false);
        }
        putChain (g, none, false);
        sequencer.clearGroupPatterns (g, sequencer.patternLength (g));
        state.groupVolume[(size_t) g] = 100;
        state.groupOut[(size_t) g] = 0;              // E3
        state.groupMidi[(size_t) g] = {};            // 31/12
        state.groupSend[(size_t) g].fill (0);        // BUS1
        state.groupLabel[(size_t) g].clear();
        state.groupPads[(size_t) g] = {};            // RC4b2c
        state.groupMute[(size_t) g] = false;
        state.groupSolo[(size_t) g] = false;
    }
    applyGroupMidi();
    loadGroupKey();
    groupChosen.clear();
    syncFx();
    updateMixers();
    syncSamples();
    refreshAll();
    refreshMuteSolo();
    toast (QString ("DELETED GROUP %1").arg (names.join (" ")));
    return true;
}

void MainWindow::pasteGroups (int target)
{
    // Les groupes gardent leur ecart (A, C colles sur E -> E, G) ; tout est lu avant d'ecrire
    if (groupClips.empty())
    {
        toast ("Nothing to paste (Copy Group first)");
        return;
    }
    const int first = groupClips.front();
    {
        std::vector<std::pair<int, int>> pads;        // V6c : les reglages des plugins suivent
        for (int from : groupClips)
            for (int p = 1; p <= 16; ++p)
                pads.push_back ({ from, p });
        refreshPluginFiles (pads);
    }
    if (groupClipFx)                                 // V6d : etat des effets ecrit avant la copie
    {
        std::vector<int> chains;
        for (int from : groupClips)
        {
            chains.push_back (from);                 // la chaine du groupe lui-meme
            for (int p = 1; p <= 16; ++p)
                chains.push_back (session::State::soundFxChain (from, p));
        }
        refreshFxFiles (chains);
    }
    struct Save { int from, to; std::array<SoundCopy, 16> sounds; seq::GroupPatterns patterns; int volume; QString label;
                  FxChainCopy fx; session::State::GroupPads pads; std::array<int, session::State::kBuses> sends; };
    std::vector<Save> saves;
    QStringList what;
    for (int from : groupClips)
    {
        const int to = target + from - first;
        if (to < 0 || to >= kGroups || (to == from && ! groupClipCut))
            continue;
        Save s { from, to, {}, sequencer.groupPatterns (from), state.groupVolume[(size_t) from].load(),
                 state.groupLabel[(size_t) from], groupClipFx ? takeChain (from) : FxChainCopy {}, state.groupPads[(size_t) from], state.groupSend[(size_t) from] };
        for (int p = 1; p <= 16; ++p)
        {
            s.sounds[(size_t) p - 1] = takeSound (from, p);
            if (groupClipFx)
                s.sounds[(size_t) p - 1].fx = takeChain (session::State::soundFxChain (from, p));
        }
        saves.push_back (s);
        what << groupName (from) + " > " + groupName (to);
    }
    if (saves.empty())
        return;
    QMessageBox box (QMessageBox::Question, tr ("Paste Group"),
                     tr ("%1: %2?\nThe 16 sounds, all the patterns and the volume replace those of the target group(s).%3")
                         .arg (groupClipCut ? tr ("Move") : tr ("Copy")).arg (what.join (", "))
                         .arg (groupClipCut ? tr ("\nThe moved groups become empty.") : QString()),
                     QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setDefaultButton (QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes)
        return;
    std::vector<int> involved;
    for (const auto& s : saves)
    {
        involved.push_back (s.to);
        if (groupClipCut)
            involved.push_back (s.from);
    }
    std::sort (involved.begin(), involved.end());
    involved.erase (std::unique (involved.begin(), involved.end()), involved.end());
    rememberSounds ({}, involved, groupClipCut ? "Move group" : "Copy group");
    if (groupClipCut)
        for (const auto& s : saves)
        {
            for (int p = 1; p <= 16; ++p)
                emptySound (s.from, p);
            sequencer.clearGroupPatterns (s.from, sequencer.patternLength (s.from));
            state.groupVolume[(size_t) s.from] = 100;
            state.groupLabel[(size_t) s.from].clear();
            state.groupPads[(size_t) s.from] = {};   // RC4b2c
            state.groupSend[(size_t) s.from].fill (0);   // BUS1
        }
    for (const auto& s : saves)
    {
        for (int p = 1; p <= 16; ++p)
        {
            putSound (s.to, p, groupClipCut ? s.sounds[(size_t) p - 1]
                                            : withOwnPlugin (s.sounds[(size_t) p - 1]));
            if (s.sounds[(size_t) p - 1].fx.valid)   // V6d : les effets de chaque son suivent
                putChain (session::State::soundFxChain (s.to, p), s.sounds[(size_t) p - 1].fx, ! groupClipCut);
        }
        if (s.fx.valid)                              // V6d : les effets du groupe lui-meme
            putChain (s.to, s.fx, ! groupClipCut);
        sequencer.setGroupPatterns (s.to, s.patterns);
        state.groupVolume[(size_t) s.to] = s.volume;
        state.groupLabel[(size_t) s.to] = s.label;
        state.groupPads[(size_t) s.to] = s.pads;
        state.groupSend[(size_t) s.to] = s.sends;    // BUS1
    }
    loadGroupKey();
    if (groupClipFx)
    {
        if (groupClipCut)                            // deplacement : le depart perd ses effets
            for (const auto& s : saves)
            {
                putChain (s.from, FxChainCopy { true, {}, {}, false }, false);
                for (int p = 1; p <= 16; ++p)
                    putChain (session::State::soundFxChain (s.from, p), FxChainCopy { true, {}, {}, false }, false);
            }
        syncFx();
        updateMixers();
    }
    if (groupClipCut)
        groupClips.clear();
    groupChosen.clear();
    syncSamples();
    refreshAll();
    refreshMuteSolo();
    showPatternState();
    toast (QString ("PASTE GROUP %1").arg (what.join (", ")));
}

void MainWindow::renameGroup (int g)
{
    // La lettre reste (A, B... A2) ; on ajoute un nom court, lisible sur l'ecran de la Maschine
    bool ok = false;
    const QString text = QInputDialog::getText (this, tr ("Group name"),
                                                tr ("Name of group %1 (16 characters: letters, 0-9, -, #, space; empty = letter only):").arg (groupName (g)),
                                                QLineEdit::Normal, state.groupLabel[(size_t) g], &ok);
    if (! ok)
        return;
    QString clean;
    for (const QChar c : text)                       // les memes lettres que l'editeur de la Maschine (RC4b2c : minuscules, #)
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '#' || (c >= '0' && c <= '9') || c == '-' || c == ' ')
            clean += c;
    clean = clean.simplified().left (kGroupLabelMax).trimmed();   // RC5a : 16 (avant : 8)
    if (clean == state.groupLabel[(size_t) g])
        return;
    rememberSounds ({}, { g }, tr ("Rename group"));
    state.groupLabel[(size_t) g] = clean;
    refreshAll();
    refreshMuteSolo();
    if (patternBar)
        patternBar->refresh (true);
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    maschine->updateScreens();
    toast (QString ("GROUP %1").arg (groupTitle (state, g)));
}

// V6r : renommer un son. 16 lettres (celles de l'ecran de la Maschine) ; vide = nom automatique
// (fichier du sample, synthe...). Le nom reste quand on charge un autre sample ; il suit le son
// (copie, deplacement) ; « Empty Pad » / « Default Sound » le retirent. Cmd+Z l'annule.
void MainWindow::renameSound (int g, int p)
{
    const size_t i = (size_t) state.index (g, p);
    QInputDialog dialog (this);
    dialog.setWindowTitle (tr ("Sound name"));
    dialog.setLabelText (tr ("Name of sound %1 %2 (%3 characters max; empty = automatic name: %4):")
                             .arg (groupName (g)).arg (p, 2, 10, QChar ('0')).arg (kSoundLabelMax)
                             .arg ([&] { const QString keep = state.soundLabel[i]; state.soundLabel[i].clear();
                                         const QString autoName = padName (g, p); state.soundLabel[i] = keep; return autoName; }()));
    dialog.setTextValue (state.soundLabel[i].isEmpty() ? padName (g, p) : state.soundLabel[i]);
    if (auto* edit = dialog.findChild<QLineEdit*>())
        edit->setMaxLength (kSoundLabelMax);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QString clean;
    for (const QChar c : dialog.textValue())         // lettres lisibles sur l'ecran de la Maschine
        clean += c.unicode() >= 32 && c.unicode() < 127 ? c : QChar ('?');
    clean = clean.simplified().left (kSoundLabelMax).trimmed();
    {
        const QString keep = state.soundLabel[i];    // le nom automatique tel quel : pas de nom donne
        state.soundLabel[i].clear();
        if (clean == padName (g, p))
            clean.clear();
        state.soundLabel[i] = keep;
    }
    if (clean == state.soundLabel[i])
        return;
    rememberSounds ({ { g, p } }, {}, tr ("Rename sound"));
    state.soundLabel[i] = clean;
    projectModified = true;
    updateTitle();
    refreshAll();
    refreshMuteSolo();
    maschine->updateScreens();
    toast (QString ("SND %1 %2").arg (p, 2, 10, QChar ('0')).arg (padName (g, p).toUpper()));
}

void MainWindow::exportGroup()
{
    // Fichier .fzgroup (JSON) : les 16 sons (samples, synthes, reglages), tous les patterns, le volume
    const int g = state.group;
    QSettings settings;
    const QString start = groupStartDir() + "/Group_" + groupName (g) + "_.fzgroup";
    QString path = QFileDialog::getSaveFileName (this, tr ("Export Group %1").arg (groupName (g)), start, tr ("Fuzzy group (*.fzgroup)"));
    if (path.isEmpty())
        return;
    if (! path.endsWith (".fzgroup"))
        path += ".fzgroup";
    settings.setValue ("groupDir", QFileInfo (path).absolutePath());
    sessionGroupDir = QFileInfo (path).absolutePath();
    bool hasSamples = false;
    for (int p = 1; p <= 16; ++p)
        hasSamples |= ! state.samples[(size_t) state.index (g, p)].isEmpty();
    // Samples copies a cote du fichier (dossier « NOM samples ») : le groupe voyage complet
    const bool copy = hasSamples && QMessageBox::question (this, tr ("Export Group"),
        tr ("Copy the samples next to the file (folder \"%1 samples\")?\nThen the group can go to another computer.")
            .arg (QFileInfo (path).completeBaseName())) == QMessageBox::Yes;
    exportGroupTo (path, copy);
}

bool MainWindow::exportGroupTo (const QString& path, bool copy)
{
    const int g = state.group;
    const QString sampleDir = QFileInfo (path).completeBaseName() + " samples";
    QJsonObject sounds;
    int failed = 0;
    for (int p = 1; p <= 16; ++p)
    {
        const SoundCopy s = takeSound (g, p);
        QJsonObject sd { { "mode", s.mode }, { "release", s.release }, { "synth", s.synth }, { "volume", s.volume },
                         { "pan", s.pan }, { "pitch", s.pitch }, { "cutoff", s.cutoff }, { "reverse", s.reverse }, { "polyphony", s.poly },
                         { "loop", QJsonObject { { "start", s.loopStart }, { "end", s.loopEnd } } },
                         { "name", padName (g, p) } };
        if (s.arp != session::SoundArp {})           // V6s4 : l'Arp du son suit le groupe
            sd["arp"] = soundArpToJson (s.arp);
        if (! s.label.isEmpty())                      // V6u1 : nom donne au son (V6r), relu a l'import
            sd["label"] = s.label;
        if (s.color.isValid())                        // V6y13
            sd["color"] = s.color.name();
        if (s.moves != 0)                             // T1
            sd["transpose"] = s.moves == 1;
        if (s.keepBelow > 0)
            sd["keep_below"] = s.keepBelow;
        if (! s.sample.isEmpty())
        {
            QString where = s.sample;
            if (copy && ! session::isInstrumentPath (s.sample))   // instrument : chemin d'origine
            {
                const QString dir = QFileInfo (path).absolutePath() + "/" + sampleDir;
                QDir().mkpath (dir);
                const QString target = dir + "/" + QString ("%1-").arg (p, 2, 10, QChar ('0')) + QFileInfo (s.sample).fileName();
                QFile::remove (target);
                if (QFile::copy (s.sample, target))
                    where = sampleDir + "/" + QFileInfo (target).fileName();   // chemin relatif au fichier
                else
                    ++failed;
            }
            sd["sample"] = where;
        }
        sounds[QString::number (p)] = sd;
    }
    QJsonArray patterns;
    for (int idx = 0; idx < seq::kPatternSlots; ++idx)
    {
        if (! sequencer.hasPattern (g, idx))
            continue;
        const seq::Pattern pat = sequencer.patternAt (g, idx);
        QJsonArray cells;
        for (int r = 0; r < seq::kMaxRows; ++r)
            for (int t = 0; t < seq::kTracks; ++t)
                if (! pat.rows[(size_t) r][(size_t) t].empty())
                    cells.append (Project::cellToJson (r, t, pat.rows[(size_t) r][(size_t) t]));
        patterns.append (QJsonObject { { "index", idx }, { "name", QString::fromStdString (sequencer.patternName (g, idx)) },
                                       { "length", pat.length }, { "cells", cells }, { "signature", seq::kMeters[(size_t) pat.meter].name } });   // Drums 2d
    }
    const QJsonObject doc { { "format", "fuzzy-group" }, { "version", 1 }, { "group", groupName (g) }, { "name", state.groupLabel[(size_t) g] },
                            { "volume", state.groupVolume[(size_t) g].load() }, { "current", sequencer.currentPattern (g) },
                            { "sounds", sounds }, { "patterns", patterns },
                            { "app_pads", Project::padsToJson (state.groupPads[(size_t) g]) },   // RC4b2c
                            { "drum_roles", state.groupPads[(size_t) g].roles },   // Drums 1a
                            { "pc_chords", Project::pcChordsToJson (state.groupPads[(size_t) g].pc) },   // C3
                            { "drum_role_names", QJsonArray::fromStringList (state.groupPads[(size_t) g].roleNames) } };   // Drums 2c1
    QSaveFile out (path);
    if (! out.open (QIODevice::WriteOnly) || out.write (QJsonDocument (doc).toJson (QJsonDocument::Indented)) < 0 || ! out.commit())
    {
        QMessageBox::warning (this, tr ("Export Group"), tr ("Cannot write %1").arg (path));
        return false;
    }
    if (failed)
        QMessageBox::warning (this, tr ("Export Group"), tr ("%1 sample(s) could not be copied (missing file?).").arg (failed));
    toast (QString ("GROUP %1 exported").arg (groupName (g)));
    return true;
}

void MainWindow::importGroup()
{
    // Remplace le groupe choisi par celui du fichier (sons, patterns, volume) ; Cmd+Z annule les sons
    const int g = state.group;
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName (this, tr ("Import Group into %1").arg (groupName (g)),
                                                       groupStartDir(),
                                                       tr ("Fuzzy group (*.fzgroup)"));
    if (path.isEmpty())
        return;
    settings.setValue ("groupDir", QFileInfo (path).absolutePath());
    sessionGroupDir = QFileInfo (path).absolutePath();
    QFile f (path);
    const QJsonObject doc = f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
    if (doc["format"].toString() != "fuzzy-group")
    {
        QMessageBox::warning (this, tr ("Import Group"), tr ("%1 is not a Fuzzy group file.").arg (QFileInfo (path).fileName()));
        return;
    }
    if (QMessageBox::question (this, tr ("Import Group"),
            tr ("Replace group %1 with \"%2\"?\nIts 16 sounds, all its patterns and its volume are replaced.")
                .arg (groupName (g), QFileInfo (path).completeBaseName())) != QMessageBox::Yes)
        return;
    importGroupFrom (path, doc);
}

void MainWindow::importGroupFrom (const QString& path, const QJsonObject& doc)
{
    const int g = state.group;
    rememberSounds ({}, { g }, "Import group");
    for (int p = 1; p <= 16; ++p)                    // V6y14 : les boucles SP des sons remplaces s'arretent
        if (const size_t i = (size_t) state.index (g, p); state.spLatched[i].exchange (false))
            engine->noteOff (p, state.spNote[i], g);
    refreshSpLoops();
    const QDir base = QFileInfo (path).absoluteDir();
    const QJsonObject sounds = doc["sounds"].toObject();
    int missing = 0;
    for (int p = 1; p <= 16; ++p)
    {
        const QJsonObject sd = sounds[QString::number (p)].toObject();
        SoundCopy s;
        s.valid = true;
        s.mode = std::clamp (sd["mode"].toInt (session::State::defaultMode (p)), 0, session::State::kPlayModes - 1);   // V6y14 : Loop SP, Audio, Audio SP aussi
        s.release = std::clamp (sd["release"].toInt (150), 5, 5000);
        s.synth = std::clamp (sd["synth"].toInt (-1), -1, 5);
        s.volume = std::clamp (sd["volume"].toInt (100), 0, 127);
        s.pan = std::clamp (sd["pan"].toInt (64), 0, 127);
        s.pitch = std::clamp (sd["pitch"].toInt (64), 0, 127);
        s.cutoff = std::clamp (sd["cutoff"].toInt (90), 0, 127);
        s.reverse = sd["reverse"].toBool();
        s.poly = std::clamp (sd["polyphony"].toInt (4), 1, 16);
        s.loopStart = (float) std::clamp (sd["loop"].toObject()["start"].toDouble (0), 0.0, 1.0);
        s.loopEnd = (float) std::clamp (sd["loop"].toObject()["end"].toDouble (1), 0.0, 1.0);
        QString sample = sd["sample"].toString();
        if (! sample.isEmpty() && QFileInfo (sample).isRelative())
            sample = base.filePath (sample);          // samples copies a cote du fichier
        sample = Project::renamedKit (sample);
        if (! sample.isEmpty() && ! QFileInfo::exists (session::instrumentFile (sample)))
            ++missing;
        s.sample = sample;
        if (sd.contains ("arp"))                     // V6s4 : l'Arp du son (ancien fichier : pas d'Arp)
            s.arp = soundArpFromJson (sd["arp"].toObject());
        // V6u1 : nom donne au son. Fichier recent : cle « label » (seulement si un nom a ete donne).
        // Ancien fichier : « name » (nom affiche) garde seulement s'il differe du nom automatique,
        // sinon le nom serait fige et ne suivrait plus un changement de sample.
        const auto clean = [] (const QString& text)  // memes regles que Rename Sound
        {
            QString out;
            for (const QChar c : text)
                out += c.unicode() >= 32 && c.unicode() < 127 ? c : QChar ('?');
            return out.simplified().left (kSoundLabelMax).trimmed();
        };
        s.label = sd.contains ("label") ? clean (sd["label"].toString()) : QString();
        s.color = session::colorFrom (sd["color"].toString());   // V6y13
        s.moves = ! sd["transpose"].isBool() ? 0 : sd["transpose"].toBool() ? 1 : 2;   // T1
        s.keepBelow = std::clamp (sd["keep_below"].toInt (0), 0, 126);
        putSound (g, p, s);
        if (! sd.contains ("label"))
        {
            const QString old = clean (sd["name"].toString());
            if (! old.isEmpty() && old != padName (g, p))
                state.soundLabel[(size_t) state.index (g, p)] = old;
        }
    }
    // Patterns : ceux du fichier remplacent tous ceux du groupe
    seq::GroupPatterns gp;
    gp.current = std::clamp (doc["current"].toInt (0), 0, seq::kPatternSlots - 1);
    gp.off = sequencer.groupOff (g);
    for (const auto& pv : doc["patterns"].toArray())
    {
        const QJsonObject pd = pv.toObject();
        const int idx = pd["index"].toInt (-1);
        if (idx < 0 || idx >= seq::kPatternSlots)
            continue;
        seq::Pattern pat;
        pat.length = std::clamp (pd["length"].toInt (16), 1, seq::kMaxRows);
        pat.meter = seq::meterNamed (pd["signature"].toString().toStdString());
        for (const auto& cv : pd["cells"].toArray())
        {
            int row = 0, track = 0;
            seq::Cell c;
            if (Project::cellFromJson (cv.toArray(), row, track, c))
                pat.rows[(size_t) row][(size_t) track] = c;
        }
        gp.patterns.push_back ({ idx, pat });
        if (! pd["name"].toString().isEmpty())
            gp.names.push_back ({ idx, pd["name"].toString().toStdString() });
    }
    sequencer.setGroupPatterns (g, gp);
    state.groupVolume[(size_t) g] = std::clamp (doc["volume"].toInt (100), 0, 127);
    state.groupLabel[(size_t) g] = doc["name"].toString().trimmed().left (kGroupLabelMax);
    if (doc["app_pads"].isObject())                  // RC4b2c
        state.groupPads[(size_t) g] = Project::padsFromJson (doc["app_pads"].toObject());
    state.groupPads[(size_t) g].roles = doc["drum_roles"].toBool (true);   // Drums 1a
    state.groupPads[(size_t) g].pc = Project::pcChordsFromJson (doc["pc_chords"].toObject());   // C3
    state.groupPads[(size_t) g].roleNames = Project::roleNamesFromJson (doc["drum_role_names"]);   // Drums 2c1
    loadGroupKey();
    syncSamples();
    patternsChanged();
    refreshMuteSolo();
    if (missing)
        QMessageBox::warning (this, tr ("Import Group"), tr ("%1 sample(s) not found: those pads stay without sample.").arg (missing));
    toast (QString ("GROUP %1 imported").arg (groupName (g)));
}

// Editeur de sample (Edit Sound) ouvert : le curseur de lecture suit les frappes de son son
void MainWindow::loopDialogPad (int pad, bool down)
{
    auto* d = qobject_cast<LoopDialog*> (openLoopDialog);
    if (! d || d->groupIndex() != state.group)
        return;
    if (padKeyboard ? state.sound == d->soundIndex() : pad == d->soundIndex())
        d->notePlayed (-1, down);
}

// --- Instruments SFZ / Decent Sampler ------------------------------------------------------
void MainWindow::importInstrumentDialog()
{
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName (this, tr ("Import Instrument"), sampleStartDir ("instrumentDir"),
                                                       tr ("Instruments (*.sfz *.dspreset *.sf2 *.sf3)"));
    if (path.isEmpty())
        return;
    settings.setValue ("instrumentDir", QFileInfo (path).absolutePath());
    sessionSampleDir = QFileInfo (path).absolutePath();   // lot 2b
    importInstrument (path, state.sound);
}

QString MainWindow::choosePreset (const QString& path)
{
    // SoundFont : souvent plusieurs instruments (General MIDI : plus de 128) ; on en choisit un
    const auto presets = fzinst::listPresets (path.toStdString());
    if (presets.empty())
        return path;                                  // illisible : l'erreur viendra ensuite
    if (presets.size() == 1)
        return path + QString ("#preset=%1:%2").arg (presets[0].bank).arg (presets[0].program);
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Choose an instrument in %1").arg (QFileInfo (path).fileName()));
    dialog.resize (460, 520);
    auto* col = new QVBoxLayout (&dialog);
    auto* search = new QLineEdit;
    search->setPlaceholderText (tr ("Search (name, or number)"));
    search->setClearButtonEnabled (true);
    auto* list = new QListWidget;
    for (const auto& p : presets)
    {
        const QString bank = p.bank == 128 ? tr ("Drums  ") : p.bank > 0 ? tr ("Bank %1  ").arg (p.bank) : QString();
        auto* item = new QListWidgetItem (QString ("%1%2   %3").arg (bank).arg (p.program + 1, 3, 10, QChar ('0'))
                                             .arg (QString::fromStdString (p.name)));   // numero 1-128 (comme en General MIDI)
        item->setData (Qt::UserRole, QString ("%1:%2").arg (p.bank).arg (p.program));
        list->addItem (item);
    }
    list->setCurrentRow (0);
    connect (search, &QLineEdit::textChanged, &dialog, [list] (const QString& t)
    {
        for (int i = 0; i < list->count(); ++i)
            list->item (i)->setHidden (! t.isEmpty() && ! list->item (i)->text().contains (t, Qt::CaseInsensitive));
    });
    auto* hint = new QLabel (tr ("%1 instruments in this SoundFont. Bank 128 = drum kits.").arg (presets.size()));
    hint->setObjectName ("hint");
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    col->addWidget (search);
    col->addWidget (list, 1);
    col->addWidget (hint);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted || ! list->currentItem())
        return {};
    return path + "#preset=" + list->currentItem()->data (Qt::UserRole).toString();
}

void MainWindow::importInstrument (const QString& chosen, int pad)
{
    QString path = chosen;
    const QString lowerPath = path.section ('#', 0, 0).toLower();
    if ((lowerPath.endsWith (".sf2") || lowerPath.endsWith (".sf3")) && ! path.contains ("#preset="))
    {
        path = choosePreset (path);
        if (path.isEmpty())
            return;
    }
    const fzinst::Instrument inst = fzinst::load (path.toStdString());
    const QString name = path.contains ("#preset=") ? QString::fromStdString (inst.name) : QFileInfo (path.section ('#', 0, 0)).completeBaseName();
    if (inst.empty())
    {
        QMessageBox::warning (this, tr ("Import Instrument"), tr ("%1: %2").arg (QFileInfo (path.section ('#', 0, 0)).fileName(), QString::fromStdString (inst.error)));
        return;
    }
    const std::vector<int> keys = inst.keys();
    std::set<std::pair<int, int>> layers;
    int rr = 1;
    for (const auto& z : inst.zones)
    {
        layers.insert ({ z.lovel, z.hivel });
        rr = std::max (rr, z.rrLen);
    }
    const int g = state.group;

    // Choix a chaque import : un son melodique, ou un kit (une note par pad)
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Import Instrument"));
    auto* col = new QVBoxLayout (&dialog);
    auto* title = new QLabel (QString ("<b>%1</b>").arg (name.toHtmlEscaped()));
    col->addWidget (title);
    auto* info = new QLabel (tr ("%1 samples, notes %2 to %3, %4 velocity layer(s)%5")
                                 .arg (inst.zones.size()).arg (session::noteName (keys.front()), session::noteName (keys.back()))
                                 .arg (layers.size()).arg (rr > 1 ? tr (", %1 alternating takes (round robin)").arg (rr) : QString()));
    info->setObjectName ("hint");
    col->addWidget (info);
    col->addSpacing (8);
    auto* melodic = new QRadioButton (tr ("One sound: pad %1 of group %2, played with the keyboard (all notes)").arg (pad).arg (groupName (g)));
    auto* kit = new QRadioButton (tr ("Drum kit: one note per pad, on the 16 pads of group %1").arg (groupName (g)));
    (inst.looksLikeKit() ? kit : melodic)->setChecked (true);
    col->addWidget (melodic);
    col->addWidget (kit);
    auto* firstRow = new QHBoxLayout;
    auto* firstLabel = new QLabel (tr ("First note (pad 1)"));
    auto* first = new QSpinBox;
    first->setRange (0, 112);
    const bool has36 = std::find (keys.begin(), keys.end(), 36) != keys.end();
    first->setValue (has36 ? 36 : keys.front());
    auto showFirst = [first] { first->setSuffix (QString ("  (%1)").arg (session::noteName (first->value()))); };
    showFirst();
    connect (first, &QSpinBox::valueChanged, &dialog, showFirst);
    firstRow->addSpacing (24);
    firstRow->addWidget (firstLabel);
    firstRow->addWidget (first);
    firstRow->addStretch (1);
    col->addLayout (firstRow);
    auto enableFirst = [kit, first, firstLabel] { first->setEnabled (kit->isChecked()); firstLabel->setEnabled (kit->isChecked()); };
    enableFirst();
    connect (kit, &QRadioButton::toggled, &dialog, enableFirst);
    auto* warn = new QLabel (tr ("The samples stay in the instrument folder (they are not copied with the project)."));
    warn->setObjectName ("hint");
    warn->setWordWrap (true);
    col->addSpacing (6);
    col->addWidget (warn);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    placeInstrument (path, inst, name, pad, kit->isChecked(), first->value());
}

// RC6a : sortie de importInstrument (meme effet) ; aussi pour LOAD / Shift + LOAD du BROWSER de la Maschine
void MainWindow::placeInstrument (const QString& path, const fzinst::Instrument& inst, const QString& name, int pad, bool asKit, int firstNote)
{
    const int g = state.group;
    const std::vector<int> keys = inst.keys();
    const int releaseMs = inst.release > 0 ? std::clamp ((int) std::lround (inst.release * 1000), 20, 5000) : 300;
    if (! asKit)
    {
        rememberSounds ({ { g, pad } }, {}, tr ("Import instrument"));
        const size_t i = (size_t) session::State::index (g, pad);
        state.playMode[i] = session::State::Gate;     // la note tient tant que la touche est enfoncee
        state.releaseMs[i] = releaseMs;
        setPadSample (g, pad, path, false);
        selectSound (pad);
        toast ("INSTRUMENT " + name.toUpper() + ": PLAY IT WITH THE KEYBOARD");
        return;
    }
    std::vector<std::pair<int, int>> pads;
    for (int p = 1; p <= 16; ++p)
        pads.push_back ({ g, p });
    rememberSounds (pads, {}, tr ("Import drum kit"));
    int placed = 0;
    for (int p = 1; p <= 16; ++p)
    {
        const int key = firstNote + p - 1;
        if (std::find (keys.begin(), keys.end(), key) == keys.end())
            continue;                                 // pas de sample sur cette note : pad laisse tel quel
        const size_t i = (size_t) session::State::index (g, p);
        state.playMode[i] = session::State::OneShot;
        state.samples[i] = path + QString ("#key=%1").arg (key);
        ++placed;
    }
    syncSamples();
    refreshAll();
    toast (QString ("KIT %1: %2 PADS").arg (name.toUpper()).arg (placed));
}

// --- Plugins VST3 / AU (V5a) ------------------------------------------------------------------
void MainWindow::scanPlugins (std::function<void (const QString&)> progress, std::function<void (const QString&)> done)
{
    // Le moteur cherche les plugins dans un processus a part. S'il plante sur un plugin, on
    // relance : ce plugin est saute (fichier .dead), jusqu'a 8 fois.
    const QString program = EngineLink::findEngine();
    if (program.isEmpty())
    {
        done (tr ("The audio engine was not found in the app: build DAW Pulses again "
                  "(cmake --build apps/daw-pulses/build)"));
        return;
    }
    QDir().mkpath (QFileInfo (plugins::listFile()).absolutePath());
    auto attempts = std::make_shared<int> (0);
    auto run = std::make_shared<std::function<void()>>();
    *run = [this, program, progress, done, attempts, run]
    {
        auto* p = new QProcess (this);
        auto finished = std::make_shared<bool> (false);
        connect (p, &QProcess::readyReadStandardOutput, this, [p, progress, finished]
        {
            for (const QString& line : QString::fromUtf8 (p->readAllStandardOutput()).split ('\n', Qt::SkipEmptyParts))
                if (line.startsWith ("SCAN "))
                    progress (tr ("Checking %1").arg (QFileInfo (line.mid (5).trimmed()).fileName()));
                else if (line.startsWith ("DONE"))
                    *finished = true;
        });
        connect (p, &QProcess::errorOccurred, this, [p, done] (QProcess::ProcessError e)
        {
            if (e == QProcess::FailedToStart)
            {
                p->deleteLater();
                done (tr ("The sound engine could not be started for the search."));
            }
        });
        connect (p, &QProcess::finished, this, [p, progress, done, attempts, run, finished] (int code, QProcess::ExitStatus status)
        {
            p->deleteLater();
            if (*finished)
            {
                done ({});
                return;
            }
            if ((status == QProcess::CrashExit || code != 0) && ++*attempts < 8)
            {
                progress (tr ("A plugin crashed during the check: it is skipped, the search goes on..."));
                (*run)();
                return;
            }
            done (tr ("The search stopped before the end (code %1). Is the sound engine up to date?").arg (code));
        });
        // Formats coches et dossiers en plus (Settings > Plugins)
        QStringList formats;
        for (const QString& f : { QString ("VST3"), QString ("AudioUnit") })
            if (plugins::formatOn (f))
                formats << f;
        p->start (program, { "--scan-plugins", plugins::listFile(), "--plugin-formats", formats.join (','),
                             "--plugin-paths", plugins::extraPaths().join (';') });
    };
    (*run)();
}

void MainWindow::loadPluginDialog (int pad)
{
    const QList<plugins::Info> found = plugins::instruments();   // SY1 : les synthes maison d'abord, puis ceux coches dans le Manager
    const bool onlyOurs = std::all_of (found.begin(), found.end(), [] (const plugins::Info& p) { return p.builtIn(); });
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Instrument plugin for pad %1 of group %2").arg (pad).arg (groupName (state.group)));
    dialog.resize (480, 480);
    auto* col = new QVBoxLayout (&dialog);
    auto* search = new QLineEdit;
    search->setPlaceholderText (tr ("Search"));
    search->setClearButtonEnabled (true);
    auto* list = new QListWidget;
    for (int k = 0; k < found.size(); ++k)
    {
        auto* item = new QListWidgetItem (found[k].builtIn() ? tr ("%1   (built in)").arg (found[k].name)
                                                            : QString ("%1   (%2, %3)").arg (found[k].name, found[k].maker, found[k].format));
        item->setData (Qt::UserRole, k);
        list->addItem (item);
    }
    list->setCurrentRow (0);
    connect (search, &QLineEdit::textChanged, &dialog, [list] (const QString& t)
    {
        for (int i = 0; i < list->count(); ++i)
            list->item (i)->setHidden (! t.isEmpty() && ! list->item (i)->text().contains (t, Qt::CaseInsensitive));
        for (int i = 0; i < list->count() && (! list->currentItem() || list->currentItem()->isHidden()); ++i)   // OK prend ce qui se voit
            if (! list->item (i)->isHidden())
                list->setCurrentRow (i);
    });
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    col->addWidget (search);
    col->addWidget (list, 1);
    if (onlyOurs)                                    // aucun plugin connu, ou aucun coche
    {
        auto* more = new QPushButton (tr ("No other instrument plugin known. Open Settings > Plugins..."));
        more->setObjectName ("morePlugins");
        more->setAutoDefault (false);
        connect (more, &QPushButton::clicked, &dialog, [this, &dialog] { dialog.reject(); QTimer::singleShot (0, this, [this] { openSettings (5); }); });
        col->addWidget (more);
    }
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted || ! list->currentItem() || list->currentItem()->isHidden())
        return;
    const plugins::Info& chosen = found[list->currentItem()->data (Qt::UserRole).toInt()];
    const QString file = plugins::newSound (chosen);
    if (file.isEmpty())
        return;
    const int g = state.group;
    rememberSounds ({ { g, pad } }, {}, tr ("Load plugin"));
    state.playMode[(size_t) session::State::index (g, pad)] = session::State::Gate;   // la note tient
    pendingPluginWindow = g * 16 + pad - 1;
    setPadSample (g, pad, file, false);
    selectSound (pad);
    toast ("PLUGIN " + chosen.name.toUpper() + ": PLAY IT WITH THE KEYBOARD");
}

bool MainWindow::savePluginStates (const QString& projectFolder)
{
    // Chaque son plugin : son etat actuel dans NOM.fuzzy/plugins/A-05.fzplugin (le moteur l'ecrit)
    unsavedPlugins.clear();                          // RC4b2
    QHash<int, QString> before;                      // P3e : les copies automatiques ne servent plus
    for (int key : pluginKeys())
        before.insert (key, pluginPathAt (key));
    savedPluginKeys.clear();
    const auto done = qScopeGuard ([&] { copiesAfterSave (before); });
    const bool fxOk = saveFxStates (projectFolder);  // effets en insert (V5b) : FX-A-1.fzplugin...
    QHash<QString, int> waiting;                     // fichier -> son
    // RC4b3 : comme les effets : lire d'abord, puis questionner le moteur pour les plugins ouverts seulement
    QHash<QString, PluginFile> files;
    QList<int> closed;
    const auto targetOf = [&] (int i) { return projectFolder + QString ("/plugins/%1-%2.fzplugin").arg (groupName (i / 16)).arg (i % 16 + 1, 2, 10, QChar ('0')); };
    for (int i = 0; i < kGroups * 16; ++i)
        if (plugins::isPluginSound (state.samples[(size_t) i]))
            files.insert (targetOf (i), readPluginFile (state.samples[(size_t) i], targetOf (i)));
    const auto keep = [&] (int i)
    {
        const QString target = targetOf (i), path = writePluginFile (files.value (target), target);
        const bool sent = sentSamples[(size_t) i] == sampleKey (i / 16, i % 16 + 1, state.samples[(size_t) i]);
        state.samples[(size_t) i] = path;
        if (sent)
            sentSamples[(size_t) i] = sampleKey (i / 16, i % 16 + 1, path);   // rien a recharger
    };
    for (int g = 0; g < kGroups; ++g)
        for (int p = 1; p <= 16; ++p)
        {
            const size_t i = (size_t) session::State::index (g, p);
            if (! plugins::isPluginSound (state.samples[i]))
                continue;
            if (! engine->running() || pluginOff (state.samples[i]) || pluginErrors.contains ((int) i))
            {
                closed << (int) i;                   // pas ouvert dans le moteur
                continue;
            }
            const QString target = targetOf ((int) i);
            QDir().mkpath (projectFolder + "/plugins");
            waiting.insert (target, (int) i);
            engine->savePlugin (g, p, target);
        }
    const auto place = [] (int i) { return tr ("Group %1, pad %2").arg (groupName (i / 16)).arg (i % 16 + 1, 2, 10, QChar ('0')); };
    int failed = 0;
    for (int i : std::as_const (closed))
    {
        if (engine->running())
        {
            ++failed;
            addUnsaved (state.samples[(size_t) i], place (i), pluginErrors.value (i), true);
        }
        keep (i);
    }
    if (waiting.isEmpty())
    {
        showUnsavedPlugins();
        return fxOk && failed == 0;
    }
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto conn = connect (engine, &EngineLink::pluginSaved, &loop, [&] (int, int, const QString& file, bool ok)
    {
        if (! waiting.contains (file))
            return;
        const int i = waiting.take (file);
        if (ok)
        {
            keepOldFormat (files.value (file), file);
            plugins::forgetName (file);
            plugins::setSyncOn (file, files.value (file).sync);   // P2
            savedPluginKeys.insert (i);              // P3e
            state.samples[(size_t) i] = file;        // le son pointe sur le fichier du projet
            sentSamples[(size_t) i] = sampleKey ((int) i / 16, (int) i % 16 + 1, file);   // deja charge
        }
        else
        {
            ++failed;
            addUnsaved (state.samples[(size_t) i], place (i), pluginErrors.value (i), true);
            keep (i);
        }
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (5000);
    loop.exec();
    disconnect (conn);
    for (int i : std::as_const (waiting))
    {
        addUnsaved (state.samples[(size_t) i], place (i), pluginErrors.value (i), false);
        keep (i);
    }
    showUnsavedPlugins();                            // instruments et effets, dans une seule fenetre
    return fxOk && failed == 0 && waiting.isEmpty();
}

// --- Le moteur a plante (le plus souvent un plugin) : on le relance avec le projet ----------
void MainWindow::restartAfterCrash()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (! lastWindowPlugin.isEmpty() && now - lastWindowMs < 15000)   // plantage juste apres l'ouverture d'une fenetre
    {
        QStringList bad = QSettings().value ("plugins/badWindows").toStringList();
        if (! bad.contains (lastWindowPlugin))
            bad << lastWindowPlugin;
        QSettings().setValue ("plugins/badWindows", bad);
        if (! lastWindowKey.isEmpty())               // et decoche (Settings > Plugins > Manager)
        {
            QStringList off = plugins::disabled();
            if (! off.contains (lastWindowKey))
                plugins::setDisabled (off << lastWindowKey);
        }
        statusBar()->showMessage (tr ("The window of %1 crashed the audio engine: it is now marked.").arg (lastWindowPlugin), 8000);
        lastWindowPlugin.clear();
    }
    engineCrashes.append (now);
    while (! engineCrashes.isEmpty() && now - engineCrashes.first() > 60000)
        engineCrashes.removeFirst();                 // les plantages de la derniere minute
    // RC5e3 : le moteur note le plugin qu'il ouvre : en cours (sur), ou ouvert il y a moins de 5 s (probable)
    plugins::LoadSuspect suspect;
    if (QFile note (plugins::loadingNoteFile()); note.open (QIODevice::ReadOnly))
        suspect = plugins::loadSuspect (QString::fromUtf8 (note.readAll()), now);
    const bool known = suspect.slot >= 0;
    QString crashToast = "AUDIO ENGINE CRASHED: RESTARTING", crashText;   // crashText : barre d'etat, apres le toast
    if (known)
    {
        QString path = enginePath (suspect.slot);
        if (path.isEmpty())
            path = suspect.file;
        const QString name = suspect.name.isEmpty() ? plugins::nameOf (path) : suspect.name;
        const QString where = enginePlace (suspect.slot);
        plugins::markLoadCrash (name);               // ⚠ dans Settings > Plugins > Manager
        crashToast = "ENGINE CRASHED: " + name.toUpper().left (28);
        if (++loadCrashCount[path] >= 2 && ! setAsidePlugins.contains (path))
        {
            setAsidePlugins.insert (path);           // lui seul : les autres plugins rejouent
            crashToast = name.toUpper().left (28) + " SET ASIDE";
            crashText = tr ("%1 (%2) crashed the audio engine twice while loading: it is set aside "
                            "(its pad stays in the project, silent, with its settings). Open the project again to try it.").arg (name, where);
        }
        else
            crashText = (suspect.sure ? tr ("%1 (%2) crashed the audio engine while loading.")
                                      : tr ("%1 (%2) probably crashed the audio engine: it had just loaded.")).arg (name, where);
    }
    bool anyPlugin = false;
    for (const QString& s : state.samples)
        anyPlugin |= plugins::isPluginSound (s);
    for (const auto& c : state.fxPath)               // effets en insert (V5b) : des plugins aussi
        for (const QString& f : c)
            anyPlugin |= ! f.isEmpty();
    // 3b (22/12) : coupable inconnu et rapports de macOS disponibles : on attend le rapport (jusqu'a 30 s) au lieu
    // de couper tous les plugins ; sans rapport (ou sans plugin dedans), crashReportMissing() applique la regle d'avant
    const bool waitReport = ! known && ! crashreport::folder().isEmpty() && anyPlugin;
    if (waitReport)
    {
        crashWatchFrom = QDateTime::fromMSecsSinceEpoch (now - 2000);
        watchCrashReport();
    }
    if (! known && ! waitReport && engineCrashes.size() >= 2 && anyPlugin && ! pluginsSuspended)   // RC5e3 : coupable inconnu seulement
    {
        // Deux plantages en une minute : un plugin est sans doute en cause. Relance sans eux.
        pluginsSuspended = true;
        QMessageBox::warning (this, tr ("Audio engine"),
                              tr ("The audio engine crashed twice in a minute, probably because of a plugin.\n\n"
                                  "It restarts now WITHOUT the plugins (their pads stay in the project, silent). "
                                  "Remove or replace the plugin that causes the problem, then reopen the project "
                                  "to hear the plugins again."));
    }
    else if (engineCrashes.size() >= 4)
    {
        QMessageBox::critical (this, tr ("Audio engine"),
                               tr ("The audio engine keeps crashing: it is not restarted. Save your project, then restart DAW Pulses."));
        return;
    }
    toast (crashToast);                              // 2 s sur la Maschine
    if (! crashText.isEmpty())
        statusBar()->showMessage (crashText, 20000);  // puis la phrase complete, 20 s
    QTimer::singleShot (1000, this, [this]
    {
        if (! engine->start (QSettings().value ("output").toString()))
            setEngineText (engine->error());
        // Les samples, plugins, boucles et le MIDI sont renvoyes quand il repond (stateChanged)
    });
}

// 3b (22/12) : rapport de plantage de macOS -------------------------------------------------------------------
void MainWindow::watchCrashReport()
{
    if (crashWatch == nullptr)
    {
        crashWatch = new QTimer (this);
        crashWatch->setInterval (1000);
        connect (crashWatch, &QTimer::timeout, this, [this]
        {
            if (checkCrashReport())
                crashWatch->stop();
            else if (++crashWatchTries >= 30)
            {
                crashWatch->stop();
                crashReportMissing();
            }
        });
    }
    crashWatchTries = 0;
    crashWatch->start();
}

bool MainWindow::checkCrashReport()
{
    const QString file = crashreport::findReport (crashreport::folder(), crashWatchFrom, seenCrashReports);
    if (file.isEmpty())
        return false;
    QFile f (file);
    if (! f.open (QIODevice::ReadOnly))
        return false;
    const crashreport::Result r = crashreport::parse (f.readAll());
    if (! r.parsed)
        return false;                                // pas encore entierement ecrit : on relit a la seconde suivante
    seenCrashReports << file;
    handleCrashReport (r);
    return true;
}

QList<int> MainWindow::pluginSlots (const QString& pluginName) const
{
    QList<int> out;
    auto same = [&pluginName] (const QString& path)
    {
        return plugins::isPluginSound (path) && plugins::nameOf (path).compare (pluginName, Qt::CaseInsensitive) == 0;
    };
    for (int i = 0; i < kGroups * 16; ++i)
        if (same (state.samples[(size_t) i]))
            out << i;
    for (int c = 0; c < session::State::kFxChains; ++c)
        for (int k = 0; k < session::State::kFxSlots; ++k)
            if (same (state.fxPath[(size_t) c][(size_t) k]))
                out << 256 + c * session::State::kFxSlots + k;
    return out;
}

void MainWindow::handleCrashReport (const crashreport::Result& r)
{
    if (r.plugin.isEmpty())
    {
        statusBar()->showMessage (r.inEngine ? tr ("The audio engine crashed by itself (not in a plugin).")
                                             : tr ("The audio engine crashed in %1 (no plugin named in the macOS report).")
                                                   .arg (r.library.isEmpty() ? tr ("an unknown place") : r.library), 20000);
        if (! r.inEngine)                            // le moteur lui-meme : couper les plugins ne servirait a rien
            crashReportMissing();
        return;
    }
    const QList<int> used = pluginSlots (r.plugin);
    QStringList places;
    for (int s : used)
        places << enginePlace (s);
    const QString where = places.isEmpty() ? tr ("not in this project") : places.join (", ");
    plugins::markPlayCrash (r.plugin);               // ⚠ dans Settings > Plugins > Manager (nombre, date)
    const int n = ++playCrashCount[r.plugin];
    if (n >= 2 && ! used.isEmpty())                 // choix 1b : au 2e plantage de la seance, lui seul de cote
    {
        for (int s : used)
            setAsidePlugins.insert (enginePath (s));
        toast (r.plugin.toUpper().left (28) + " SET ASIDE");
        statusBar()->showMessage (tr ("%1 (%2) crashed the audio engine twice: it is set aside (its pad stays in the project, "
                                      "silent, with its settings). Open the project again to try it.").arg (r.plugin, where), 20000);
        syncSamples();                               // le moteur le retire (son muet, reglages gardes)
        syncFx();
        return;
    }
    toast ("ENGINE CRASHED: " + r.plugin.toUpper().left (28));
    statusBar()->showMessage (tr ("%1 (%2) crashed the audio engine (macOS report). If it happens again, it is set aside.")
                                  .arg (r.plugin, where), 20000);
}

void MainWindow::crashReportMissing()
{
    // Regle d'avant la 3b : 2 plantages en une minute, coupable inconnu : tous les plugins coupes
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int recent = 0;
    for (qint64 t : engineCrashes)
        recent += now - t <= 60000 + 31000 ? 1 : 0;  // (la minute du plantage, plus l'attente du rapport)
    if (recent < 2 || pluginsSuspended)
        return;
    pluginsSuspended = true;
    syncSamples();
    syncFx();
    QMessageBox::warning (this, tr ("Audio engine"),
                          tr ("The audio engine crashed twice in a minute, probably because of a plugin.\n\n"
                              "The plugins are now OFF (their pads stay in the project, silent). "
                              "Remove or replace the plugin that causes the problem, then reopen the project "
                              "to hear the plugins again."));
}

// RC5e3 : emplacements du moteur (PluginRack) : son = groupe x 16 + pad - 1 ; effet = 256 + chaine x 4 + effet
QString MainWindow::enginePath (int slot) const
{
    using session::State;
    if (slot >= 0 && slot < kGroups * 16)
        return state.samples[(size_t) slot];
    const int fx = slot - 256, c = fx / State::kFxSlots, k = fx % State::kFxSlots;
    if (fx >= 0 && c < State::kFxChains)
        return state.fxPath[(size_t) c][(size_t) k];
    return {};
}

QString MainWindow::enginePlace (int slot) const
{
    using session::State;
    if (slot >= 0 && slot < kGroups * 16)
        return QString ("%1 %2").arg (groupName (slot / 16)).arg (slot % 16 + 1, 2, 10, QChar ('0'));
    const int fx = slot - 256;
    if (fx >= 0 && fx / State::kFxSlots < State::kFxChains)
        return fxPlace (fx / State::kFxSlots, fx % State::kFxSlots);
    return tr ("unknown place");
}

bool MainWindow::pluginOff (const QString& path) const
{
    return pluginsSuspended || (! path.isEmpty() && setAsidePlugins.contains (path));
}

void MainWindow::openPluginWindow (int g, int pad, bool askIfRisky)
{
    const QString path = state.samples[(size_t) session::State::index (g, pad)];
    if (! plugins::isPluginSound (path))
        return;
    if (const int slot = session::State::index (g, pad); crashedPlugins.contains (slot))   // P3b : d'abord le relancer
    {
        restartPlugin (slot);
        pendingPluginWindow = slot;
        return;
    }
    const QString name = plugins::nameOf (path);
    if (QSettings().value ("plugins/badWindows").toStringList().contains (name))
    {
        if (! askIfRisky)                            // ouverture automatique (chargement) : non
        {
            statusBar()->showMessage (tr ("%1: its window crashed the engine before, it is not opened automatically.").arg (name), 6000);
            return;
        }
        QMessageBox box (QMessageBox::Warning, tr ("Plugin window"),
                         tr ("The window of %1 made the audio engine crash before (the sound stops, then comes back).\n\n"
                             "Open it anyway?").arg (name), QMessageBox::NoButton, this);
        auto* open = box.addButton (tr ("Open anyway"), QMessageBox::AcceptRole);
        auto* forget = box.addButton (tr ("Open and forget the warning"), QMessageBox::ResetRole);
        box.addButton (QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == forget)
        {
            QStringList bad = QSettings().value ("plugins/badWindows").toStringList();
            bad.removeAll (name);
            QSettings().setValue ("plugins/badWindows", bad);
            sendWindowRules();                       // W1
        }
        else if (box.clickedButton() != open)
            return;
    }
    lastWindowPlugin = name;
    lastWindowKey = plugins::keyOf (path);
    lastWindowMs = QDateTime::currentMSecsSinceEpoch();
    // V6a3 : le moteur est un programme separe ; en vrai plein ecran macOS lui donne son propre bureau,
    // sa fenetre ne peut donc pas passer devant. On le dit, au lieu de laisser croire a une panne.
    if (isFullScreen())
        statusBar()->showMessage (tr ("%1: in fullscreen its window stays behind — use a maximized window instead "
                                      "(double-click the title bar).").arg (name), 8000);
    engine->editPlugin (g, pad);
}

// V6q : le pad d'arrivee joue sa propre note par defaut (pads 1-4 : C4 ; 5-16 : la gamme depuis C3).
// Un sample (ou un pad de kit) est charge a la hauteur de son pad : il la garde tout seul. Un synthe,
// un instrument joue en notes ou un plugin joue la note telle quelle : on corrige son Pitch.
MainWindow::SoundCopy MainWindow::retuned (SoundCopy s, int fromPad, int toPad) const
{
    if (fromPad == toPad)
        return s;
    const bool sample = ! s.sample.isEmpty() && ! plugins::isPluginSound (s.sample)
                        && (! session::isInstrumentPath (s.sample) || s.sample.contains ("#key="));
    if (! sample)
        s.pitch = std::clamp (s.pitch - noteShift (fromPad, toPad), 64 - 24, 64 + 24);
    return s;
}
