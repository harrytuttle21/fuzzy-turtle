// Formats d'entrée et de sortie de Fuzzy Audio Converter.
//
// Code couleur (icône à côté de chaque format) :
//   "low"  = bleu    : formats les moins compressés (PCM non compressé)
//   "mid"  = orange  : moyennement compressés (compression sans perte)
//   "high" = rouge   : très compressés (compression avec perte)
// Pour changer la couleur d'un format, il suffit de modifier son champ `cls`.

export const INPUT_EXTENSIONS = [
  // audio courant
  "mp3", "wav", "flac", "aac", "m4a", "m4b", "m4r", "ogg", "oga", "opus", "wma",
  "aiff", "aif", "aifc", "caf", "au", "snd", "w64", "voc", "amr", "awb", "3ga",
  "ac3", "eac3", "ec3", "dts", "mp2", "mp1", "mpa", "mka", "wv", "ape", "tta",
  "tak", "mpc", "spx", "gsm", "alac", "ra", "dsf", "dff", "sbc", "oma", "aa3",
  // conteneurs vidéo (extraction de la piste audio)
  "mp4", "m4v", "mov", "mkv", "webm", "avi", "flv", "wmv", "mpg", "mpeg", "3gp", "ogv", "ts"
];

const IN_LOW = ["wav", "aiff", "aif", "aifc", "caf", "au", "snd", "w64", "voc", "dsf", "dff"];
const IN_MID = ["flac", "alac", "wv", "ape", "tta", "tak"];

export function inputClass(ext) {
  const e = (ext || "").toLowerCase();
  if (IN_LOW.includes(e)) return "low";
  if (IN_MID.includes(e)) return "mid";
  return "high";
}

const LOSSY_BITRATES = [64, 96, 128, 160, 192, 256, 320];

// codec : nom de l'encodeur FFmpeg. Les formats dont l'encodeur n'existe pas
// dans le FFmpeg embarqué sont masqués automatiquement au démarrage.
export const OUTPUT_FORMATS = [
  // --- peu compressés (bleu) ---
  { id: "wav",    label: "WAV (16 bits)",          ext: "wav",  codec: "pcm_s16le", cls: "low" },
  { id: "wav24",  label: "WAV (24 bits)",          ext: "wav",  codec: "pcm_s24le", cls: "low" },
  { id: "wav32f", label: "WAV (32 bits flottant)", ext: "wav",  codec: "pcm_f32le", cls: "low" },
  { id: "aiff",   label: "AIFF (16 bits)",         ext: "aiff", codec: "pcm_s16be", cls: "low" },
  { id: "aiff24", label: "AIFF (24 bits)",         ext: "aiff", codec: "pcm_s24be", cls: "low" },
  { id: "caf",    label: "CAF",                    ext: "caf",  codec: "pcm_s16le", cls: "low" },
  { id: "au",     label: "AU",                     ext: "au",   codec: "pcm_s16be", cls: "low" },
  { id: "w64",    label: "Wave64 (W64)",           ext: "w64",  codec: "pcm_s16le", cls: "low" },

  // --- moyennement compressés (orange) ---
  { id: "flac",   label: "FLAC",                   ext: "flac", codec: "flac", cls: "mid", args: ["-compression_level", "8"] },
  { id: "alac",   label: "ALAC (Apple Lossless)",  ext: "m4a",  codec: "alac", cls: "mid" },
  { id: "wv",     label: "WavPack",                ext: "wv",   codec: "libwavpack", cls: "mid" },
  { id: "tta",    label: "TTA",                    ext: "tta",  codec: "tta", cls: "mid" },

  // --- très compressés (rouge) ---
  { id: "mp3",    label: "MP3",                    ext: "mp3",  codec: "libmp3lame", cls: "high", bitrates: LOSSY_BITRATES, defaultBitrate: 192, args: ["-id3v2_version", "3"] },
  { id: "aac",    label: "AAC (M4A)",              ext: "m4a",  codec: "aac", cls: "high", bitrates: LOSSY_BITRATES, defaultBitrate: 192 },
  { id: "adts",   label: "AAC (ADTS)",             ext: "aac",  codec: "aac", cls: "high", bitrates: LOSSY_BITRATES, defaultBitrate: 192, args: ["-f", "adts"] },
  { id: "ogg",    label: "Ogg Vorbis",             ext: "ogg",  codec: "libvorbis", cls: "high", bitrates: LOSSY_BITRATES, defaultBitrate: 160 },
  { id: "opus",   label: "Opus",                   ext: "opus", codec: "libopus", cls: "high", bitrates: [32, 64, 96, 128, 160, 192, 256], defaultBitrate: 128 },
  { id: "wma",    label: "WMA",                    ext: "wma",  codec: "wmav2", cls: "high", bitrates: LOSSY_BITRATES, defaultBitrate: 160 },
  { id: "ac3",    label: "AC-3 (Dolby Digital)",   ext: "ac3",  codec: "ac3", cls: "high", bitrates: [128, 192, 224, 256, 320, 384, 448, 640], defaultBitrate: 192 },
  { id: "mp2",    label: "MP2",                    ext: "mp2",  codec: "mp2", cls: "high", bitrates: LOSSY_BITRATES, defaultBitrate: 192 },
  { id: "spx",    label: "Speex",                  ext: "spx",  codec: "libspeex", cls: "high" },
  { id: "amr",    label: "AMR-NB",                 ext: "amr",  codec: "libopencore_amrnb", cls: "high", fixedRate: 8000, fixedChannels: 1 },
  { id: "gsm",    label: "GSM",                    ext: "gsm",  codec: "libgsm", cls: "high", fixedRate: 8000, fixedChannels: 1 }
];

export const SAMPLE_RATES = [8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000];
