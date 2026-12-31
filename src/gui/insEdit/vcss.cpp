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

#include "insEditCommon.h"
#include "../intConst.h"
#include "IconsFontAwesome4.h"
#include "misc/cpp/imgui_stdlib.h"
#include "vcss_control_latch.h"
#include "vcss_log_to_linear.h"
#include "vcss_registers.h"
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace {

const unsigned char VCSS_U8_0   = 0;
const unsigned char VCSS_U8_1   = 1;
const unsigned char VCSS_U8_15  = 15;
const unsigned char VCSS_U8_63  = 63;
const unsigned char VCSS_U8_95  = 95;
const unsigned char VCSS_U8_127 = 127;
const unsigned char VCSS_U8_237 = vcss::FILTER_CUTOFF_MAX;
const unsigned char VCSS_U8_255 = 255;

const signed char VCSS_S8_MIN     = -128;
const signed char VCSS_S8_MAX     = 127;
const signed char VCSS_S8_OCT_MIN = -8;
const signed char VCSS_S8_OCT_MAX = 7;

const unsigned short VCSS_U16_0   = 0;
const unsigned short VCSS_U16_MAX = 65535;

const char* vcssWaveNames[4]={
  "Sine",
  "Triangle",
  "Sawtooth",
  "Square"
};

const char* vcssOscModeNames[4]={
  "Sync (Reset on Note-On)",
  "One-Shot",
  "Random Phase",
  "Free Run"
};

const char* vcssEgModeNames[4]={
  "Gated (Hold Sustain)",
  "One-Shot Release",
  "Auto-Release (AD)",
  "One-Shot Cut"
};

const char* vcssFilterStageNames[2]={
  "1st Stage (12 dB/oct)",
  "2nd Stage (24 dB/oct)"
};

const char* vcssFilterTypeNames[6]={
  "Low-Pass (LPF)",
  "High-Pass (HPF)",
  "Band-Pass (BPF)",
  "Notch",
  "All-Pass",
  "Peak"
};

const char* vcssNoiseClockNames[2]={
  "48 kHz Tick",
  "Osc 2 Rollover (Pitch-Tracked)"
};

const char* vcssRingRouteNames[2]={
  "Osc 1 x Osc 2",
  "Osc 1 x Noise"
};

const char* vcssModSourceNames[16]={
  "None",
  "Pitch (Key Track)",
  "Velocity",
  "Inverse Velocity",
  "Random (S&H)",
  "EG 1",
  "EG 2",
  "LFO 1",
  "LFO 2",
  "Osc 2",
  "Noise",
  "Voice Mod",
  "Mod Ctrl 1",
  "Mod Ctrl 2",
  "Mod Ctrl 3",
  "Mod Ctrl 4"
};

const char* vcssModDestNames[16]={
  "None",
  "Voice Level",
  "Osc 1 Level",
  "Osc 2 Level",
  "Osc 1 Shape",
  "Osc 2 Shape",
  "FM Depth",
  "Feedback Depth",
  "Filter Cutoff",
  "Filter Resonance",
  "Filter Drive",
  "Mod 2 Depth (Chain)",
  "Mod 4 Depth (Chain)",
  "Pitch (Shared)",
  "Osc 1 Detune",
  "Osc 2 Detune"
};

const char* vcssTimbreSlotNames[5]={
  "Auto",
  "Slot 0 ($80-$9F)",
  "Slot 1 ($A0-$BF)",
  "Slot 2 ($C0-$DF)",
  "Slot 3 ($E0-$FF)"
};

// Exact hardware math helpers matching extern/vcss DSP headers

double vcssAttackTimeMs(unsigned char rate) {
  rate&=0x3F;
  double stepBase=(double)VcssLogToLinear<4,2,0,22,4,2,false,true>::convert(rate);
  // Octaves 0..1: 0x1000000 units at attack_shift = 6
  double samples=(double)0x1000000u/(stepBase*64.0);
  // Octaves 2..7: 0x0800000 units each at attack_shift = (7 - oct)
  for (int oct=2; oct<=7; oct++) {
    samples+=(double)0x0800000u/(stepBase*std::ldexp(1.0,7-oct));
  }
  return (samples/48000.0)*1000.0;
}

double vcssDecayReleaseTimeMs(unsigned char rate) {
  rate&=0x3F;
  double stepBase=(double)VcssLogToLinear<4,2,0,22,4,2,false,true>::convert(rate);
  double step=stepBase*4.0; // attack_shift = 2
  double samples=(double)0x4000000u/step;
  return (samples/48000.0)*1000.0;
}

String formatTimeMs(double ms) {
  if (ms>=1000.0) {
    return fmt::sprintf("%.2f s",ms/1000.0);
  } else if (ms>=10.0) {
    return fmt::sprintf("%.1f ms",ms);
  }
  return fmt::sprintf("%.2f ms",ms);
}

double vcssLevelGain(unsigned char raw6) {
  uint8_t latched=VcssControlLatch::latch_level6(raw6);
  if (latched==0) return 0.0;
  // ULQ4.3+8 -> UQ1.10 (1024 = 1.0x), 8 steps per octave (6.02 dB)
  uint32_t fixed=(VcssLogToLinear<4,7,8,19,14,2,true,true>::convert((uint32_t)latched<<4)>>4)&0x7FFu;
  return (double)fixed/1024.0;
}

String formatLevelDb(unsigned char raw6) {
  if ((raw6&0x3F)==0) return "0 (-inf dB)";
  double g=vcssLevelGain(raw6);
  double db=(g>0.0)?(20.0*std::log10(g)):-99.0;
  return fmt::sprintf("%u (%.1f dB)",(unsigned)(raw6&0x3F),db);
}

double vcssDriveGain(unsigned char raw7) {
  uint8_t latched=VcssControlLatch::latch_drive7(raw7);
  if (latched==0) return 0.0;
  // ULQ4.3+8 -> UQ5.8 (256 = 1.0x, 4096 = 16.0x)
  uint32_t fixed=(VcssLogToLinear<4,7,8,19,14,2,true,true>::convert((uint32_t)latched<<4)>>6)&0x1FFFu;
  return (double)fixed/256.0;
}

String formatDrive(unsigned char raw7) {
  if ((raw7&0x7F)==0) return "0 (Mute)";
  double g=vcssDriveGain(raw7);
  double db=(g>0.0)?(20.0*std::log10(g)):-99.0;
  return fmt::sprintf("%u (%.2fx / %+.1f dB)",(unsigned)(raw7&0x7F),g,db);
}

double vcssCutoffHz(unsigned char cutoff) {
  uint32_t aVal=VcssLogToLinear<3,5,8,11,11,2,true,true>::convert(cutoff)&0x7FFu;
  double aNorm=(double)aVal/2048.0;
  double half=aNorm*0.5;
  if (half>0.9999) half=0.9999;
  return (192000.0/3.14159265358979323846)*std::asin(half);
}

String formatCutoff(unsigned char cutoff) {
  double hz=vcssCutoffHz(cutoff);
  if (hz>=1000.0) {
    return fmt::sprintf("%u (%.2f kHz)",(unsigned)cutoff,hz/1000.0);
  }
  return fmt::sprintf("%u (%.0f Hz)",(unsigned)cutoff,hz);
}

double vcssFmCycles(unsigned char raw) {
  uint16_t latched=VcssControlLatch::latch_depth8(raw);
  if (latched==0) return 0.0;
  uint32_t fixed=(VcssLogToLinear<4,7,8,19,14,2,true,true>::convert((uint32_t)latched<<2)>>1)&0x3FFFu;
  return (double)fixed/2048.0;
}

double vcssFbCycles(unsigned char raw) {
  uint16_t latched=VcssControlLatch::latch_depth8(raw);
  if (latched==0) return 0.0;
  uint32_t fixed=(VcssLogToLinear<4,7,8,19,14,2,true,true>::convert((uint32_t)latched<<2)>>1)&0x3FFFu;
  return (double)fixed/4096.0;
}

double vcssModDepthNormalized(signed char d) {
  if (d==0) return 0.0;
  int absD=(d<0)?(-static_cast<int>(d)):static_cast<int>(d);
  double sign=(d<0)?-1.0:1.0;
  if (absD>=127) return sign;
  int q215=(absD*(absD+2))<<1;
  return sign*((double)q215/32768.0);
}

double vcssLfoHz(unsigned short rate) {
  uint32_t rateLin=VcssLogToLinear<4,12,0,24,6,4,true,true>::convert(rate);
  uint32_t phaseStep=(rateLin>>4)>>2;
  return (double)phaseStep*48000.0/16777216.0;
}

// Interactive draggable visual ADSR envelope editor
bool drawVcssAdsrGraph(
  const char* id,
  unsigned char& attack,
  unsigned char& decay,
  unsigned char& sustain,
  unsigned char& release,
  unsigned char egMode,
  bool cycle,
  float dpiScale,
  ImU32 lineCol,
  ImU32 fillCol
) {
  bool changed=false;
  const float graphH=118.0f*dpiScale;
  const float availW=MAX(140.0f*dpiScale,ImGui::GetContentRegionAvail().x);
  ImVec2 p0=ImGui::GetCursorScreenPos();
  ImVec2 p1(p0.x+availW,p0.y+graphH);

  ImGui::InvisibleButton(id,ImVec2(availW,graphH));
  bool hovered=ImGui::IsItemHovered();
  bool active=ImGui::IsItemActive();
  ImGuiID widgetId=ImGui::GetItemID();

  const float padX=10.0f*dpiScale;
  const float padY=10.0f*dpiScale;
  const float xMin=p0.x+padX;
  const float xMax=p1.x-padX;
  const float yTop=p0.y+padY;
  const float yBot=p1.y-padY;
  const float innerW=MAX(1.0f,xMax-xMin);
  const float innerH=MAX(1.0f,yBot-yTop);

  // Horizontal budget: Attack 27%, Decay 27%, Sustain hold 19%, Release 27%
  const float segA=innerW*0.27f;
  const float segD=innerW*0.27f;
  const float segS=innerW*0.19f;
  const float segR=innerW*0.27f;

  // Higher rate = faster = shorter horizontal width
  float aFrac=1.0f-(float)(attack&0x3F)/63.0f;
  float dFrac=1.0f-(float)(decay&0x3F)/63.0f;
  float sFrac=(float)(sustain&0x3F)/63.0f;
  float rFrac=1.0f-(float)(release&0x3F)/63.0f;

  float xA=xMin+aFrac*segA;
  float xD=xA+dFrac*segD;
  float yS=yBot-sFrac*innerH;
  float xS=xD+((egMode==vcss::EG_MODE_AUTO_RELEASE || (sustain==0 && !cycle))?(segS*0.2f):segS);
  float xR=(egMode==vcss::EG_MODE_ONESHOT_CUT)?xS:(xS+rFrac*segR);

  ImVec2 ptStart(xMin,yBot);
  ImVec2 ptA(xA,yTop);
  ImVec2 ptD(xD,yS);
  ImVec2 ptS(xS,yS);
  ImVec2 ptR(xR,yBot);

  // Drag state per widget
  static ImGuiID dragWidget=0;
  static int dragHandle=-1; // 0=A, 1=D/S, 2=R

  ImVec2 mouse=ImGui::GetIO().MousePos;
  auto dist2=[](ImVec2 a, ImVec2 b) -> float {
    float dx=a.x-b.x;
    float dy=a.y-b.y;
    return dx*dx+dy*dy;
  };

  int hoverHandle=-1;
  float grabR=13.0f*dpiScale;
  if (hovered || (active && dragWidget==widgetId)) {
    if (active && dragWidget==widgetId) {
      hoverHandle=dragHandle;
    } else {
      float dA=dist2(mouse,ptA);
      float dD=dist2(mouse,ptD);
      float dR=dist2(mouse,ptR);
      float best=grabR*grabR;
      if (dA<best) { best=dA; hoverHandle=0; }
      if (dD<best) { best=dD; hoverHandle=1; }
      if (dR<best) { best=dR; hoverHandle=2; }
    }
  }

  if (ImGui::IsItemActivated()) {
    dragWidget=widgetId;
    if (hoverHandle>=0) {
      dragHandle=hoverHandle;
    } else {
      // Clicking anywhere in a stage selects nearest handle
      float dA=dist2(mouse,ptA);
      float dD=dist2(mouse,ptD);
      float dR=dist2(mouse,ptR);
      if (dA<=dD && dA<=dR) dragHandle=0;
      else if (dD<=dR) dragHandle=1;
      else dragHandle=2;
    }
  }

  if (active && dragWidget==widgetId && dragHandle>=0) {
    if (dragHandle==0) {
      float newFrac=CLAMP((mouse.x-xMin)/segA,0.0f,1.0f);
      unsigned char newAtk=(unsigned char)CLAMP((int)std::lround((1.0f-newFrac)*63.0f),0,63);
      if (newAtk!=attack) { attack=newAtk; changed=true; }
    } else if (dragHandle==1) {
      float newDFrac=CLAMP((mouse.x-xA)/segD,0.0f,1.0f);
      float newSFrac=CLAMP((yBot-mouse.y)/innerH,0.0f,1.0f);
      unsigned char newDec=(unsigned char)CLAMP((int)std::lround((1.0f-newDFrac)*63.0f),0,63);
      unsigned char newSus=(unsigned char)CLAMP((int)std::lround(newSFrac*63.0f),0,63);
      if (newDec!=decay) { decay=newDec; changed=true; }
      if (newSus!=sustain) { sustain=newSus; changed=true; }
    } else if (dragHandle==2) {
      float newRFrac=CLAMP((mouse.x-xS)/segR,0.0f,1.0f);
      unsigned char newRel=(unsigned char)CLAMP((int)std::lround((1.0f-newRFrac)*63.0f),0,63);
      if (newRel!=release) { release=newRel; changed=true; }
    }
    // Recompute handle coords immediately after drag edit
    aFrac=1.0f-(float)(attack&0x3F)/63.0f;
    dFrac=1.0f-(float)(decay&0x3F)/63.0f;
    sFrac=(float)(sustain&0x3F)/63.0f;
    rFrac=1.0f-(float)(release&0x3F)/63.0f;
    xA=xMin+aFrac*segA;
    xD=xA+dFrac*segD;
    yS=yBot-sFrac*innerH;
    xS=xD+((egMode==vcss::EG_MODE_AUTO_RELEASE || (sustain==0 && !cycle))?(segS*0.2f):segS);
    xR=(egMode==vcss::EG_MODE_ONESHOT_CUT)?xS:(xS+rFrac*segR);
    ptA=ImVec2(xA,yTop);
    ptD=ImVec2(xD,yS);
    ptS=ImVec2(xS,yS);
    ptR=ImVec2(xR,yBot);
  }

  if (ImGui::IsItemDeactivated() && dragWidget==widgetId) {
    dragWidget=0;
    dragHandle=-1;
  }

  // Render canvas
  ImDrawList* dl=ImGui::GetWindowDrawList();
  dl->AddRectFilled(p0,p1,ImGui::GetColorU32(ImGuiCol_FrameBg),4.0f*dpiScale);
  dl->AddRect(p0,p1,ImGui::GetColorU32(ImGuiCol_Border),4.0f*dpiScale);

  // Horizontal dB grid lines (0, -12, -24, -36, -48 dB)
  ImU32 gridCol=ImGui::GetColorU32(ImGuiCol_TextDisabled,0.22f);
  for (int g=0; g<=4; g++) {
    float gy=yTop+(innerH*g)/4.0f;
    dl->AddLine(ImVec2(xMin,gy),ImVec2(xMax,gy),gridCol,1.0f);
  }

  // Build polyline points with slight convex attack & concave decay/release feel
  ImVec2 poly[64];
  int nPts=0;
  poly[nPts++]=ptStart;
  for (int k=1; k<=10; k++) {
    float t=(float)k/10.0f;
    float curve=std::pow(t,0.75f);
    poly[nPts++]=ImVec2(ptStart.x+(ptA.x-ptStart.x)*t,yBot-curve*innerH);
  }
  for (int k=1; k<=10; k++) {
    float t=(float)k/10.0f;
    float curve=std::pow(1.0f-t,1.35f);
    float y=yS+(yTop-yS)*curve;
    poly[nPts++]=ImVec2(ptA.x+(ptD.x-ptA.x)*t,y);
  }
  poly[nPts++]=ptS;
  if (egMode==vcss::EG_MODE_ONESHOT_CUT) {
    poly[nPts++]=ImVec2(ptS.x,yBot);
  } else {
    for (int k=1; k<=10; k++) {
      float t=(float)k/10.0f;
      float curve=std::pow(1.0f-t,1.35f);
      float y=yBot-(yBot-yS)*curve;
      poly[nPts++]=ImVec2(ptS.x+(ptR.x-ptS.x)*t,y);
    }
  }

  // Translucent shaded fill under curve (vertical quads)
  for (int k=0; k<nPts-1; k++) {
    dl->AddQuadFilled(
      poly[k],
      poly[k+1],
      ImVec2(poly[k+1].x,yBot),
      ImVec2(poly[k].x,yBot),
      fillCol
    );
  }

  // Draw curve outline
  dl->AddPolyline(poly,nPts,lineCol,0,2.2f*dpiScale);

  // Subtle vertical stage separator at Gate-Off (ptS)
  ImU32 gateCol=ImGui::GetColorU32(ImGuiCol_TextDisabled,0.45f);
  dl->AddLine(ImVec2(ptS.x,yTop),ImVec2(ptS.x,yBot),gateCol,1.0f);

  // Optional cycle indicator badge for EG 2
  if (cycle) {
    dl->AddText(ImVec2(p1.x-48.0f*dpiScale,p0.y+3.0f*dpiScale),lineCol,"CYCLE");
  }

  // Draw draggable control handles
  ImVec2 handles[3]={ptA,ptD,ptR};
  for (int h=0; h<3; h++) {
    bool isHot=(hoverHandle==h);
    float r=(isHot?6.0f:4.5f)*dpiScale;
    dl->AddCircleFilled(handles[h],r,isHot?IM_COL32(255,255,255,255):lineCol);
    dl->AddCircle(handles[h],r,IM_COL32(20,20,24,220),0,1.5f*dpiScale);
  }

  // Interactive tooltip on hover / drag
  if (hovered || (active && dragWidget==widgetId)) {
    if (hoverHandle==0) {
      ImGui::SetTooltip("Attack: %u (%s)\nDrag left/right to adjust",(unsigned)attack,formatTimeMs(vcssAttackTimeMs(attack)).c_str());
    } else if (hoverHandle==1) {
      ImGui::SetTooltip("Decay: %u (%s)\nSustain: %s\nDrag horizontally (Decay) / vertically (Sustain)",(unsigned)decay,formatTimeMs(vcssDecayReleaseTimeMs(decay)).c_str(),formatLevelDb(sustain).c_str());
    } else if (hoverHandle==2) {
      ImGui::SetTooltip("Release: %u (%s)\nDrag left/right to adjust",(unsigned)release,formatTimeMs(vcssDecayReleaseTimeMs(release)).c_str());
    } else {
      ImGui::SetTooltip("A: %s  D: %s  S: %s  R: %s\nDrag handles to edit envelope",
        formatTimeMs(vcssAttackTimeMs(attack)).c_str(),
        formatTimeMs(vcssDecayReleaseTimeMs(decay)).c_str(),
        formatLevelDb(sustain).c_str(),
        formatTimeMs(vcssDecayReleaseTimeMs(release)).c_str()
      );
    }
  }

  return changed;
}

// Mini SVF frequency response preview (illustrative shape for selected type/stage/cutoff/res)
void drawVcssFilterPreview(
  bool enabled,
  unsigned char stage,
  unsigned char type,
  unsigned char cutoff,
  unsigned char resonance,
  float dpiScale,
  ImU32 lineCol,
  ImU32 fillCol
) {
  const float h=72.0f*dpiScale;
  const float w=MAX(140.0f*dpiScale,ImGui::GetContentRegionAvail().x);
  ImVec2 p0=ImGui::GetCursorScreenPos();
  ImVec2 p1(p0.x+w,p0.y+h);
  ImGui::Dummy(ImVec2(w,h));

  ImDrawList* dl=ImGui::GetWindowDrawList();
  dl->AddRectFilled(p0,p1,ImGui::GetColorU32(ImGuiCol_FrameBg),4.0f*dpiScale);
  dl->AddRect(p0,p1,ImGui::GetColorU32(ImGuiCol_Border),4.0f*dpiScale);

  const float padX=8.0f*dpiScale;
  const float padY=8.0f*dpiScale;
  const float x0=p0.x+padX;
  const float x1=p1.x-padX;
  const float yTop=p0.y+padY;
  const float yBot=p1.y-padY;
  const float yMid=yTop+(yBot-yTop)*0.45f;

  ImU32 gridCol=ImGui::GetColorU32(ImGuiCol_TextDisabled,0.25f);
  dl->AddLine(ImVec2(x0,yMid),ImVec2(x1,yMid),gridCol,1.0f);

  if (!enabled) {
    dl->AddLine(ImVec2(x0,yMid),ImVec2(x1,yMid),ImGui::GetColorU32(ImGuiCol_TextDisabled),2.0f*dpiScale);
    dl->AddText(ImVec2(x0+4.0f*dpiScale,yTop),ImGui::GetColorU32(ImGuiCol_TextDisabled),"Bypassed (Flat)");
    return;
  }

  double fc=vcssCutoffHz(cutoff);
  double logMin=std::log10(20.0);
  double logMax=std::log10(20000.0);
  double d=MAX(0.08,2.0-(double)resonance/128.0);
  double q=1.0/d;
  int stages=(stage==0)?1:2;

  const int N=64;
  ImVec2 pts[N];
  for (int i=0; i<N; i++) {
    double u=(double)i/(double)(N-1);
    double f=std::pow(10.0,logMin+u*(logMax-logMin));
    double r=f/MAX(15.0,fc);
    double r2=r*r;
    double denom=std::sqrt((1.0-r2)*(1.0-r2)+(r/q)*(r/q));
    double mag=1.0;
    switch (type) {
      case vcss::FILTER_LPF: mag=1.0/denom; break;
      case vcss::FILTER_HPF: mag=r2/denom; break;
      case vcss::FILTER_BPF: mag=(r/q)/denom; break;
      case vcss::FILTER_NOTCH: mag=std::fabs(1.0-r2)/denom; break;
      case vcss::FILTER_ALLPASS: mag=1.0; break;
      case vcss::FILTER_PEAK: mag=std::sqrt((1.0-r2)*(1.0-r2)+((r*1.8)/q)*((r*1.8)/q))/denom; break;
      default: mag=1.0/denom; break;
    }
    if (stages==2 && type!=vcss::FILTER_ALLPASS) {
      mag*=mag;
    }
    double db=(mag>1e-4)?(20.0*std::log10(mag)):-48.0;
    // Map -36 dB .. +18 dB to yBot .. yTop
    float norm=CLAMP((float)((db+36.0)/54.0),0.0f,1.0f);
    pts[i]=ImVec2(x0+(float)u*(x1-x0),yBot-norm*(yBot-yTop));
  }

  for (int i=0; i<N-1; i++) {
    dl->AddQuadFilled(pts[i],pts[i+1],ImVec2(pts[i+1].x,yBot),ImVec2(pts[i].x,yBot),fillCol);
  }
  dl->AddPolyline(pts,N,lineCol,0,2.0f*dpiScale);

  // Cutoff marker line
  double fcU=CLAMP((std::log10(CLAMP(fc,20.0,20000.0))-logMin)/(logMax-logMin),0.0,1.0);
  float fcX=x0+(float)fcU*(x1-x0);
  dl->AddLine(ImVec2(fcX,yTop),ImVec2(fcX,yBot),ImGui::GetColorU32(ImGuiCol_TextDisabled,0.55f),1.0f);
}

String vcssSanitizeLabel(const String& name) {
  String out;
  bool lastUnderscore=false;
  for (size_t i=0; i<name.size(); i++) {
    unsigned char c=(unsigned char)name[i];
    if (std::isalnum(c)) {
      out+=(char)std::tolower(c);
      lastUnderscore=false;
    } else if (!out.empty() && !lastUnderscore) {
      out+='_';
      lastUnderscore=true;
    }
  }
  while (!out.empty() && out.back()=='_') {
    out.pop_back();
  }
  if (out.empty()) {
    return "vcss_patch";
  }
  if (std::isdigit((unsigned char)out[0])) {
    out="vcss_"+out;
  }
  return out;
}

String vcssFormatHex(const unsigned char packed[32]) {
  String out;
  for (int i=0; i<32; i++) {
    if (i>0) out+=' ';
    out+=fmt::sprintf("%02X",packed[i]);
  }
  return out;
}

String vcssFormatCa65(const unsigned char packed[32], const String& insName) {
  String label=vcssSanitizeLabel(insName);
  String out;
  out+=fmt::sprintf("%s:\n",label.c_str());
  out+=fmt::sprintf(
    "    .byte $%02X, $%02X, $%02X, $%02X, $%02X, $%02X          ; +0..5:   Osc 1 (wave/shape, A, D, S, R, level)\n",
    packed[0],packed[1],packed[2],packed[3],packed[4],packed[5]
  );
  out+=fmt::sprintf(
    "    .byte $%02X, $%02X, $%02X, $%02X, $%02X, $%02X, $%02X, $%02X ; +6..13:  Osc 2 (detune L/H, wave/shape, A, D, S, R, level)\n",
    packed[6],packed[7],packed[8],packed[9],packed[10],packed[11],packed[12],packed[13]
  );
  out+=fmt::sprintf(
    "    .byte $%02X, $%02X, $%02X, $%02X, $%02X                ; +14..18: FM, feedback, noise, ring, options\n",
    packed[14],packed[15],packed[16],packed[17],packed[18]
  );
  out+=fmt::sprintf(
    "    .byte $%02X, $%02X, $%02X, $%02X, $%02X                ; +19..23: Filter (mode, cutoff, res, drive), EG2 dest\n",
    packed[19],packed[20],packed[21],packed[22],packed[23]
  );
  out+=fmt::sprintf(
    "    .byte $%02X, $%02X, $%02X, $%02X, $%02X, $%02X, $%02X, $%02X ; +24..31: Mod matrix slots 1..4 (route, depth)\n",
    packed[24],packed[25],packed[26],packed[27],packed[28],packed[29],packed[30],packed[31]
  );
  return out;
}

String vcssFormatBasicData(const unsigned char packed[32], const String& insName, int startLine, int step) {
  if (startLine<0) startLine=0;
  if (step<1) step=1;
  String remName;
  for (size_t i=0; i<insName.size(); i++) {
    unsigned char c=(unsigned char)insName[i];
    if (c>=32 && c<127) {
      remName+=(char)std::toupper(c);
    }
  }
  if (remName.empty()) {
    remName="VCSS PATCH";
  }
  String out;
  out+=fmt::sprintf("%d REM %s\n",startLine,remName.c_str());
  out+=fmt::sprintf(
    "%d DATA %u,%u,%u,%u,%u,%u\n",
    startLine+step*1,
    packed[0],packed[1],packed[2],packed[3],packed[4],packed[5]
  );
  out+=fmt::sprintf(
    "%d DATA %u,%u,%u,%u,%u,%u,%u,%u\n",
    startLine+step*2,
    packed[6],packed[7],packed[8],packed[9],packed[10],packed[11],packed[12],packed[13]
  );
  out+=fmt::sprintf(
    "%d DATA %u,%u,%u,%u,%u\n",
    startLine+step*3,
    packed[14],packed[15],packed[16],packed[17],packed[18]
  );
  out+=fmt::sprintf(
    "%d DATA %u,%u,%u,%u,%u\n",
    startLine+step*4,
    packed[19],packed[20],packed[21],packed[22],packed[23]
  );
  out+=fmt::sprintf(
    "%d DATA %u,%u,%u,%u,%u,%u,%u,%u\n",
    startLine+step*5,
    packed[24],packed[25],packed[26],packed[27],packed[28],packed[29],packed[30],packed[31]
  );
  return out;
}

bool vcssStrCaseEq(const String& a, const char* b) {
  size_t i=0;
  for (; i<a.size() && b[i]; i++) {
    if (std::tolower((unsigned char)a[i])!=std::tolower((unsigned char)b[i])) {
      return false;
    }
  }
  return i==a.size() && b[i]=='\0';
}

bool vcssParsePatchText(const char* text, unsigned char out[32], String& errMsg) {
  if (text==NULL || !text[0]) {
    errMsg="Clipboard is empty.";
    return false;
  }

  std::vector<String> tokens;
  bool hasPrefixedHex=false;
  bool hasUnprefixedHexLetter=false;

  const char* p=text;
  while (*p) {
    const char* lineStart=p;
    while (*p && *p!='\n' && *p!='\r') p++;
    String line(lineStart,(size_t)(p-lineStart));
    while (*p=='\n' || *p=='\r') p++;

    // Strip ; and // comments
    size_t semi=line.find(';');
    if (semi!=String::npos) line.resize(semi);
    size_t slash=line.find("//");
    if (slash!=String::npos) line.resize(slash);

    // Skip leading whitespace
    size_t idx=0;
    while (idx<line.size() && std::isspace((unsigned char)line[idx])) idx++;
    if (idx>=line.size()) continue;

    // Handle BASIC line numbers followed by REM or DATA
    if (std::isdigit((unsigned char)line[idx])) {
      size_t numEnd=idx;
      while (numEnd<line.size() && std::isdigit((unsigned char)line[numEnd])) numEnd++;
      size_t kwStart=numEnd;
      while (kwStart<line.size() && std::isspace((unsigned char)line[kwStart])) kwStart++;
      size_t kwEnd=kwStart;
      while (kwEnd<line.size() && std::isalpha((unsigned char)line[kwEnd])) kwEnd++;
      String kw=line.substr(kwStart,kwEnd-kwStart);
      if (vcssStrCaseEq(kw,"rem")) {
        continue;
      }
      if (vcssStrCaseEq(kw,"data")) {
        idx=kwEnd;
      }
    } else {
      // Check unnumbered REM
      size_t kwEnd=idx;
      while (kwEnd<line.size() && std::isalpha((unsigned char)line[kwEnd])) kwEnd++;
      String kw=line.substr(idx,kwEnd-idx);
      if (vcssStrCaseEq(kw,"rem") && (kwEnd>=line.size() || std::isspace((unsigned char)line[kwEnd]))) {
        continue;
      }
    }

    // Skip label prefix ending in ':' (e.g., "saw_lead:")
    size_t colon=line.find(':',idx);
    if (colon!=String::npos) {
      idx=colon+1;
    }

    // Tokenize remainder on whitespace, commas, brackets, equals
    while (idx<line.size()) {
      while (idx<line.size() && (std::isspace((unsigned char)line[idx]) ||
             line[idx]==',' || line[idx]=='{' || line[idx]=='}' ||
             line[idx]=='[' || line[idx]==']' || line[idx]=='=')) {
        idx++;
      }
      if (idx>=line.size()) break;
      size_t tokStart=idx;
      while (idx<line.size() && !std::isspace((unsigned char)line[idx]) &&
             line[idx]!=',' && line[idx]!='{' && line[idx]!='}' &&
             line[idx]!='[' && line[idx]!=']' && line[idx]!='=') {
        idx++;
      }
      String tok=line.substr(tokStart,idx-tokStart);
      if (tok.empty()) continue;

      // Ignore common assembler / BASIC / C directives
      if (vcssStrCaseEq(tok,".byte") || vcssStrCaseEq(tok,".byt") ||
          vcssStrCaseEq(tok,".db") || vcssStrCaseEq(tok,"db") ||
          vcssStrCaseEq(tok,"fcb") || vcssStrCaseEq(tok,"data") ||
          vcssStrCaseEq(tok,"const") || vcssStrCaseEq(tok,"unsigned") ||
          vcssStrCaseEq(tok,"char") || vcssStrCaseEq(tok,"uint8_t")) {
        continue;
      }

      if (tok[0]=='$' || (tok.size()>2 && tok[0]=='0' && (tok[1]=='x' || tok[1]=='X'))) {
        hasPrefixedHex=true;
        tokens.push_back(tok);
      } else {
        bool allHex=true;
        bool hasAlpha=false;
        for (size_t i=0; i<tok.size(); i++) {
          unsigned char c=(unsigned char)tok[i];
          if (!std::isxdigit(c)) {
            allHex=false;
            break;
          }
          if (std::isalpha(c)) hasAlpha=true;
        }
        if (allHex) {
          if (hasAlpha) hasUnprefixedHexLetter=true;
          tokens.push_back(tok);
        }
      }
    }
  }

  bool assumeRawHex=(!hasPrefixedHex && hasUnprefixedHexLetter);
  std::vector<unsigned char> parsed;
  parsed.reserve(tokens.size());

  for (size_t i=0; i<tokens.size(); i++) {
    const String& tok=tokens[i];
    const char* numStr=tok.c_str();
    int base=10;
    if (tok[0]=='$') {
      numStr=tok.c_str()+1;
      base=16;
    } else if (tok.size()>2 && tok[0]=='0' && (tok[1]=='x' || tok[1]=='X')) {
      numStr=tok.c_str()+2;
      base=16;
    } else if (assumeRawHex) {
      base=16;
    }
    if (!numStr[0]) {
      errMsg=fmt::sprintf("Invalid token '%s'.",tok.c_str());
      return false;
    }
    char* endPtr=NULL;
    long val=std::strtol(numStr,&endPtr,base);
    if (endPtr==numStr || (endPtr && *endPtr!='\0') || val<0 || val>255) {
      errMsg=fmt::sprintf("Byte out of range or invalid: '%s'.",tok.c_str());
      return false;
    }
    parsed.push_back((unsigned char)val);
  }

  if (parsed.size()!=32) {
    errMsg=fmt::sprintf("Found %zu bytes in clipboard (expected exactly 32).",parsed.size());
    return false;
  }

  for (int i=0; i<32; i++) {
    out[i]=parsed[i];
  }
  return true;
}

} // namespace

static void vcssWaveHover(int id, float val, void* u) {
  int v=(int)val;
  if (v>=0 && v<4) {
    ImGui::SetTooltip("%d: %d (%s)",id,v,vcssWaveNames[v]);
  } else {
    ImGui::SetTooltip("%d: %d",id,v);
  }
}

static void vcssFilterModeHover(int id, float val, void* u) {
  static const char* filtNames[7]={
    "Bypass",
    "Low-Pass",
    "High-Pass",
    "Band-Pass",
    "Notch",
    "All-Pass",
    "Peak"
  };
  int v=(int)val;
  if (v>=0 && v<7) {
    ImGui::SetTooltip("%d: %d (%s)",id,v,filtNames[v]);
  } else {
    ImGui::SetTooltip("%d: %d",id,v);
  }
}

void FurnaceGUI::insEditVCSS(DivInstrument* ins) {
  std::vector<FurnaceGUIMacroDesc> macroList;
  DivInstrumentVCSS& v=ins->vcss;

  // =========================================================================
  // Tab 1: Oscillators & Envelopes
  // =========================================================================
  if (ImGui::BeginTabItem(_("Oscillators & Envelopes"))) {
    // Top patch control strip
    if (ImGui::BeginTable("VCSSHeader",3,ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      int slotIdx=(v.timbreSlot<0 || v.timbreSlot>3)?0:(v.timbreSlot+1);
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::Combo(_("Hardware Slot##VCSSSlot"),&slotIdx,vcssTimbreSlotNames,5)) {
        v.timbreSlot=(slotIdx==0)?-1:(signed char)(slotIdx-1);
        PARAMETER
      }
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(_("Auto reuses/allocates among the 4 VCSS hardware timbre slots.\nPinning a slot forces this instrument into that exact hardware slot."));
      }

      ImGui::TableNextColumn();
      ImGui::SetNextItemWidth(-FLT_MIN);
      P(CWSliderScalar(_("Velocity##VCSSVel"),ImGuiDataType_U8,&v.velocity,&VCSS_U8_1,&VCSS_U8_127)); rightClickable

      ImGui::TableNextColumn();
      if (ImGui::Button(_("Reset to Init##VCSSInit"))) {
        v=DivInstrumentVCSS();
        PARAMETER
      }
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(_("Reset timbre parameters to minimal Sine init patch."));
      }
      ImGui::EndTable();
    }

    ImGui::Separator();

    ImU32 eg1Line=ImGui::GetColorU32(uiColors[GUI_COLOR_MACRO_VOLUME]);
    ImVec4 eg1FillV=uiColors[GUI_COLOR_MACRO_VOLUME];
    eg1FillV.w=0.20f;
    ImU32 eg1Fill=ImGui::GetColorU32(eg1FillV);

    ImU32 eg2Line=ImGui::GetColorU32(uiColors[GUI_COLOR_MACRO_FILTER]);
    ImVec4 eg2FillV=uiColors[GUI_COLOR_MACRO_FILTER];
    eg2FillV.w=0.20f;
    ImU32 eg2Fill=ImGui::GetColorU32(eg2FillV);

    int oscCols=(ImGui::GetContentRegionAvail().x>=540.0f*dpiScale)?2:1;
    if (ImGui::BeginTable("VCSSOscGrid",oscCols,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_SizingStretchSame)) {
      ImGui::TableNextRow();

      // --- Oscillator 1 & EG 1 ---
      ImGui::TableNextColumn();
      ImGui::SeparatorText(_("Oscillator 1 & EG 1 (Amplitude)"));

      int w1=v.osc1Wave&3;
      if (ImGui::Combo(_("Waveform##O1W"),&w1,vcssWaveNames,4)) {
        v.osc1Wave=(unsigned char)w1;
        PARAMETER
      }
      P(CWSliderScalar(_("Shape##O1Sh"),ImGuiDataType_U8,&v.osc1Shape,&VCSS_U8_0,&VCSS_U8_15)); rightClickable
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(_("0-15: Pulse width (Square) or wavefolding/morphing (Sine/Tri/Saw)."));
      }
      int m1=v.osc1Mode&3;
      if (ImGui::Combo(_("Playback Mode##O1M"),&m1,vcssOscModeNames,4)) {
        v.osc1Mode=(unsigned char)m1;
        PARAMETER
      }
      String lvl1Txt=formatLevelDb(v.osc1Level);
      P(CWSliderScalar(_("Level##O1Lvl"),ImGuiDataType_U8,&v.osc1Level,&VCSS_U8_0,&VCSS_U8_63,lvl1Txt.c_str())); rightClickable

      ImGui::Spacing();
      if (drawVcssAdsrGraph("##VcssEG1Graph",v.osc1Attack,v.osc1Decay,v.osc1Sustain,v.osc1Release,v.osc1EgMode,false,dpiScale,eg1Line,eg1Fill)) {
        PARAMETER
      }

      String a1Txt=fmt::sprintf("%u (%s)",(unsigned)v.osc1Attack,formatTimeMs(vcssAttackTimeMs(v.osc1Attack)).c_str());
      String d1Txt=fmt::sprintf("%u (%s)",(unsigned)v.osc1Decay,formatTimeMs(vcssDecayReleaseTimeMs(v.osc1Decay)).c_str());
      String s1Txt=formatLevelDb(v.osc1Sustain);
      String r1Txt=fmt::sprintf("%u (%s)",(unsigned)v.osc1Release,formatTimeMs(vcssDecayReleaseTimeMs(v.osc1Release)).c_str());

      P(CWSliderScalar(_("Attack##EG1A"),ImGuiDataType_U8,&v.osc1Attack,&VCSS_U8_0,&VCSS_U8_63,a1Txt.c_str())); rightClickable
      P(CWSliderScalar(_("Decay##EG1D"),ImGuiDataType_U8,&v.osc1Decay,&VCSS_U8_0,&VCSS_U8_63,d1Txt.c_str())); rightClickable
      P(CWSliderScalar(_("Sustain##EG1S"),ImGuiDataType_U8,&v.osc1Sustain,&VCSS_U8_0,&VCSS_U8_63,s1Txt.c_str())); rightClickable
      P(CWSliderScalar(_("Release##EG1R"),ImGuiDataType_U8,&v.osc1Release,&VCSS_U8_0,&VCSS_U8_63,r1Txt.c_str())); rightClickable

      int eg1m=v.osc1EgMode&3;
      if (ImGui::Combo(_("EG 1 Mode##EG1Mode"),&eg1m,vcssEgModeNames,4)) {
        v.osc1EgMode=(unsigned char)eg1m;
        PARAMETER
      }

      // --- Oscillator 2 & EG 2 ---
      if (oscCols==1) ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::SeparatorText(_("Oscillator 2 & EG 2 (Modulator / Aux)"));

      int w2=v.osc2Wave&3;
      if (ImGui::Combo(_("Waveform##O2W"),&w2,vcssWaveNames,4)) {
        v.osc2Wave=(unsigned char)w2;
        PARAMETER
      }
      P(CWSliderScalar(_("Shape##O2Sh"),ImGuiDataType_U8,&v.osc2Shape,&VCSS_U8_0,&VCSS_U8_15)); rightClickable
      int m2=v.osc2Mode&3;
      if (ImGui::Combo(_("Playback Mode##O2M"),&m2,vcssOscModeNames,4)) {
        v.osc2Mode=(unsigned char)m2;
        PARAMETER
      }
      String lvl2Txt=formatLevelDb(v.osc2Level);
      P(CWSliderScalar(_("Level##O2Lvl"),ImGuiDataType_U8,&v.osc2Level,&VCSS_U8_0,&VCSS_U8_63,lvl2Txt.c_str())); rightClickable

      String octTxt=fmt::sprintf("%+d oct",(int)v.osc2Octave);
      P(CWSliderScalar(_("Octave##O2Oct"),ImGuiDataType_S8,&v.osc2Octave,&VCSS_S8_OCT_MIN,&VCSS_S8_OCT_MAX,octTxt.c_str())); rightClickable
      {
        double totalCents=(double)v.osc2Detune/32768.0*1200.0;
        int semi=(int)std::floor((totalCents+50.0)/100.0);
        semi=CLAMP(semi,-12,12);
        float fine=(float)(totalCents-semi*100.0);
        fine=CLAMP(fine,-50.0f,49.9f);

        String semiTxt=fmt::sprintf("%+d st",semi);
        if (CWSliderInt(_("Semitones##O2Semi"),&semi,-12,12,semiTxt.c_str())) {
          double combined=CLAMP(semi*100.0+(double)fine,-1200.0,1199.96);
          int raw=(int)std::lround(combined/1200.0*32768.0);
          v.osc2Detune=(short)CLAMP(raw,-32768,32767);
          PARAMETER
        }
        rightClickable

        String fineTxt=fmt::sprintf("%+.1f ct (%+d)",fine,(int)v.osc2Detune);
        if (CWSliderFloat(_("Fine Detune##O2Fine"),&fine,-49.9f,49.9f,fineTxt.c_str())) {
          double combined=CLAMP(semi*100.0+(double)fine,-1200.0,1199.96);
          int raw=(int)std::lround(combined/1200.0*32768.0);
          v.osc2Detune=(short)CLAMP(raw,-32768,32767);
          PARAMETER
        }
        rightClickable
        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip(_("Combined Osc 2 Detune register: %+d / 32768 (%+.2f cents).\nRight-click either slider to enter an exact value."),(int)v.osc2Detune,totalCents);
        }
      }

      ImGui::Spacing();
      if (drawVcssAdsrGraph("##VcssEG2Graph",v.osc2Attack,v.osc2Decay,v.osc2Sustain,v.osc2Release,v.osc2EgMode,v.eg2Cycle,dpiScale,eg2Line,eg2Fill)) {
        PARAMETER
      }

      String a2Txt=fmt::sprintf("%u (%s)",(unsigned)v.osc2Attack,formatTimeMs(vcssAttackTimeMs(v.osc2Attack)).c_str());
      String d2Txt=fmt::sprintf("%u (%s)",(unsigned)v.osc2Decay,formatTimeMs(vcssDecayReleaseTimeMs(v.osc2Decay)).c_str());
      String s2Txt=formatLevelDb(v.osc2Sustain);
      String r2Txt=fmt::sprintf("%u (%s)",(unsigned)v.osc2Release,formatTimeMs(vcssDecayReleaseTimeMs(v.osc2Release)).c_str());

      P(CWSliderScalar(_("Attack##EG2A"),ImGuiDataType_U8,&v.osc2Attack,&VCSS_U8_0,&VCSS_U8_63,a2Txt.c_str())); rightClickable
      P(CWSliderScalar(_("Decay##EG2D"),ImGuiDataType_U8,&v.osc2Decay,&VCSS_U8_0,&VCSS_U8_63,d2Txt.c_str())); rightClickable
      P(CWSliderScalar(_("Sustain##EG2S"),ImGuiDataType_U8,&v.osc2Sustain,&VCSS_U8_0,&VCSS_U8_63,s2Txt.c_str())); rightClickable
      P(CWSliderScalar(_("Release##EG2R"),ImGuiDataType_U8,&v.osc2Release,&VCSS_U8_0,&VCSS_U8_63,r2Txt.c_str())); rightClickable

      int eg2m=v.osc2EgMode&3;
      if (ImGui::Combo(_("EG 2 Mode##EG2Mode"),&eg2m,vcssEgModeNames,4)) {
        v.osc2EgMode=(unsigned char)eg2m;
        PARAMETER
      }
      P(ImGui::Checkbox(_("EG 2 Cycling (LFO-style loop)##EG2Cyc"),&v.eg2Cycle));

      ImGui::EndTable();
    }

    ImGui::EndTabItem();
  }

  // =========================================================================
  // Tab 2: Filter & Routing
  // =========================================================================
  if (ImGui::BeginTabItem(_("Filter & Routing"))) {
    ImGui::SeparatorText(_("Chamberlin State-Variable Filter & Drive"));

    P(ImGui::Checkbox(_("Enable Filter##FltEn"),&v.filterEnable));
    ImGui::SameLine();
    int stageIdx=v.filterStage?1:0;
    ImGui::SetNextItemWidth(175.0f*dpiScale);
    if (ImGui::Combo(_("Slope##FltStage"),&stageIdx,vcssFilterStageNames,2)) {
      v.filterStage=(unsigned char)stageIdx;
      PARAMETER
    }

    int fType=CLAMP((int)v.filterType,0,5);
    if (ImGui::Combo(_("Filter Type##FltType"),&fType,vcssFilterTypeNames,6)) {
      v.filterType=(unsigned char)fType;
      PARAMETER
    }

    ImU32 fltLine=ImGui::GetColorU32(uiColors[GUI_COLOR_MACRO_FILTER]);
    ImVec4 fltFillV=uiColors[GUI_COLOR_MACRO_FILTER];
    fltFillV.w=0.18f;
    ImU32 fltFill=ImGui::GetColorU32(fltFillV);
    drawVcssFilterPreview(v.filterEnable,v.filterStage,v.filterType,v.filterCutoff,v.filterResonance,dpiScale,fltLine,fltFill);

    String cutTxt=formatCutoff(v.filterCutoff);
    P(CWSliderScalar(_("Cutoff##FltCut"),ImGuiDataType_U8,&v.filterCutoff,&VCSS_U8_0,&VCSS_U8_237,cutTxt.c_str())); rightClickable
    P(CWSliderScalar(_("Resonance##FltRes"),ImGuiDataType_U8,&v.filterResonance,&VCSS_U8_0,&VCSS_U8_255)); rightClickable
    String drvTxt=formatDrive(v.filterDrive);
    P(CWSliderScalar(_("Post-Filter Drive##FltDrv"),ImGuiDataType_U8,&v.filterDrive,&VCSS_U8_0,&VCSS_U8_95,drvTxt.c_str())); rightClickable
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip(_("63 = 1.00x unity gain; values >63 push into the soft wavefolder (max 95 = 16x)."));
    }

    ImGui::SeparatorText(_("FM, Feedback, Noise & Ring Modulation"));

    String fmTxt=fmt::sprintf("%u (%.3f cyc)",(unsigned)v.fmDepth,vcssFmCycles(v.fmDepth));
    P(CWSliderScalar(_("FM Depth (Osc 2 -> Osc 1)##FM"),ImGuiDataType_U8,&v.fmDepth,&VCSS_U8_0,&VCSS_U8_255,fmTxt.c_str())); rightClickable
    String fbTxt=fmt::sprintf("%u (%.3f cyc)",(unsigned)v.fbDepth,vcssFbCycles(v.fbDepth));
    P(CWSliderScalar(_("Feedback Depth (Osc 2 -> Osc 2)##FB"),ImGuiDataType_U8,&v.fbDepth,&VCSS_U8_0,&VCSS_U8_255,fbTxt.c_str())); rightClickable

    String noiseTxt=formatLevelDb(v.noiseLevel);
    P(CWSliderScalar(_("White Noise Level##NoiseLvl"),ImGuiDataType_U8,&v.noiseLevel,&VCSS_U8_0,&VCSS_U8_63,noiseTxt.c_str())); rightClickable
    int nMode=v.noiseMode?1:0;
    if (ImGui::Combo(_("Noise Clock##NoiseClk"),&nMode,vcssNoiseClockNames,2)) {
      v.noiseMode=(nMode!=0);
      PARAMETER
    }

    String ringTxt=formatLevelDb(v.ringLevel);
    P(CWSliderScalar(_("Ring Mod Level##RingLvl"),ImGuiDataType_U8,&v.ringLevel,&VCSS_U8_0,&VCSS_U8_63,ringTxt.c_str())); rightClickable
    int rMode=v.ringMode?1:0;
    if (ImGui::Combo(_("Ring Mod Source##RingSrc"),&rMode,vcssRingRouteNames,2)) {
      v.ringMode=(rMode!=0);
      PARAMETER
    }

    P(ImGui::Checkbox(_("Hard Sync (Osc 1 synced to Osc 2)##HSync"),&v.hardSync));

    ImGui::SeparatorText(_("EG 2 Direct Operator VCA Targets"));
    ImGui::TextDisabled(_("Multiplicative EG 2 scaling applied after the modulation matrix:"));

    static const char* eg2BitLabels[6]={
      "Osc 1 Level",
      "Osc 2 Level",
      "FM Depth",
      "Feedback Depth",
      "Noise Level",
      "Ring Level"
    };
    for (int b=0; b<6; b++) {
      if (b>0 && b!=3) ImGui::SameLine();
      bool on=(v.eg2Dest&(1<<b))!=0;
      pushToggleColors(on);
      if (ImGui::Button(fmt::sprintf("%s##EG2Bit%d",eg2BitLabels[b],b).c_str())) {
        v.eg2Dest^=(1<<b);
        PARAMETER
      }
      popToggleColors();
    }

    ImGui::EndTabItem();
  }

  // =========================================================================
  // Tab 3: Mod Matrix & LFOs
  // =========================================================================
  if (ImGui::BeginTabItem(_("Mod Matrix & LFOs"))) {
    ImGui::SeparatorText(_("4-Slot Modulation Matrix (Q2.15 Quadratic Depth)"));

    if (ImGui::BeginTable("VCSSModMatrix",4,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn(_("Slot"),ImGuiTableColumnFlags_WidthFixed,44.0f*dpiScale);
      ImGui::TableSetupColumn(_("Source"),ImGuiTableColumnFlags_WidthStretch,1.0f);
      ImGui::TableSetupColumn(_("Destination"),ImGuiTableColumnFlags_WidthStretch,1.1f);
      ImGui::TableSetupColumn(_("Depth"),ImGuiTableColumnFlags_WidthStretch,1.1f);
      ImGui::TableHeadersRow();

      for (int s=0; s<4; s++) {
        ImGui::PushID(s);
        ImGui::TableNextRow();

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Slot %d",s+1);

        ImGui::TableNextColumn();
        int src=v.mod[s].src&0x0F;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::Combo("##Src",&src,vcssModSourceNames,16)) {
          v.mod[s].src=(unsigned char)src;
          PARAMETER
        }

        ImGui::TableNextColumn();
        int dst=v.mod[s].dst&0x0F;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::Combo("##Dst",&dst,vcssModDestNames,16)) {
          v.mod[s].dst=(unsigned char)dst;
          PARAMETER
        }

        ImGui::TableNextColumn();
        double norm=vcssModDepthNormalized(v.mod[s].depth);
        String depthTxt;
        if (dst==vcss::MOD_DST_PITCH || dst==vcss::MOD_DST_OSC1_DETUNE || dst==vcss::MOD_DST_OSC2_DETUNE) {
          depthTxt=fmt::sprintf("%+d (%+.1f ct)",(int)v.mod[s].depth,norm*1200.0);
        } else {
          depthTxt=fmt::sprintf("%+d (%+.1f%%)",(int)v.mod[s].depth,norm*100.0);
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        P(CWSliderScalar("##Depth",ImGuiDataType_S8,&v.mod[s].depth,&VCSS_S8_MIN,&VCSS_S8_MAX,depthTxt.c_str())); rightClickable
        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip(_("Signed quadratic taper (-128..+127 -> -100%%..+100%%).\nRight-click to type an exact value."));
        }

        ImGui::PopID();
      }

      ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::SeparatorText(_("Global LFO Initialization (Optional, like C64 Init Filter)"));
    ImGui::TextDisabled(_("VCSS LFO 1 and LFO 2 are chip-global ($08-$0D). Enable to initialize them on note-on:"));

    // LFO 1
    P(ImGui::Checkbox(_("Initialize Global LFO 1 on Note-On##InitLFO1"),&v.initLfo1));
    ImGui::BeginDisabled(!v.initLfo1);
    {
      int lw1=v.lfo1Wave&3;
      if (ImGui::Combo(_("LFO 1 Waveform##LFO1W"),&lw1,vcssWaveNames,4)) {
        v.lfo1Wave=(unsigned char)lw1;
        PARAMETER
      }
      String r1Txt=fmt::sprintf("%u (%.2f Hz)",(unsigned)v.lfo1Rate,vcssLfoHz(v.lfo1Rate));
      P(CWSliderScalar(_("LFO 1 Rate##LFO1R"),ImGuiDataType_U16,&v.lfo1Rate,&VCSS_U16_0,&VCSS_U16_MAX,r1Txt.c_str())); rightClickable
    }
    ImGui::EndDisabled();

    // LFO 2
    P(ImGui::Checkbox(_("Initialize Global LFO 2 on Note-On##InitLFO2"),&v.initLfo2));
    ImGui::BeginDisabled(!v.initLfo2);
    {
      int lw2=v.lfo2Wave&3;
      if (ImGui::Combo(_("LFO 2 Waveform##LFO2W"),&lw2,vcssWaveNames,4)) {
        v.lfo2Wave=(unsigned char)lw2;
        PARAMETER
      }
      String r2Txt=fmt::sprintf("%u (%.2f Hz)",(unsigned)v.lfo2Rate,vcssLfoHz(v.lfo2Rate));
      P(CWSliderScalar(_("LFO 2 Rate##LFO2R"),ImGuiDataType_U16,&v.lfo2Rate,&VCSS_U16_0,&VCSS_U16_MAX,r2Txt.c_str())); rightClickable
    }
    ImGui::EndDisabled();

    ImGui::EndTabItem();
  }

  // =========================================================================
  // Tab 4: Macros
  // =========================================================================
  if (ImGui::BeginTabItem(_("Macros"))) {
    macroList.push_back(FurnaceGUIMacroDesc(_("Volume"),&ins->std.volMacro,0,vcss::MIXER_LEVEL_MAX,160,uiColors[GUI_COLOR_MACRO_VOLUME]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Arpeggio"),&ins->std.arpMacro,-120,120,160,uiColors[GUI_COLOR_MACRO_PITCH],true,NULL,macroHoverNote,false,NULL,true,ins->std.arpMacro.val));
    macroList.push_back(FurnaceGUIMacroDesc(_("Pitch"),&ins->std.pitchMacro,-2048,2047,160,uiColors[GUI_COLOR_MACRO_PITCH],true,macroRelativeMode));
    macroList.push_back(FurnaceGUIMacroDesc(_("Panning (left)"),&ins->std.panLMacro,0,255,160,uiColors[GUI_COLOR_MACRO_OTHER],false,NULL));
    macroList.push_back(FurnaceGUIMacroDesc(_("Panning (right)"),&ins->std.panRMacro,0,255,160,uiColors[GUI_COLOR_MACRO_OTHER]));

    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Wave"),&ins->std.waveMacro,0,3,96,uiColors[GUI_COLOR_MACRO_WAVE],false,NULL,vcssWaveHover));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Shape"),&ins->std.dutyMacro,0,15,96,uiColors[GUI_COLOR_MACRO_WAVE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Level"),&ins->std.opMacros[0].tlMacro,0,vcss::LEVEL_UNITY,128,uiColors[GUI_COLOR_MACRO_VOLUME]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Attack"),&ins->std.opMacros[0].arMacro,0,63,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Decay"),&ins->std.opMacros[0].drMacro,0,63,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Sustain"),&ins->std.opMacros[0].slMacro,0,vcss::LEVEL_UNITY,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 1 Release"),&ins->std.opMacros[0].rrMacro,0,63,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));

    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Wave"),&ins->std.ex1Macro,0,3,96,uiColors[GUI_COLOR_MACRO_WAVE],false,NULL,vcssWaveHover));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Shape"),&ins->std.ex2Macro,0,15,96,uiColors[GUI_COLOR_MACRO_WAVE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Level"),&ins->std.opMacros[1].tlMacro,0,vcss::LEVEL_UNITY,128,uiColors[GUI_COLOR_MACRO_VOLUME]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Octave"),&ins->std.opMacros[1].multMacro,-8,7,96,uiColors[GUI_COLOR_MACRO_PITCH]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Attack"),&ins->std.opMacros[1].arMacro,0,63,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Decay"),&ins->std.opMacros[1].drMacro,0,63,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Sustain"),&ins->std.opMacros[1].slMacro,0,vcss::LEVEL_UNITY,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Osc 2 Release"),&ins->std.opMacros[1].rrMacro,0,63,96,uiColors[GUI_COLOR_MACRO_ENVELOPE]));

    macroList.push_back(FurnaceGUIMacroDesc(_("Filter Cutoff"),&ins->std.algMacro,0,vcss::FILTER_CUTOFF_MAX,160,uiColors[GUI_COLOR_MACRO_FILTER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Filter Resonance"),&ins->std.ex3Macro,0,255,160,uiColors[GUI_COLOR_MACRO_FILTER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Filter Drive"),&ins->std.ex4Macro,0,vcss::FILTER_DRIVE_MAX,128,uiColors[GUI_COLOR_MACRO_FILTER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Filter Mode"),&ins->std.ex5Macro,0,6,96,uiColors[GUI_COLOR_MACRO_FILTER],false,NULL,vcssFilterModeHover));

    macroList.push_back(FurnaceGUIMacroDesc(_("FM Depth"),&ins->std.fmsMacro,0,255,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Feedback Depth"),&ins->std.fbMacro,0,255,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Noise Level"),&ins->std.ex6Macro,0,vcss::LEVEL_UNITY,128,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Ring Mod Level"),&ins->std.ex7Macro,0,vcss::LEVEL_UNITY,128,uiColors[GUI_COLOR_MACRO_OTHER]));

    macroList.push_back(FurnaceGUIMacroDesc(_("Voice Mod"),&ins->std.amsMacro,-128,127,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Velocity"),&ins->std.ex8Macro,1,127,128,uiColors[GUI_COLOR_MACRO_VOLUME]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Mod 1 Depth"),&ins->std.ex9Macro,-128,127,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Mod 2 Depth"),&ins->std.ex10Macro,-128,127,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Mod 3 Depth"),&ins->std.opMacros[0].amMacro,-128,127,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Mod 4 Depth"),&ins->std.opMacros[1].amMacro,-128,127,160,uiColors[GUI_COLOR_MACRO_OTHER]));
    macroList.push_back(FurnaceGUIMacroDesc(_("Phase Reset"),&ins->std.phaseResetMacro,0,1,32,uiColors[GUI_COLOR_MACRO_OTHER],false,NULL,NULL,true));

    drawMacros(macroList,macroEditStateMacros,ins);
    ImGui::EndTabItem();
  }

  // =========================================================================
  // Tab 5: Patch / Export
  // =========================================================================
  if (ImGui::BeginTabItem(_("Patch / Export"))) {
    unsigned char packed[32];
    v.packTimbre(packed);

    static String vcssClipboardStatus;
    static bool vcssClipboardError=false;
    static int vcssBasicStartLine=1000;
    static int vcssBasicStep=10;

    ImGui::SeparatorText(_("Patch Librarian (.fui / raw 32-byte .snd)"));
    if (ImGui::Button(ICON_FA_FOLDER_OPEN " " "Replace from File (.fui / .snd)...")) {
      doAction(GUI_ACTION_INS_LIST_OPEN_REPLACE);
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_PLUS " " "Import File / Bank...")) {
      doAction(GUI_ACTION_INS_LIST_OPEN);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip(_("Imports a .fui instrument, a single 32-byte .snd patch, or a multi-patch .snd bank (multiple of 32 bytes)."));
    }

    if (ImGui::Button(ICON_FA_FLOPPY_O " " "Save .fui (Full Instrument)...")) {
      doAction(GUI_ACTION_INS_LIST_SAVE);
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FLOPPY_O " " "Save Raw 32B .snd...")) {
      openFileDialog(GUI_FILE_INS_SAVE_VCSS);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip(_("Writes the exact 32-byte VCSS hardware timbre register block ($80-$9F format)."));
    }

    ImGui::Spacing();
    ImGui::SeparatorText(_("Clipboard Import / Hex (32 Hardware Bytes)"));
    if (ImGui::Button(ICON_FA_CLIPBOARD " " "Paste 32 Bytes from Clipboard")) {
      char* clipText=SDL_GetClipboardText();
      unsigned char imported[32];
      String err;
      if (vcssParsePatchText(clipText,imported,err)) {
        v.unpackTimbre(imported);
        PARAMETER
        vcssClipboardStatus=_("Imported 32 hardware register bytes from clipboard.");
        vcssClipboardError=false;
      } else {
        vcssClipboardStatus=err;
        vcssClipboardError=true;
      }
      if (clipText!=NULL) {
        SDL_free(clipText);
      }
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip(_("Parses 32 bytes from ca65 .byte tables ($xx), BASIC DATA lines, C arrays (0xXX), or raw hex dumps."));
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FILES_O " " "Copy Hex")) {
      String hexText=vcssFormatHex(packed);
      SDL_SetClipboardText(hexText.c_str());
      vcssClipboardStatus=_("Copied 32 hex bytes to clipboard.");
      vcssClipboardError=false;
    }
    if (!vcssClipboardStatus.empty()) {
      if (vcssClipboardError) {
        ImGui::TextColored(uiColors[GUI_COLOR_LOGLEVEL_ERROR],"%s",vcssClipboardStatus.c_str());
      } else {
        ImGui::TextColored(uiColors[GUI_COLOR_MACRO_VOLUME],"%s",vcssClipboardStatus.c_str());
      }
    }

    ImGui::Spacing();
    ImGui::SeparatorText(_("ca65 Assembly (.byte Table)"));
    String ca65Text=vcssFormatCa65(packed,ins->name);
    if (ImGui::Button(ICON_FA_FILES_O " " "Copy ca65")) {
      SDL_SetClipboardText(ca65Text.c_str());
      vcssClipboardStatus=_("Copied ca65 .byte table to clipboard.");
      vcssClipboardError=false;
    }
    ImGui::PushFont(patFont);
    ImGui::InputTextMultiline("##VCSSCa65",&ca65Text,ImVec2(-FLT_MIN,116.0f*dpiScale),ImGuiInputTextFlags_ReadOnly);
    ImGui::PopFont();

    ImGui::Spacing();
    ImGui::SeparatorText(_("Astra 83 BASIC (DATA Statements)"));
    if (ImGui::Button(ICON_FA_FILES_O " " "Copy BASIC DATA")) {
      String basicText=vcssFormatBasicData(packed,ins->name,vcssBasicStartLine,vcssBasicStep);
      SDL_SetClipboardText(basicText.c_str());
      vcssClipboardStatus=_("Copied BASIC DATA statements to clipboard.");
      vcssClipboardError=false;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f*dpiScale);
    ImGui::InputInt(_("Start Line##VCSSBasicStart"),&vcssBasicStartLine,100,1000);
    if (vcssBasicStartLine<0) vcssBasicStartLine=0;
    if (vcssBasicStartLine>60000) vcssBasicStartLine=60000;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70.0f*dpiScale);
    ImGui::InputInt(_("Step##VCSSBasicStep"),&vcssBasicStep,1,10);
    if (vcssBasicStep<1) vcssBasicStep=1;
    if (vcssBasicStep>100) vcssBasicStep=100;

    String basicText=vcssFormatBasicData(packed,ins->name,vcssBasicStartLine,vcssBasicStep);
    ImGui::PushFont(patFont);
    ImGui::InputTextMultiline("##VCSSBasic",&basicText,ImVec2(-FLT_MIN,116.0f*dpiScale),ImGuiInputTextFlags_ReadOnly);
    ImGui::PopFont();

    ImGui::EndTabItem();
  }
}
