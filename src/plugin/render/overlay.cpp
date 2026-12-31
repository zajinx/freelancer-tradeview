#include "overlay.h"

#include <d3d8.hpp>

#include "config.h"
#include "data/economy.h"
#include "data/prices_in_force.h"
#include "data/game_data.h"
#include "data/memory.h"
#include "data/page_data.h"
#include "hooks/d3d8_hook.h"
#include "hooks/input_hook.h"
#include "fldata/format.h"
#include "fldata/index.h"
#include "fldata/savegame.h"
#include "imgui.h"
#include "imgui_internal.h"  // GetHoveredID, for the sound of the pointer passing over something
#include "imgui_impl_dx8.h"
#include "imgui_impl_win32.h"
#include "icons.h"
#include "live/economy_run.h"
#include "live/multiplayer.h"
#include "live/probe.h"
#include "live/waypoints_run.h"
#include "log.h"
#include "sound.h"
#include "stack.h"
#include "style.h"
#include "ui/fit.h"
#include "ui/head_line.h"
#include "ui/kept_route.h"
#include "ui/tab_icons.h"
#include "ui/tabs.h"
#include "ui/title_bar.h"
#include "ui/ui.h"
#include "ui/ui_common.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace tv::overlay {
namespace {

// The game calls the player's information system the Neural Net.
const char kTitle[] = "NEURAL NET : SHIP'S COMPUTER";

CRITICAL_SECTION g_uiLock;
bool g_uiLockReady = false;
DWORD g_uiLockOwner = 0;
int g_uiLockDepth = 0;

bool g_disabled = false;       // set after a fault in our own code; never cleared
bool g_imguiReady = false;     // context, fonts and platform backend exist
bool g_rendererReady = false;  // the Direct3D 8 backend is bound to g_device
bool g_open = false;

IDirect3DDevice8* g_device = nullptr;
HWND g_window = nullptr;
int g_width = 0;
int g_height = 0;
bool g_windowed = false;
float g_scale = 1.0f;
float g_scaleRefused = 0.0f;   // one the letters could not be made for: not tried again in every frame

unsigned g_framesSeen = 0;
unsigned g_framesDrawn = 0;
unsigned g_framesSinceOpen = 0;
bool g_fading = false;         // the window was just opened and is not fully there yet
std::chrono::steady_clock::time_point g_fadeFrom;
int g_shownTab = -1;           // which tab was drawn last
int g_tabFrames = 0;           // frames its contents have been drawn since it was brought up or the window
                               // opened; frames spent waiting for the data do not count
float g_laidOutFor[2] = {0.0f, 0.0f};  // the screen size the window was last placed for
std::shared_ptr<const data::Scope> g_scope;  // what the newest save says; held for as long as a frame uses it
std::shared_ptr<const data::Career> g_career;  // likewise the pilot's log
std::shared_ptr<const data::History> g_history;  // and what the career adds up to
std::shared_ptr<const data::Economy> g_economy;  // the living market, and what came of setting its prices
std::shared_ptr<const data::PricesSet> g_pricesSet;
std::shared_ptr<const data::PricesInForce> g_pricesInForce;
ui::TabFit g_tabFit;                         // how the tabs share their bar in this frame
ui::TabMeasures g_tabMeasures;               // the sizes they are made of
float g_tabWidths[ui::kTabDiagnostics + 1];  // and how wide each is
ui::Shared g_shared;
ui::PickKeeper g_pickKeeper;  // what is picked, from one start of the game to the next                         // what the tabs hand to each other
int g_pilotLineLogged = 0;                   // the save version whose pilot line was last written to the log
std::string g_headLogged;                    // what the line at the top last told the log, places included
ImGuiID g_hoveredBefore = 0;                 // what the pointer was over the frame before
ULONGLONG g_hoverSoundAt = 0;                // when the pointer last made a sound
bool g_tabChanged = false;                   // this frame brought another tab up
bool g_pointerOnTab = false;                 // this frame the pointer is over one of the tabs' names
bool g_tabAsked = false;                     // this frame a tab asked for another to be brought up
ULONGLONG g_lookedForSaveAt = 0;             // when the save games were last asked about
unsigned g_assertsLogged = 0;
bool g_loggedSceneState = false;
bool g_ourSceneOpen = false;   // between our BeginScene and our EndScene
bool g_loggedThreads = false;
unsigned g_loggedClipFailures = 0;

struct UiLock {
    UiLock() { LockUi(); }
    ~UiLock() { UnlockUi(); }
};

void EnsureLock()
{
    if (!g_uiLockReady) {
        InitializeCriticalSection(&g_uiLock);
        g_uiLockReady = true;
    }
}

// The back buffer is what we draw into, so its size is the size Dear ImGui works in. Asking the
// device is the only reliable source: wrappers do not write the real size back into the present
// parameters when the game passed zeros.
void QueryTargetSize(IDirect3DDevice8* device, const D3DPRESENT_PARAMETERS8* pp)
{
    int width = 0, height = 0;
    IDirect3DSurface8* backBuffer = nullptr;
    if (SUCCEEDED(device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) && backBuffer != nullptr) {
        D3DSURFACE_DESC8 desc;
        if (SUCCEEDED(backBuffer->GetDesc(&desc))) {
            width = static_cast<int>(desc.Width);
            height = static_cast<int>(desc.Height);
        }
        backBuffer->Release();
    }
    if ((width <= 0 || height <= 0) && pp != nullptr) {
        width = static_cast<int>(pp->BackBufferWidth);
        height = static_cast<int>(pp->BackBufferHeight);
    }
    if ((width <= 0 || height <= 0) && g_window != nullptr) {
        RECT client;
        if (GetClientRect(g_window, &client)) {
            width = client.right - client.left;
            height = client.bottom - client.top;
        }
    }
    g_width = width;
    g_height = height;
    if (pp != nullptr)
        g_windowed = pp->Windowed != FALSE;
    Log("drawing surface is %dx%d, %s", g_width, g_height, g_windowed ? "windowed" : "fullscreen");
}

void HotkeyName(char* buffer, size_t size)
{
    const int key = g_cfg.hotkey;
    if (key >= VK_F1 && key <= VK_F24)
        _snprintf_s(buffer, size, _TRUNCATE, "F%d", key - VK_F1 + 1);
    else
        _snprintf_s(buffer, size, _TRUNCATE, "key %d", key);
}

// How large letters and controls are: what the ini says, or what goes with the height of the screen.
float WantedScale()
{
    const float scale = g_cfg.uiScale > 0.0f ? g_cfg.uiScale : static_cast<float>(g_height) / 1080.0f;
    return scale < 1.0f ? 1.0f : scale > 3.0f ? 3.0f : scale;
}

// The resolution was changed in the game's menu: letters and controls are made anew at the size that goes with the
// new one. Called between two frames, with everything of ours still to be made on the device or made again.
void FollowTheScreen()
{
    const float scale = WantedScale();
    if (g_height <= 0 || scale == g_scale || scale == g_scaleRefused)
        return;
    ReleaseDeviceObjects();  // the texture with the letters is one of them

    ImGuiIO& io = ImGui::GetIO();
    ImFontAtlas* const before = io.Fonts;
    const float globalBefore = io.FontGlobalScale;
    io.Fonts = IM_NEW(ImFontAtlas)();
    io.FontGlobalScale = 1.0f;
    const style::LoadedFont font = style::LoadFonts(scale);
    if (style::HeadingFont() != nullptr && style::HeadingFont()->ContainerAtlas != io.Fonts) {
        // The game's font files could be read when the game started and cannot be now. What is there stays.
        IM_DELETE(io.Fonts);
        io.Fonts = before;
        io.FontGlobalScale = globalBefore;
        g_scaleRefused = scale;
        Log("overlay: letters and controls keep their size, scale %.2f", g_scale);
        return;
    }
    IM_DELETE(before);
    ImGui::GetStyle() = ImGuiStyle();  // Apply scales what it finds
    style::Apply(scale);
    g_scale = scale;
    g_scaleRefused = 0.0f;
    Log("overlay: the screen is %d pixels high now, scale %.2f, font %s %.0f px", g_height, g_scale, font.name, font.pixels);
}

bool InitImGui()
{
    IMGUI_CHECKVERSION();
    if (ImGui::CreateContext() == nullptr)
        return false;

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // never write imgui.ini into the game's folder
    io.LogFilename = nullptr;
    // The game and its other plugins (FLSharp, flplusplus) own the system cursor; leave it alone.
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    g_scale = WantedScale();
    style::Apply(g_scale);
    const style::LoadedFont font = style::LoadFonts(g_scale);

    if (!ImGui_ImplWin32_Init(g_window)) {
        Log("overlay: the window backend failed to start; overlay stays off");
        ImGui::DestroyContext();
        return false;
    }
    io.MouseDrawCursor = g_open;

    Log("overlay: Dear ImGui %s ready, scale %.2f, font %s %.0f px, window %p",
        ImGui::GetVersion(), g_scale, font.name, font.pixels, static_cast<void*>(g_window));
    char hotkey[16];
    HotkeyName(hotkey, sizeof(hotkey));
    Log("overlay: window '%s', closes with %s or Esc, fades in over %d ms", kTitle, hotkey, g_cfg.fadeMs);

    g_imguiReady = true;
    input::Install(g_window);
    data::Start();  // reads the game's data files on a thread of its own; the tabs fill in when it is done
    return true;
}

void LogMeasurements(const char* when)
{
    if (!g_cfg.diagnostics)
        return;
    const d3d::SceneStats& scene = d3d::GetSceneStats();
    const input::Stats& in = input::GetStats();
    const ImGui_ImplDX8_Stats& draw = ImGui_ImplDX8_GetStats();
    Log("measure (%s): frames seen %u, drawn %u; scenes per game frame now %u/%u, most %u; resets %u; devices %u",
        when, g_framesSeen, g_framesDrawn, scene.beginScenePerFrame, scene.endScenePerFrame, scene.maxScenesPerFrame,
        scene.resets, scene.devicesCreated);
    Log("measure (%s): pointer via %s; DirectInput reads: mouse polled %u (%u bytes), mouse buffered %u, keyboard %u; window messages: mouse move %u, raw input %u, key down %u, character %u",
        when, input::MouseSourceName(), in.mouseStateReads, in.mouseStateSize, in.mouseDataReads, in.keyboardReads,
        in.mouseMoveMessages, in.rawInputMessages, in.keyDownMessages, in.charMessages);
    Log("measure (%s): keys for a text box: Backspace %u by message and %u without; other editing keys %u and %u; keys that type %u and %u; Backspace characters without the key %u; messages that came late %u; kept from the game %u",
        when, in.backspaces, in.backspacesMissed, in.edits, in.editsMissed, in.letters, in.lettersMissed, in.bareBackspaces, in.lateMessages, in.keptFromGame);
    float pointerX = 0.0f, pointerY = 0.0f;
    if (input::PointerPosition(&pointerX, &pointerY))
        Log("measure (%s): pointer at %.0f, %.0f", when, pointerX, pointerY);
    Log("measure (%s): last frame %u draw calls; clip rectangles refused %u; frames with another render target selected %u; state block failures %u; device references held %ld",
        when, draw.drawCalls, draw.clipFailures, draw.targetSwitches, draw.stateBlockFailures, ImGui_ImplDX8_DeviceRefsHeld());
}

// Self-test only (test_fault_frame in the ini). Runs as a draw callback, which is the worst place
// for a fault: half-way through drawing, device state changed, our scene open.
void FaultOnPurpose(const ImDrawList*, const ImDrawCmd*)
{
    Log("self-test: faulting on purpose in the middle of drawing");
    if (g_cfg.testFaultStack == 1)
        RunOutOfStack("the drawing");
    if (g_cfg.testFaultThrow)
        throw std::runtime_error("self-test");  // the other kind of fault: this one runs destructors on its way out
    volatile int* nowhere = nullptr;
    *nowhere = 1;
}

// The step 1 test controls. They stay as a tab for whoever asks for it (diagnostics_tab = 1): the
// off-game test drives them, and they are the quickest way to see whether the overlay itself is healthy.
void DrawDiagnostics()
{
    ImGuiIO& io = ImGui::GetIO();
    const float s = g_scale;

    const d3d::SceneStats& scene = d3d::GetSceneStats();
    const input::Stats& in = input::GetStats();
    ImGui::Text("Screen: %d x %d, %s", g_width, g_height, g_windowed ? "windowed" : "fullscreen");
    ImGui::Text("Frames: %u seen, %u drawn. Scenes per game frame: %u", g_framesSeen, g_framesDrawn, scene.beginScenePerFrame);
    ImGui::Text("Pointer: %s, at %.0f, %.0f", input::MouseSourceName(), io.MousePos.x, io.MousePos.y);
    ImGui::Text("Mouse reads by the game: %u polled, %u buffered", in.mouseStateReads, in.mouseDataReads);
    ImGui::Separator();

    static int clicks = 0;
    if (ImGui::Button("Click me")) {
        ++clicks;
        Log("spike: button clicked (%d)", clicks);
    }
    if (g_tabFrames == 3)  // lets a test (or a reader of the log) tie pointer positions to something on screen
        ui::LogCentre("spike: 'Click me' button");
    ImGui::SameLine();
    ImGui::Text("clicked %d times", clicks);

    static char text[64] = "";
    ImGui::SetNextItemWidth(260.0f * s);
    ImGui::InputText("Type here", text, sizeof(text));

    static float value = 0.5f;
    ImGui::SetNextItemWidth(260.0f * s);
    ImGui::SliderFloat("Drag me", &value, 0.0f, 1.0f);

    ImGui::Spacing();
    ImGui::TextUnformatted("Clipping test: the rows below must stay inside their box, and scroll with the wheel.");
    ImGui::BeginChild("clip", ImVec2(0.0f, 130.0f * s), ImGuiChildFlags_Borders);
    for (int row = 1; row <= 40; ++row)
        ImGui::Text("Row %02d   Manhattan -> New London   a long line that runs past the right edge of the box to test clipping", row);
    ImGui::EndChild();
}

// What a trade tab shows until the data is there.
void DrawDataState()
{
    if (data::GetState() == data::State::Failed) {
        ImGui::PushStyleColor(ImGuiCol_Text, style::Bad);
        ImGui::TextWrapped("The game's data files could not be read: %s", data::FailureText());
        ImGui::PopStyleColor();
        ImGui::TextDisabled("The log has the details: %s", fl::PathText(LogPath()).c_str());
    } else {
        ImGui::TextUnformatted("Reading the game's data files...");
        static bool logged = false;
        if (g_cfg.diagnostics && !logged) {
            logged = true;
            Log("ui: the window is open before the data is read; the tab says so");
        }
    }
}

// Who is flying, as of the game's newest save, in one line: "Trent, level 19, ...".
std::string PilotLine(const fl::Index& index, const fl::Situation& pilot)
{
    std::string line = pilot.name.empty() ? std::string("Pilot") : pilot.name;
    line += "  \xC2\xB7  level " + std::to_string(pilot.rank);
    line += "  \xC2\xB7  " + fl::FormatNumber(pilot.money) + " credits";
    if (!pilot.shipName.empty())
        line += "  \xC2\xB7  " + pilot.shipName + ", hold " + std::to_string(pilot.hold);
    if (pilot.system >= 0) {
        const std::string& system = index.systemNames[static_cast<size_t>(pilot.system)];
        line += pilot.base >= 0 ? "  \xC2\xB7  docked at " + index.baseNames[static_cast<size_t>(pilot.base)] + ", " + system
                                : "  \xC2\xB7  in space, " + system;
    }
    return line;
}

// The line above the tabs: who is flying and, at its right-hand end, how far the pages reach. It is there
// from the first frame, so that the tabs do not move when the data arrives. Where there is not room for
// both, the right-hand end gets shorter first; the pointer brings everything in full.
void DrawHeadLine(const fl::Index* index, bool multiplayer)
{
    ui::HeadState state;
    state.multiplayer = multiplayer;
    state.read = index != nullptr && g_scope != nullptr;
    state.failed = data::GetState() == data::State::Failed;
    state.showAll = g_cfg.showAll;
    if (state.read) {
        state.haveSave = g_scope->haveSave;
        state.saveName = g_scope->saveName;
        state.savedAt = g_scope->savedAt;
        state.bases = g_scope->bases;
        state.systems = g_scope->systems;
        if (g_scope->havePilot)
            state.pilot = PilotLine(*index, g_scope->pilot);
    }
    const ui::HeadLine line = ui::MakeHeadLine(state);

    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const float room = ImGui::GetContentRegionAvail().x, height = ImGui::GetTextLineHeight(), apart = ImGui::GetFontSize() * 1.5f;
    const float left = ImGui::CalcTextSize(line.left.c_str()).x;
    std::vector<float> widths;
    for (const std::string& step : line.right)
        widths.push_back(ImGui::CalcTextSize(step.c_str()).x);
    const int step = ui::StepThatFits(widths, room - (left > 0.0f ? left + apart : 0.0f));
    const float x = step >= 0 ? std::floor(corner.x + room - widths[static_cast<size_t>(step)]) : corner.x + room;

    ImGui::Dummy(ImVec2(room, height));
    const bool pointed = !line.more.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const ImVec4& colour = line.tone == ui::HeadLine::Tone::Warning ? style::Warning : line.tone == ui::HeadLine::Tone::Dim ? style::Dim : style::Text;
    if (left > room) {  // a long name in a small window: it ends in dots, and the pointer has the rest
        ImGui::PushStyleColor(ImGuiCol_Text, colour);
        const ImVec2 end(corner.x + room, corner.y + height);
        ImGui::RenderTextEllipsis(canvas, corner, end, end.x, end.x, line.left.c_str(), nullptr, nullptr);
        ImGui::PopStyleColor();
    } else {
        canvas->AddText(corner, ImGui::GetColorU32(colour), line.left.c_str());
    }
    if (step >= 0)
        canvas->AddText(ImVec2(x, corner.y), ImGui::GetColorU32(style::Dim), line.right[static_cast<size_t>(step)].c_str());

    if (pointed && ImGui::BeginTooltip()) {
        if (left > room)
            ImGui::TextUnformatted(line.left.c_str());
        ImGui::TextUnformatted(line.more.c_str());
        ImGui::EndTooltip();
    }

    if (!g_cfg.diagnostics)
        return;
    if (state.read && !state.pilot.empty() && g_pilotLineLogged != g_scope->version) {
        g_pilotLineLogged = g_scope->version;
        Log("ui: pilot line: %s", state.pilot.c_str());
    }
    static bool toldAtPointer = false;
    if (pointed && !toldAtPointer) {
        std::string more = line.more;
        for (char& c : more)
            c = c == '\n' ? ' ' : c;
        Log("ui: head: at the pointer: %s", more.c_str());
    }
    toldAtPointer = pointed;
    char place[96];
    _snprintf_s(place, sizeof(place), _TRUNCATE, " at %.0f, %.0f to %.0f; at the right, from %.0f to %.0f: ", corner.x, corner.y + std::floor(height * 0.5f),
                corner.x + (left < room ? left : room), x, corner.x + room);
    const std::string now = "'" + line.left + "'" + place + "'" + (step >= 0 ? line.right[static_cast<size_t>(step)] : std::string()) + "'" + (left > room ? "; cut" : "");
    if (g_framesSinceOpen == 3 || (g_framesSinceOpen > 3 && now != g_headLogged && !ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
        g_headLogged = now;
        Log("ui: head: %s", now.c_str());
    }
}

// The tabs the bar has, in their order (ui/tabs.h has all there are).
struct TabsInBar {
    const ui::TabEntry* tab[ui::kTabEntries];
    int count = 0;
    TabsInBar()
    {
        for (const ui::TabEntry& entry : ui::kTabs)
            if (entry.tab != ui::kTabDiagnostics || g_cfg.diagnosticsTab)
                tab[count++] = &entry;
    }
};

// What Dear ImGui is told of a tab: who it is, but nothing to write. Its icon and its name are drawn in BeginTab.
struct TabLabel {
    explicit TabLabel(const char* name) { _snprintf_s(text, sizeof(text), _TRUNCATE, "##%s", name); }
    char text[32];
};

// Settles whether the tabs have their names beside their icons and how much room they get around them (see
// ui::FitTabBar), from the room there is in this frame. (Left to itself, Dear ImGui cuts the longest names
// short.) Where they have none, writes the name of the page that is up beside them. Call right after BeginTabBar.
void FitTabs()
{
    ImGuiTabBar* const bar = ImGui::GetCurrentTabBar();
    const ImGuiStyle& style = ImGui::GetStyle();
    const TabsInBar tabsInBar;
    const int count = tabsInBar.count;
    const auto whole = [](float value) { return static_cast<float>(static_cast<int>(value + 0.5f)); };

    // The icons go with the letters: about as tall as a capital with what hangs below the line.
    g_tabMeasures.icon = whole(ImGui::GetFontSize() * 0.8f);
    g_tabMeasures.gap = whole(ImGui::GetFontSize() * 0.3f);
    g_tabMeasures.around = whole(style.FramePadding.x);
    g_tabMeasures.between = whole(style.ItemInnerSpacing.x);
    g_tabMeasures.least = whole(style.FramePadding.x * 0.5f);

    // Dear ImGui lays the bar out when the first tab is opened, and brings up then what was pressed in the
    // frame before. So the widths are handed to it here, or they would lag a frame behind the change.
    const ImGuiID up = bar->NextSelectedTabId != 0 ? bar->NextSelectedTabId : bar->SelectedTabId;
    float names[ui::kTabEntries];
    ImGuiTabItem* tabs[ui::kTabEntries];
    int page = up == 0 ? 0 : -1;  // no tab has been up yet: it will be the first
    for (int i = 0; i < count; ++i) {
        const ImGuiID id = ImGui::GetID(TabLabel(tabsInBar.tab[i]->name).text);
        names[i] = ImGui::CalcTextSize(tabsInBar.tab[i]->name).x;
        tabs[i] = ImGui::TabBarFindTabByID(bar, id);
        if (id == up)
            page = i;
    }
    const float room = bar->BarRect.GetWidth();
    g_tabFit = ui::FitTabBar(names, count, room, g_tabMeasures);
    for (int i = 0; i < count; ++i) {
        float& width = g_tabWidths[tabsInBar.tab[i]->tab];
        width = g_tabFit.around * 2.0f + g_tabMeasures.icon + (g_tabFit.named ? g_tabMeasures.gap + names[i] : 0.0f);
        if (tabs[i] != nullptr)
            tabs[i]->RequestedWidth = width;
    }

    const bool beside = page >= 0 && !g_tabFit.named && names[page] <= g_tabFit.beside;
    const ImVec2 text(std::floor(bar->BarRect.Min.x + g_tabFit.taken + g_tabFit.apart), bar->BarRect.Min.y + style.FramePadding.y);
    if (beside)
        ImGui::GetWindowDrawList()->AddText(text, ImGui::GetColorU32(style::Accent), tabsInBar.tab[page]->name);

    static float loggedWidth = 0.0f, loggedRoom = 0.0f;
    static int loggedPage = -2;
    const int shown = g_tabFit.named ? -1 : beside ? page : -2;
    const bool changed = g_tabFit.taken != loggedWidth || room != loggedRoom || shown != loggedPage;
    if (g_cfg.diagnostics && changed && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {  // not in every frame of a drag at the window's corner
        loggedWidth = g_tabFit.taken;
        loggedRoom = room;
        loggedPage = shown;
        char where[96] = "";
        if (beside)
            _snprintf_s(where, sizeof(where), _TRUNCATE, ", '%s' beside them at %.0f, %.0f, %.0f x %.0f", tabsInBar.tab[page]->name, text.x, text.y, names[page], ImGui::GetTextLineHeight());
        Log("ui: tab bar: %d tabs take %.0f of %.0f pixels, %.0f around each %s%s%s", count, loggedWidth, room, g_tabFit.around,
            g_tabFit.named ? "name; every name shown" : "icon; no name shown", where, g_tabFit.fits ? "" : "; they do not fit");
    }
}

// Draws what a tab holds, over what Dear ImGui has drawn of it: its icon, and its name beside it or, if
// there is no room for that, beside the pointer once that rests on the tab. A tab whose page is locked has a padlock at its
// icon and says at the pointer what it needs. Call right after BeginTabItem.
void DrawTabContents(const ui::Frame& frame, const char* name, int id)
{
    const bool locked = ui::Locked(frame, id);
    const ImVec2 corner = ImGui::GetItemRectMin(), end = ImGui::GetItemRectMax();
    if (end.x <= corner.x)
        return;  // the bar's very first frame, in which nothing is laid out yet
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const bool lit = locked && g_shownTab != id && ImGui::IsItemHovered();  // the tab under the pointer is lighter, and a faint name would be lost on it
    const ImU32 colour = lit ? ImGui::GetColorU32(style::Text) : ImGui::GetColorU32(ImGuiCol_Text);
    const ImVec2 text(corner.x + g_tabFit.around + g_tabMeasures.icon + g_tabMeasures.gap, corner.y + ImGui::GetStyle().FramePadding.y);
    const ImVec2 icon(corner.x + g_tabFit.around, text.y + static_cast<float>(static_cast<int>((ImGui::GetFontSize() - g_tabMeasures.icon) * 0.5f + 0.5f)));
    if (!g_tabFit.fits)
        canvas->PushClipRect(corner, end, true);  // Dear ImGui has made the tabs narrower than their icons
    if (locked)
        ui::DrawLockedTabIcon(canvas, id, icon, g_tabMeasures.icon, colour, g_shownTab == id ? colour : ImGui::GetColorU32(style::Text));
    else
        ui::DrawTabIcon(canvas, id, icon, g_tabMeasures.icon, colour);
    if (g_tabFit.named)
        canvas->AddText(text, colour, name);
    if (!g_tabFit.fits)
        canvas->PopClipRect();

    static int pointedAt = -1;  // the tab whose name is beside the pointer
    const bool pointed = (!g_tabFit.named || locked) && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
    if (pointed) {
        if (locked)
            ui::NeedsTooltip(frame, id);
        else
            ImGui::SetTooltip("%s", name);
        if (g_cfg.diagnostics && pointedAt != id)
            Log("ui: tab '%s': its name is shown at the pointer%s", name, locked ? ", and what it needs" : "");
        pointedAt = id;
    } else if (pointedAt == id) {
        pointedAt = -1;
    }

    // Where the tab is, for tests and for reading the log: once the window is open, and again when it has
    // moved and come to rest.
    static ImVec2 before[ui::kTabDiagnostics + 1], logged[ui::kTabDiagnostics + 1];
    const auto same = [](const ImVec2& a, const ImVec2& b) { return a.x == b.x && a.y == b.y; };
    const ImVec2 centre((corner.x + end.x) * 0.5f, (corner.y + end.y) * 0.5f);
    const bool atRest = same(centre, before[id]) && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (g_cfg.diagnostics && (g_framesSinceOpen == 3 || (g_framesSinceOpen > 3 && atRest && !same(centre, logged[id])))) {
        logged[id] = centre;
        Log("ui: tab '%s' centre at %.0f, %.0f; icon %.0f at %.0f, %.0f", name, centre.x, centre.y, g_tabMeasures.icon, icon.x, icon.y);
    }
    before[id] = centre;
}

// Opens one tab of the bar. True if it is the one on screen, in which case the caller draws it
// and calls EndTabItem.
bool BeginTab(const ui::Frame& frame, const char* name, int id)
{
    // Another tab may have asked for this one (a route's base, shown on its own page).
    ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
    if (g_shared.showTab == id) {
        g_shared.showTab = -1;
        g_tabAsked = true;
        flags = ImGuiTabItemFlags_SetSelected;
    }
    const bool active = g_shownTab == id, coloured = active || ui::Locked(frame, id);
    if (coloured)
        ImGui::PushStyleColor(ImGuiCol_Text, active ? style::Accent : style::Off);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(g_tabFit.between, ImGui::GetStyle().ItemInnerSpacing.y));  // see FitTabs
    ImGui::SetNextItemWidth(g_tabWidths[id]);
    const bool visible = ImGui::BeginTabItem(TabLabel(name).text, nullptr, flags);
    ImGui::PopStyleVar();
    if (ImGui::IsItemHovered())
        g_pointerOnTab = true;
    DrawTabContents(frame, name, id);
    if (coloured)
        ImGui::PopStyleColor();
    if (!visible)
        return false;
    if (g_shownTab != id) {
        if (g_shownTab >= 0 && g_framesSinceOpen > 1) {
            g_tabChanged = true;
            sound::Play(data::Cue::Tab);
        }
        g_shownTab = id;
        g_tabFrames = 0;
        if (g_cfg.diagnostics)
            Log("ui: showing tab '%s'", name);
    }
    return true;
}

void DrawWindow()
{
    ImGuiIO& io = ImGui::GetIO();
    const float s = g_scale;

    // In the middle of the screen, as large as is comfortable but always inside it. Placed again
    // whenever the screen changes size, so a smaller resolution never leaves it out of reach.
    const bool screenChanged = io.DisplaySize.x != g_laidOutFor[0] || io.DisplaySize.y != g_laidOutFor[1];
    g_laidOutFor[0] = io.DisplaySize.x;
    g_laidOutFor[1] = io.DisplaySize.y;
    const ImGuiCond when = screenChanged ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    float width = ui::kWindowWidth * s, height = ui::kWindowHeight * s;
    if (width > io.DisplaySize.x - 80.0f) width = io.DisplaySize.x - 80.0f;
    if (height > io.DisplaySize.y - 60.0f) height = io.DisplaySize.y - 60.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), when, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(width, height), when);
    // It can be dragged smaller, down to where the tabs still have their icons and the open page its name beside
    // them, and what a page says above its rows is still to be seen. On a small screen that is all there is.
    const float leastWidth = 548.0f * s, leastHeight = 300.0f * s;
    ImGui::SetNextWindowSizeConstraints(ImVec2(leastWidth < width ? leastWidth : width, leastHeight < height ? leastHeight : height), ImVec2(FLT_MAX, FLT_MAX));

    if (g_framesSinceOpen == 1)
        g_tabFrames = 0;  // just opened: the tab on screen counts as newly brought up

    // The game may have saved since: ask on opening and about once a second while open. The
    // looking is done on the background thread; what it finds is picked up here a frame later.
    const ULONGLONG now = GetTickCount64();
    if (g_framesSinceOpen == 1 || now - g_lookedForSaveAt >= 1000) {
        g_lookedForSaveAt = now;
        data::LookForNewerSave();
    }

    char title[80];
    _snprintf_s(title, sizeof(title), _TRUNCATE, "%s###tradeview", kTitle);  // what follows ### is the window's identity, whatever the title says

    bool open = true;
    ImGui::PushFont(style::TitleFont());
    ImGui::PushStyleColor(ImGuiCol_Text, style::Bright);
    const bool visible = ImGui::Begin(title, &open, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    char hotkey[16], hint[48];
    HotkeyName(hotkey, sizeof(hotkey));
    _snprintf_s(hint, sizeof(hint), _TRUNCATE, "%s or Esc closes", hotkey);
    ui::DrawTitleBar(kTitle, hint, g_cfg.diagnostics && g_framesSinceOpen == 3);
    ImGui::PopFont();
    if (visible) {
        ui::Frame frame;
        frame.index = data::GetIndex();
        g_scope = frame.index != nullptr ? data::GetScope() : nullptr;
        frame.known = g_scope != nullptr && !g_cfg.showAll ? &g_scope->known : nullptr;
        frame.visited = g_scope != nullptr && g_scope->haveSave ? &g_scope->known : nullptr;
        frame.knownVersion = g_scope != nullptr ? g_scope->version : 0;
        frame.pilot = g_scope != nullptr && g_scope->havePilot ? &g_scope->pilot : nullptr;
        frame.storyReached = g_scope != nullptr ? g_scope->storyReached : -1;
        frame.storyPath = g_scope != nullptr && g_scope->storyPath;
        frame.lore = data::GetLore();
        g_career = data::GetCareer();
        frame.career = g_career.get();
        g_history = data::GetHistory();
        frame.history = g_history.get();
        g_economy = data::GetEconomy();
        frame.economy = g_economy.get();
        g_pricesSet = data::GetPricesSet();
        frame.pricesSet = g_pricesSet.get();
        g_pricesInForce = data::GetPricesInForce();
        frame.asked = g_pricesInForce != nullptr && !g_pricesInForce->asked.Empty() ? &g_pricesInForce->asked : nullptr;
        frame.askedVersion = g_pricesInForce != nullptr ? g_pricesInForce->version : 0;
        frame.repRules = data::GetRepRules();
        frame.patrols = data::GetPatrols();
        frame.mentions = data::GetMentions();
        frame.shared = &g_shared;
        frame.scale = s;
        frame.diagnostics = g_cfg.diagnostics;
        frame.modules = g_scope != nullptr ? &g_scope->modules : nullptr;
        frame.iconSize = icons::RowSize(static_cast<float>(static_cast<int>(16.0f * s + 0.5f)));  // the same whatever the font, and so is how many rows fit
        frame.largeIconSize = frame.iconSize > 0.0f ? static_cast<float>(static_cast<int>(64.0f * (s > 1.0f ? s : 1.0f))) : 0.0f;
        if (frame.index != nullptr)
            icons::Prepare(frame.iconSize);
        frame.mapPicture = frame.index != nullptr ? icons::MapPicture() : 0;
        frame.multiplayer = live::InMultiplayer(GetTickCount64());
        DrawHeadLine(frame.index, frame.multiplayer);
        g_tabChanged = false;
        g_pointerOnTab = false;
        g_tabAsked = false;
        if (frame.index != nullptr) {
            g_pickKeeper.PickAgain(frame);
            ui::KeepWithinModules(frame);
            ui::KeepRunOnMapCurrent(frame);
            ui::KeepPickedRouteCurrent(frame);
        }
        if (ImGui::BeginTabBar("tabs")) {
            FitTabs();
            // A trade tab's frames are counted from when its contents first appear, which can be
            // later than the tab itself: until the data is read there is only a line of text.
            static bool lockedBefore = false;  // whether what the tab on screen showed last was the page that says what is missing
            const TabsInBar tabsInBar;
            for (int i = 0; i < tabsInBar.count; ++i) {
                const ui::TabEntry& tab = *tabsInBar.tab[i];
                if (!BeginTab(frame, tab.name, tab.tab))
                    continue;
                const bool locked = ui::Locked(frame, tab.tab);
                if (locked != lockedBefore)
                    g_tabFrames = 0;  // another page, though in the same tab
                lockedBefore = locked;
                if (tab.tab != ui::kTabDiagnostics && frame.index == nullptr) {
                    DrawDataState();
                } else {
                    frame.tabFrames = ++g_tabFrames;
                    if (locked)
                        ui::DrawLockedPage(frame, tab.tab);
                    else if (tab.draw != nullptr)
                        tab.draw(frame);
                    else
                        DrawDiagnostics();
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        if (frame.index != nullptr)
            g_pickKeeper.KeepWhatIsPicked(frame);

        // The game's own sounds for the pointer: a faint one as it comes over something that can
        // be pressed, another when that is pressed. A change of tab makes its own, a frame or two
        // after the press that asked for it, and a second sound would cut the first off: so a
        // press on a tab's name, or on something that brings another tab up, makes none here.
        const ImGuiID hovered = ImGui::GetHoveredID();
        if (hovered != 0 && g_framesSinceOpen > 2) {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if (!g_tabChanged && !g_pointerOnTab && !g_tabAsked && g_shared.showTab < 0)
                    sound::Play(data::Cue::Select);
            } else if (hovered != g_hoveredBefore && now - g_hoverSoundAt >= 120) {
                g_hoverSoundAt = now;
                sound::Play(data::Cue::Hover);
            }
        }
        g_hoveredBefore = hovered;
        if (g_cfg.testFaultFrame > 0 && static_cast<int>(g_framesDrawn) + 1 == g_cfg.testFaultFrame)
            ImGui::GetWindowDrawList()->AddCallback(FaultOnPurpose, nullptr);
    }
    ImGui::End();

    if (!open)
        SetOpen(false);
}

// How much of the window is there: it fades in when it opens, by the clock, since the game runs
// anywhere from 15 to 200 frames a second. (It never fades out: when it closes the game has its
// mouse back at once, so nothing of ours may still be on the screen.)
float FadeIn()
{
    constexpr float kFirst = 0.05f;  // not 0: Dear ImGui skips a window that cannot be seen, and lays nothing out
    if (!g_fading)
        return 1.0f;
    if (g_framesSinceOpen == 1)
        return kFirst;
    const float passed = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - g_fadeFrom).count();
    if (passed >= static_cast<float>(g_cfg.fadeMs)) {
        g_fading = false;
        if (g_cfg.diagnostics)
            Log("overlay: faded in after %.0f ms, %u frames", passed, g_framesSinceOpen);
        return 1.0f;
    }
    const float part = passed / static_cast<float>(g_cfg.fadeMs);
    const float eased = part * (2.0f - part);  // quick at first, then settling
    return eased > kFirst ? eased : kFirst;
}

void DrawFrame(IDirect3DDevice8* device)
{
    UiLock lock;

    FollowTheScreen();
    if (!g_rendererReady) {
        if (!ImGui_ImplDX8_Init(device)) {
            Log("overlay: the Direct3D 8 renderer failed to start; overlay stays off");
            g_disabled = true;
            return;
        }
        g_rendererReady = true;
    }
    if (!ImGui_ImplDX8_NewFrame()) {
        Log("overlay: could not create the font texture; overlay stays off");
        g_disabled = true;
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    ImGui_ImplWin32_NewFrame();
    // The platform backend sizes itself from the window; we draw in back buffer pixels.
    io.DisplaySize = ImVec2(static_cast<float>(g_width), static_cast<float>(g_height));
    input::FeedMouse(io, static_cast<float>(g_width), static_cast<float>(g_height));
    input::FeedKeys(io);

    ++g_framesSinceOpen;
    ImGui::GetStyle().Alpha = FadeIn();  // everything of ours but the pointer, tooltips and drop-downs included
    ImGui::NewFrame();
    DrawWindow();
    ImGui::Render();
    if (g_fading && g_framesSinceOpen == 1)
        g_fadeFrom = std::chrono::steady_clock::now();  // after the first frame, which may take long: the tabs fill in it

    const HRESULT scene = device->BeginScene();  // fails harmlessly if the game left its scene open
    g_ourSceneOpen = SUCCEEDED(scene);
    ImGui_ImplDX8_RenderDrawData(ImGui::GetDrawData());
    if (g_ourSceneOpen) {
        device->EndScene();
        g_ourSceneOpen = false;
    }

    if (!g_loggedSceneState) {
        g_loggedSceneState = true;
        Log("overlay: first frame drawn; our BeginScene returned 0x%08lX (%s)", static_cast<unsigned long>(scene),
            SUCCEEDED(scene) ? "the game had closed its scene" : "the game's scene was still open");
        if (g_cfg.diagnostics)
            Log("overlay: font texture %d x %d", io.Fonts->TexWidth, io.Fonts->TexHeight);
    }
    const unsigned clipFailures = ImGui_ImplDX8_GetStats().clipFailures;
    if (clipFailures != 0 && g_loggedClipFailures == 0) {
        g_loggedClipFailures = clipFailures;
        Log("overlay: the device refused a clip rectangle set through the viewport (%u so far)", clipFailures);
    }
    ++g_framesDrawn;
}

}  // namespace

void LockUi()
{
    EnsureLock();
    EnterCriticalSection(&g_uiLock);
    g_uiLockOwner = GetCurrentThreadId();
    ++g_uiLockDepth;
}

void UnlockUi()
{
    // After a fault OnCrash has given the lock back already. A C++ exception still runs the
    // destructors on its way out, and one of those ends up here with nothing left to give back.
    if (g_uiLockDepth <= 0 || g_uiLockOwner != GetCurrentThreadId())
        return;
    if (--g_uiLockDepth == 0)
        g_uiLockOwner = 0;
    LeaveCriticalSection(&g_uiLock);
}

void OnDeviceCreated(IDirect3DDevice8* device, HWND window, const D3DPRESENT_PARAMETERS8* pp)
{
    EnsureLock();
    if (g_disabled)
        return;

    g_device = device;
    const bool windowChanged = window != g_window;
    g_window = window;
    QueryTargetSize(device, pp);

    if (g_imguiReady && windowChanged) {
        UiLock lock;
        ImGui_ImplWin32_Shutdown();
        ImGui_ImplWin32_Init(g_window);
        input::OnWindowChanged(g_window);
        Log("overlay: moved to window %p", static_cast<void*>(g_window));
    }
}

void OnPresent(IDirect3DDevice8* device)
{
    if (g_framesSeen == 0)
        KeepRoomForTheEnd();
    ++g_framesSeen;
    live::EconomyFrame(g_disabled);  // does nothing unless the ini says economy = on
    if (g_disabled) {
        // After a fault nothing is drawn again, so nothing of ours should stay on the device:
        // a buffer left behind would make the game's next Reset fail.
        ReleaseDeviceObjects();
        return;
    }
    if (device != g_device)
        return;

    // Everything heavier than installing the first hook starts here, on the first rendered frame.
    if (!g_imguiReady) {
        if (g_width <= 0 || g_height <= 0 || g_window == nullptr || !InitImGui()) {
            Log("overlay: could not start on the first frame; overlay stays off");
            g_disabled = true;
            return;
        }
    }
    input::OnFrame();
    if (!g_loggedThreads && input::GetStats().windowThread != 0) {
        g_loggedThreads = true;
        Log("threads: frames are presented on %lu, window messages arrive on %lu", GetCurrentThreadId(), input::GetStats().windowThread);
    }
    live::OnFrame();  // does nothing unless the ini says live = probe
    live::WaypointsFrame(&g_shared.waypoints);  // does nothing until the Map shows its button with a way behind it; with the window closed it watches for a load

    if (!g_open)
        return;
    if (device->TestCooperativeLevel() != D3D_OK)
        return;  // device lost (alt-tab): nothing can be drawn until the game resets it

    DrawFrame(device);
}

void OnBeforeReset()
{
    if (!g_rendererReady)
        return;
    if (g_disabled) {
        ReleaseDeviceObjects();  // switched off after a fault: let go of everything, for good
        return;
    }
    UiLock lock;
    ImGui_ImplDX8_InvalidateDeviceObjects();
}

void OnAfterReset(IDirect3DDevice8* device, HRESULT result, const D3DPRESENT_PARAMETERS8* pp)
{
    if (g_disabled || device != g_device || FAILED(result))
        return;
    QueryTargetSize(device, pp);
}

void ReleaseDeviceObjects()
{
    if (!g_rendererReady)
        return;
    UiLock lock;
    g_rendererReady = false;  // first, so that a fault in here is not walked into a second time
    LogMeasurements("device objects released");
    ImGui_ImplDX8_Shutdown();
    icons::Forget();  // its textures were the backend's
}

void OnDeviceGone(IDirect3DDevice8* device)
{
    if (device != g_device)
        return;
    ReleaseDeviceObjects();
    g_device = nullptr;
    input::RemoveKeyHook();  // no box can lose the keyboard while nothing is drawn; a next device has it back
}

static void SwitchOff(unsigned long exceptionCode)
{
    const bool wasOpen = g_open;
    g_disabled = true;
    g_open = false;
    // The fault skipped our destructors, so give the lock back by hand.
    if (g_uiLockReady && g_uiLockOwner == GetCurrentThreadId()) {
        while (g_uiLockDepth > 0) {
            --g_uiLockDepth;
            LeaveCriticalSection(&g_uiLock);
        }
        g_uiLockOwner = 0;
    }
    if (wasOpen)
        input::OnOverlayOpenChanged(false);  // a button held in the window must not turn into a press in the game
    input::RemoveKeyHook();
    Log("overlay: fault 0x%08lX in TradeView's own drawing; the overlay is switched off for this session, the game carries on", exceptionCode);
}

// While a filter runs the stack is as full as it was at the fault. If that is what ran out, the little there is left may
// not do for a line in the log, and then the game would end here: so that waits until the stack has been unwound.
void OnCrash(unsigned long exceptionCode)
{
    if (exceptionCode != EXCEPTION_STACK_OVERFLOW)
        SwitchOff(exceptionCode);
}

void OnCaught(unsigned long exceptionCode)
{
    if (exceptionCode == EXCEPTION_STACK_OVERFLOW)
        SwitchOff(exceptionCode);
}

void RecoverAfterCrash()
{
    // By now everything between the fault and the place that caught it has been left. The lock
    // must have been given back exactly once on the way, whichever kind of fault it was.
    if (g_uiLockDepth != 0 || g_uiLockOwner != 0)
        Log("overlay: after the fault the window's lock is left at depth %d", g_uiLockDepth);
    IDirect3DDevice8* const device = g_device;
    if (device == nullptr)
        return;
    if (g_rendererReady)
        ImGui_ImplDX8_AbortFrame();  // a draw cut short left the game's device state changed
    if (g_ourSceneOpen) {
        g_ourSceneOpen = false;
        device->EndScene();          // or the game's next BeginScene would be refused
    }
    ReleaseDeviceObjects();          // nothing is drawn again, so nothing of ours stays on the device
}

bool HoldsDeviceObjects()
{
    return g_rendererReady;  // also after a fault: what was made still has to be released
}

long DeviceRefsHeld()
{
    if (!g_rendererReady)
        return 0;
    UiLock lock;
    return ImGui_ImplDX8_DeviceRefsHeld();
}

bool IsOpen()
{
    return g_open && !g_disabled;
}

bool IsDisabled()
{
    return g_disabled;
}

bool IsReady()
{
    return g_imguiReady && !g_disabled;
}

void Toggle()
{
    SetOpen(!g_open);
}

void SetOpen(bool open)
{
    if (g_disabled || open == g_open)
        return;

    UiLock lock;
    g_open = open;
    g_framesSinceOpen = 0;
    g_fading = open && g_cfg.fadeMs > 0;
    if (g_imguiReady) {
        ImGuiIO& io = ImGui::GetIO();
        io.MouseDrawCursor = open;
        // Start clean both ways: no key or button may stay "held" across the switch.
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
    input::OnOverlayOpenChanged(open);
    sound::Play(open ? data::Cue::Open : data::Cue::Close);
    Log("overlay %s", open ? "opened" : "closed");
    LogMeasurements(open ? "opened" : "closed");
}

}  // namespace tv::overlay

// Dear ImGui's assertion hook (see tv_imconfig.h). Logged a few times, then silent.
extern "C" void TvImGuiAssertFail(const char* expression, const char* file, int line)
{
    if (tv::overlay::g_assertsLogged < 5) {
        ++tv::overlay::g_assertsLogged;
        tv::Log("imgui assertion failed: %s (%s:%d)", expression, file, line);
    }
}
