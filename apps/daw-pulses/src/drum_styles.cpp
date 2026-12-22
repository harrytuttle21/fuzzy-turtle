// Les 22 styles : voir drum_styles.h. Une ligne = un pad ; les espaces ne comptent pas.
#include "drum_styles.h"

#include <algorithm>
#include <cctype>

namespace drumstyles
{
namespace
{
enum { K = 1, S, CH, OH, CP, RM, LT, MT, HT, CR, RD, CB, TB, CG };   // les roles fixes (13 Tambourine, 14 Conga Hi)

int cells (const char* steps)
{
    int n = 0;
    for (; *steps; ++steps)
        n += *steps != ' ';
    return n;
}

int velocityOf (char c)
{
    return c == 'X' ? 127 : c == 'x' ? 100 : c == 'm' ? 80 : c == 'o' ? 55 : 0;
}
}

const std::vector<Style>& all()
{
    static const std::vector<Style> list = [] { std::vector<Style> v {
        { "Blues", 90, true, 0, { {
            { { K, "x.. ..x x.. ..." }, { S, "... X.. ... X.." }, { CH, "x.x m.x x.x m.x" } },
            { { K, "x.. ..x x.x ..." }, { S, "... X.. ..o X.o" }, { RD, "x.x X.x x.x X.x" } },
            { { K, "x.. ... x.. ..." }, { S, "..x X.. xxx X.." }, { HT, "... .xx ... ..." }, { LT, "... ... ... .xX" }, { CH, "x.x ... ... ..." } } } } },
        { "Jazz", 140, true, 0, { {
            { { RD, "x.. X.m x.. X.m" }, { CH, "... x.. ... x.." }, { K, "o.. o.. o.. o.." } },
            { { RD, "x.. X.m x.. X.m" }, { CH, "... x.. ... x.." }, { K, "o.. ..m ... ..." }, { S, "..o ... .o. ..m" } },
            { { RD, "x.. ... ... ..." }, { S, "..o xox ... xox" }, { HT, "... ... x.x ..." }, { K, "x.. ... ... ..x" }, { CH, "... x.. ... x.." } } } } },
        { "Pop", 110, false, 0, { {
            { { K, "x... ..x. x... ...." }, { S, ".... X... .... X..." }, { CH, "x.m. x.m. x.m. x.m." } },
            { { K, "x... ..x. x.x. ...." }, { S, ".... X... .... X..." }, { CP, ".... x... .... x..." }, { CH, "x.m. x.m. x.m. x..." }, { OH, ".... .... .... ..x." } },
            { { K, "x... ..x. x... ...." }, { S, ".... X... ..x. X.xx" }, { CH, "x.m. x.m. .... ...." }, { HT, ".... .... xx.. ...." }, { MT, ".... .... ...x ...." } } } } },
        { "Rock", 120, false, 0, { {
            { { K, "x... .... x.x. ...." }, { S, ".... X... .... X..." }, { CH, "X.x. X.x. X.x. X.x." } },
            { { K, "x..x .... x.x. ..x." }, { S, ".... X... .... X..." }, { RD, "X.x. X.x. X.x. X.x." }, { CR, "x... .... .... ...." } },
            { { K, "x... .... x... x..." }, { S, ".... X... xxxx ...." }, { CH, "X.x. X.x. .... ...." }, { HT, ".... .... .... xx.." }, { LT, ".... .... .... ..xX" } } } } },
        { "Metal", 140, false, 0, { {
            { { K, "x.xx x.xx x.xx x.xx" }, { S, ".... X... .... X..." }, { CH, "X... X... X... X..." } },
            { { K, "xxxx xxxx xxxx xxxx" }, { S, ".... X... .... X..." }, { RD, "X.x. X.x. X.x. X.x." }, { CR, "X... .... .... ...." } },
            { { K, "x.x. x.x. x.x. x.x." }, { S, "XxXx .... .... ..XX" }, { HT, ".... XxXx .... ...." }, { LT, ".... .... XxXx Xx.." } } } } },
        { "Heavy", 150, false, 0, { {
            { { K, "x.x. ..x. x.x. ..x." }, { S, ".... X... .... X..." }, { OH, "x... x... x... x..." } },
            { { K, "x.xx ..xx x.xx ..xx" }, { S, ".... X... .... X..." }, { RD, "X.xx X.xx X.xx X.xx" } },
            { { K, "x... x... x... x..." }, { S, "X.xx .... X.xx ...." }, { HT, ".... x.xx .... ...." }, { LT, ".... .... .... x.xX" }, { CR, "X... .... .... ...." } } } } },
        { "Death", 200, false, 0, { {
            { { K, "xxxx xxxx xxxx xxxx" }, { S, "..X. ..X. ..X. ..X." }, { RD, "X.x. X.x. X.x. X.x." } },
            { { K, "xxxx xxxx xxxx xxxx" }, { S, ".... .... X... ...." }, { CR, "X... .... X... ...." }, { CB, "..x. x.x. ..x. x.x." } },
            { { K, "xxxx xxxx xxxx xxxx" }, { S, "XxXx .... .... X.X." }, { HT, ".... XxXx .... ...." }, { LT, ".... .... XxXx ...." }, { CR, ".... .... .... x.x." } } } } },
        { "Hardcore", 180, false, 0, { {
            { { K, "x... ..x. x... ..x." }, { S, "..X. ..X. ..X. ..X." }, { CH, "x.x. x.x. x.x. x.x." } },
            { { K, "x... x.x. ..x. x..." }, { S, ".... X... .... X..." }, { CR, "x... x... x... x..." } },
            { { K, "x... .... x... .x.x" }, { S, "X.XX X.XX .... X.X." }, { LT, ".... .... X.XX ...." }, { CR, "x... .... .... ...." } } } } },
        { "Reggae", 76, false, 5, { {
            { { K, ".... .... X... ...." }, { RM, ".... .... X... ...." }, { CH, "x.xm x.x. x.xm x.x." } },
            { { K, "x... .... X... ...." }, { RM, "...m ..m. X... ..m." }, { CH, "x.x. x.xm x.x. x..." }, { OH, ".... .... .... ..x." } },
            { { K, "x... .... X... ...." }, { S, "X.xx .... ..xx X..." }, { HT, ".... x.x. .... ...." }, { LT, ".... ...x x... ...." }, { CR, ".... .... .... x..." } } } } },
        { "Dub", 70, false, 5, { {
            { { K, "x... x... X... x..." }, { RM, ".... .... X... ...m" }, { CH, "..x. ..x. ..x. ..xm" } },
            { { K, "X... .... X... ..x." }, { RM, "...x ..x. .... x..." }, { OH, "..x. .... ..x. ...." }, { CH, ".... ..x. .... ..x." } },
            { { K, "X... .... .... x..." }, { S, "..X. .X.. X... ...." }, { RM, ".... ...x ..x. .x.x" }, { LT, ".... .... ...x ..x." } } } } },
        { "Bossa", 130, false, 0, { {
            { { K, "x..x x..x x..x x..x x..x x..x x..x x..x" }, { RM, "x..x ..x. ..x. x... x..x ..x. ..x. .x.." }, { CH, "x.x. x.x. x.x. x.x. x.x. x.x. x.x. x.x." } },
            { { K, "x..x x..x x..x x..x x..x x..x x..x x..x" }, { RM, "..x. x... x..x ..x. ..x. x... x..x ..x." }, { RD, "x.mx x.mx x.mx x.mx x.mx x.mx x.mx x.mx" }, { CH, ".... x... .... x... .... x... .... x..." } },
            { { K, "x..x x..x x..x x..." }, { RM, "x..x ..x. .... ...." }, { HT, ".... .... x.x. ...." }, { MT, ".... .... ...x x..." }, { LT, ".... .... .... ..x." }, { CH, "x.x. x.x. .... ...." } } } } },
        { "Waltz", 150, false, 0, { {
            { { K, "x... .... ...." }, { S, ".... m... m..." }, { CH, "x... x... x..." } },
            { { K, "x... .... ..x." }, { RM, ".... x... x..." }, { RD, "X... x.m. x.m." } },
            { { K, "x... .... ...." }, { S, "..x. x.x. ...." }, { HT, ".... .... x..." }, { LT, ".... .... ..X." } } } }, seq::kMeter34 },
        { "Tango", 120, false, 0, { {
            { { K, "X... x... x... x..." }, { S, ".... .... .... ..xX" }, { RM, "x... x... x... x..." } },
            { { K, "X..x ..x. X..x ..x." }, { S, "...m ..x. ...m ..x." }, { CH, "x... x... x... x..." } },
            { { K, "X... x... X... x..." }, { S, "X.xx xxxx X.xx xxxX" }, { CR, ".... .... .... x..." } } } } },
        { "Funk", 104, false, 3, { {
            { { K, "X.x. ..x. ..x. .x.." }, { S, "...o X..o .o.. X..o" }, { CH, "xmxm xmxm xmxm xmxm" } },
            { { K, "X..x ..x. ..xx ...." }, { S, ".o.. X..o .o.o X..." }, { CH, "x.xx x.x. x.xx x..." }, { OH, ".... .... .... ..x." } },
            { { K, "X.x. .... x... ..x." }, { S, "...o X.ox .xo. X.xx" }, { CH, "xmxm .... .... ...." }, { HT, ".... .... x... ...." }, { LT, ".... .... ...x .x.." } } } } },
        { "Disco", 118, false, 0, { {
            { { K, "X... X... X... X..." }, { S, ".... x... .... x..." }, { CH, "xm.m xm.m xm.m xm.m" }, { OH, "..x. ..x. ..x. ..x." } },
            { { K, "X... X... X... X..." }, { CP, ".... X... .... X..." }, { OH, "..x. ..x. ..x. ..x." }, { TB, "x.mx x.mx x.mx x.mx" }, { CB, "x..x ..x. .... x..." } },
            { { K, "X... X... X... X..." }, { S, ".... x... x.xx xxxX" }, { OH, "..x. ..x. .... ...." }, { HT, ".... .... .x.. ...." } } } } },
        { "House", 124, false, 0, { {
            { { K, "X... X... X... X..." }, { CP, ".... x... .... x..." }, { OH, "..x. ..x. ..x. ..x." } },
            { { K, "X... X... X... X..." }, { CP, ".... x... .... x..m" }, { OH, "..x. ..x. ..x. ..x." }, { CH, "m.mm m.mm m.mm m.mm" }, { RM, "...x ..x. ...x ...." } },
            { { K, "X... X... X... ...." }, { CP, ".... x... x..x x.xx" }, { OH, "..x. ..x. ..x. ...." }, { S, ".... .... ...m mxxX" } } } } },
        { "Techno", 132, false, 0, { {
            { { K, "X... X... X... X..." }, { CH, "..x. ..x. ..x. ..x." }, { RM, "...m ..m. .m.. m..." } },
            { { K, "X... X... X... X..x" }, { OH, "..x. ..x. ..x. ..x." }, { CH, "mmom mmom mmom mmom" }, { CP, ".... x... .... x..." }, { LT, "..m. ...m ..m. .m.." } },
            { { K, "X... X... .... ...." }, { CH, "..x. ..x. xxxx xxxx" }, { S, ".... .... oomm xxXX" }, { LT, ".... ..x. ..x. ..x." } } } } },
        { "Hip-hop", 90, false, 4, { {
            { { K, "X... ...x ..x. ...." }, { S, ".... X... .... X..." }, { CH, "x.x. x.x. x.x. x.xm" } },
            { { K, "X..x .... .xx. ...." }, { S, ".... X..o .... X..." }, { CH, "x.xm x.x. x.xm x..." }, { OH, ".... .... .... ..x." } },
            { { K, "X... ...x ..x. .x.." }, { S, ".... X... .x.x X.xx" }, { CH, "x.x. x.x. .... ...." }, { CP, ".... .... .... x..." } } } } },
        { "Drum'n'Bass", 174, false, 0, { {
            { { K, "X... .... ..x. ...." }, { S, ".... X... .... X..." }, { CH, "x.x. x.x. x.x. x.x." } },
            { { K, "X.x. .... ..x. ...." }, { S, ".... X..o .o.. X..o" }, { RD, "x.x. x.x. x.x. x.x." }, { CH, ".m.m .m.m .m.m .m.m" } },
            { { K, "X.x. ..x. ..x. ...." }, { S, ".... X..x .x.. XxxX" }, { CH, "x.x. x.x. x.x. ...." }, { CR, "x... .... .... ...." } } } } },
        { "Shuffle", 120, true, 0, { {
            { { K, "X.. x.. X.. x.." }, { S, "..o X.o ..o X.o" }, { CH, "x.x x.x x.x x.x" } },
            { { K, "X.x ..x X.. ..x" }, { S, "..o X.o ..o X.o" }, { RD, "X.x X.x X.x X.x" } },
            { { K, "X.. x.. X.. x.." }, { S, "X.x X.x ... xxX" }, { HT, "... ... x.x ..." }, { CR, "x.. ... ... ..." } } } } },
        { "Samba", 100, false, 2, { {
            { { K, "x..x X..x x..x X..x x..x X..x x..x X..x" }, { CH, "xmmx xmmx xmmx xmmx xmmx xmmx xmmx xmmx" }, { RM, "x.x. .x.x .x.. x.x. x.x. .x.x .xx. x.x." } },
            { { K, "x..x X..x x..x X..x x..x X..x x..x X..x" }, { TB, "XmmX XmmX XmmX XmmX XmmX XmmX XmmX XmmX" }, { S, "o.x. ox.o x.o. x.xo o.x. ox.o x.ox .x.x" }, { CG, "..x. .... ..xx .... ..x. .... ..xx .x.." } },
            { { K, "x..x X..x x... X..." }, { S, "x.xx .xx. xxxx X.xX" }, { TB, "XmmX XmmX .... ...." }, { HT, ".... .... .x.x ...." }, { LT, ".... .... .... .x.." } } } } },
        { "Afrobeat", 110, false, 2, { {
            { { K, "x... ..x. ..x. .... x... ..x. ..xx ...." }, { S, "...o ..x. ...x ..o. ...o ..x. .x.. x..." }, { CH, "x.xx x.xx x.xx x.xx x.xx x.xx x.xx x.xx" }, { CB, "x..x ..x. ..x. x... x..x ..x. ..x. x..." } },
            { { K, "x.x. ...x ..x. ...x x.x. ...x ..x. x..." }, { S, "...o x..o .x.o ..x. ...o x..o .x.. x..x" }, { RD, "x.x. xx.x .x.x x.x. x.x. xx.x .x.x x.x." }, { CG, "..xx .... ..xx .x.. ..xx .... ..xx .x.x" } },
            { { K, "x... ..x. x... x..." }, { S, "..xx .x.x ..x. xx.X" }, { HT, ".... x... xx.. ...." }, { LT, ".... .... ...x ..x." }, { CB, "x..x ..x. .... ...." } } } } },
        // Drums 2d : 4 styles dans d'autres signatures
        { "Slow Blues", 90, false, 0, { {            // 12/8 : 4 temps de 3 croches
            { { K, "X..... ....x. X..... ......" }, { S, "...... X..... ...... X....." }, { CH, "x.m.m. x.m.m. x.m.m. x.m.m." } },
            { { K, "X..... ....x. X...x. ....x." }, { S, "....o. X..... ....o. X...o." }, { RD, "X.x.x. X.x.x. X.x.x. X.x.x." } },
            { { K, "X..... ...... X..... ......" }, { S, "...... X.x.x. ...... x.xxxX" }, { CH, "x.m.m. ...... ...... ......" }, { HT, "...... ...... x.x... ......" }, { LT, "...... ...... ....x. ......" } } } }, seq::kMeter128 },
        { "Ballad", 84, false, 0, { {                // 6/8
            { { K, "X..... ....x." }, { RM, "...... x....." }, { CH, "x.m.m. x.m.m." } },
            { { K, "X...x. ....x." }, { S, "...... X....." }, { RD, "X.x.x. X.x.x." } },
            { { K, "X..... ......" }, { S, "...... X.x.xx" }, { HT, "..x.x. ......" }, { CH, "x..... ......" } } } }, seq::kMeter68 },
        { "Jazz 5/4", 160, true, 0, { {
            { { RD, "x.. X.m x.. x.. X.m" }, { CH, "... x.. ... ... x.." }, { K, "x.. ..m ... x.. ..." } },
            { { RD, "x.. X.m x.. x.. X.m" }, { CH, "... x.. ... ... x.." }, { K, "x.. ... ..x ... ..." }, { RM, "... ..x ... x.. ..o" } },
            { { RD, "x.. X.m ... ... ..." }, { S, "... ... xox x.x ..X" }, { HT, "... ... ... .x. ..." }, { LT, "... ... ... ... xx." }, { K, "x.. ... ... ... ..x" } } } }, seq::kMeter54 },
        { "Balkan", 140, false, 0, { {               // 7/8 : 2 + 2 + 3
            { { K, "X... .... X..x.." }, { S, ".... X... ...X.." }, { CH, "x.m. x.m. x.m.m." } },
            { { K, "X..x ..x. X..x.." }, { S, ".... X..o ..X.X." }, { TB, "x.xx x.xx x.xxxx" }, { CG, "..x. ..xx .x..x." } },
            { { K, "X... x... X....." }, { S, "X.xx .... ..xxXX" }, { HT, ".... x.xx ......" }, { LT, ".... .... xx...." } } } }, seq::kMeter78 },
    };
        // Demande du 22/12 : par ordre alphabetique (ordinateur et Maschine)
        std::sort (v.begin(), v.end(), [] (const Style& x, const Style& y) { return std::string (x.name) < y.name; });
        return v; }();
    return list;
}

int find (const std::string& name)
{
    for (size_t i = 0; i < all().size(); ++i)
        if (name == all()[i].name)
            return (int) i;
    return -1;
}

seq::Pattern make (const Style& s, int variant, const std::function<int (int pad)>& noteOf, const std::function<int (int role)>& padOf)
{
    seq::Pattern p;
    const auto& lines = s.parts[(size_t) variant];
    const int n = lines.empty() ? 16 : cells (lines.front().steps);
    p.length = s.triplet ? n / 3 * 4 : n;
    p.meter = s.meter;
    for (const Line& line : lines)
    {
        const int pad = padOf ? padOf (line.pad) : line.pad;
        if (pad < 1 || pad > 16)
            continue;
        int k = 0;
        for (const char* c = line.steps; *c; ++c)
        {
            if (*c == ' ')
                continue;
            const int velocity = velocityOf (*c);
            int row = k, offset = k % 2 == 1 ? s.swing : 0;
            if (s.triplet)                           // croches ternaires : 0, 1 + 8/24, 3 - 8/24 lignes dans le temps
            {
                row = k / 3 * 4 + (k % 3 == 0 ? 0 : k % 3 == 1 ? 1 : 3);
                offset = k % 3 == 0 ? 0 : k % 3 == 1 ? 8 : -8;
            }
            ++k;
            if (velocity > 0 && row < seq::kMaxRows)
                p.rows[(size_t) row][(size_t) (pad - 1)] = { noteOf (pad), velocity, 1, offset };
        }
    }
    return p;
}

std::string patternName (const std::string& base, int variant)
{
    return base + (variant == A ? " A" : variant == B ? " B" : " Fill");
}

bool split (const std::string& name, std::string& base, int& variant)
{
    for (int v : { A, B, Fill })
    {
        const std::string tail = patternName ("", v);
        if (name.size() <= tail.size())
            continue;
        const size_t at = name.size() - tail.size();
        bool same = true;                            // « Live fill », « LIVE FILL » : aussi
        for (size_t i = 0; i < tail.size() && same; ++i)
            same = std::toupper ((unsigned char) name[at + i]) == std::toupper ((unsigned char) tail[i]);
        if (same)
        {
            base = name.substr (0, at);
            variant = v;
            return true;
        }
    }
    return false;
}
}
