// Fuzzy John DAW Pulses — reglage de la lecture d'un son : One-shot, Gate ou Loop,
// avec la forme d'onde du sample et les points de debut / fin de la boucle a la souris.
// Les changements s'entendent tout de suite (bouton « Hold to preview ») ; Cancel revient
// aux reglages d'avant.
// ED1 (28/12) : « Edit Sound » : aussi Normalize, Fade In et Fade Out. Le moteur fait un WAV d'essai a partir du fichier d'origine
// (jamais touche), pose sur le pad : on l'entend tout de suite. OK : mw_sound_edit.cpp le range dans le projet. Licence : GPLv3.
#pragma once
#include "engine_link.h"
#include "session.h"

#include <QColor>
#include <QDialog>
#include <QElapsedTimer>
#include <QList>

#include <functional>

class QLabel;
class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class QSpinBox;
class QTimer;
class QButtonGroup;

// Forme d'onde avec la zone de boucle (deux poignees : debut et fin)
class WaveView : public QWidget
{
    Q_OBJECT
public:
    explicit WaveView (QWidget* parent = nullptr);
    void setPeaks (const QList<float>& p, double seconds);
    void setLoop (float start, float end, bool active);
    void setPlayhead (float f) { playhead = f; update(); }   // curseur de lecture (< 0 : cache)
    void setColor (const QColor& c) { color = c; update(); }
    void setFades (float in, float out, bool on);    // ED1 : fractions du fichier ; on : les poignees se tirent
    void setMovable (bool on) { movable = on; update(); }   // ED3 : un bloc se coupe sur la timeline, pas ici
    QSize sizeHint() const override { return { 640, 180 }; }

signals:
    void loopChanged (float start, float end);
    void fadesChanged (float in, float out);         // ED1

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;

private:
    double xOf (float f) const;
    float fractionAt (double x) const;
    QList<float> peaks;
    double seconds = 0;
    float start = 0, end = 1;
    bool active = true;                              // mode Loop : zone en couleur
    float playhead = -1;
    QRectF fadeBox() const;                          // la zone, sous les triangles de Start et End
    int fadeAt (const QPointF& p) const;             // 3 = ouverture, 4 = fermeture, 0 = rien
    float fadeIn = 0, fadeOut = 0;
    bool fades = false;
    bool movable = true;
    int dragging = 0;                                // 1 = debut, 2 = fin, 3 et 4 = fondus
    QColor color { 230, 60, 60 };
};

class LoopDialog : public QDialog
{
    Q_OBJECT
public:
    LoopDialog (EngineLink& engine, session::State& state, int group, int sound,
                const QString& title, const QColor& color, QWidget* parent = nullptr);
    // ED3 (28/12, choix 1a 2a) : la meme fenetre pour un bloc audio (Multi Audio, Songs) : Normalize, Stretch, Tune sur la partie
    // visible. Le bloc garde sa place, sa coupe et ses fondus ; l'essai est charge a cote, le bloc ne change qu'apres OK
    struct ClipTarget
    {
        session::Clip clip;
        int others = 0;                              // autres blocs qui jouent le meme fichier
        int spare = -1;                              // emplacement libre du moteur, pour l'essai (-1 : pas d'ecoute)
        std::function<bool (int slot, double in, double keep)> play;   // slot -1 : arreter. Faux : pas possible (lecture en cours)
    };
    LoopDialog (EngineLink& engine, session::State& state, const ClipTarget& target,
                const QString& title, const QColor& color, QWidget* parent = nullptr);
    bool allBlocks() const;                          // la case « Also the other blocks »

    int groupIndex() const { return group; }
    int soundIndex() const { return sound; }
    void notePlayed (int note, bool down);           // le son joue (apercu, pad, Maschine, pattern) : curseur
    void notePlayedFor (int ms);                     // note du pattern : duree connue

    // ED1 : ce qui a ete choisi, une fois la fenetre fermee par OK. file : le WAV d'essai, ou l'original (edit.neutral())
    bool soundChanged() const { return heardFile != openedFile && stillOurs(); }
    const session::SoundEdit& edit() const { return heard; }
    const QString& editedFile() const { return heardFile; }
    const QString& openedSample() const { return openedFile; }
    int modeBefore() const { return oldMode; }
    float startBefore() const { return oldStart; }
    float endBefore() const { return oldEnd; }
    bool needsProject() const;                       // OK ecrira un WAV dans le dossier du projet
    void setTempo (double bpm);                      // ED2 : le tempo du projet, avant d'ouvrir
    std::function<QString()> trialFile;              // un nom neuf pour chaque WAV d'essai
    std::function<bool()> beforeKeep;                // projet jamais enregistre : faux = la fenetre reste
    qint64 patience = 15000;                         // sans nouvelle du moteur (ms)

    void accept() override;                          // attend la fin du rendu en cours

protected:
    void reject() override;                          // Cancel : reglages d'avant
    void keyPressEvent (QKeyEvent*) override;        // Entree dans une case : valide le nombre, ne ferme pas la fenetre

private:
    LoopDialog (EngineLink& engine, session::State& state, int group, int sound, const ClipTarget* target,
                const QString& title, const QColor& color, QWidget* parent);
    // Un pad : dans l'etat ; un bloc : sa partie visible (fixe)
    float zoneStart() const { return isClip ? clipFrom : state.loopStart[slot].load(); }
    float zoneEnd() const { return isClip ? clipTo : state.loopEnd[slot].load(); }
    bool reversed() const { return ! isClip && state.soundReverse[slot]; }
    int mode() const { return isClip ? (int) session::State::OneShot : (int) state.playMode[slot]; }
    void gotPeaks (double secs, const QList<float>& p);
    const bool isClip;
    ClipTarget target;
    float clipFrom = 0, clipTo = 1;
    bool touched = false;                            // bloc : rien n'est refait tant qu'on n'a touche a rien
    QCheckBox* othersBox = nullptr;
    void apply();                                    // etat + moteur (s'entend tout de suite)
    void refreshText();

    EngineLink& engine;
    session::State& state;
    const int group, sound;
    const size_t slot;
    int oldMode;
    float oldStart, oldEnd;
    double seconds = 0;
    int previewNote = 60;
    WaveView* wave = nullptr;
    QLabel* info = nullptr;
    QButtonGroup* modes = nullptr;
    // curseur de lecture : calcule a partir du temps (le moteur ne renvoie pas sa position)
    class QTimer* playTimer = nullptr;
    qint64 startedMs = 0, releasedMs = -1, gateMs = 0;
    double ratio = 1;                                // vitesse de lecture (hauteur jouee)
    bool running = false;
    void tickPlayhead();

    // ED1
    session::SoundEdit wanted() const;               // les reglages a l'ecran, dans le sens du fichier
    bool stillOurs() const { return isClip || state.samples[slot] == openedFile; }   // un autre son pose depuis la Maschine : on n'y touche plus
    void editChanged();                              // rendu dans un instant (un seul pour tout un geste)
    void render();
    void put (const session::SoundEdit& e, const QString& file);   // ce que joue le pad
    void fitFades();                                 // jamais plus longs que la zone
    void showFades();
    void say (const QString& text, bool error);
    bool editable = false, ready = false, pending = false, closing = false;
    double fadeIn = 0, fadeOut = 0;                  // secondes, comme on les entend
    const QString openedFile;
    session::SoundEdit opened, heard, asked;
    QString heardFile;
    int renderId = 0;
    QElapsedTimer news;
    QTimer* soon = nullptr;
    QCheckBox* normalize = nullptr;
    QSpinBox* fadeBoxes[2] { nullptr, nullptr };
    QPushButton* original = nullptr;
    QLabel* editInfo = nullptr;
    // ED2 : Stretch (2a : on donne les mesures, ou le tempo, du son entre Start et End) et Tune
    double source = 0;                               // duree du fichier d'origine sur ce pad ; seconds : celle du son qu'on entend
    double projectBpm = 120, bars = 0, bpm = 0;      // byBars : bars commande, bpm suit Start et End ; sinon l'inverse
    bool byBars = true, guess = true;                // guess : rien de regle encore, le nombre de mesures est une proposition
    double longest() const;                          // ce qu'un pad lit au plus, dans son mode
    double zoneSource() const;                       // Start -> End, dans l'original
    double soundBpm() const;
    double outSeconds() const;                       // duree du son avec les reglages a l'ecran
    void firstBars();                                // mesures proposees : 1/4, 1/2, 1, 2, 4... au plus pres du tempo voulu
    void showTempo();
    QCheckBox* stretch = nullptr;
    QDoubleSpinBox* barsBox = nullptr;
    QDoubleSpinBox* bpmBox = nullptr;
    QDoubleSpinBox* newBpmBox = nullptr;
    QDoubleSpinBox* tuneBox = nullptr;
    QPushButton* projectTempo = nullptr;
};
