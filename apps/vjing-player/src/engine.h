// Fuzzy VJing Player — le moteur de l'image : deux couches, le crossfader, la sortie. Il a son propre fil et sa propre horloge :
// un menu ouvert ou une fenetre lente ne fige pas la sortie. Il ne connait aucun bouton (Qt Gui seulement, pas Widgets). Licence : GPLv3.
#pragma once
#include "beat.h"
#include "player.h"
#include "shape.h"
#include "tempo_link.h"
#include "title.h"

#include <QImage>
#include <QObject>
#include <functional>

class QOffscreenSurface;
class QWindow;

class Engine : public QObject
{
    Q_OBJECT
public:
    enum Power { Share = 0, Standard = 1, Full = 2 };             // 720p a 30, 1080p a 30, 1080p a 60
    static QSize sizeOf (Power p) { return p == Share ? QSize (1280, 720) : QSize (1920, 1080); }
    static int rateOf (Power p) { return p == Full ? 60 : 30; }

    enum Effect { Color, Negative, Mono, Grain, Vhs, Kaleidoscope, Mirror, Split, Zoom, Echo, Pixels, Posterize, kEffects };      // noms : effect_names.h
    enum Blend { Mix, Add, Screen, Multiply, Difference, kBlends };
    struct EffectState { bool on = false; double amount = 0.5; bool beat = false; };

    explicit Engine (QObject* parent = nullptr);
    ~Engine() override;
    void start (Power p);
    void stop();

    void play (int layer, const video::ClipPtr& clip, bool loop, double speed, bool reverse = false);   // 0 = A, 1 = B ; part tout de suite
    void setClipOptions (const QString& path, bool loop, double speed, bool reverse);          // pour les couches qui le jouent
    void clear (int layer);                                        // plus de video sur cette couche ; une forme ou un texte y reste
    bool hasClip (int layer) const;
    void setFade (double x) { fade = x; }                          // 0 = A, 1 = B
    void setPanic (bool on) { panic = on; }
    void setShape (const std::optional<Shape>& s);                 // devant, ou sur une couche (Shape::on) ; rien : l'enleve
    void setEffect (int layer, Effect e, EffectState s);           // reste sur la couche quand le clip change
    void setBlend (Blend b) { blend = b; }
    void setTempo (double bpm);
    std::optional<double> tap();                                   // un temps tombe maintenant ; rend le tempo des le troisieme coup
    void setStrobe (bool on, int every) { strobeEvery = every; strobe = on; }      // un flash tous les « every » temps, sur toute la sortie
    double beats() const { const std::lock_guard g (lock); return clock.beats (beat::now()); }      // ou on en est, en temps
    double pulse() const { return pulseNow; }                      // 1 sur le temps, puis redescend
    // Le tempo recu (MIDI Clock). Mesure tout le temps, suivi seulement si on le demande. midiClock : de n'importe quel fil,
    // pour qu'une fenetre lente ne decale jamais les temps
    struct Followed { bool on = false, locked = false, placed = false; double bpm = 0; QString from; };
    void midiClock (const QString& device, int status, int position, double at);
    enum Source { Own, Midi, Net };                                // Net : Ableton Link
    void setSource (Source s);
    void setFollow (bool on) { setSource (on ? Midi : Own); }
    Followed followed() const;                                     // la source choisie
    Followed heardClock() const;                                   // l'horloge MIDI, suivie ou non
    void setTitle (const std::optional<Title>& t, bool fresh = false);      // devant la forme ; fresh : son defilement repart du debut
    void setPanicPicture (const QImage& image);                    // vide = noir
    void setPattern (bool on) { pattern = on; }                    // la mire
    void setPower (Power p) { power = p; }
    double wanted() const { return wantedRate; }                   // images par seconde attendues dans la derniere mesure : 30 au plus quand la sortie est eteinte ou cachee

    // La fenetre de sortie. Les trois attendent que le fil de l'image ait fini : la fenetre peut ensuite etre changee ou detruite
    bool attach (QWindow* window);
    void resized();
    void detach();
    bool attached() const { return onScreen; }
    // Faux quand le systeme cache toute la fenetre : on n'y dessine plus (un Mac ne donne plus de surface), le reste continue
    void setVisible (bool on) { visible = on; }
    int refused() const { return refusals; }                       // images que le systeme n'a pas voulu montrer
    int shown() const { return onScreenFrames; }                   // images vraiment envoyees a l'ecran
    QSize screenSize() const { return { screenWidth, screenHeight }; }
    bool isVisible() const { return visible; }
    std::atomic<bool> lateSizeForTest { false };                   // tests : comme un Mac, la fenetre n'a pas encore sa taille
    std::atomic<int> wakeLateForTest { 0 };                       // tests : comme un Mac qui economise, chaque reveil a ce retard (ms)
    std::atomic<bool> refuseForTest { false };                     // tests : comme un Mac sans surface libre

    QString backend() const { return backendName; }
    int compressedUploads() const { return direct; }              // images HAP donnees telles quelles a la carte graphique (tests)
    int drawnOf (int layer) const { return drawnLayers[layer]; }   // dessins de cette couche (tests)
    std::atomic<bool> noCompressedForTest { false };               // tests : comme une carte graphique qui ne lit pas le HAP
signals:
    void previews (const QImage& a, const QImage& b, const QImage& out);
    void measured (double fps, bool lateA, bool lateB, bool failedA, bool failedB);
    void failed (const QString& why);                              // la carte graphique ne repond pas
    void outputNeedsResize();
private:
    struct Gpu;
    void run();
    void post (std::function<void()> f);                           // au fil de l'image, et attend
    std::shared_ptr<video::Player> layer[2];
    std::vector<std::shared_ptr<video::Player>> old;               // remplaces : ranges quand leur fil a fini
    mutable std::mutex lock;
    std::condition_variable wake;
    std::vector<std::function<void()>> jobs;
    std::atomic<double> fade { 0 };
    std::atomic<bool> panic { false }, pattern { false }, quit { false }, onScreen { false }, running { false }, visible { false };
    std::atomic<double> wantedRate { 30 };
    std::atomic<int> drawnLayers[2] { 0, 0 };
    std::atomic<int> direct { 0 }, refusals { 0 }, onScreenFrames { 0 }, screenWidth { 0 }, screenHeight { 0 };
    std::atomic<Power> power { Share };
    std::atomic<Blend> blend { Mix };
    std::atomic<bool> strobe { false };
    std::atomic<int> strobeEvery { 1 };
    std::atomic<double> pulseNow { 0 };
    EffectState effects[2][kEffects];
    beat::Clock clock;
    beat::Tap taps;
    beat::Follow follow;
    bool following = false, onNet = false;
    std::unique_ptr<TempoLink> net = std::make_unique<TempoLink>();
    std::optional<TempoLink::Reading> netNow;
    std::optional<Shape> shape;
    std::optional<Title> title;
    Title::Drawn words;                                            // le texte deja ecrit
    int wordsNumber = 0, titleStarts = 0, titleTexts = 0;
    QString clockFrom;
    int songPosition = -1;                                         // donnee par l'appareil avant de reprendre, en coups
    QImage picture;
    int pictureNumber = 0;
    std::unique_ptr<QOffscreenSurface> fallback;
    std::unique_ptr<Gpu> gpu;
    QString backendName;
    std::thread thread;
};
