// Fuzzy Quick Audio Editor — AE2b : titre, artiste, album, numero de piste dans un MP3 (ID3v2.3) et un FLAC (Vorbis comment).
// Un champ vide n'est pas ecrit ; tout vide : rien n'est ajoute. Licence : GPLv3.
#pragma once
#include "audio.h"

#include <juce_core/juce_core.h>

namespace tagging
{
inline std::vector<std::pair<const char*, std::string>> fields (const audio::Tags& t, bool mp3)
{
    std::vector<std::pair<const char*, std::string>> list { { mp3 ? "TIT2" : "TITLE", t.title }, { mp3 ? "TPE1" : "ARTIST", t.artist }, { mp3 ? "TALB" : "ALBUM", t.album },
                                                            { mp3 ? "TRCK" : "TRACKNUMBER", t.track > 0 ? std::to_string (t.track) : std::string() } };
    std::erase_if (list, [] (const auto& f) { return f.second.empty(); });
    return list;
}

inline std::vector<unsigned char> id3 (const audio::Tags& t)
{
    std::vector<unsigned char> all;
    for (const auto& [id, text] : fields (t, true))
    {
        std::vector<unsigned char> body { 1, 0xff, 0xfe };                             // UTF-16 : tous les accents, compris partout
        const juce::String words = juce::String::fromUTF8 (text.c_str());
        const auto utf16 = words.toUTF16();
        for (const juce::CharPointer_UTF16::CharType* c = utf16.getAddress(); *c != 0; ++c)
        {
            body.push_back ((unsigned char) ((unsigned) *c & 0xff));
            body.push_back ((unsigned char) (((unsigned) *c >> 8) & 0xff));
        }
        all.insert (all.end(), id, id + 4);
        for (int shift : { 24, 16, 8, 0 }) all.push_back ((unsigned char) ((body.size() >> shift) & 0xff));
        all.insert (all.end(), { 0, 0 });
        all.insert (all.end(), body.begin(), body.end());
    }
    if (all.empty()) return all;
    std::vector<unsigned char> head { 'I', 'D', '3', 3, 0, 0 };
    for (int shift : { 21, 14, 7, 0 }) head.push_back ((unsigned char) ((all.size() >> shift) & 0x7f));
    head.insert (head.end(), all.begin(), all.end());
    return head;
}

// Ajoute les mots a un FLAC deja ecrit : JUCE ne le fait pas
inline bool flac (const juce::File& file, const audio::Tags& t)
{
    const auto list = fields (t, false);
    if (list.empty()) return true;
    juce::MemoryOutputStream words;
    const std::string maker = "Fuzzy Quick Audio Editor";
    const auto put = [&] (const std::string& s) { words.writeInt ((int) s.size()); words.write (s.data(), s.size()); };
    put (maker);
    words.writeInt ((int) list.size());
    for (const auto& [id, text] : list) put (std::string (id) + "=" + text);

    const juce::File done = file.getSiblingFile (file.getFileName() + ".tags");
    done.deleteFile();
    {
        juce::FileInputStream in (file);
        juce::FileOutputStream out (done);
        char mark[4];
        if (! in.openedOk() || ! out.openedOk() || in.read (mark, 4) != 4 || std::memcmp (mark, "fLaC", 4) != 0) return false;
        bool ok = out.write (mark, 4);
        for (bool last = false; ! last && ok;)
        {
            unsigned char head[4];
            if (in.read (head, 4) != 4) return false;
            last = (head[0] & 0x80) != 0;
            const int size = (head[1] << 16) | (head[2] << 8) | head[3];
            juce::MemoryBlock block;
            if ((int) in.readIntoMemoryBlock (block, size) != size) return false;
            if ((head[0] & 0x7f) == 4) continue;      // d'anciens mots
            head[0] &= 0x7f;
            ok = out.write (head, 4) && out.write (block.getData(), block.getSize());
        }
        const int size = (int) words.getDataSize();
        const unsigned char head[4] { 0x84, (unsigned char) (size >> 16), (unsigned char) (size >> 8), (unsigned char) size };
        ok = ok && out.write (head, 4) && out.write (words.getData(), words.getDataSize()) && out.writeFromInputStream (in, -1) >= 0;
        out.flush();
        if (! ok || out.getStatus().failed()) { done.deleteFile(); return false; }
    }
    return done.moveFileTo (file);
}
}
