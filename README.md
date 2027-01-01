<p align="center"><img src="assets/branding/fuzzy-turtle-badge_noir.png" width="240" alt="Fuzzy Turtle Software"></p>

# Fuzzy Turtle Software 🐢

**Light, independent and connected creative apps for audio, video, VJing and music — for macOS, Linux and Raspberry Pi.**

*Suite d'applications créatives légères, indépendantes et reliées entre elles (audio, vidéo, VJing, musique) — pour macOS, Linux et Raspberry Pi.*

> ⚠️ **Status: in development.** Fuzzy DAW Pulses is usable but not finished; four other apps have a first version. There is no ready-made download yet: each app is built from its source code.

---

## The idea

Instead of one huge, complex application, Fuzzy Turtle is a family of small apps. Each one does a few things well, starts fast, runs on modest hardware, and hands work over to the others with one click ("Open in…" / "Send back").

- **Lightness first** — every app must stay usable on a Raspberry Pi 5. Heavy features (AI stem separation, advanced denoising…) are enabled only when the hardware can handle them.
- **Simplicity and creativity before complexity** — clean interfaces, advanced settings folded away.
- **Independent modules** — each app installs and runs on its own; a small hub ties them together.
- **Open by default** — GPLv3 source code, documented file formats.

## The apps

| App | What it does | Status |
| --- | --- | --- |
| **Fuzzy DAW Pulses** | Pattern- and pad-based DAW in the spirit of Maschine, driven by Maschine MK3 / Maschine+ — [`apps/daw-pulses`](apps/daw-pulses) | In development (C++ / Qt 6, macOS and Linux) |
| **Fuzzy Audio Converter** | Audio format conversion (60+ input formats, 22 output formats) — [`apps/fuzzy-audio-converter`](apps/fuzzy-audio-converter) | v0.1.2 (Tauri / Rust, macOS) |
| **Fuzzy Commander** | Dual-pane file manager — [`apps/fuzzy-commander`](apps/fuzzy-commander) | v1.0.4 (Python / Qt 6) |
| **Fuzzy Deck Connect** | SSH / SFTP / FTP / VNC / RDP connection manager with encrypted vault — [`apps/fuzzy-deck-connect`](apps/fuzzy-deck-connect) | v1.7.1 (Swift / SwiftUI, macOS) |
| **Fuzzy Hub** | Dashboard: launches the apps, opens the recent projects — [`apps/hub`](apps/hub) | v0.3.0 (C++ / Qt 6, macOS and Linux) |
| **Fuzzy Quick Audio Editor** | Record, open, cut, fade, normalize and export a sound in a few gestures, on up to 16 tracks, with the Fuzzy effects; plugins and stems later — [`apps/audio-editor`](apps/audio-editor) | v0.11.0 (C++ / Qt 6 / JUCE, macOS and Linux) |
| **Fuzzy VJing Player** | Live video mixing, cameras, BPM-synced effects, MIDI & Maschine control, DMX | In development (0.13.0) |
| **Fuzzy Quick Video Editor** | Multitrack video editing, light GPU effects, transitions, LUTs, subtitles | Specified |

## Platforms

| Platform | Priority |
| --- | --- |
| macOS (Intel & Apple Silicon), Sonoma 14 or later | Main |
| Linux x86-64 | Main |
| Raspberry Pi 5 / Pi 500 (8 GB) | "Light" profile |
| Raspberry Pi 4 / Pi 400 | Best effort |
| Windows | Later |

## Hardware support

Working in DAW Pulses:

- Any **USB class-compliant** audio interface (Core Audio, ALSA, PipeWire)
- **Native Instruments Maschine MK3 & Maschine+** (controller mode), driven directly over HID — pads, encoders, LEDs and both 480 × 272 colour screens
- **MIDI** in and out, MIDI Clock

Planned:

- MIDI controller mappings shared by all the apps (Akai MPD, Novation Launchpad / Circuit, Ableton Push, Roland SP-404…)
- Webcams, Pi cameras and USB HDMI capture devices
- **Ableton Link** for tempo sync

## Technology

| Area | Building blocks |
| --- | --- |
| Language | C++20 (Python for prototyping) |
| User interface | Qt 6 (Widgets + QML) |
| Audio engine | Our own engine, written with JUCE |
| Video (planned) | FFmpeg, MLT Framework, GLSL shaders (`fuzzy-fx`) |
| Analysis (planned) | aubio (tempo, onsets), libKeyFinder (key) |
| Control | hidapi, libusb, OSC; planned: Ableton Link |
| Build | CMake, GitHub Actions |

## Repository layout

```
fuzzy-turtle/
├── docs/            User guides (drum kits, drum patterns)
├── libs/
│   ├── fuzzy-core/     Shared headers; planned: project format, OSC, hardware probe
│   ├── fuzzy-ui/       Planned: shared Qt theme and widgets
│   ├── fuzzy-audio/    Planned: shared audio engine and effects
│   ├── fuzzy-fx/       Planned: video effects (GLSL shaders)
│   └── fuzzy-control/  Maschine MK3 / Maschine+: pads, lights, screens
├── apps/
│   ├── daw-pulses/
│   ├── fuzzy-audio-converter/
│   ├── fuzzy-commander/
│   ├── fuzzy-deck-connect/
│   ├── hub/                  (planned)
│   ├── audio-editor/
│   ├── vjing-player/
│   └── video-editor/         (planned)
└── prototypes/      DAW Pulses audio engine, Python Maschine driver, drum kits
```

## Roadmap

1. **Fuzzy DAW Pulses** V1.0 — in progress
2. **Foundation** — shared `.fuzzy` project format, OSC protocol, hardware probe, shared theme, first Hub
3. **Fuzzy Quick Audio Editor**, **Fuzzy VJing Player**, **Fuzzy Quick Video Editor**
4. **Raspberry Pi 5** — tested at the end of the project

## Licence

Source code is released under the **GNU General Public License v3.0** — see [LICENSE](LICENSE).

The name **"Fuzzy Turtle Software"** and its logo are not covered by the GPL: forks are welcome, but please use a different name.

Fuzzy Turtle is an independent project and is **not affiliated with Native Instruments**. Maschine, Kontakt and related names are trademarks of their respective owners.

## Support the project

Ready-to-use builds and content packs (effects, LUTs, sample kits) will be available at pay-what-you-want prices on itch.io, and donations on Ko-fi. Links coming soon.

## Contributing

Ideas, feedback and testing on Raspberry Pi are welcome — feel free to open an issue.
