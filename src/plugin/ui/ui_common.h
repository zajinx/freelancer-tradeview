// Small helpers shared by the tabs.
#pragma once

#include <string>
#include <vector>

#include "fldata/access.h"
#include "fldata/eventwords.h"
#include "fit.h"
#include "fldata/index.h"
#include "fldata/starmap.h"
#include "head_line.h"
#include "imgui.h"
#include "ui.h"

namespace tv::ui {

// "Planet Manhattan (New York)"
std::string BaseAndSystem(const fl::Index& index, int base);
const std::string& SystemOfBase(const fl::Index& index, int base);

// --- the pilot -----------------------------------------------------------------------------------
// All of these do nothing special while no save game has been read (frame.pilot is null).

// Why a page that lists only what the pilot has been to has nothing at all to list, and then `goesOn`. Without a save it begins
// as the line above the tabs does (head_line.h), and ends with what can be done about it, on a server as well. Empty where there
// is a base it can list.
std::string NothingYet(const Frame& frame, const char* goesOn);

// "Liberty Navy": the game's name for a faction of the index; "" for -1 or anything out of range.
const std::string& FactionName(const fl::Index& index, int faction);
// How a base's owners regard the pilot. False where that is not known: no pilot, or a base
// nobody owns.
bool BaseAttitude(const Frame& frame, int base, fl::Attitude* attitude, double* standing);
// style::Bad for hostile, style::Good for friendly, the ordinary text colour for neutral.
ImVec4 AttitudeColour(fl::Attitude attitude);
const char* AttitudeWord(fl::Attitude attitude);  // "hostile", "neutral", "friendly"
// "Owned by Liberty Navy, hostile to you (-0.86)." / "Owned by Liberty Navy." without a pilot /
// "" for a base nobody owns. For tooltips and page headers.
std::string OwnerLine(const Frame& frame, int base);
fl::Words OwnerWords(const Frame& frame, int base);  // the same, the owner as a name that leads somewhere
// Dim words, broken into lines where the room ends.
void DimText(const std::string& text);
// For a base the story has closed, that it has: "It is closed by the story for now: you cannot dock there."
std::string ClosedLine(const Frame& frame, int base);
// Text in the colour of the base's owners' attitude (ordinary where that is not known or neutral).
void BaseText(const Frame& frame, int base, const char* text);
// Why the pilot cannot buy a line of a base's market, as a sentence: "Needs level 12; you are
// level 4." or "Needs standing 0.30 with Liberty Navy; yours is -0.86." or both. "" when they
// can, and when there is no pilot.
std::string RefusalText(const Frame& frame, int base, const fl::MarketGood& line);

// --- where a pilot can get to ------------------------------------------------------------------------
// Whether the game's own map has that system: some it never shows, copies that its story needs and places a
// player is not meant to know of. One the pilot has been to is no secret any more.
bool OnTheGamesMap(const Frame& frame, int system);
// Whether that base counts among those there are to land on: a ship can (fldata/landing.h) in such a system, or the
// pilot has been there. The scenes behind the main menu are bases as well, and so are stations that are only there
// while the story has them.
bool CanBeLandedOn(const Frame& frame, int base);
// Whether there is no way for the pilot to come to that base: no ship of theirs can land at it, and they are not in it now.
bool NoWayIn(const Frame& frame, int base);

// --- names that lead to a page ---------------------------------------------------------------------
// A faction to its page in Reputation, a base to its page in Stations, a system to its bases in Stations, a
// good to its page in Items. Such a name looks the same on every page: whatever colour it has there, and a line
// under it, faint until the pointer is on it. What is only picked where it stands, as a route or a row of a list
// at the left, has no such line; nor has a name in a tooltip, which cannot be pressed.
using Leads = fl::Piece::Leads;

// Whether that page has anything to show for it: Stations and Items list only what the pilot has been to
// and seen traded, unless everything is shown, and Reputation has nothing without a pilot. A page that is switched off
// (tabs.h) has nothing to show either.
bool LeadsSomewhere(const Frame& frame, Leads leads, int index);
void LeadTo(const Frame& frame, Leads leads, int index);  // brings the page up
// The name as an item of its own. True when it is pressed, and then its page is on the way already. Plain
// text if there is no page for it.
bool NameLink(const Frame& frame, Leads leads, int index, const char* text, const ImVec4& colour);
// Words that can be pressed and look like such a name, for what leads somewhere else than to a name's page.
bool PressableWords(const char* text, const ImVec4& colour);
// The line alone, for a name that is drawn or pressed in another way: `at` is where its letters begin.
void NameLine(ImVec2 at, float width, const ImVec4& colour, bool pointed);
// The same under a name somewhere in a text that is already broken into lines, from `at`.
void NameLineIn(ImVec2 at, const std::string& lines, const std::string& name, const ImVec4& colour, bool pointed);
// "A", "A and B", "A, B and C", "A, B, C and 2 more".
fl::Words ListedNames(const fl::Words& names, size_t most = 99);
// Words of one colour with such names in them, broken into lines where the room ends. With `logAs`, each
// name in sight has its place written to the log: "<logAs> '<name>' centre at x, y".
void TextWithNames(const Frame& frame, const fl::Words& words, const ImVec4& colour, const char* logAs);

// --- headings, in the heading font ---------------------------------------------------------------
// The name of the thing a page or a panel is about.
void HeadingText(const char* text);
// A label with a line after it, above a part of a page.
void SectionText(const char* text);
// The header row of a table, in place of ImGui::TableHeadersRow.
void HeadersRow();
// The box above a list to type a part of a name into, as wide as there is room, and while there is something in it a
// cross at its right end that empties it and leaves the keyboard in the box. True when the text has changed.
bool FilterBox(const Frame& frame, const char* id, char* text, size_t size);
// An entry of a list or a drop-down; the selected one is in the colour of what is selected.
bool ListSelectable(const char* label, bool selected);

// Text at the right-hand edge of the current table cell.
void TextRight(const char* text);
// The same for a number that is already text: digits of equal width, so that a column lines up.
void FigureRight(const char* text);
// A whole number with thousands separators, right-aligned.
void NumberCell(double value);
// The level a base asks for ("-" for none) and the standing it asks for ("-" for none).
void LevelCell(int level);
void StandingCell(double standing);

// --- prices that have moved ----------------------------------------------------------------------------
// With the living market's prices in the game a trader asks something else here and there than the game's files say, and what the
// pages show and reckon with is what the trader asks (Frame::asked). All of these say nothing, and take no room, where that is not so.

// "usually 150": what the good costs at that base by the game's files.
std::string Usually(const Frame& frame, int base, int good);
// The same as a sentence, for the pointer on a row: "Its price here is usually 150."
std::string UsuallyLine(const Frame& frame, int base, int good);
// NumberCell for the price of a good at a base, with a small arrow before it, up or down, where it has moved. The column needs
// PriceWidth for that; `moved`: whether any price in it has.
void PriceCell(const Frame& frame, int base, int good, double price);
float PriceWidth(double largest, bool moved);
// "Some prices have moved: see Market", the last of it a link to that page; `beside`: on the line of the item before it, if there is
// room. For once on a page, by whoever has seen that one of the prices on it has moved. The log gets the link's place with `log`.
void PricesHaveMoved(const Frame& frame, bool beside, bool log);

// A drop-down of the systems in name order (only the known ones, if `known` is given), with one
// extra entry at the top for "no particular system" (*system is then -1). True when the choice
// changed.
bool SystemCombo(const char* label, const fl::Index& index, int* system, const char* anyLabel, float width, const fl::Known* known);

// --- the goods' pictures ----------------------------------------------------------------------
// Rows that show a good are made as tall as its picture (frame.iconSize). With no pictures to
// show, all of these leave things as they were.

// Between a table's header row and its rows: makes the rows tall, with the text of every cell in
// the middle of its row. PopTallRows goes after the last row, before EndTable.
void PushTallRows(const Frame& frame);
void PopTallRows(const Frame& frame);
// In a tall row: leaves room for a picture where the cursor is, and says where it goes.
ImVec2 IconSpot(const Frame& frame);
// The good's picture at that spot. False if it has none (or none yet).
bool DrawIcon(const Frame& frame, int good, ImVec2 spot);
// In a tall row: the good's picture, then the text.
void IconText(const Frame& frame, int good, const char* text);
// In a tall row: a name that leads to its page, whose whole row lights up under the pointer and can be
// pressed. True when it is. `height`: of what the row holds in all, where that is more than the name.
bool RowNameLink(const char* name, float height = 0.0f);
// A row of a plain list (not a table): picture and text on a bar as tall as the picture. True
// when it is clicked.
bool IconSelectable(const Frame& frame, int good, const char* text, bool selected, bool greyed);

// Takes what the map draws off it (Shared::routeGood and the rest); it stays empty until something is put there again.
void TakeOffTheMap(Shared* shared);

// --- waypoints in the game's own navigation --------------------------------------------------------------
// The Map's "Set waypoints" puts the way it draws there. The buttons that take that way off the map take them out again: Clear on
// the Map, whatever they were set for, and for a way of its own Clear in Trade Routes and "Remove from map" in Black
// Market. Only while the game still has what was set, and only at such a press. `page`: the one the button is on, a Tab value.

// What such a button's tooltip says of it, a line of its own with its break before it; empty where there is nothing to take out.
const char* WaypointsGoToo(const Shared& shared, int page);
// For when it is pressed.
void TakeWaypointsOut(Shared* shared, int page);
// For when "Set waypoints" is pressed. `first`: the base they lead to before the way on the map begins; empty if they begin with that.
void PutWaypointsIn(Shared* shared, const fl::WaypointList& list, const std::string& first);
// Why the running game cannot be given waypoints just now, whatever is on the map. Null if it can.
const char* GameSaysNo(const Frame& frame);
// Once in every frame of a page with such a button, before it draws: what it is to say of the last press. That stands until something else is
// on the map; until the game has let go of them, where they were set; else until the page is left. True if it is another than before.
bool FollowWaypointsNote(const Frame& frame, int page, WaypointsNote* note);
// On one line, and at the pointer where the room is too short for it.
void NoteText(const WaypointsNote& note);

// Text that ends in dots where the room does. True if it does.
bool CutText(const char* text);

// Whether all that lies between those heights is on screen: lists and pages scroll, and are cut at their edges.
bool InSight(float top, float bottom);
// Writes "<what> centre at x, y" to the log for the control drawn last, if its middle is in sight: the log says where a
// thing can be seen and pressed.
void LogCentre(const char* what);

// --- charts with a dot for every save ---------------------------------------------------------------
// Which of these points get one, by their places in the list: with thousands of saves nearly every dot would lie
// on others, and each takes time to draw. Of those within the same `size` pixels each way the first has one, and
// the last point of all, the newest save, always.
std::vector<size_t> DotsToDraw(const std::vector<fl::DrawPoint>& points, float size);

// A table laid out the way all of ours are.
// --- tables that do not cut names -------------------------------------------------------------------
// A column of a table, for FitTable. One with WidthStretch holds names, which are not to be cut.
struct TableColumn {
    const char* name;
    ImGuiTableColumnFlags flags;
    float usual;             // where there is room: its share of what the others leave or, with WidthFixed, its pixels
    float content;           // how wide the widest thing in it is
    int goes = 0;            // see FitColumn
    ImGuiID id = 0;          // for sorting
};
// As wide as any number up to that one is as a figure.
float FigureWidth(double largest);
// Between BeginTable and SetUpTable: how the columns share the table (see FitColumns). What the rows are sorted
// by never goes.
ColumnFit FitTable(const std::vector<TableColumn>& columns, int mostGoes = 0);
// How wide a table with those columns has to be for nothing in it to be cut. To be asked before BeginTable, and not of
// one that can be sorted.
float LeastWidth(const std::vector<TableColumn>& columns);
// How wide the longest word of a text is: what is broken between words needs no more than that.
float WidestWord(const std::string& text);
// Around a table that would be cut, or its words broken, if it got narrower than `least`: where there is less room than
// that, the table is in a part of the page of its own that scrolls sideways. To be there until after EndTable.
class Sideways {
public:
    Sideways(const char* id, float least);
    ~Sideways();
    Sideways(const Sideways&) = delete;
    Sideways& operator=(const Sideways&) = delete;
    float Width() const { return m_width; }  // for BeginTable; 0, all the room there is, where nothing scrolls

private:
    float m_width = 0.0f;
};
// Sets the columns up like that and draws their names; the next thing is the first row. Widths the player has
// dragged stay until there is something else to share out. `log`, if any, names the table in the log, with
// the place and the width of every column.
void SetUpTable(const std::vector<TableColumn>& columns, const ColumnFit& fit, const char* log = nullptr);

// As wide as a table has to be for FitTable to cut no name in it, with all of these columns there.
float WidthForAll(const std::vector<TableColumn>& columns, ImGuiTableFlags flags);
// BeginTable and EndTable for a table of these columns, laid out as below, that does not scroll. Where the room is
// too narrow for the names it is as wide as they need, in a part of the page that scrolls sideways.
bool BeginWholeTable(const char* id, const std::vector<TableColumn>& columns);
void EndWholeTable();

constexpr ImGuiTableFlags kTableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter |
                                        ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;

}  // namespace tv::ui
