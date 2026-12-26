// Fuzzy DAW Pulses — blocs audio de Multi Audio : ce que partagent les vues Multi Audio et Songs (S2a, 26/12) :
// l'aimantation (Bar / Beat / 1/16 / Off, le meme choix partout) et les fichiers acceptes. Licence : GPLv3.
#pragma once
#include "sequencer.h"
#include "session.h"

#include <QFileInfo>
#include <QMimeData>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace audio
{
enum Snap { SnapOff = 0, SnapBar = 1, SnapBeat = 2, SnapStep = 3 };
inline const QStringList& snapNames()
{
    static const QStringList names { "Off", "Bar", "Beat", "1/16" };
    return names;
}
inline int validSnap (int mode) { return mode >= SnapOff && mode <= SnapStep ? mode : (int) SnapBar; }

// La place la plus proche, en secondes. bars : les mesures du morceau (vraie signature des blocs) ; rowSec : duree d'une double croche
inline double snapped (double seconds, int mode, const seq::SongBars& bars, double rowSec)
{
    seconds = std::max (0.0, seconds);
    if (mode == SnapStep)
        return std::round (seconds / rowSec) * rowSec;
    if (mode == SnapBeat)
    {
        const int near = (int) std::round (seconds / rowSec);
        double best = -1;
        for (int r = std::max (0, near - 8); r <= near + 8; ++r)
        {
            const auto at = bars.at (r);
            if (r > 0 && at.inBar > 0 && at.beat == bars.at (r - 1).beat)
                continue;                            // pas le debut d'un temps
            if (best < 0 || std::abs (r * rowSec - seconds) < std::abs (best - seconds))
                best = r * rowSec;
        }
        return best < 0 ? seconds : best;
    }
    if (mode == SnapBar)
    {
        double best = 0;
        for (const int r : bars.lines ((int) std::ceil (seconds / rowSec) + 2 * seq::kRowsPerBar))
            if (std::abs (r * rowSec - seconds) <= std::abs (best - seconds))
                best = r * rowSec;
        return best;
    }
    return seconds;
}
inline double snapUnit (int mode, double rowSec) { return rowSec * (mode == SnapBar ? seq::kRowsPerBar : mode == SnapBeat ? 4 : 1); }

// S2b : la hauteur de l'onde (0-1) entre deux instants du fichier : le detail (1 ms) s'il est la, sinon les 256 crêtes
inline double level (const session::Clip& c, double from, double to)
{
    if (const int n = (int) c.wave.size(); n > 0)
    {
        const int a = std::clamp ((int) std::floor (from * 1000), 0, n - 1), b = std::clamp ((int) std::ceil (to * 1000), a + 1, n);
        const auto* d = reinterpret_cast<const unsigned char*> (c.wave.constData());
        return *std::max_element (d + a, d + b) / 255.0;
    }
    const int n = (int) c.peaks.size();
    return n == 0 || c.length <= 0 ? 0 : c.peaks[std::clamp ((int) (from / c.length * n), 0, n - 1)];
}

inline bool isFile (const QString& path)
{
    static const QStringList kinds { "wav", "aif", "aiff", "flac", "ogg", "mp3", "m4a", "caf", "aac" };
    return kinds.contains (QFileInfo (path).suffix().toLower());
}
inline QStringList files (const QMimeData* m)
{
    QStringList out;
    if (m && m->hasUrls())
        for (const QUrl& u : m->urls())
            if (isFile (u.toLocalFile()))
                out << u.toLocalFile();
    return out;
}
}
