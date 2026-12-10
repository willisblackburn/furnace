# Astra 83 VCSS

the Vintage Computer Sound Synthesizer (VCSS) is the 8-voice FPGA sound synthesizer of the Astra 83 retrocomputer, running at 192 kHz internal sample rate (48 kHz stereo output).

each of the 8 voices (`V1`–`V8`) references one of 4 hardware timbre slots (`$80`–`$FF`, 32 bytes each). each timbre provides two oscillators with waveshaping, two ADSR envelope generators, FM and self-feedback, white noise, ring modulation, a 12/24 dB/oct Chamberlin state-variable filter with post-filter wavefolding drive, and a 4-slot modulation matrix. two global LFOs and four global modulation controllers are shared across all voices.

## volume, panning, and velocity

- **Volume column (`00`–`47`)** and **Panning (`08xy` / `80xx`)** control the hardware Voice Left/Right Mix registers (`$44`/`$45`, `0`–`71`, where `3F` = `63` is `1.0x` unity gain and `47` = `71` is `+6 dB` / `2.0x`).
- **Note Velocity (`$43`, `01`–`7F`)** defaults to the instrument's Default Velocity (`127`) and can be modified per note with `10xx` or automated via the Velocity macro.

## effect commands

### voice & timbre allocation (pre-note)

- `10xx`: **set note velocity** (`01`–`7F`; `00`: instrument default).
- `11xx`: **set hardware portamento rate** (`00`: off; `01`–`3F`: slow to fast).
- `12xx`: **set Voice Mod controller** (`$47`, signed 8-bit: `00`–`7F` = `+0`..`+127`, `80`–`FF` = `-128`..`-1`).
- `13xx`: **override hardware timbre slot** (`00`–`03`: pin slot; `FF`: auto allocation).
- `14xx`: **legato trigger mode** (`00`: normal retrigger; `01`: legato on next note without restarting active envelopes).

### semantic timbre shortcuts (active timbre slot)

- `15xy`: **set Osc 1 wave & shape** (`x`: `0`=Sine, `1`=Tri, `2`=Saw, `3`=Square; `y`: shape `0`–`F`).
- `16xy`: **set Osc 2 wave & shape** (`x`: `0`=Sine, `1`=Tri, `2`=Saw, `3`=Square; `y`: shape `0`–`F`).
- `17xx`: **set filter mode** (bit 7: enable; bit 6: 2nd stage 24 dB/oct; bits 2–0: `0`=LP, `1`=HP, `2`=BP, `3`=Notch, `4`=AP, `5`=Peak).
- `18xx`: **set filter cutoff** (`00`–`ED`).
- `19xx`: **set filter resonance** (`00`–`FF`).
- `1Axx`: **set filter drive** (`00`–`5F`; `3F` = `1.0x` unity).
- `1Bxx`: **set FM depth** (Osc 2 → Osc 1, `00`–`FF`).
- `1Cxx`: **set Osc 2 self-feedback depth** (`00`–`FF`).
- `1Dxx`: **set white noise level** (`00`–`3F`).
- `1Exx`: **set ring mod level** (`00`–`3F`).
- `1Fxx`: **set EG 2 direct destination mask** (bit 0: Osc 1, bit 1: Osc 2, bit 2: FM, bit 3: FB, bit 4: Noise, bit 5: Ring).
- `20xx`: **filter cutoff slide up** (`00`: stop).
- `21xx`: **filter cutoff slide down** (`00`: stop).
- `22xx`–`25xx`: **set Mod Matrix slot 1–4 depth** (signed 8-bit).

### global registers (`$00`–`$0D`)

- `26xx`–`29xx`: **set Global Mod Control 1–4** (`$04`–`$07`, signed 8-bit).
- `2Axx`: **set Global LFO 1 waveform** (`$08`, `0`=Sine, `1`=Tri, `2`=Saw, `3`=Square).
- `2Bxx` / `2Cxx`: **set Global LFO 1 rate high (`$0A`) / low (`$09`) byte**.
- `2Dxx`: **set Global LFO 2 waveform** (`$0B`).
- `2Exx` / `2Fxx`: **set Global LFO 2 rate high (`$0D`) / low (`$0C`) byte**.
- `50xx` / `51xx`: **set Global Master Left (`$00`) / Right (`$01`) level** (`00`–`47`; `3F` = unity).

### direct timbre register writes (`30xx`–`4Fxx`)

- `30xx`–`4Fxx`: write `xx` directly to timbre register offset `+0` (`30xx`) through `+31` (`4Fxx`) of the voice's active hardware timbre slot.

see the [VCSS instrument editor](../4-instrument/vcss.md) page for full parameter and patch librarian details.
