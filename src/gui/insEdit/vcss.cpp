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
#include "vcss_registers.h"

static void vcssWaveHover(int id, float val, void* u) {
  static const char* waveNames[4]={
    "Sine",
    "Triangle",
    "Sawtooth",
    "Square"
  };
  int v=(int)val;
  if (v>=0 && v<4) {
    ImGui::SetTooltip("%d: %d (%s)",id,v,waveNames[v]);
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

  if (ImGui::BeginTabItem("VCSS")) {
    ImGui::TextWrapped(_("Astra 83 VCSS synthesizer timbre (custom visual timbre editor coming in Milestone 3; all registers are editable via pattern effects 10xx-51xx and the Macros tab)."));
    ImGui::EndTabItem();
  }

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
}
