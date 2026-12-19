// Fuzzy John DAW Pulses — fenetre principale : vumetres des ecrans MIXER de la Maschine (RC5f).
// Le moteur envoie les crêtes (/fuzzy/proto/meters : groupes + master ; /fuzzy/proto/soundmeters : 256 sons)
// 20 fois par seconde quand il y a du son. Ici : 12 cases vert / jaune / rouge dans une bande fine sous le nom
// de chaque voie (memes lignes pour les 4 voies d'un ecran) et une bande pour le master dans le bandeau de
// l'ecran droit. La Maschine ne recoit que les lignes qui changent : une bande fine = peu de donnees.
// Licence : GPLv3.
#include "maschine_draw.h"

#include <cmath>

using namespace maschinedraw;

namespace
{
constexpr float kFloor = 60.0f;                      // niveau 0 = -60 dB
constexpr float kFallPerSecond = 24.0f;              // descente douce : 24 dB par seconde
constexpr qint64 kClipHold = 1000;                   // saturation : 1 s
// Seuil (dB) de chaque case : pas reguliers en bas, serres en haut (la ou on regle)
constexpr std::array<float, 12> kThreshold { -48, -40, -33, -27, -22, -18, -15, -12, -9, -6, -3, -0.5f };
fc::Rgb blockColor (int k, bool lit)
{
    if (! lit)
        return { 34, 34, 42 };
    if (k >= 10)
        return { 235, 60, 50 };                      // rouge : au-dessus de -6 dB
    if (k >= 8)
        return { 240, 200, 40 };                     // jaune : -12 a -6 dB
    return { 60, 200, 90 };                          // vert
}
}

void MainWindow::setupMeters()
{
    connect (engine, &EngineLink::meters, this, [this] (const std::array<float, 17>& p) { meterPeaks (p.data(), 0, 17); });
    connect (engine, &EngineLink::soundMeters, this, [this] (const std::vector<float>& p)
    {
        if (p.size() >= 256)
            meterPeaks (p.data(), 17, 256);
    });
    meterTimer = new QTimer (this);
    meterTimer->setInterval (50);                    // 20 fois par seconde au plus
    connect (meterTimer, &QTimer::timeout, this, [this]
    {
        if (maschine && maschine->isOpen())
            meterTick (QDateTime::currentMSecsSinceEpoch());
    });
    meterTimer->start();
}

void MainWindow::meterPeaks (const float* peaks, int first, int count)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < count; ++i)
    {
        const float p = peaks[i];
        if (p >= 0.999f)
            meterClipUntil[(size_t) (first + i)] = now + kClipHold;
        const float level = p > 0 ? std::clamp (20.0f * std::log10 (p) + kFloor, 0.0f, kFloor + 6) : 0.0f;
        float& shown = meterLevel[(size_t) (first + i)];
        shown = std::max (shown, level);             // montee immediate ; descente par meterTick
    }
}

void MainWindow::meterTick (qint64 now)
{
    const float dt = meterLastMs > 0 ? std::clamp ((now - meterLastMs) / 1000.0f, 0.0f, 1.0f) : 0.0f;
    meterLastMs = now;
    for (float& l : meterLevel)
        l = std::max (0.0f, l - kFallPerSecond * dt);
    const QString key = meterKey();
    if (key == meterShown)
        return;                                      // aucune case ne change : rien a envoyer
    meterShown = key;
    if (key.isEmpty())
        return;
    ++meterRefreshes;
    refreshMaschine();
}

int MainWindow::meterSource (int ch) const
{
    if (ch == 4 && mixMaster)
        return 16;                                   // RC5d : la voie 5 est le master
    const int n = mixPage * 8 + ch;
    if (n < 0 || n >= 16)
        return -1;
    return mixerGroups() ? n : 17 + state.group * 16 + n;
}

int MainWindow::meterBlocksOf (int source, bool* clip) const
{
    if (source < 0 || source >= kMeterSources)
        return 0;
    const float db = meterLevel[(size_t) source] - kFloor;
    int lit = 0;
    for (int k = 0; k < kMeterBlocks; ++k)
        if (meterLevel[(size_t) source] > 0 && db >= kThreshold[(size_t) k])
            lit = k + 1;
    if (clip)
        *clip = QDateTime::currentMSecsSinceEpoch() < meterClipUntil[(size_t) source];
    return lit;
}

QString MainWindow::meterKey() const
{
    if (maschineMode != ModeMixer || mixFx)
        return {};                                   // pas d'ecran MIXER (FX : pas de vumetres, choix 4a)
    QString key;
    for (int ch = -1; ch < 8; ++ch)                  // -1 : le master du bandeau
    {
        bool clip = false;
        const int n = meterBlocksOf (ch < 0 ? 16 : meterSource (ch), &clip);
        key += QChar ('a' + n);
        key += clip ? '!' : '.';
    }
    return key;
}

// Une bande de 12 cases : x = debut, y / h = lignes, step = largeur d'une case (avec 1 px d'ecart)
void MainWindow::paintMeter (fc::Canvas& c, int x, int y, int h, int step, int source) const
{
    bool clip = false;
    const int lit = meterBlocksOf (source, &clip);
    for (int k = 0; k < kMeterBlocks; ++k)
    {
        const bool on = k < lit || (clip && k == kMeterBlocks - 1);
        c.fillRect (x + k * step, y, step - 1, h, blockColor (k, on));
    }
}
