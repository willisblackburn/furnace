/**
 * Furnace Tracker - multi-system chiptune tracker
 * Copyright (C) 2021-2026 tildearrow and contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "vcss.h"
#include "../engine.h"
#include <cmath>
#include <cstring>

// VCSS ULQ4.12 log-pitch note register:
//   f_Hz = (192000 / 2^20) * 2^(P / 4096)
//   P = round(4096 * (log2(tuning * 1048576 / 192000) + (note - 117) / 12))
// where note = 117 is A-4 (dispatch note offset +60).
#define VCSS_INTERNAL_CLOCK 192000
#define VCSS_DEFAULT_LFO1_RATE 0xAC57 // ~5.0 Hz (ULQ4.12)
#define VCSS_DEFAULT_LFO2_RATE 0x7730 // ~0.5 Hz (ULQ4.12)

const char* regCheatSheetVCSS[]={
  "MasterL", "00",
  "MasterR", "01",
  "IRQEn", "02",
  "IRQStat", "03",
  "ModCtrl1", "04",
  "ModCtrl2", "05",
  "ModCtrl3", "06",
  "ModCtrl4", "07",
  "LFO1Wave", "08",
  "LFO1RateL", "09",
  "LFO1RateH", "0A",
  "LFO2Wave", "0B",
  "LFO2RateL", "0C",
  "LFO2RateH", "0D",
  "VN_PitchL", "40+N*8",
  "VN_PitchH", "41+N*8",
  "VN_Style", "42+N*8",
  "VN_Vel", "43+N*8",
  "VN_Left", "44+N*8",
  "VN_Right", "45+N*8",
  "VN_Status", "46+N*8",
  "VN_Mod", "47+N*8",
  "TM_O1Wave", "80+M*20",
  "TM_O1Atk", "81+M*20",
  "TM_O1Dec", "82+M*20",
  "TM_O1Sus", "83+M*20",
  "TM_O1Rel", "84+M*20",
  "TM_O1Lvl", "85+M*20",
  "TM_O2DetL", "86+M*20",
  "TM_O2DetH", "87+M*20",
  "TM_O2Wave", "88+M*20",
  "TM_O2Atk", "89+M*20",
  "TM_O2Dec", "8A+M*20",
  "TM_O2Sus", "8B+M*20",
  "TM_O2Rel", "8C+M*20",
  "TM_O2Lvl", "8D+M*20",
  "TM_FM", "8E+M*20",
  "TM_FB", "8F+M*20",
  "TM_Noise", "90+M*20",
  "TM_Ring", "91+M*20",
  "TM_Opts", "92+M*20",
  "TM_FltMode", "93+M*20",
  "TM_FltCut", "94+M*20",
  "TM_FltRes", "95+M*20",
  "TM_FltDrv", "96+M*20",
  "TM_EG2Dst", "97+M*20",
  "TM_Mod1Rt", "98+M*20",
  "TM_Mod1Dp", "99+M*20",
  "TM_Mod2Rt", "9A+M*20",
  "TM_Mod2Dp", "9B+M*20",
  "TM_Mod3Rt", "9C+M*20",
  "TM_Mod3Dp", "9D+M*20",
  "TM_Mod4Rt", "9E+M*20",
  "TM_Mod4Dp", "9F+M*20",
  NULL
};

const char** DivPlatformVCSS::getRegisterSheet() {
  return regCheatSheetVCSS;
}

void DivPlatformVCSS::rWrite(uint8_t addr, uint8_t val) {
  if (skipRegisterWrites) return;
  synth.write(addr,val);
  regPool[addr]=synth.read(addr);
  if (dumpWrites) {
    addWrite(addr,val);
  }
}

void DivPlatformVCSS::rWriteGlobal(vcss::GlobalReg8 reg, uint8_t val) {
  rWrite(reg.addr,val);
}

void DivPlatformVCSS::rWriteGlobal(vcss::GlobalReg16 reg, uint16_t val) {
  rWrite(reg.addr,static_cast<uint8_t>(val&0xFF));
  rWrite(static_cast<uint8_t>(reg.addr+1),static_cast<uint8_t>((val>>8)&0xFF));
}

void DivPlatformVCSS::rWriteVoice(uint8_t voice, vcss::VoiceReg8 reg, uint8_t val) {
  rWrite(vcss::voice_addr(voice,reg),val);
}

void DivPlatformVCSS::rWriteVoice(uint8_t voice, vcss::VoiceReg16 reg, uint16_t val) {
  uint8_t base=vcss::voice_addr(voice,reg);
  rWrite(base,static_cast<uint8_t>(val&0xFF));
  rWrite(static_cast<uint8_t>(base+1),static_cast<uint8_t>((val>>8)&0xFF));
}

void DivPlatformVCSS::writeChannelTimbreReg(int ch, uint8_t offset, uint8_t val) {
  if (ch<0 || ch>=vcss::NUM_VOICES) return;
  int slot=chan[ch].timbreSlot;
  if (slot<0 || slot>=numTimbres) slot=0;
  offset&=vcss::TIMBRE_OFFSET_MASK;
  rWrite(vcss::timbre_addr(static_cast<uint8_t>(slot),offset),val);
  timbreSlots[slot].bytes[offset]=val;
  timbreSlots[slot].loaded=true;
  timbreSlots[slot].lastUsedSeq=++timbreAllocSeq;
}

uint8_t DivPlatformVCSS::readChannelTimbreReg(int ch, uint8_t offset) const {
  if (ch<0 || ch>=vcss::NUM_VOICES) return 0;
  int slot=chan[ch].timbreSlot;
  if (slot<0 || slot>=numTimbres) slot=0;
  return timbreSlots[slot].bytes[offset&vcss::TIMBRE_OFFSET_MASK];
}

void DivPlatformVCSS::updateVoiceLevels(int ch) {
  if (ch<0 || ch>=vcss::NUM_VOICES) return;
  if (isMuted[ch]) {
    rWriteVoice(static_cast<uint8_t>(ch),vcss::VOICE_LEFT_LEVEL_OFFSET,0);
    rWriteVoice(static_cast<uint8_t>(ch),vcss::VOICE_RIGHT_LEVEL_OFFSET,0);
    return;
  }
  int v=chan[ch].outVol;
  if (v<0) v=0;
  if (v>vcss::MIXER_LEVEL_MAX) v=vcss::MIXER_LEVEL_MAX;
  int left=(v*chan[ch].panL+127)/255;
  int right=(v*chan[ch].panR+127)/255;
  if (left>vcss::MIXER_LEVEL_MAX) left=vcss::MIXER_LEVEL_MAX;
  if (right>vcss::MIXER_LEVEL_MAX) right=vcss::MIXER_LEVEL_MAX;
  rWriteVoice(static_cast<uint8_t>(ch),vcss::VOICE_LEFT_LEVEL_OFFSET,static_cast<uint8_t>(left));
  rWriteVoice(static_cast<uint8_t>(ch),vcss::VOICE_RIGHT_LEVEL_OFFSET,static_cast<uint8_t>(right));
}

void DivPlatformVCSS::updateVoiceStyle(int ch) {
  if (ch<0 || ch>=vcss::NUM_VOICES) return;
  uint8_t style=static_cast<uint8_t>(
    ((chan[ch].portamento&vcss::VOICE_PORTAMENTO_MASK)<<vcss::VOICE_PORTAMENTO_SHIFT) |
    (chan[ch].timbreSlot&vcss::VOICE_TIMBRE_MASK)
  );
  rWriteVoice(static_cast<uint8_t>(ch),vcss::VOICE_TIMBRE_STYLE_OFFSET,style);
}

int DivPlatformVCSS::calcVcssBaseFreq(int note) const {
  if (note&DIV_NOTE_RAW_FLAG) {
    return note&(~DIV_NOTE_RAW_FLAG);
  }
  if (parent->song.compatFlags.linearPitch) {
    return note<<7;
  }
  return static_cast<int>(std::lround(logPitchAtA4+((double)(note-117)*(4096.0/12.0))));
}

int DivPlatformVCSS::calcVcssFreq(int ch) const {
  if (chan[ch].rawFreq) {
    return CLAMP(chan[ch].baseFreq+chan[ch].pitch2,0,0xffff);
  }
  if (!parent->song.compatFlags.linearPitch) {
    return CLAMP(chan[ch].baseFreq+chan[ch].pitch+chan[ch].pitch2,1,0xffff);
  }
  int linearBase=chan[ch].fixedArp
    ?(chan[ch].baseNoteOverride<<7)
    :(chan[ch].baseFreq+(chan[ch].arpOff<<7));
  double noteSemitones=(double)(linearBase+chan[ch].pitch+chan[ch].pitch2)/128.0;
  int logPitch=static_cast<int>(std::lround(logPitchAtA4+((noteSemitones-117.0)*(4096.0/12.0))));
  return CLAMP(logPitch,1,0xffff);
}

int DivPlatformVCSS::allocateTimbreSlot(int ch, const DivInstrumentVCSS& v) {
  uint8_t packed[vcss::TIMBRE_STRIDE];
  v.packTimbre(packed);

  int chosen=-1;
  if (chan[ch].slotOverride>=0 && chan[ch].slotOverride<numTimbres) {
    chosen=chan[ch].slotOverride;
  } else if (v.timbreSlot>=0 && v.timbreSlot<numTimbres) {
    chosen=v.timbreSlot;
  } else {
    // 1. Reuse an already-loaded slot with identical bytes
    for (int s=0; s<numTimbres; s++) {
      if (timbreSlots[s].loaded && memcmp(timbreSlots[s].bytes,packed,vcss::TIMBRE_STRIDE)==0) {
        chosen=s;
        break;
      }
    }

    // 2. Otherwise pick an idle slot (preferring this channel's current slot if unused by other active voices)
    if (chosen<0) {
      bool slotBusy[MAX_TIMBRES];
      for (int s=0; s<numTimbres; s++) slotBusy[s]=false;
      for (int voice=0; voice<vcss::NUM_VOICES; voice++) {
        if (voice==ch) continue;
        if (chan[voice].active || synth.get_voice_eg1_stage(static_cast<uint8_t>(voice))!=0) {
          int vs=chan[voice].timbreSlot;
          if (vs>=0 && vs<numTimbres) slotBusy[vs]=true;
        }
      }

      if (chan[ch].timbreSlot>=0 && chan[ch].timbreSlot<numTimbres && !slotBusy[chan[ch].timbreSlot]) {
        chosen=chan[ch].timbreSlot;
      } else {
        uint64_t oldestSeq=~uint64_t(0);
        for (int s=0; s<numTimbres; s++) {
          if (!slotBusy[s]) {
            if (!timbreSlots[s].loaded) {
              chosen=s;
              break;
            }
            if (timbreSlots[s].lastUsedSeq<oldestSeq) {
              oldestSeq=timbreSlots[s].lastUsedSeq;
              chosen=s;
            }
          }
        }
      }
    }

    // 3. Fallback: evict least-recently-used hardware slot
    if (chosen<0) {
      uint64_t oldestSeq=~uint64_t(0);
      chosen=0;
      for (int s=0; s<numTimbres; s++) {
        if (timbreSlots[s].lastUsedSeq<oldestSeq) {
          oldestSeq=timbreSlots[s].lastUsedSeq;
          chosen=s;
        }
      }
    }
  }

  for (uint8_t off=0; off<vcss::TIMBRE_STRIDE; off++) {
    if (!timbreSlots[chosen].loaded || timbreSlots[chosen].bytes[off]!=packed[off]) {
      rWrite(vcss::timbre_addr(static_cast<uint8_t>(chosen),off),packed[off]);
      timbreSlots[chosen].bytes[off]=packed[off];
    }
  }
  timbreSlots[chosen].loaded=true;
  timbreSlots[chosen].lastUsedSeq=++timbreAllocSeq;
  chan[ch].timbreSlot=chosen;
  updateVoiceStyle(ch);
  return chosen;
}

void DivPlatformVCSS::applyInstrument(int ch, DivInstrument* ins) {
  DivInstrumentVCSS profile;
  if (ins!=NULL && ins->type==DIV_INS_VCSS) {
    profile=ins->vcss;
  }
  allocateTimbreSlot(ch,profile);
  if (chan[ch].velocityOverride>0) {
    chan[ch].velocity=chan[ch].velocityOverride;
  } else {
    chan[ch].velocity=(profile.velocity>0)?(profile.velocity&vcss::VOICE_VELOCITY_MASK):127;
  }

  if (profile.initLfo1) {
    rWriteGlobal(vcss::GLOBAL_LFO1_WAVE_ADDR,profile.lfo1Wave&vcss::LFO_WAVE_MASK);
    rWriteGlobal(vcss::GLOBAL_LFO1_RATE_ADDR,profile.lfo1Rate);
  }
  if (profile.initLfo2) {
    rWriteGlobal(vcss::GLOBAL_LFO2_WAVE_ADDR,profile.lfo2Wave&vcss::LFO_WAVE_MASK);
    rWriteGlobal(vcss::GLOBAL_LFO2_RATE_ADDR,profile.lfo2Rate);
  }
}

void DivPlatformVCSS::acquire(short** buf, size_t len) {
  for (int v=0; v<vcss::NUM_VOICES; v++) {
    oscBuf[v]->begin(len);
  }

  for (size_t i=0; i<len; i++) {
    VcssMixer::StereoSample s=synth.step_frame();
    buf[0][i]=s.left;
    buf[1][i]=s.right;

    for (int v=0; v<vcss::NUM_VOICES; v++) {
      if (isMuted[v]) {
        oscBuf[v]->putSample(i,0);
      } else {
        const auto& vs=synth.get_voice_samples(static_cast<uint8_t>(v));
        int32_t avg=(static_cast<int32_t>(vs[0])+vs[1]+vs[2]+vs[3])>>2;
        oscBuf[v]->putSample(i,static_cast<short>(avg));
      }
    }
  }

  // Keep live voice status registers reflected in regPool for Register View
  for (uint8_t v=0; v<vcss::NUM_VOICES; v++) {
    uint8_t statAddr=vcss::voice_addr(v,vcss::VOICE_STATUS_OFFSET);
    regPool[statAddr]=synth.read(statAddr);
  }

  for (int v=0; v<vcss::NUM_VOICES; v++) {
    oscBuf[v]->end(len);
  }
}

void DivPlatformVCSS::tick(bool sysTick) {
  for (int i=0; i<vcss::NUM_VOICES; i++) {
    chan[i].std.next();

    if (chan[i].std.vol.had) {
      chan[i].outVol=VOL_SCALE_LINEAR(chan[i].vol&0x7f,MIN(vcss::MIXER_LEVEL_MAX,chan[i].std.vol.val),vcss::MIXER_LEVEL_MAX);
      updateVoiceLevels(i);
    }

    if (NEW_ARP_STRAT) {
      chan[i].handleArp();
    } else if (chan[i].std.arp.had) {
      if (!chan[i].inPorta) {
        int arpNote=parent->calcArp(chan[i].note,chan[i].std.arp.val);
        chan[i].rawFreq=(arpNote&DIV_NOTE_RAW_FLAG)!=0;
        chan[i].baseFreq=calcVcssBaseFreq(arpNote);
      }
      chan[i].freqChanged=true;
    }

    if (chan[i].std.pitch.had) {
      if (chan[i].std.pitch.mode) {
        chan[i].pitch2+=chan[i].std.pitch.val;
        CLAMP_VAR(chan[i].pitch2,-65535,65535);
      } else {
        chan[i].pitch2=chan[i].std.pitch.val;
      }
      chan[i].freqChanged=true;
    }

    if (chan[i].std.panL.had || chan[i].std.panR.had) {
      if (chan[i].std.panL.had) chan[i].panL=static_cast<unsigned char>(CLAMP(chan[i].std.panL.val,0,255));
      if (chan[i].std.panR.had) chan[i].panR=static_cast<unsigned char>(CLAMP(chan[i].std.panR.val,0,255));
      updateVoiceLevels(i);
    }

    // Osc 1 Wave (wave) & Shape (duty)
    if (chan[i].std.wave.had || chan[i].std.duty.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OSC1_WAVE_SHAPE_OFFSET.offset);
      uint8_t w=chan[i].std.wave.had
        ? static_cast<uint8_t>(CLAMP(chan[i].std.wave.val,0,3))
        : static_cast<uint8_t>((cur>>vcss::TIMBRE_WAVE_SHIFT)&vcss::TIMBRE_WAVE_MASK);
      uint8_t sh=chan[i].std.duty.had
        ? static_cast<uint8_t>(CLAMP(chan[i].std.duty.val,0,15))
        : static_cast<uint8_t>(cur&vcss::TIMBRE_SHAPE_MASK);
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC1_WAVE_SHAPE_OFFSET.offset,vcss::pack_wave_shape(w,sh));
    }

    // Osc 2 Wave (ex1) & Shape (ex2)
    if (chan[i].std.ex1.had || chan[i].std.ex2.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OSC2_WAVE_SHAPE_OFFSET.offset);
      uint8_t w=chan[i].std.ex1.had
        ? static_cast<uint8_t>(CLAMP(chan[i].std.ex1.val,0,3))
        : static_cast<uint8_t>((cur>>vcss::TIMBRE_WAVE_SHIFT)&vcss::TIMBRE_WAVE_MASK);
      uint8_t sh=chan[i].std.ex2.had
        ? static_cast<uint8_t>(CLAMP(chan[i].std.ex2.val,0,15))
        : static_cast<uint8_t>(cur&vcss::TIMBRE_SHAPE_MASK);
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC2_WAVE_SHAPE_OFFSET.offset,vcss::pack_wave_shape(w,sh));
    }

    // Filter Cutoff (alg) & Cutoff Slide (20xx/21xx)
    if (chan[i].std.alg.had) {
      int cut=CLAMP(chan[i].std.alg.val,0,vcss::FILTER_CUTOFF_MAX);
      writeChannelTimbreReg(i,vcss::TIMBRE_FILTER_CUTOFF_OFFSET.offset,static_cast<uint8_t>(cut));
    } else if (chan[i].cutoffSlide!=0) {
      int cut=readChannelTimbreReg(i,vcss::TIMBRE_FILTER_CUTOFF_OFFSET.offset)+chan[i].cutoffSlide;
      cut=CLAMP(cut,0,vcss::FILTER_CUTOFF_MAX);
      writeChannelTimbreReg(i,vcss::TIMBRE_FILTER_CUTOFF_OFFSET.offset,static_cast<uint8_t>(cut));
    }

    // Filter Resonance (ex3), Drive (ex4), Mode (ex5: 0=Bypass, 1..6=LPF..Peak)
    if (chan[i].std.ex3.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_FILTER_RESONANCE_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.ex3.val,0,255)));
    }
    if (chan[i].std.ex4.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_FILTER_DRIVE_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.ex4.val,0,vcss::FILTER_DRIVE_MAX)));
    }
    if (chan[i].std.ex5.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_FILTER_MODE_OFFSET.offset);
      int modeVal=CLAMP(chan[i].std.ex5.val,0,6);
      uint8_t next=(modeVal==0)
        ? static_cast<uint8_t>(cur&~vcss::FILTER_ENABLE_BIT)
        : static_cast<uint8_t>((cur&vcss::FILTER_STAGE_BIT)|vcss::FILTER_ENABLE_BIT|((modeVal-1)&vcss::FILTER_TYPE_MASK));
      writeChannelTimbreReg(i,vcss::TIMBRE_FILTER_MODE_OFFSET.offset,next);
    }

    // FM Depth (fms) & Feedback Depth (fb)
    if (chan[i].std.fms.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_FM_DEPTH_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.fms.val,0,255)));
    }
    if (chan[i].std.fb.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_FEEDBACK_DEPTH_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.fb.val,0,255)));
    }

    // Noise Level (ex6) & Ring Level (ex7)
    if (chan[i].std.ex6.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_NOISE_LEVEL_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.ex6.val,0,vcss::LEVEL_UNITY)));
    }
    if (chan[i].std.ex7.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_RING_LEVEL_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.ex7.val,0,vcss::LEVEL_UNITY)));
    }

    // Voice Mod (ams, per-voice $47 signed)
    if (chan[i].std.ams.had) {
      chan[i].voiceMod=static_cast<signed char>(CLAMP(chan[i].std.ams.val,-128,127));
      rWriteVoice(static_cast<uint8_t>(i),vcss::VOICE_MOD_OFFSET,static_cast<uint8_t>(chan[i].voiceMod));
    }

    // Velocity macro (ex8, 1..127)
    if (chan[i].std.ex8.had) {
      chan[i].velocity=static_cast<unsigned char>(CLAMP(chan[i].std.ex8.val,1,127));
      if (chan[i].active && !chan[i].pendingNoteOn) {
        chan[i].pendingLegato=true;
      }
    }

    // Mod Matrix Slot 1 & 2 Depth macros (ex9, ex10, signed -128..127)
    if (chan[i].std.ex9.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_MOD1_DEPTH_OFFSET.offset,static_cast<uint8_t>(static_cast<signed char>(CLAMP(chan[i].std.ex9.val,-128,127))));
    }
    if (chan[i].std.ex10.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_MOD2_DEPTH_OFFSET.offset,static_cast<uint8_t>(static_cast<signed char>(CLAMP(chan[i].std.ex10.val,-128,127))));
    }

    // Per-oscillator macros via op[0] (Osc 1 / EG 1 / Mod 3) & op[1] (Osc 2 / EG 2 / Mod 4)
    if (chan[i].std.op[0].tl.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OSC1_LEVEL_OFFSET.offset);
      uint8_t lvl=static_cast<uint8_t>(CLAMP(chan[i].std.op[0].tl.val,0,vcss::LEVEL_UNITY));
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC1_LEVEL_OFFSET.offset,static_cast<uint8_t>((cur&~vcss::TIMBRE_LEVEL_MASK)|lvl));
    }
    if (chan[i].std.op[1].tl.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OSC2_LEVEL_OFFSET.offset);
      uint8_t lvl=static_cast<uint8_t>(CLAMP(chan[i].std.op[1].tl.val,0,vcss::LEVEL_UNITY));
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC2_LEVEL_OFFSET.offset,static_cast<uint8_t>((cur&~vcss::TIMBRE_LEVEL_MASK)|lvl));
    }
    if (chan[i].std.op[0].ar.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC1_ATTACK_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.op[0].ar.val,0,63)));
    }
    if (chan[i].std.op[0].dr.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC1_DECAY_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.op[0].dr.val,0,63)));
    }
    if (chan[i].std.op[0].sl.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OSC1_SUSTAIN_OFFSET.offset);
      uint8_t sus=static_cast<uint8_t>(CLAMP(chan[i].std.op[0].sl.val,0,vcss::LEVEL_UNITY));
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC1_SUSTAIN_OFFSET.offset,static_cast<uint8_t>((cur&~vcss::TIMBRE_LEVEL_MASK)|sus));
    }
    if (chan[i].std.op[0].rr.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC1_RELEASE_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.op[0].rr.val,0,63)));
    }
    if (chan[i].std.op[1].ar.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC2_ATTACK_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.op[1].ar.val,0,63)));
    }
    if (chan[i].std.op[1].dr.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC2_DECAY_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.op[1].dr.val,0,63)));
    }
    if (chan[i].std.op[1].sl.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OSC2_SUSTAIN_OFFSET.offset);
      uint8_t sus=static_cast<uint8_t>(CLAMP(chan[i].std.op[1].sl.val,0,vcss::LEVEL_UNITY));
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC2_SUSTAIN_OFFSET.offset,static_cast<uint8_t>((cur&~vcss::TIMBRE_LEVEL_MASK)|sus));
    }
    if (chan[i].std.op[1].rr.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_OSC2_RELEASE_OFFSET.offset,static_cast<uint8_t>(CLAMP(chan[i].std.op[1].rr.val,0,63)));
    }
    if (chan[i].std.op[1].mult.had) {
      uint8_t cur=readChannelTimbreReg(i,vcss::TIMBRE_OPTIONS_OFFSET.offset);
      int oct=CLAMP(chan[i].std.op[1].mult.val,-8,7);
      uint8_t next=static_cast<uint8_t>((cur&~vcss::OPT_OSC2_OCTAVE_MASK)|((static_cast<uint8_t>(oct)&0x0F)<<vcss::OPT_OSC2_OCTAVE_SHIFT));
      writeChannelTimbreReg(i,vcss::TIMBRE_OPTIONS_OFFSET.offset,next);
    }
    if (chan[i].std.op[0].am.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_MOD3_DEPTH_OFFSET.offset,static_cast<uint8_t>(static_cast<signed char>(CLAMP(chan[i].std.op[0].am.val,-128,127))));
    }
    if (chan[i].std.op[1].am.had) {
      writeChannelTimbreReg(i,vcss::TIMBRE_MOD4_DEPTH_OFFSET.offset,static_cast<uint8_t>(static_cast<signed char>(CLAMP(chan[i].std.op[1].am.val,-128,127))));
    }

    // Phase reset / Retrigger macro
    if (chan[i].std.phaseReset.had && chan[i].std.phaseReset.val==1 && chan[i].active) {
      chan[i].pendingNoteOn=true;
    }

    if (chan[i].freqChanged || chan[i].pendingNoteOn || chan[i].pendingLegato) {
      chan[i].freq=calcVcssFreq(i);
      rWriteVoice(static_cast<uint8_t>(i),vcss::VOICE_PITCH_OFFSET,static_cast<uint16_t>(chan[i].freq));
      chan[i].freqChanged=false;

      if (chan[i].pendingNoteOn) {
        uint8_t velByte=chan[i].velocity&vcss::VOICE_VELOCITY_MASK;
        if (chan[i].forceLegato) {
          velByte|=vcss::VOICE_LEGATO_BIT;
        }
        rWriteVoice(static_cast<uint8_t>(i),vcss::VOICE_VELOCITY_OFFSET,velByte);
        chan[i].pendingNoteOn=false;
        chan[i].pendingLegato=false;
      } else if (chan[i].active) {
        // Commit pitch or velocity update smoothly without restarting active envelopes
        rWriteVoice(static_cast<uint8_t>(i),vcss::VOICE_VELOCITY_OFFSET,static_cast<uint8_t>(vcss::VOICE_LEGATO_BIT|(chan[i].velocity&vcss::VOICE_VELOCITY_MASK)));
        chan[i].pendingLegato=false;
      }
    }

    if (chan[i].pendingNoteOff) {
      rWriteVoice(static_cast<uint8_t>(i),vcss::VOICE_VELOCITY_OFFSET,0);
      chan[i].pendingNoteOff=false;
    }
  }
}

int DivPlatformVCSS::dispatch(DivCommand c) {
  if (c.chan<0 || c.chan>=vcss::NUM_VOICES) return 0;

  switch (c.cmd) {
    case DIV_CMD_NOTE_ON: {
      DivInstrument* ins=parent->getIns(chan[c.chan].ins,DIV_INS_VCSS);
      if (c.value!=DIV_NOTE_NULL) {
        chan[c.chan].rawFreq=(c.value&DIV_NOTE_RAW_FLAG)!=0;
        chan[c.chan].baseFreq=calcVcssBaseFreq(c.value);
        chan[c.chan].freqChanged=true;
        chan[c.chan].note=c.value;
      }
      chan[c.chan].active=true;
      chan[c.chan].keyOn=true;
      chan[c.chan].pendingNoteOn=true;
      chan[c.chan].pendingNoteOff=false;
      chan[c.chan].macroInit(ins);
      if (!chan[c.chan].std.vol.will) {
        chan[c.chan].outVol=chan[c.chan].vol;
      }
      applyInstrument(c.chan,ins);
      updateVoiceLevels(c.chan);
      chan[c.chan].insChanged=false;
      break;
    }
    case DIV_CMD_NOTE_OFF:
      chan[c.chan].active=false;
      chan[c.chan].keyOff=true;
      chan[c.chan].pendingNoteOn=false;
      chan[c.chan].pendingNoteOff=true;
      chan[c.chan].macroInit(NULL);
      break;
    case DIV_CMD_NOTE_OFF_ENV:
      chan[c.chan].active=false;
      chan[c.chan].keyOff=true;
      chan[c.chan].pendingNoteOn=false;
      chan[c.chan].pendingNoteOff=true;
      chan[c.chan].std.release();
      break;
    case DIV_CMD_ENV_RELEASE:
      chan[c.chan].std.release();
      break;
    case DIV_CMD_INSTRUMENT:
      if (chan[c.chan].ins!=c.value || c.value2==1) {
        chan[c.chan].ins=c.value;
        chan[c.chan].insChanged=true;
      }
      break;
    case DIV_CMD_VOLUME:
      if (chan[c.chan].vol!=c.value) {
        chan[c.chan].vol=CLAMP(c.value,0,vcss::MIXER_LEVEL_MAX);
        if (!chan[c.chan].std.vol.has) {
          chan[c.chan].outVol=chan[c.chan].vol;
          updateVoiceLevels(c.chan);
        }
      }
      break;
    case DIV_CMD_GET_VOLUME:
      return chan[c.chan].vol;
    case DIV_CMD_GET_VOLMAX:
      return vcss::MIXER_LEVEL_MAX;
    case DIV_CMD_PANNING:
      chan[c.chan].panL=static_cast<unsigned char>(CLAMP(c.value,0,255));
      chan[c.chan].panR=static_cast<unsigned char>(CLAMP(c.value2,0,255));
      updateVoiceLevels(c.chan);
      break;
    case DIV_CMD_PITCH:
      chan[c.chan].pitch=c.value;
      chan[c.chan].freqChanged=true;
      break;
    case DIV_CMD_NOTE_PORTA: {
      int destFreq=calcVcssBaseFreq(c.value2);
      bool return2=false;
      if (destFreq>chan[c.chan].baseFreq) {
        chan[c.chan].baseFreq+=c.value;
        if (chan[c.chan].baseFreq>=destFreq) {
          chan[c.chan].baseFreq=destFreq;
          return2=true;
        }
      } else {
        chan[c.chan].baseFreq-=c.value;
        if (chan[c.chan].baseFreq<=destFreq) {
          chan[c.chan].baseFreq=destFreq;
          return2=true;
        }
      }
      chan[c.chan].freqChanged=true;
      if (return2) {
        chan[c.chan].inPorta=false;
        return 2;
      }
      break;
    }
    case DIV_CMD_LEGATO: {
      int legNote=c.value+((HACKY_LEGATO_MESS)?(chan[c.chan].std.arp.val):(0));
      chan[c.chan].rawFreq=(legNote&DIV_NOTE_RAW_FLAG)!=0;
      chan[c.chan].baseFreq=calcVcssBaseFreq(legNote);
      chan[c.chan].freqChanged=true;
      chan[c.chan].note=c.value;
      chan[c.chan].pendingLegato=true;
      break;
    }
    case DIV_CMD_PRE_PORTA:
      if (chan[c.chan].active && c.value2) {
        if (parent->song.compatFlags.resetMacroOnPorta) chan[c.chan].macroInit(parent->getIns(chan[c.chan].ins,DIV_INS_VCSS));
      }
      chan[c.chan].inPorta=c.value;
      break;
    case DIV_CMD_C64_CUTOFF_SLIDE:
      chan[c.chan].cutoffSlide=static_cast<short>(c.value*static_cast<signed char>(c.value2));
      break;
    case DIV_CMD_VCSS_TIMBRE_REG: {
      uint8_t off=static_cast<uint8_t>(c.value&vcss::TIMBRE_OFFSET_MASK);
      uint8_t val=static_cast<uint8_t>(c.value2&0xFF);
      writeChannelTimbreReg(c.chan,off,val);
      break;
    }
    case DIV_CMD_VCSS_GLOBAL_REG: {
      uint8_t addr=static_cast<uint8_t>(c.value&0xFF);
      uint8_t val=static_cast<uint8_t>(c.value2&0xFF);
      if (addr<vcss::UNMAPPED_START_ADDR) {
        rWrite(addr,val);
      }
      break;
    }
    case DIV_CMD_VCSS_VOICE_PARAM: {
      uint8_t val=static_cast<uint8_t>(c.value2&0xFF);
      switch (c.value) {
        case 0: // 10xx: Note velocity (01-7F; 00 = instrument default)
          chan[c.chan].velocityOverride=val&vcss::VOICE_VELOCITY_MASK;
          if (chan[c.chan].velocityOverride>0) {
            chan[c.chan].velocity=chan[c.chan].velocityOverride;
            if (chan[c.chan].active && !chan[c.chan].pendingNoteOn) {
              chan[c.chan].pendingLegato=true;
            }
          }
          break;
        case 1: // 11xx: Hardware portamento rate (00 = off, 01-3F = glide rate)
          chan[c.chan].portamento=val&vcss::VOICE_PORTAMENTO_MASK;
          updateVoiceStyle(c.chan);
          break;
        case 2: // 12xx: Voice Mod controller ($47, signed)
          chan[c.chan].voiceMod=static_cast<signed char>(val);
          rWriteVoice(static_cast<uint8_t>(c.chan),vcss::VOICE_MOD_OFFSET,val);
          break;
        case 3: // 13xx: Timbre slot override (00-03; FF = auto)
          if (val==0xFF) {
            chan[c.chan].slotOverride=-1;
          } else {
            chan[c.chan].slotOverride=val%numTimbres;
            chan[c.chan].timbreSlot=chan[c.chan].slotOverride;
            updateVoiceStyle(c.chan);
          }
          break;
        case 4: // 14xx: Legato trigger mode (00 = normal, 01 = legato)
          chan[c.chan].forceLegato=(val!=0);
          break;
        default:
          break;
      }
      break;
    }
    default:
      break;
  }
  return 1;
}

void DivPlatformVCSS::muteChannel(int ch, bool mute) {
  if (ch<0 || ch>=vcss::NUM_VOICES) return;
  isMuted[ch]=mute;
  updateVoiceLevels(ch);
}

int DivPlatformVCSS::getOutputCount() {
  return 2;
}

bool DivPlatformVCSS::hasSoftPan(int ch) {
  return true;
}

unsigned short DivPlatformVCSS::getPan(int ch) {
  if (ch<0 || ch>=vcss::NUM_VOICES) return 0xffff;
  return (static_cast<unsigned short>(chan[ch].panL)<<8)|chan[ch].panR;
}

SharedChannel* DivPlatformVCSS::getChanState(int ch) {
  return &chan[ch];
}

DivDispatchOscBuffer* DivPlatformVCSS::getOscBuffer(int ch) {
  return oscBuf[ch];
}

DivMacroInt* DivPlatformVCSS::getChanMacroInt(int ch) {
  return &chan[ch].std;
}

unsigned char* DivPlatformVCSS::getRegisterPool() {
  return regPool;
}

int DivPlatformVCSS::getRegisterPoolSize() {
  return vcss::REG_COUNT;
}

void DivPlatformVCSS::notifyInsChange(int ins) {
  DivInstrument* inst=parent->getIns(ins,DIV_INS_VCSS);
  bool updatedSlots[MAX_TIMBRES];
  for (int s=0; s<numTimbres; s++) updatedSlots[s]=false;
  for (int i=0; i<vcss::NUM_VOICES; i++) {
    if (chan[i].ins==ins) {
      chan[i].insChanged=true;
      if (inst!=NULL && inst->type==DIV_INS_VCSS) {
        int slot=chan[i].timbreSlot;
        if (slot>=0 && slot<numTimbres && !updatedSlots[slot]) {
          uint8_t packed[vcss::TIMBRE_STRIDE];
          inst->vcss.packTimbre(packed);
          for (uint8_t off=0; off<vcss::TIMBRE_STRIDE; off++) {
            if (!timbreSlots[slot].loaded || timbreSlots[slot].bytes[off]!=packed[off]) {
              rWrite(vcss::timbre_addr(static_cast<uint8_t>(slot),off),packed[off]);
              timbreSlots[slot].bytes[off]=packed[off];
            }
          }
          timbreSlots[slot].loaded=true;
          updatedSlots[slot]=true;
        }
        if (inst->vcss.initLfo1) {
          rWriteGlobal(vcss::GLOBAL_LFO1_WAVE_ADDR,inst->vcss.lfo1Wave&vcss::LFO_WAVE_MASK);
          rWriteGlobal(vcss::GLOBAL_LFO1_RATE_ADDR,inst->vcss.lfo1Rate);
        }
        if (inst->vcss.initLfo2) {
          rWriteGlobal(vcss::GLOBAL_LFO2_WAVE_ADDR,inst->vcss.lfo2Wave&vcss::LFO_WAVE_MASK);
          rWriteGlobal(vcss::GLOBAL_LFO2_RATE_ADDR,inst->vcss.lfo2Rate);
        }
      }
    }
  }
}

void DivPlatformVCSS::notifyInsDeletion(void* ins) {
  for (int i=0; i<vcss::NUM_VOICES; i++) {
    chan[i].std.notifyInsDeletion((DivInstrument*)ins);
  }
}

void DivPlatformVCSS::notifyPitchTable(int sample) {
  double tuning=(parent->song.tuning>0.0f)?static_cast<double>(parent->song.tuning):440.0;
  logPitchAtA4=4096.0*std::log2(tuning*1048576.0/static_cast<double>(VCSS_INTERNAL_CLOCK));
}

unsigned int DivPlatformVCSS::getMaxFreq(int ch) {
  return 0xffff;
}

void DivPlatformVCSS::poke(unsigned int addr, unsigned short val) {
  uint8_t a=static_cast<uint8_t>(addr&0xFF);
  uint8_t v=static_cast<uint8_t>(val&0xFF);
  rWrite(a,v);
  // Keep timbre slot cache coherent with manual pokes
  if (a>=vcss::TIMBRE0_ADDR) {
    int slot=(a-vcss::TIMBRE0_ADDR)/vcss::TIMBRE_STRIDE;
    int off=(a-vcss::TIMBRE0_ADDR)%vcss::TIMBRE_STRIDE;
    if (slot>=0 && slot<numTimbres) {
      timbreSlots[slot].bytes[off]=v;
      timbreSlots[slot].loaded=true;
    }
  }
}

void DivPlatformVCSS::poke(std::vector<DivRegWrite>& wlist) {
  for (DivRegWrite& i: wlist) {
    poke(i.addr,i.val);
  }
}

void DivPlatformVCSS::forceIns() {
  for (int i=0; i<vcss::NUM_VOICES; i++) {
    chan[i].insChanged=true;
    updateVoiceLevels(i);
    updateVoiceStyle(i);
  }
}

void DivPlatformVCSS::setFlags(const DivConfig& flags) {
  chipClock=VCSS_INTERNAL_CLOCK;
  rate=vcss::SAMPLE_RATE;

  cfgMasterLeft=static_cast<unsigned char>(CLAMP(flags.getInt("masterLeft",vcss::LEVEL_UNITY),0,vcss::MIXER_LEVEL_MAX));
  cfgMasterRight=static_cast<unsigned char>(CLAMP(flags.getInt("masterRight",vcss::LEVEL_UNITY),0,vcss::MIXER_LEVEL_MAX));
  cfgLfo1Wave=static_cast<unsigned char>(flags.getInt("lfo1Wave",vcss::WAVE_TRIANGLE)&vcss::LFO_WAVE_MASK);
  cfgLfo1Rate=static_cast<unsigned short>(CLAMP(flags.getInt("lfo1Rate",VCSS_DEFAULT_LFO1_RATE),0,0xffff));
  cfgLfo2Wave=static_cast<unsigned char>(flags.getInt("lfo2Wave",vcss::WAVE_SINE)&vcss::LFO_WAVE_MASK);
  cfgLfo2Rate=static_cast<unsigned short>(CLAMP(flags.getInt("lfo2Rate",VCSS_DEFAULT_LFO2_RATE),0,0xffff));
  cfgModCtrl[0]=static_cast<signed char>(CLAMP(flags.getInt("modCtrl1",0),-128,127));
  cfgModCtrl[1]=static_cast<signed char>(CLAMP(flags.getInt("modCtrl2",0),-128,127));
  cfgModCtrl[2]=static_cast<signed char>(CLAMP(flags.getInt("modCtrl3",0),-128,127));
  cfgModCtrl[3]=static_cast<signed char>(CLAMP(flags.getInt("modCtrl4",0),-128,127));

  for (int i=0; i<vcss::NUM_VOICES; i++) {
    oscBuf[i]->setRate(rate);
  }

  notifyPitchTable();
}

void DivPlatformVCSS::reset() {
  synth.reset();
  memset(regPool,0,sizeof(regPool));
  timbreAllocSeq=0;
  for (int s=0; s<MAX_TIMBRES; s++) {
    timbreSlots[s]=TimbreSlotState();
  }

  for (int i=0; i<vcss::NUM_VOICES; i++) {
    chan[i]=DivPlatformVCSS::Channel(parent->song.compatFlags.linearPitch);
    chan[i].std.setEngine(parent);
    chan[i].vol=vcss::LEVEL_UNITY;
    chan[i].outVol=vcss::LEVEL_UNITY;
  }

  // Initialize global registers from chip config
  rWriteGlobal(vcss::GLOBAL_MASTER_LEFT_ADDR,cfgMasterLeft);
  rWriteGlobal(vcss::GLOBAL_MASTER_RIGHT_ADDR,cfgMasterRight);
  rWriteGlobal(vcss::GLOBAL_MOD_CONTROL1_ADDR,static_cast<uint8_t>(cfgModCtrl[0]));
  rWriteGlobal(vcss::GLOBAL_MOD_CONTROL2_ADDR,static_cast<uint8_t>(cfgModCtrl[1]));
  rWriteGlobal(vcss::GLOBAL_MOD_CONTROL3_ADDR,static_cast<uint8_t>(cfgModCtrl[2]));
  rWriteGlobal(vcss::GLOBAL_MOD_CONTROL4_ADDR,static_cast<uint8_t>(cfgModCtrl[3]));
  rWriteGlobal(vcss::GLOBAL_LFO1_WAVE_ADDR,cfgLfo1Wave);
  rWriteGlobal(vcss::GLOBAL_LFO1_RATE_ADDR,cfgLfo1Rate);
  rWriteGlobal(vcss::GLOBAL_LFO2_WAVE_ADDR,cfgLfo2Wave);
  rWriteGlobal(vcss::GLOBAL_LFO2_RATE_ADDR,cfgLfo2Rate);

  // Preload Timbre 0 with default init Sine timbre
  DivInstrumentVCSS defaultTimbre;
  uint8_t packed[vcss::TIMBRE_STRIDE];
  defaultTimbre.packTimbre(packed);
  for (uint8_t off=0; off<vcss::TIMBRE_STRIDE; off++) {
    rWrite(vcss::timbre_addr(0,off),packed[off]);
    timbreSlots[0].bytes[off]=packed[off];
  }
  timbreSlots[0].loaded=true;
  timbreSlots[0].lastUsedSeq=++timbreAllocSeq;

  // Initialize per-voice mix levels & styles
  for (int i=0; i<vcss::NUM_VOICES; i++) {
    updateVoiceStyle(i);
    updateVoiceLevels(i);
    rWriteVoice(static_cast<uint8_t>(i),vcss::VOICE_MOD_OFFSET,0);
  }
}

int DivPlatformVCSS::init(DivEngine* p, int channels, int sugRate, const DivConfig& flags) {
  parent=p;
  dumpWrites=false;
  skipRegisterWrites=false;
  numTimbres=vcss::NUM_TIMBRES;
  timbreAllocSeq=0;

  for (int i=0; i<vcss::NUM_VOICES; i++) {
    isMuted[i]=false;
    oscBuf[i]=new DivDispatchOscBuffer;
  }

  setFlags(flags);
  reset();
  return vcss::NUM_VOICES;
}

void DivPlatformVCSS::quit() {
  for (int i=0; i<vcss::NUM_VOICES; i++) {
    delete oscBuf[i];
  }
}

DivPlatformVCSS::~DivPlatformVCSS() {
}
