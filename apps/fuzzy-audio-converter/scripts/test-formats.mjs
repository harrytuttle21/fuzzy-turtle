// Vérifie chaque format de sortie avec le FFmpeg disponible : node scripts/test-formats.mjs
import { execFileSync } from "node:child_process";
import { mkdtempSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { OUTPUT_FORMATS } from "../src/formats.js";
import { buildArgs, outputPath, parseEncoders } from "../src/core.js";

const FF = process.env.FFMPEG || "ffmpeg";
const dir = mkdtempSync(join(tmpdir(), "fac-"));
const src = join(dir, "test.wav");
execFileSync(FF, ["-v", "error", "-f", "lavfi", "-i", "sine=frequency=440:duration=2", "-ac", "2", src]);
const enc = parseEncoders(execFileSync(FF, ["-hide_banner", "-encoders"]).toString());
let bad = 0;
for (const fmt of OUTPUT_FORMATS) {
  if (!enc.has(fmt.codec)) { console.log(`-- ${fmt.id.padEnd(7)} encodeur ${fmt.codec} absent (masqué dans l'appli)`); continue; }
  const out = outputPath(src, { ...fmt, ext: fmt.id + "." + fmt.ext }, dir);
  try {
    execFileSync(FF, buildArgs({ input: src, output: out, fmt, bitrate: null, sampleRate: "auto", channels: "auto" }), { stdio: "pipe" });
    console.log(`OK ${fmt.id.padEnd(7)} ${statSync(out).size} octets`);
  } catch (e) { bad++; console.log(`KO ${fmt.id.padEnd(7)} ${String(e.stderr || e).split("\n").slice(-3).join(" | ")}`); }
}
process.exit(bad ? 1 : 0);
