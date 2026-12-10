# VCSS instrument editor

the VCSS instrument editor configures patches for the Astra 83 VCSS (Vintage Computer Sound Synthesizer), a 32-byte hardware timbre synthesizer with dual oscillators, dual ADSR envelopes, FM/feedback, noise, ring modulation, a 12/24 dB/oct Chamberlin state-variable filter with soft wavefolder drive, and a 4-slot modulation matrix.

## header options

- **Timbre Slot**: selects how the instrument maps onto the 4 hardware timbre slots (`$80`–`$FF`):
  - **Auto** (default): automatically reuses an identical loaded slot, selects an idle slot, or replaces the least-recently-used slot.
  - **Slot 0–3**: pins the instrument to a specific hardware timbre slot.
- **Default Velocity**: default note-on velocity (`1`–`127`) written to voice register `$43` unless overridden by `10xx` or the Velocity macro.

## Oscillators & Envelopes

side-by-side panels for **Oscillator 1 + EG 1** and **Oscillator 2 + EG 2**:

- **Waveform**: Sine, Triangle, Sawtooth, or Square.
- **Wave Shape (`0`–`15`)**: waveform-specific shaping (phase warp / fold / pulse width).
- **Playback Mode**: Sync (Reset on Note-On), One-Shot, Random Phase, or Free Run.
- **Output Level (`0`–`63`)**: logarithmic output level (`63` = `0.0 dB` unity).
- **Osc 2 Octave (`-8` to `+7`)**: coarse octave offset for Oscillator 2.
- **Osc 2 Semitones (`-12` to `+12`) & Fine Detune (`-49.9` to `+49.9` cents)**: packed into the signed 16-bit Osc 2 detune register (`1/32768` octave resolution).
- **Interactive ADSR Envelope Graph**: drag the Attack, Decay/Sustain, and Release handles directly, or adjust the sliders below with real-time millisecond/dB readouts.
- **EG Mode**: Gated (Hold Sustain), One-Shot Release, Auto-Release (AD), or One-Shot Cut.
- **EG 2 Cycling**: loops EG 2 continuously like a per-voice LFO.

## Filter & Routing

- **Chamberlin State-Variable Filter**: Enable toggle, Slope (`1st Stage 12 dB/oct` or `2nd Stage 24 dB/oct`), Type (`Low-Pass`, `High-Pass`, `Band-Pass`, `Notch`, `All-Pass`, `Peak`), live frequency-response preview, Cutoff (`0`–`237`, `~20 Hz`–`20 kHz`), Resonance (`0`–`255`), and Post-Filter Drive (`0`–`95`; `63` = `1.0x` unity, `>63` enters soft wavefolding up to `16x`).
- **FM / Feedback / Noise / Ring Mod / Hard Sync**: Osc 2 → Osc 1 FM depth, Osc 2 self-feedback depth, White Noise level and clock mode (`48 kHz` vs `192 kHz`), Ring Mod level and routing, and Osc 1 → Osc 2 hard sync.
- **EG 2 Direct Operator VCA Targets**: 6 toggles multiplying Osc 1 Level, Osc 2 Level, FM Depth, Feedback Depth, Noise Level, and Ring Level by EG 2.

## Mod Matrix & LFOs

- **4-Slot Modulation Matrix**: each slot maps a named Source (EG 1, EG 2, LFO 1, LFO 2, Noise, Velocity, Note Pitch, Voice Mod, Mod Controls 1–4, etc.) to a named Destination (Pitch, Osc 1/2 Detune, Osc 1/2 Shape, Osc 1/2 Level, FM, Feedback, Noise, Ring, Filter Cutoff, Filter Resonance, Filter Drive) with a signed quadratic depth (`-128` to `+127`).
- **Global LFO Initialization**: optional per-instrument toggles to initialize the chip-global LFO 1 (`$08`–`$0A`) and LFO 2 (`$0B`–`$0D`) waveform and rate on note-on.

## Macros

supports standard Furnace macros (Volume, Arpeggio, Pitch, Panning L/R) plus VCSS-specific macros for Osc 1/2 Wave, Shape, Level, ADSR, Osc 2 Octave, Filter Cutoff, Resonance, Drive, Mode, FM/Feedback/Noise/Ring, Voice Mod, Velocity, Mod 1–4 Depths, and Phase Reset.

## Patch / Export

- **`.fui` (Furnace Instrument)**: saves and loads the full instrument, including hardware timbre, macros, timbre slot preference, default velocity, and global LFO init settings.
- **`.snd` (Raw 32-Byte Hardware Patch / Bank)**:
  - **Save Raw 32B `.snd`**: exports the exact 32-byte hardware timbre register block (`$80`–`$9F` format). Also available via right-click on the Save button in the Instrument Editor and Instruments list.
  - **Load `.snd`**: loads either a single 32-byte patch or a multi-patch bank (any positive multiple of 32 bytes creates one instrument per 32-byte block).
- **Clipboard Import & Code Export**:
  - **ca65 `.byte` Table**: live-formatted 6502 assembly patch block with one-click copy.
  - **Astra 83 BASIC `DATA` Statements**: live-formatted `REM`/`DATA` lines with configurable start line and step.
  - **Paste 32 Bytes from Clipboard**: imports 32 bytes directly from `ca65` `.byte` tables (`$xx`), BASIC `DATA` statements, C arrays (`0xXX`), or raw hex dumps.
