#include "title_bar.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../log.h"
#include "../render/style.h"
#include "../version.h"
#include "fit.h"
#include "imgui.h"

namespace tv::ui {

void DrawTitleBar(const char* title, const char* closeHint, bool log)
{
    static const char* const versions[] = {"TradeView " TV_VERSION_STRING, TV_VERSION_STRING};  // the longest first
    const ImGuiStyle& style = ImGui::GetStyle();
    const float letters = ImGui::GetFontSize(), barHeight = ImGui::GetFrameHeight();
    const ImVec2 corner = ImGui::GetWindowPos();
    const float titleEnd = corner.x + style.FramePadding.x + ImGui::CalcTextSize(title).x;
    // The close button is as wide as the title's letters are tall, and has the padding on its right.
    const float end = corner.x + ImGui::GetWindowWidth() - style.FramePadding.x * 2.0f - letters - style.ItemSpacing.x;

    ImGui::PushFont(nullptr);  // the ordinary one
    std::vector<float> widths;
    for (const char* const version : versions)
        widths.push_back(ImGui::CalcTextSize(version).x);
    const ImVec2 hint = ImGui::CalcTextSize(closeHint);
    const float from = std::floor(titleEnd + letters * 0.5f), hintFrom = std::floor(end - hint.x), y = std::floor(corner.y + (barHeight - hint.y) * 0.5f);
    int step = StepThatFits(widths, hintFrom - letters - from);
    const bool hinted = step >= 0;
    if (!hinted)
        step = StepThatFits(widths, end - from);

    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const ImU32 dim = ImGui::GetColorU32(style::Dim);
    canvas->PushClipRect(corner, ImVec2(corner.x + ImGui::GetWindowWidth(), corner.y + barHeight));  // the bar is outside the contents' own
    if (step >= 0)
        canvas->AddText(ImVec2(from, y), dim, versions[step]);
    if (hinted)
        canvas->AddText(ImVec2(hintFrom, y), dim, closeHint);
    canvas->PopClipRect();
    ImGui::PopFont();

    if (!log)
        return;
    char where[64] = "", closes[128] = "";
    if (step >= 0)
        _snprintf_s(where, sizeof(where), _TRUNCATE, " from %.0f to %.0f", from, from + widths[static_cast<size_t>(step)]);
    if (hinted)
        _snprintf_s(closes, sizeof(closes), _TRUNCATE, "; '%s' from %.0f to %.0f", closeHint, hintFrom, hintFrom + hint.x);
    Log("ui: title bar: '%s'%s, after the title's end at %.0f%s; room to %.0f, at %.0f", step >= 0 ? versions[step] : "", where, titleEnd, closes, end, y + std::floor(hint.y * 0.5f));
}

}  // namespace tv::ui
