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

#ifndef _VCSS_H
#define _VCSS_H

#include "../dispatch.h"
#include "vcss_synthesizer.h"
#include <cstdint>

class DivPlatformVCSS: public DivDispatch {
  static constexpr int MAX_TIMBRES = 12; // Future-ready for 12-timbre percussion spec

  struct Channel: public SharedChannel {
    unsigned char panL, panR;
    unsigned char velocity;
    unsigned char velocityOverride; // 0 = use instrument default, 1..127 = sticky 10xx override
    unsigned char portamento;
    signed char voiceMod;
    int timbreSlot;
    int slotOverride; // -1 = auto / instrument pin, 0..numTimbres-1 = sticky 13xx override
    short cutoffSlide;
    bool forceLegato;
    bool pendingNoteOn;
    bool pendingLegato;
    bool pendingNoteOff;
    Channel(bool linear=true):
      SharedChannel(vcss::LEVEL_UNITY,linear),
      panL(255),
      panR(255),
      velocity(127),
      velocityOverride(0),
      portamento(0),
      voiceMod(0),
      timbreSlot(0),
      slotOverride(-1),
      cutoffSlide(0),
      forceLegato(false),
      pendingNoteOn(false),
      pendingLegato(false),
      pendingNoteOff(false) {}
  };

  struct TimbreSlotState {
    uint8_t bytes[vcss::TIMBRE_STRIDE];
    bool loaded;
    uint64_t lastUsedSeq;
    TimbreSlotState():
      loaded(false),
      lastUsedSeq(0) {
      memset(bytes,0,sizeof(bytes));
    }
  };

  Channel chan[vcss::NUM_VOICES];
  DivDispatchOscBuffer* oscBuf[vcss::NUM_VOICES];
  bool isMuted[vcss::NUM_VOICES];
  double logPitchAtA4;

  VcssSynthesizer synth;
  unsigned char regPool[vcss::REG_COUNT];

  int numTimbres;
  TimbreSlotState timbreSlots[MAX_TIMBRES];
  uint64_t timbreAllocSeq;

  // Song / chip config defaults
  unsigned char cfgMasterLeft;
  unsigned char cfgMasterRight;
  unsigned char cfgLfo1Wave;
  unsigned short cfgLfo1Rate;
  unsigned char cfgLfo2Wave;
  unsigned short cfgLfo2Rate;
  signed char cfgModCtrl[4];

  friend void putDispatchChip(void*,int);
  friend void putDispatchChan(void*,int,int);

  void rWrite(uint8_t addr, uint8_t val);
  void rWriteGlobal(vcss::GlobalReg8 reg, uint8_t val);
  void rWriteGlobal(vcss::GlobalReg16 reg, uint16_t val);
  void rWriteVoice(uint8_t voice, vcss::VoiceReg8 reg, uint8_t val);
  void rWriteVoice(uint8_t voice, vcss::VoiceReg16 reg, uint16_t val);
  void writeChannelTimbreReg(int ch, uint8_t offset, uint8_t val);
  uint8_t readChannelTimbreReg(int ch, uint8_t offset) const;

  void updateVoiceLevels(int ch);
  void updateVoiceStyle(int ch);
  int calcVcssBaseFreq(int note) const;
  int calcVcssFreq(int ch) const;
  int allocateTimbreSlot(int ch, const DivInstrumentVCSS& v);
  void applyInstrument(int ch, DivInstrument* ins);

  public:
    void acquire(short** buf, size_t len);
    int dispatch(DivCommand c);
    SharedChannel* getChanState(int chan);
    DivDispatchOscBuffer* getOscBuffer(int chan);
    DivMacroInt* getChanMacroInt(int ch);
    unsigned char* getRegisterPool();
    int getRegisterPoolSize();
    void reset();
    void forceIns();
    void tick(bool sysTick=true);
    void muteChannel(int ch, bool mute);
    int getOutputCount();
    bool hasSoftPan(int ch);
    unsigned short getPan(int ch);
    void setFlags(const DivConfig& flags);
    void notifyInsChange(int ins);
    void notifyInsDeletion(void* ins);
    void notifyPitchTable(int sample=-1);
    unsigned int getMaxFreq(int ch);
    void poke(unsigned int addr, unsigned short val);
    void poke(std::vector<DivRegWrite>& wlist);
    const char** getRegisterSheet();
    int init(DivEngine* parent, int channels, int sugRate, const DivConfig& flags);
    void quit();
    ~DivPlatformVCSS();
};

#endif
