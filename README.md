# maze

A feature-exact software emulation of the *parallel generative* semi-modular
synthesizer architecture popularized in 2024, written from scratch in C++ with JUCE.

- **Developer:** dysk0net
- **Name:** maze
- **Type:** monophonic semi-modular synth plugin (VST3 / AU / Standalone)
- **State:** personal project — all panel and patch state persists with the DAW project

> maze is an original implementation: all DSP, UI artwork, and layout are original
> works by dysk0net. It is *not* affiliated with, endorsed by, or connected to
> Moog Music Inc. No Moog artwork, trademarks, code, or manual text is used.
> Built for personal study only.

## Architecture (feature map)

See [docs/FEATURE_MAP.md](docs/FEATURE_MAP.md) for the section-by-section mapping.

Signal flow, in one breath:

```
VCO(sine) ─┐
MOD VCO ───┤  saturating MIXER ──┬─ VCW (wavefolder) ─┐
RING MOD ──┤  (ring: no drive)   └─ VCF (SVF LP/BP) ───┤ ORDER (parallel /
NOISE ─────┘                                            │  VCW->VCF / VCF->VCW)
                     U MIX (utility, IN1 <- RING)       ▼
                                          per-path VCAs (EG2) -> BLEND -> VOLUME -> OUT

EG1 -> VCO/MOD VCO pitch, VCW FOLD, VCF CUTOFF      (bipolar amounts)
EG2 -> both path VCAs                                (decay only, 10 ms - 5 s)
SEQ1 -> VCO pitch + VCW FOLD    SEQ2 -> MOD VCO + VCF CUTOFF   (generative 8-step)
```

## Build

Prereqs: CMake 3.22+, a C++17 compiler, and either internet access (JUCE is
fetched automatically) or a JUCE checkout placed in `./JUCE`.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target maze_Standalone
# or: --target maze_VST3   /   maze_AU   (macOS)
```

## Push to GitHub

The prepared repo is `maze/` (already `git init` + one commit). To push:

```bash
cd maze
git remote add origin git@github.com:dysk0net/maze2.git
git branch -M main
git push -u origin main
```

(If you prefer HTTPS: `git remote add origin https://github.com/dysk0net/maze2.git`)

## License

Private / personal use. No license granted.
