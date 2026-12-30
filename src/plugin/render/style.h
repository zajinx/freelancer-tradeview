// How the window looks: the colours, shapes and letters of Freelancer's own interface, set in one
// place. Tabs take their colours from the names below (or from Dear ImGui's own defaults, which
// Apply sets) and never write colour values of their own.
#pragma once

#include "imgui.h"

namespace tv::style {

// --- colours a tab can ask for ------------------------------------------------------------------
// ImGui::TextColored(style::Good, "...") or ImGui::PushStyleColor(ImGuiCol_Text, style::Accent).
// Anything drawn by hand (ImDrawList) should go through ImGui::GetColorU32, which also applies
// the fade when the window opens.
constexpr ImVec4 Rgb(int red, int green, int blue, float alpha = 1.0f)
{
    return ImVec4(static_cast<float>(red) / 255.0f, static_cast<float>(green) / 255.0f, static_cast<float>(blue) / 255.0f, alpha);
}

constexpr ImVec4 Text = Rgb(135, 195, 224);     // ordinary text (what ImGui::Text uses); the game's own value
constexpr ImVec4 Dim = Rgb(108, 154, 180);      // hints, and what matters less (what ImGui::TextDisabled uses)
constexpr ImVec4 Off = Rgb(108, 154, 180, 0.8f);     // the name of a tab whose page is switched off
constexpr ImVec4 Bright = Rgb(220, 244, 255);   // titles and headings
constexpr ImVec4 Accent = Rgb(245, 234, 82);    // what is selected or active; the game's own value
constexpr ImVec4 Good = Rgb(112, 214, 96);      // friendly, allowed, a gain
constexpr ImVec4 Bad = Rgb(240, 96, 84);        // hostile, forbidden, a loss
constexpr ImVec4 Warning = Rgb(240, 168, 72);   // look here

// --- letters ------------------------------------------------------------------------------------
// Any of these may be null, which Dear ImGui takes to mean the ordinary font: ImGui::PushFont(HeadingFont()).
ImFont* HeadingFont();  // table headers, section labels, the name of the thing a page is about
ImFont* TitleFont();    // the window's title
ImFont* FigureFont();   // digits all equally wide, for columns of numbers; has nothing but digits and , . - + ( ) %

// --- set up once, after Dear ImGui's context has been made and before its first frame ----------
// Every Dear ImGui colour and measure, for text and controls `scale` times their normal size.
void Apply(float scale);

struct LoadedFont {
    const char* name;  // for the log
    float pixels;      // height of a line of ordinary text
};
// Puts the fonts into Dear ImGui's atlas: the game's own, or the system's if the ini asks for
// that or the game's cannot be used (which is logged in one line).
LoadedFont LoadFonts(float scale);

}  // namespace tv::style
