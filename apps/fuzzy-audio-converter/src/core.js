// Fonctions pures (sans dépendance à Tauri) : faciles à tester.

export function splitPath(p) {
  const i = Math.max(p.lastIndexOf("/"), p.lastIndexOf("\\"));
  const dir = i >= 0 ? p.slice(0, i) : "";
  const file = p.slice(i + 1);
  const dot = file.lastIndexOf(".");
  const stem = dot > 0 ? file.slice(0, dot) : file;
  const ext = dot > 0 ? file.slice(dot + 1).toLowerCase() : "";
  const sep = p.includes("\\") && !p.includes("/") ? "\\" : "/";
  return { dir, file, stem, ext, sep };
}

// Chemin de sortie souhaité (le code Rust ajoute « (1) » s'il existe déjà).
export function outputPath(inputPath, fmt, outDir) {
  const { dir, stem, sep } = splitPath(inputPath);
  const base = outDir ? outDir : dir;
  const s = outDir ? (outDir.includes("\\") && !outDir.includes("/") ? "\\" : "/") : sep;
  return `${base}${base ? s : ""}${stem}.${fmt.ext}`;
}

export function buildArgs({ input, output, fmt, bitrate, sampleRate, channels }) {
  const a = ["-hide_banner", "-nostdin", "-y", "-i", input, "-vn", "-map", "0:a:0", "-map_metadata", "0", "-c:a", fmt.codec];
  if (fmt.args) a.push(...fmt.args);
  if (fmt.bitrates) a.push("-b:a", `${bitrate || fmt.defaultBitrate}k`);
  const rate = fmt.fixedRate || (sampleRate && sampleRate !== "auto" ? Number(sampleRate) : null);
  if (rate) a.push("-ar", String(rate));
  const ch = fmt.fixedChannels || (channels && channels !== "auto" ? Number(channels) : null);
  if (ch) a.push("-ac", String(ch));
  a.push("-progress", "pipe:1", "-nostats", output);
  return a;
}

export function parseDuration(line) {
  const m = /Duration:\s*(\d+):(\d+):(\d+(?:\.\d+)?)/.exec(line);
  return m ? Number(m[1]) * 3600 + Number(m[2]) * 60 + Number(m[3]) : null;
}

// out_time_ms de FFmpeg est (par compatibilité historique) exprimé en microsecondes.
export function parseProgress(line) {
  const m = /^out_time_(?:us|ms)=(-?\d+)/.exec(line.trim());
  return m ? Math.max(0, Number(m[1]) / 1e6) : null;
}

export function parseEncoders(text) {
  const set = new Set();
  for (const line of text.split(/\r?\n/)) {
    const m = /^\s*A[A-Z.]{5}\s+(\S+)/.exec(line);
    if (m) set.add(m[1]);
  }
  return set;
}
