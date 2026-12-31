// The Log tab: the ship's log. Its first view is the timeline: every flight of the career being played, the
// newest first, one line each, which folds open to what happened on it in plain words. Its second view is
// the ledger: where the credits came from and went, how they went over time, the best runs and the goods.
//
// The words are made in fldata (eventwords.h). What is drawn is laid out once and kept until something
// changes: the history, the width, what is folded open, what is left out. In between, a frame only draws
// the lines that are in sight.
#include "ui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "data/game_data.h"
#include "data/memory.h"
#include "fldata/eventwords.h"
#include "fldata/format.h"
#include "fldata/starmap.h"
#include "fit.h"
#include "log.h"
#include "render/style.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

enum View { kFlights, kLedger, kViews };
const char* const kViewNames[kViews] = {"Flights", "Ledger"};
constexpr size_t kRunsListed = 12;

// Some letters of a line and where they go, from the corner of the block they are in. A name that leads
// somewhere can be pressed.
struct Letters {
    float x = 0.0f, y = 0.0f, width = 0.0f;
    std::string text;
    ImVec4 colour;
    Leads leads = Leads::Nowhere;
    int index = -1;
    size_t piece = 0;  // which piece of the line they are from: a name can go over two lines
};

// One line of an opened flight, over as many lines on the screen as it takes.
struct Block {
    float top = 0.0f, height = 0.0f;  // from under the flight's own line
    std::vector<Letters> letters;
    std::string about, figure;        // at the right-hand edge: "about ", "+1,485"
    bool gain = false;
    std::string hint;                 // about that amount, for when it is pointed at
    std::string fold;                 // there is small print behind the line: what it is remembered by
    bool unfolded = false;
    bool print = false;               // it is such small print
    float left = 0.0f;                // where its arrow goes, if it has one
    std::string text;                 // all of it, for the log file
};

// One flight.
struct Entry {
    int branch = -1;  // -1: on the line; else an index into History::offLine
    int flight = -1;  // an index into the flights there
    uint64_t key = 0;
    std::string when;
    std::string doubt;  // it is on its line against the computer's clock: what that means
    bool told = false, laid = false;
    fl::FlightWords words;
    std::string route;  // cut to the room there is
    std::vector<Block> blocks;
    float height = 0.0f;  // of those
    float widest = 0.0f;  // how far to the right their letters reach
};

// A save along the career, for the chart.
struct SavePoint {
    std::string title, where, more, written, file;
    double seconds = 0.0, credits = 0.0;
    int level = 0;
};

struct State {
    // What everything below was made from.
    const fl::Index* index = nullptr;
    int historyVersion = -1, careerVersion = -1, knownVersion = -1;
    std::unique_ptr<fl::Catalog> catalog;
    std::unique_ptr<fl::Narrator> narrator;

    unsigned systems = 0, bases = 0;    // how many have been visited...
    unsigned allSystems = 0, allBases = 0;  // ...of those a pilot can get to
    int newest = -1;                    // the save the window works from, as an index into Career::saves

    int view = kFlights;
    bool shown[fl::kTopics] = {true, true, true, true, true, true};
    std::vector<Entry> flights;         // the newest first
    std::vector<Entry> back;            // those gone back on
    std::vector<std::string> branches;  // per branch of those: where it left the line
    std::string backLine;               // "1 flight flown and then gone back on"
    std::set<uint64_t> open;            // flights that are folded open, by their keys
    std::set<std::string> unfolded;     // small print that is
    bool backOpen = false;
    // What was just folded open is brought into sight: a flight, small print, or the flights gone back on.
    uint64_t revealFlight = 0;
    std::string revealFold;
    bool revealBack = false;
    float width = 0.0f, font = 0.0f;    // what they are laid out for

    std::string foot, footHint, unread, unreadHint;
    std::string without, withoutHint;  // that the ship's memory is not in use, though it is switched on; and why

    std::vector<SavePoint> saves;
    std::vector<fl::Purpose> purposes;
    std::set<uint32_t> estimated;  // goods of the ledger whose profit hangs on a guess (Thing::id)
    float purposesHeight = 0.0f;
    fl::CreditsChart chart;             // for the size it was made for
    std::vector<size_t> chartDots;      // the points of it that have a dot
    ImVec2 chartSize = ImVec2(0.0f, 0.0f);
    bool chartStale = true;
    int pointed = -1;                   // the save the pointer is on

    // For the log file: after a change the page is written down once it has settled.
    int settle = 0;
    bool write = false;                 // in this very frame
    uint64_t tipFor = 0;                // the flight whose tooltip is up
};

State g_state;

size_t At(int i) { return static_cast<size_t>(i); }

ImU32 Ink(ImVec4 colour, float alpha = 1.0f)
{
    colour.w *= alpha;
    return ImGui::GetColorU32(colour);
}

void Settle() { g_state.settle = 3; }

// Whether the middle of something is inside the part of the window that can be seen.
bool InSight(ImVec2 middle)
{
    const ImVec2 a = ImGui::GetWindowDrawList()->GetClipRectMin(), b = ImGui::GetWindowDrawList()->GetClipRectMax();
    return middle.x > a.x && middle.y > a.y && middle.x < b.x && middle.y < b.y;
}

// A small triangle beside what folds: to the right while it is shut, down while it is open.
void Arrow(ImVec2 middle, float size, bool open, ImU32 ink)
{
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const float half = size * 0.5f, x = std::floor(middle.x) + 0.5f, y = std::floor(middle.y) + 0.5f;
    if (open)
        canvas->AddTriangleFilled(ImVec2(x - half, y - half * 0.6f), ImVec2(x + half, y - half * 0.6f), ImVec2(x, y + half * 0.7f), ink);
    else
        canvas->AddTriangleFilled(ImVec2(x - half * 0.6f, y - half), ImVec2(x - half * 0.6f, y + half), ImVec2(x + half * 0.7f, y), ink);
}

std::string Plural(size_t count, const char* one, const char* many) { return fl::FormatNumber(static_cast<double>(count)) + " " + (count == 1 ? one : many); }

// --- names that lead somewhere -------------------------------------------------------------------------

void SayPressed(const Frame& frame, const std::string& name)
{
    if (frame.diagnostics)
        Log("ui: log: '%s' pressed: its page is asked for", name.c_str());
}

void LogLink(const std::string& name)
{
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (InSight(ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f)))
        LogCentre(("ui: log: link '" + name + "'").c_str());
}

// A name in a cell of a table.
void NameCell(const Frame& frame, const std::string& text, Leads leads, int index)
{
    const bool link = !text.empty() && LeadsSomewhere(frame, leads, index);
    ImGui::PushID(ImGui::TableGetColumnIndex());
    if (NameLink(frame, leads, index, text.c_str(), link ? style::Bright : style::Text))
        SayPressed(frame, text);
    if (link && g_state.write)
        LogLink(text);
    ImGui::PopID();
}

// --- laying out the lines of a flight -------------------------------------------------------------------

float WidthOf(const char* begin, const char* end)
{
    return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, begin, end).x;
}

// Puts words between `left` and `right`, going on under `hang` where they need another line. A number
// stays with what it counts. Returns how many lines it took.
int LayWords(const Frame& frame, const fl::Words& words, const ImVec4& plain, float left, float hang, float right, float line, std::vector<Letters>* letters)
{
    struct Part {
        size_t piece, begin, end;
    };
    std::vector<Part> word;  // up to the next space, over as many pieces as that takes
    const float space = WidthOf(" ", nullptr);
    float x = left;
    int lines = 1;
    bool first = true, gap = false;
    size_t lastPiece = 0, lastEnd = 0;  // what the last letters put down were
    const auto put = [&] {
        if (word.empty())
            return;
        float width = 0.0f;
        for (const Part& part : word)
            width += WidthOf(words[part.piece].text.data() + part.begin, words[part.piece].text.data() + part.end);
        if (!first && x + (gap ? space : 0.0f) + width > right) {
            x = hang;
            ++lines;
            first = true;
        }
        const bool spaced = gap && !first;
        if (spaced)
            x += space;
        for (size_t i = 0; i < word.size(); ++i) {
            const Part& part = word[i];
            const fl::Piece& piece = words[part.piece];
            const std::string text = piece.text.substr(part.begin, part.end - part.begin);
            const float wide = WidthOf(text.data(), text.data() + text.size());
            const bool goesOn = !first && lastPiece == part.piece && lastEnd + (i == 0 && spaced ? 1 : 0) == part.begin && !letters->empty();
            if (goesOn) {
                Letters& run = letters->back();
                run.text += (i == 0 && spaced ? " " : "") + text;
                run.width = x + wide - run.x;
            } else {
                Letters run;
                run.x = x;
                run.y = static_cast<float>(lines - 1) * line;
                run.width = wide;
                run.text = text;
                run.piece = part.piece;
                const bool leads = LeadsSomewhere(frame, piece.leads, piece.index);
                run.leads = leads ? piece.leads : Leads::Nowhere;
                run.index = leads ? piece.index : -1;
                run.colour = piece.tone == fl::Piece::Tone::Quiet  ? style::Dim
                             : piece.tone == fl::Piece::Tone::Gain ? style::Good
                             : piece.tone == fl::Piece::Tone::Loss ? style::Bad
                                                                   : plain;
                letters->push_back(std::move(run));
            }
            x += wide;
            first = false;
            lastPiece = part.piece;
            lastEnd = part.end;
        }
        gap = false;
        word.clear();
    };
    bool number = true;  // the word so far is one
    for (size_t p = 0; p < words.size(); ++p) {
        const std::string& text = words[p].text;
        for (size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            if (c == ' ' && !(number && !word.empty())) {
                put();
                gap = true;
                number = true;
                continue;
            }
            number = number && ((c >= '0' && c <= '9') || c == ',');
            if (!word.empty() && word.back().piece == p && word.back().end == i)
                word.back().end = i + 1;
            else
                word.push_back({p, i, i + 1});
        }
    }
    put();
    return lines;
}

const fl::Flight& FlightOf(const data::History& history, const Entry& entry)
{
    return entry.branch < 0 ? history.flights[At(entry.flight)] : history.offLine[At(entry.branch)].flights[At(entry.flight)];
}

void Tell(const data::History& history, Entry* entry)
{
    if (entry->told)
        return;
    entry->words = g_state.narrator->Tell(FlightOf(history, *entry));
    entry->told = true;
}

// What there is to say about a flight's own line: what is doubtful about it, and what its amount leaves out. Folded, the flight
// has it at the pointer; unfolded, right under that line (LayOut).
std::vector<const std::string*> NotesAbout(const Entry& entry)
{
    std::vector<const std::string*> notes;
    for (const std::string* const note : {&entry.doubt, &entry.words.onwardNote})
        if (!note->empty())
            notes.push_back(note);
    return notes;
}

// The lines a flight folds open to, for the width there is.
void LayOut(const Frame& frame, Entry* entry)
{
    State& s = g_state;
    if (entry->laid)
        return;
    entry->laid = true;
    entry->blocks.clear();
    entry->widest = 0.0f;
    const float u = frame.scale, line = ImGui::GetTextLineHeight() + std::floor(2.0f * u), step = std::floor(16.0f * u), right = s.width;
    float y = std::floor(2.0f * u);
    const auto add = [&](const fl::Words& words, const ImVec4& plain, float left, float hang, const std::string& amount) -> Block& {
        Block block;
        block.top = y;
        block.left = left;
        float edge = right;
        if (!amount.empty()) {
            const size_t space = amount.find(' ');
            block.about = space == std::string::npos ? "" : amount.substr(0, space + 1);
            block.figure = amount.substr(block.about.size());
            block.gain = block.figure[0] == '+';
            edge -= ImGui::CalcTextSize(amount.c_str()).x + 14.0f * u;
        }
        block.height = line * static_cast<float>(LayWords(frame, words, plain, left, left + hang, edge, line, &block.letters));
        block.text = fl::TextOf(words) + (amount.empty() ? "" : " [" + amount + "]");
        for (const Letters& letters : block.letters)
            entry->widest = std::max(entry->widest, letters.x + letters.width);
        y += block.height;
        entry->blocks.push_back(std::move(block));
        return entry->blocks.back();
    };
    const auto say = [](const char* text) {
        fl::Piece piece;
        piece.text = text;
        piece.tone = fl::Piece::Tone::Quiet;
        return fl::Words{piece};
    };

    for (const std::string* const note : NotesAbout(*entry))
        add(say(note->c_str()), style::Dim, step, step, "");
    const std::vector<fl::Chapter> chapters = fl::Only(entry->words.chapters, s.shown);
    for (const fl::Chapter& chapter : chapters) {
        if (!entry->blocks.empty())
            y += std::floor(4.0f * u);
        add(chapter.title, style::Bright, step, step, "");
        for (const fl::EventLine& told : chapter.lines) {
            const bool folds = !told.folded.empty();
            const std::string key = std::to_string(entry->key) + "/" + std::to_string(static_cast<int>(chapter.when)) + "/" + std::to_string(static_cast<int>(told.topic));
            const float left = step * 2.0f;
            Block& block = add(told.words, style::Text, folds ? left + step : left, folds ? 0.0f : step, told.amount);
            if (!block.figure.empty()) {
                if (block.about == "about ")
                    block.hint = "Worked out from the listed prices.";
                else if (block.about == "exactly ")
                    block.hint = "At the listed prices the credits come out to the last one.";
                for (size_t i = 0; i < told.shares.size(); ++i)
                    block.hint += (block.hint.empty() ? "" : "\n") + told.shares[i];
            }
            if (!folds)
                continue;
            block.fold = key;
            block.left = left;
            block.unfolded = s.unfolded.count(key) != 0;
            if (!block.unfolded)
                continue;
            const bool pages = told.topic == fl::Topic::Missions;  // of the diary: whole paragraphs, set apart
            for (const fl::Words& print : told.folded) {
                add(print, pages ? style::Text : style::Dim, left + step, 0.0f, "").print = true;
                if (pages)
                    y += std::floor(line * 0.4f);
            }
        }
    }
    if (chapters.empty())
        add(say(entry->words.chapters.empty() ? "Nothing that the saves would tell." : "Nothing but what is switched off above."), style::Dim, step, step, "");
    entry->height = y + std::floor(8.0f * u);
}

void LayOutAgain()
{
    for (std::vector<Entry>* entries : {&g_state.flights, &g_state.back})
        for (Entry& entry : *entries)
            entry.laid = false;
    Settle();
}

// --- making it all again when something has changed ----------------------------------------------------

std::string NameOfSave(const data::History::Moment& moment)
{
    std::string name = moment.title.empty() ? moment.file : moment.title;
    std::replace_if(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');  // it has one line
    return name;
}

std::string WhereText(const fl::Place& place)
{
    return place.base >= 0 ? place.baseName + " (" + place.systemName + ")" : fl::PlaceText(place);
}

// A save as the chart tells of it. All of it is in the history: many saves can have been AutoSave.fl, and
// the folder holds the last of them only.
SavePoint PointOf(const data::History::Moment& moment)
{
    SavePoint point;
    point.title = NameOfSave(moment);
    point.where = WhereText(moment.place);
    point.written = moment.written;
    point.file = moment.file;
    point.seconds = moment.secondsPlayed;
    point.credits = moment.credits;
    point.level = moment.level;
    if (moment.kills >= 0 && moment.missionsDone >= 0)
        point.more = (moment.shipName.empty() ? "" : moment.shipName + ", ") + Plural(At(moment.kills), "kill", "kills") + ", " +
                     Plural(At(moment.missionsDone), "mission", "missions");
    return point;
}

void MakeFoot(const data::History& history)
{
    State& s = g_state;
    size_t saves = 0;
    std::string since;
    for (const data::History::Moment& moment : history.moments) {
        saves += moment.career == history.career ? 1 : 0;
        if (moment.career == history.career && since.empty())
            since = moment.written.substr(0, moment.written.find(' '));
    }
    const std::string back = since.empty() ? "." : ", back to " + since + ".";
    if (history.source == data::History::Source::Saves) {
        s.foot = "From " + Plural(saves, "save game", "save games") + back;
        s.footHint = "A save that has been written over is not among them.\n";
    } else {
        s.foot = "From the ship's memory and the save games: " + Plural(saves, "save", "saves") + back;
        s.footHint.clear();
    }
    s.footHint += "What happened between two saves is worked out from what is different in the later one:\nin what order it happened in flight is not known, nor a flight on which the game never saved.";
    if (history.careers > 1)
        s.foot += " There are saves of " + Plural(At(history.careers), "career", "careers") + "; this is the one being played.";
    // One sentence each, but for what the memory has left out: that is all in the last one.
    const size_t unread = history.problems.size() - (history.leftOut > 0 ? 1 : 0) + At(history.leftOut);
    s.unread = unread == 0 ? std::string() : Plural(unread, "save", "saves") + " could not be read.";
    s.without = history.withoutMemory.empty() ? "" : "The ship's memory is not in use.";
    s.withoutHint = history.withoutMemory;
    s.unreadHint.clear();
    for (size_t i = 0; i < history.problems.size() && i < 12; ++i)
        s.unreadHint += (i == 0 ? "" : "\n") + history.problems[i];
    if (history.problems.size() > 12)
        s.unreadHint += "\n...";
}

// Whether a flight that was gone back on is in the list: not where the pilot was only at a base, and did nothing.
bool Listed(const fl::Flight& flight)
{
    return flight.state != fl::Flight::State::OnBase || !flight.events.empty();
}

// Where a save of the flight was by the clock made before the one it follows, the flight is where it stands by what is
// likely only (fl::Flight::againstClock). The list has the newest flight at the top: the one before it is below.
std::string DoubtAbout(const data::History& history, const Entry& entry)
{
    const fl::Flight& flight = FlightOf(history, entry);
    if (!flight.againstClock)
        return std::string();
    std::vector<int> way = history.line;
    if (entry.branch >= 0) {
        const data::History::OffLine& off = history.offLine[At(entry.branch)];
        way = off.moments;
        way.insert(way.begin(), off.from);
    }
    // It begins with the save the one before it ended with. Is it the next that does not go with that, or one further on?
    const auto begins = std::find(way.begin(), way.end(), flight.first);
    const bool atOnce = begins != way.end() && begins + 1 != way.end() && history.moments[At(*(begins + 1))].againstClock;
    std::string what = "a save of this flight before the one it follows";
    if (atOnce && entry.flight > 0)
        what = entry.branch < 0 || Listed(history.offLine[At(entry.branch)].flights[At(entry.flight - 1)])
                   ? "this before the flight below"
                   : "this before the save of " + history.moments[At(flight.first)].written + " that it goes on from";
    else if (atOnce && entry.branch >= 0)
        what = "this before the flight it left from";
    return "The computer's clock has " + what + ". Either the clock was wrong, or this was flown first and given up.";
}

Entry MakeEntry(const data::History& history, int branch, int flight)
{
    Entry entry;
    entry.branch = branch;
    entry.flight = flight;
    const fl::Flight& what = FlightOf(history, entry);
    const auto moment = [&history](int i) { return i >= 0 && At(i) < history.moments.size() ? &history.moments[At(i)] : nullptr; };
    if (const data::History::Moment* last = moment(what.last))
        entry.when = last->written;
    // It stays the same flight while more is saved on it, so it goes by where it began.
    if (const data::History::Moment* first = moment(what.first))
        entry.key = first->savedAt * 31u + static_cast<uint64_t>(first->career + 1);
    entry.key = entry.key * 31u + static_cast<uint64_t>(branch + 2);
    entry.doubt = DoubtAbout(history, entry);
    return entry;
}

// The goods that were bought or sold at a base which is only the likeliest: what came of them is an estimate too.
std::set<uint32_t> EstimatedGoods(const data::History& history)
{
    std::set<uint32_t> goods;
    for (const fl::Ledger::Run& run : history.ledger.runs)
        if (!run.addsUp)
            goods.insert(run.good.id);
    for (const fl::Flight& flight : history.flights)
        for (const fl::Event& event : flight.events)
            if ((event.kind == fl::EventKind::Bought || event.kind == fl::EventKind::Sold) && !event.PlaceIsKnown())
                goods.insert(event.what.id);
    return goods;
}

void RebuildHistory(const Frame& frame)
{
    State& s = g_state;
    s.flights.clear();
    s.back.clear();
    s.branches.clear();
    s.saves.clear();
    s.purposes.clear();
    s.estimated.clear();
    s.foot.clear();
    s.unread.clear();
    s.without.clear();
    s.chartStale = true;
    s.pointed = -1;
    if (frame.history == nullptr)
        return;
    const data::History& history = *frame.history;
    for (size_t i = history.flights.size(); i-- > 0;)
        s.flights.push_back(MakeEntry(history, -1, static_cast<int>(i)));
    for (size_t branch = history.offLine.size(); branch-- > 0;) {
        const data::History::OffLine& off = history.offLine[branch];
        for (size_t i = off.flights.size(); i-- > 0;)
            if (Listed(off.flights[i]))
                s.back.push_back(MakeEntry(history, static_cast<int>(branch), static_cast<int>(i)));
    }
    for (const data::History::OffLine& off : history.offLine) {
        const bool known = off.from >= 0 && At(off.from) < history.moments.size();
        s.branches.push_back(known ? "Flown from the save '" + NameOfSave(history.moments[At(off.from)]) + "' of " + history.moments[At(off.from)].written +
                                         ", which was loaded again later:"
                                   : "Flown before an older save was loaded:");
    }
    s.backLine = history.flightsOffLine > 0 ? Plural(At(history.flightsOffLine), "flight", "flights") + " flown and then gone back on" : "What was done at a base and then gone back on";
    for (const int save : history.line)
        s.saves.push_back(PointOf(history.moments[At(save)]));
    s.purposes = fl::PurposesOf(history.ledger);
    s.estimated = EstimatedGoods(history);
    MakeFoot(history);
}

void Rebuild(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (s.index != &index) {
        s.narrator.reset();
        s.catalog = std::make_unique<fl::Catalog>(index);
        s.narrator = std::make_unique<fl::Narrator>(*s.catalog);
        s.index = &index;
    }
    s.historyVersion = frame.history != nullptr ? frame.history->version : -1;
    s.careerVersion = frame.career != nullptr ? frame.career->version : -1;
    s.knownVersion = frame.knownVersion;

    // The save the window works from goes by its file's name. (It is the one written last, which is not the
    // one played longest when an older save has been loaded.)
    const std::shared_ptr<const data::Scope> scope = data::GetScope();
    s.newest = -1;
    if (frame.career != nullptr && scope != nullptr && scope->haveSave)
        for (size_t i = 0; i < frame.career->saves.size(); ++i)
            if (frame.career->saves[i].fileName == scope->saveName)
                s.newest = static_cast<int>(i);
    // (`visited` and not `known`: where the pilot has been does not hang on what the window shows.)
    s.systems = s.bases = s.allSystems = s.allBases = 0;
    if (frame.visited != nullptr) {
        for (int i = 0; At(i) < index.universe.systems.size(); ++i) {
            s.systems += frame.visited->System(i);
            s.allSystems += OnTheGamesMap(frame, i);
        }
        for (int i = 0; At(i) < index.universe.bases.size(); ++i) {
            s.bases += frame.visited->Base(i);
            s.allBases += CanBeLandedOn(frame, i);
        }
    }
    RebuildHistory(frame);
    Settle();
}

// --- the totals ----------------------------------------------------------------------------------------

struct Total {
    std::string figure;
    const char* label;     // "kills"
    const char* fullName;  // for the pointer: "Kills"
};

// What the career comes to, in one line at the right-hand end of the views' row: from `left`, where the views
// end, to `right`. The level and the credits are in the line at the top of the window. What there is no room
// for is left out from the end, and the pointer has it all.
void Totals(const Frame& frame, const data::Career& career, float left, float right, float top)
{
    const State& s = g_state;
    // As of the newest save, or, if that is not among them, the last one played.
    const fl::Situation& pilot = s.newest >= 0 ? career.saves[At(s.newest)].pilot : frame.pilot != nullptr ? *frame.pilot : career.saves.back().pilot;
    std::vector<Total> totals = {{fl::PlayedText(pilot.secondsPlayed), "flown", "Time flown"},
                                 {fl::FormatNumber(pilot.kills), pilot.kills == 1 ? "kill" : "kills", "Kills"},
                                 {fl::FormatNumber(pilot.missionsDone), pilot.missionsDone == 1 ? "mission" : "missions", "Missions flown"}};
    if (frame.visited != nullptr) {
        totals.push_back({std::to_string(s.systems) + " of " + std::to_string(s.allSystems), "systems", "Systems visited"});
        totals.push_back({std::to_string(s.bases) + " of " + std::to_string(s.allBases), "bases", "Bases visited"});
    }
    const float space = std::ceil(ImGui::CalcTextSize(" ").x), apart = std::floor(ImGui::GetFontSize());
    std::vector<float> widths;
    for (const Total& total : totals)
        widths.push_back(ImGui::CalcTextSize(total.figure.c_str()).x + space + ImGui::CalcTextSize(total.label).x);
    const size_t shown = static_cast<size_t>(PiecesThatFit(widths, apart, right - left - apart * 1.5f));
    float taken = shown > 0 ? apart * static_cast<float>(shown - 1) : 0.0f;
    for (size_t i = 0; i < shown; ++i)
        taken += widths[i];

    const ImVec2 corner(std::floor(right - taken), std::floor(top + ImGui::GetStyle().FramePadding.y)), after = ImGui::GetCursorScreenPos();
    if (shown > 0) {
        ImDrawList* const canvas = ImGui::GetWindowDrawList();
        float x = corner.x;
        for (size_t i = 0; i < shown; ++i) {
            canvas->AddText(ImVec2(std::floor(x), corner.y), Ink(style::Bright), totals[i].figure.c_str());
            canvas->AddText(ImVec2(std::floor(x + widths[i] - ImGui::CalcTextSize(totals[i].label).x), corner.y), Ink(style::Dim), totals[i].label);
            x += widths[i] + apart;
        }
        ImGui::SetCursorScreenPos(corner);
        ImGui::Dummy(ImVec2(taken, ImGui::GetTextLineHeight()));
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            std::string text = "As of the newest save:";
            for (const Total& total : totals)
                text += std::string("\n") + total.fullName + ": " + total.figure;
            ImGui::SetTooltip("%s", text.c_str());
        }
        ImGui::SetCursorScreenPos(after);
    }
    if (!s.write)
        return;
    char where[96] = "not counted";
    if (frame.visited != nullptr)
        _snprintf_s(where, sizeof(where), _TRUNCATE, "%s systems, %s bases", totals[3].figure.c_str(), totals[4].figure.c_str());
    Log("ui: log: totals: %s, %d kills, %d missions; visited %s", totals[0].figure.c_str(), pilot.kills, pilot.missionsDone, where);
    Log("ui: log: line of totals: %u of %u shown, from %.0f to %.0f at %.0f, the views end at %.0f", static_cast<unsigned>(shown), static_cast<unsigned>(totals.size()),
        corner.x, right, corner.y + ImGui::GetTextLineHeight() * 0.5f, left);
}

// --- the timeline -----------------------------------------------------------------------------------------

// Which of the topics are told. More than fit beside each other go on the next line.
void Filters(const Frame& frame)
{
    State& s = g_state;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Show");
    const float edge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < fl::kTopics; ++i) {
        const fl::Topic topic = static_cast<fl::Topic>(i);
        const char* const name = fl::TopicName(topic);
        const float width = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(name).x, gap = 14.0f * frame.scale;
        if (ImGui::GetItemRectMax().x + gap + width < edge)
            ImGui::SameLine(0.0f, gap);
        if (ImGui::Checkbox(name, &s.shown[i]))
            LayOutAgain();
        ImGui::SetItemTooltip("%s", fl::TopicNote(topic));
        if (s.write)
            LogCentre((std::string("ui: log: filter '") + name + "'").c_str());
    }
}

// Where the columns of the list are: left edges for the texts, right edges for the numbers.
struct Columns {
    float route = 0.0f, routeEnd = 0.0f, when = 0.0f, flownEnd = 0.0f, jumpsEnd = 0.0f, creditsEnd = 0.0f;
};

Columns PlaceColumns(const Frame& frame, float width)
{
    const float u = frame.scale, gap = std::floor(14.0f * u);
    const auto wide = [u](const char* heading, const char* entry) {
        return std::ceil(std::max(ImGui::CalcTextSize(heading).x * 1.15f, ImGui::CalcTextSize(entry).x) + 2.0f * u);  // headings are in a wider font
    };
    Columns columns;
    columns.creditsEnd = width;
    columns.jumpsEnd = columns.creditsEnd - wide("Credits", "about +4,444,444") - gap;
    columns.flownEnd = columns.jumpsEnd - wide("Jumps", "44") - gap;
    const float whenEnd = columns.flownEnd - wide("Flown", "44 h 44 min") - gap;
    columns.when = whenEnd - wide("Last save", "2026-12-26 20:44");
    columns.route = std::floor(16.0f * u);
    columns.routeEnd = columns.when - gap;
    return columns;
}

void TextEndingAt(float x, float y, ImU32 ink, const char* text)
{
    ImGui::GetWindowDrawList()->AddText(ImVec2(std::floor(x - ImGui::CalcTextSize(text).x), y), ink, text);
}

// "+2,000" or "about +2,000". The two are drawn apart, as the figures' font has no letters. Returns how wide the figure is.
float AmountEndingAt(float x, float y, float gap, ImU32 ink, const std::string& amount)
{
    const std::string figure = amount.substr(std::min(amount.find_first_of("+-0123456789"), amount.size()));
    ImGui::PushFont(style::FigureFont());
    const float width = ImGui::CalcTextSize(figure.c_str()).x;
    TextEndingAt(x, y, ink, figure.c_str());
    ImGui::PopFont();
    if (figure.size() < amount.size())
        TextEndingAt(x - width - gap, y, Ink(style::Dim), amount.substr(0, amount.find_last_not_of(' ', amount.size() - figure.size() - 1) + 1).c_str());
    return width;
}

// The names of the columns, over the list and not in it, so that they stay where they are.
void Headings(const Frame& frame, const Columns& columns)
{
    const float pad = std::floor(3.0f * frame.scale), line = ImGui::GetTextLineHeight();
    const ImVec2 cursor = ImGui::GetCursorScreenPos(), corner(std::floor(cursor.x), std::floor(cursor.y));
    const float width = ImGui::GetContentRegionAvail().x;
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    canvas->AddRectFilled(corner, ImVec2(corner.x + width, corner.y + line + pad * 2.0f), ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
    ImGui::PushFont(style::HeadingFont());
    const ImU32 ink = Ink(style::Bright);
    const float y = std::floor(corner.y + pad + (line - ImGui::GetTextLineHeight()) * 0.5f);
    canvas->AddText(ImVec2(corner.x + columns.route, y), ink, "Flight");
    canvas->AddText(ImVec2(corner.x + columns.when, y), ink, "Last save");
    TextEndingAt(corner.x + columns.flownEnd, y, ink, "Flown");
    TextEndingAt(corner.x + columns.jumpsEnd, y, ink, "Jumps");
    TextEndingAt(corner.x + columns.creditsEnd, y, ink, "Credits");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(width, line + pad * 2.0f));
}

// The text if it fits, else as much of it as does, and an ellipsis.
std::string Cut(const std::string& text, float room)
{
    if (ImGui::CalcTextSize(text.c_str()).x <= room)
        return text;
    std::string part = text;
    while (!part.empty() && ImGui::CalcTextSize((part + "\xE2\x80\xA6").c_str()).x > room) {
        while (!part.empty() && (static_cast<unsigned char>(part.back()) & 0xC0) == 0x80)
            part.pop_back();
        if (!part.empty())
            part.pop_back();
    }
    return part + "\xE2\x80\xA6";
}

void DrawBlock(const Frame& frame, const Block& block, ImVec2 corner)
{
    State& s = g_state;
    const float u = frame.scale, line = ImGui::GetTextLineHeight();
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    if (!block.fold.empty()) {
        ImGui::SetCursorScreenPos(ImVec2(corner.x + block.left, corner.y));
        const float reach = block.letters.empty() ? 0.0f : block.letters.back().x + block.letters.back().width - block.left;
        if (ImGui::InvisibleButton("fold", ImVec2(std::max(1.0f, reach), std::max(1.0f, block.height)))) {
            if (s.unfolded.insert(block.fold).second)
                s.revealFold = block.fold;
            else
                s.unfolded.erase(block.fold);
            LayOutAgain();
        }
        const bool pointed = ImGui::IsItemHovered();
        Arrow(ImVec2(corner.x + block.left + 6.0f * u, corner.y + line * 0.5f), 8.0f * u, block.unfolded, Ink(pointed ? style::Bright : style::Text));
        for (const Letters& letters : block.letters)
            canvas->AddText(ImVec2(std::floor(corner.x + letters.x), std::floor(corner.y + letters.y)), Ink(pointed ? style::Bright : letters.colour), letters.text.c_str());
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        if (s.write && InSight(ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f)))
            LogCentre(("ui: log: fold '" + block.text + "'").c_str());
        return;
    }
    // A name can go over two lines: under the pointer all of it lights up.
    size_t pointed = SIZE_MAX;
    for (size_t i = 0; i < block.letters.size(); ++i) {
        const Letters& letters = block.letters[i];
        if (letters.leads == Leads::Nowhere)
            continue;
        ImGui::SetCursorScreenPos(ImVec2(corner.x + letters.x, corner.y + letters.y));
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::InvisibleButton("name", ImVec2(std::max(1.0f, letters.width), line))) {
            LeadTo(frame, letters.leads, letters.index);
            SayPressed(frame, letters.text);
        }
        if (ImGui::IsItemHovered()) {
            pointed = letters.piece;
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        if (s.write)
            LogLink(letters.text);
        ImGui::PopID();
    }
    for (const Letters& letters : block.letters) {
        const ImVec2 at(std::floor(corner.x + letters.x), std::floor(corner.y + letters.y));
        const bool leads = letters.leads != Leads::Nowhere;
        canvas->AddText(at, Ink(leads ? style::Bright : letters.colour), letters.text.c_str());
        if (leads)
            NameLine(at, letters.width, style::Bright, letters.piece == pointed);
    }
    if (block.figure.empty())
        return;
    const float right = corner.x + s.width;
    ImGui::PushFont(style::FigureFont());
    const float width = ImGui::CalcTextSize(block.figure.c_str()).x;
    canvas->AddText(ImVec2(std::floor(right - width), corner.y), Ink(block.gain ? style::Good : style::Text), block.figure.c_str());
    ImGui::PopFont();
    TextEndingAt(right - width - 4.0f * u, corner.y, Ink(style::Dim), block.about.substr(0, block.about.empty() ? 0 : block.about.size() - 1).c_str());
    const ImVec2 from(right - ImGui::CalcTextSize((block.about + block.figure).c_str()).x - 6.0f * u, corner.y);
    if (!block.hint.empty() && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(from, ImVec2(right, corner.y + line)))
        ImGui::SetTooltip("%s", block.hint.c_str());
}

// The flight's own line, and what it folds open to. Returns its height. Out of sight, only that is worked out.
// The line of an opened flight stays at the top of the list for as long as any of what it says is in sight.
float DrawEntry(const Frame& frame, const data::History& history, Entry* entry, int number, const Columns& columns, ImVec2 origin, float top)
{
    State& s = g_state;
    const float u = frame.scale, line = ImGui::GetTextLineHeight(), pad = std::floor(3.0f * u), row = line + pad * 2.0f;
    const bool open = s.open.count(entry->key) != 0;
    if (open) {
        Tell(history, entry);
        LayOut(frame, entry);
    }
    const float height = row + (open ? entry->height : 0.0f);
    const ImVec2 corner(std::floor(origin.x), std::floor(origin.y + top));
    const float seenTop = ImGui::GetWindowPos().y, seenEnd = seenTop + ImGui::GetWindowSize().y;
    if (corner.y > seenEnd || corner.y + height < seenTop)
        return height;
    Tell(history, entry);

    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    ImGui::PushID(static_cast<int>(entry->key ^ (entry->key >> 32)));
    const ImVec2 head(corner.x, open ? std::max(corner.y, std::min(std::floor(seenTop), corner.y + height - row)) : corner.y);
    if (head.y + row >= seenTop) {
        ImGui::SetCursorScreenPos(head);
        if (ImGui::InvisibleButton("flight", ImVec2(s.width, row))) {
            if (s.open.insert(entry->key).second) {
                s.revealFlight = entry->key;
            } else {
                s.open.erase(entry->key);
                if (corner.y < seenTop)
                    ImGui::SetScrollY(top);  // else the list would jump to some flight further down
            }
            Settle();
        }
        const bool pointed = ImGui::IsItemHovered();
        if (pointed || open || number % 2 == 0)
            canvas->AddRectFilled(head, ImVec2(head.x + s.width, head.y + row),
                                  ImGui::GetColorU32(pointed ? ImGuiCol_HeaderHovered : open ? ImGuiCol_Header : ImGuiCol_TableRowBgAlt));
        if (s.write && InSight(ImVec2(head.x + s.width * 0.5f, head.y + row * 0.5f)))
            LogCentre(("ui: log: " + std::string(entry->branch < 0 ? "flight " : "back flight ") + std::to_string(number)).c_str());
        const float y = head.y + pad;
        const ImU32 text = Ink(open ? style::Bright : style::Text);
        if (entry->route.empty())
            entry->route = Cut(entry->words.route, columns.routeEnd - columns.route);
        // Opened, it says these itself: what is doubtful about it, and what its amount leaves out.
        std::string besides;
        if (pointed && !open)
            for (const std::string* const note : NotesAbout(*entry))
                besides += (besides.empty() ? "" : "\n") + *note;
        const bool cut = entry->route != entry->words.route;
        if (pointed && (cut || !besides.empty()) && ImGui::BeginTooltip()) {
            if (cut)
                ImGui::TextUnformatted(entry->words.route.c_str());
            ImGui::PushTextWrapPos(360.0f * u);
            if (!besides.empty())
                ImGui::TextDisabled("%s", besides.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
            if (!besides.empty() && frame.diagnostics && s.tipFor != entry->key)
                Log("ui: log: tooltip of %s%d: %s", entry->branch < 0 ? "flight " : "back flight ", number, besides.c_str());
            s.tipFor = entry->key;
        } else if (s.tipFor == entry->key) {
            s.tipFor = 0;
        }
        Arrow(ImVec2(head.x + 7.0f * u, y + line * 0.5f), 8.0f * u, open, text);
        canvas->AddText(ImVec2(head.x + columns.route, y), text, entry->route.c_str());
        canvas->AddText(ImVec2(head.x + columns.when, y), Ink(style::Dim), entry->when.c_str());
        if (!entry->doubt.empty()) {
            const ImVec2 mark(std::floor(head.x + columns.when + ImGui::CalcTextSize(entry->when.c_str()).x + 4.0f * u), y);
            canvas->AddText(mark, Ink(style::Dim), "?");
            if (s.write && InSight(ImVec2(mark.x, y + line * 0.5f)))
                Log("ui: log: %s%d doubt centre at %.0f, %.0f", entry->branch < 0 ? "flight " : "back flight ", number, mark.x + ImGui::CalcTextSize("?").x * 0.5f, y + line * 0.5f);
        }
        TextEndingAt(head.x + columns.flownEnd, y, text, entry->words.time.c_str());
        const fl::Flight& flight = FlightOf(history, *entry);
        if (flight.jumps > 0)
            TextEndingAt(head.x + columns.jumpsEnd, y, text, std::to_string(flight.jumps).c_str());
        const bool gain = flight.credits - flight.boughtToGoOn > 0.0;  // as the amount: without what was bought for the way on
        const float figure = AmountEndingAt(head.x + columns.creditsEnd, y, 4.0f * u, gain ? Ink(style::Good) : text, entry->words.credits);
        if (s.write && InSight(ImVec2(head.x + columns.creditsEnd - 1.0f, y + line * 0.5f)))
            Log("ui: log: %s%d credits centre at %.0f, %.0f", entry->branch < 0 ? "flight " : "back flight ", number,
                head.x + columns.creditsEnd - figure * 0.5f, y + line * 0.5f);
    }
    if (open) {
        ImGui::PushClipRect(ImVec2(corner.x, head.y + row), ImVec2(corner.x + s.width, seenEnd), true);  // nothing of it under its line
        for (size_t i = 0; i < entry->blocks.size(); ++i) {
            const Block& block = entry->blocks[i];
            const float y = corner.y + row + block.top;
            if (y > seenEnd || y + block.height < seenTop)
                continue;
            ImGui::PushID(static_cast<int>(i));
            DrawBlock(frame, block, ImVec2(corner.x, y));
            ImGui::PopID();
        }
        ImGui::PopClipRect();
    }
    ImGui::PopID();
    return height;
}

// What the list holds, for the log file: every flight's line, and what the opened ones say.
void WriteDown(const data::History& history, const Columns& columns)
{
    State& s = g_state;
    int cut = 0;
    for (Entry& entry : s.flights) {
        Tell(history, &entry);
        cut += ImGui::CalcTextSize(entry.words.route.c_str()).x > columns.routeEnd - columns.route ? 1 : 0;
    }
    std::string topics;
    for (int i = 0; i < fl::kTopics; ++i)
        if (s.shown[i])
            topics += std::string(topics.empty() ? "" : ", ") + fl::TopicName(static_cast<fl::Topic>(i));
    Log("ui: log: flights: %d on the line, %d gone back on; %d cut short; showing %s", static_cast<int>(s.flights.size()), history.flightsOffLine, cut,
        topics.empty() ? "nothing" : topics.c_str());
    const auto write = [&](std::vector<Entry>& entries, const char* kind) {
        for (size_t i = 0; i < entries.size() && i < 60; ++i) {
            Entry& entry = entries[i];
            Tell(history, &entry);
            const fl::FlightWords& words = entry.words;
            Log("ui: log: %s %u: %s | %s%s | %s | %s | %s%s%s", kind, static_cast<unsigned>(i + 1), words.route.c_str(), entry.when.c_str(), entry.doubt.empty() ? "" : " ?",
                words.time.c_str(), words.jumps.c_str(), words.credits.c_str(), words.onward.empty() ? "" : ", for the way on ", words.onward.c_str());
            if (s.open.count(entry.key) == 0)
                continue;
            Log("ui: log: %s %u opened: %u lines, the widest %.0f of %.0f", kind, static_cast<unsigned>(i + 1), static_cast<unsigned>(entry.blocks.size()), std::ceil(entry.widest),
                s.width);
            for (const Block& block : entry.blocks)
                Log("ui: log: %s %u says: %s", kind, static_cast<unsigned>(i + 1), block.text.c_str());
        }
    };
    write(s.flights, "flight");
    if (s.backOpen)
        write(s.back, "back flight");
}

void Timeline(const Frame& frame, const data::History& history, float below)
{
    State& s = g_state;
    const float u = frame.scale, line = ImGui::GetTextLineHeight(), pad = std::floor(3.0f * u), row = line + pad * 2.0f;
    Filters(frame);

    // As wide with its scroll bar as without, so that nothing moves when it comes.
    const float width = std::floor(ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize - 4.0f * u);
    const Columns columns = PlaceColumns(frame, width);
    if (s.width != width || s.font != ImGui::GetFontSize()) {
        s.width = width;
        s.font = ImGui::GetFontSize();
        LayOutAgain();
        for (std::vector<Entry>* entries : {&s.flights, &s.back})
            for (Entry& entry : *entries)
                entry.route.clear();
    }
    if (s.write)
        WriteDown(history, columns);
    Headings(frame, columns);

    ImGui::BeginChild("flights", ImVec2(0.0f, -below));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float top = 0.0f, openTop = -1.0f, openEnd = 0.0f;  // the latter: what was just folded open
    const auto draw = [&](std::vector<Entry>& entries, size_t i) {
        const uint64_t key = entries[i].key;
        const float height = DrawEntry(frame, history, &entries[i], static_cast<int>(i + 1), columns, origin, top);
        if (key == s.revealFlight && height > row) {
            openTop = top;
            openEnd = top + height;
        }
        if (!s.revealFold.empty() && height > row && entries[i].laid) {
            const std::vector<Block>& blocks = entries[i].blocks;
            for (size_t b = 0; b < blocks.size(); ++b) {
                if (blocks[b].fold != s.revealFold || !blocks[b].unfolded)
                    continue;
                openTop = top + blocks[b].top;  // under the flight's own line
                for (openEnd = openTop + row + blocks[b].height; b + 1 < blocks.size() && blocks[b + 1].print; ++b)
                    openEnd = top + row + blocks[b + 1].top + blocks[b + 1].height;
                break;
            }
        }
        top += height;
    };
    const auto put = [&](float x, float room) {  // the cursor, for a line of its own
        ImGui::SetCursorScreenPos(ImVec2(std::floor(origin.x + x), std::floor(origin.y + top)));
        top += room;
    };
    for (size_t i = 0; i < s.flights.size(); ++i)
        draw(s.flights, i);
    if (history.line.size() < 2) {
        put(columns.route, line * 2.5f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + line * 0.5f);
        ImGui::PushTextWrapPos(width);
        ImGui::TextDisabled("%s", "There is one save so far. The log tells of a flight once the game has saved again.");
        ImGui::PopTextWrapPos();
    }
    if (!s.back.empty()) {
        top += pad * 2.0f;
        put(0.0f, row);
        const ImVec2 corner = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("gone back on", ImVec2(width, row))) {
            s.backOpen = s.revealBack = !s.backOpen;
            Settle();
        }
        const bool pointed = ImGui::IsItemHovered();
        ImGui::SetItemTooltip("%s", "An older save was loaded after these, so they are no part of the career:\nnot in the list above, nor in the ledger.");
        if (pointed)
            ImGui::GetWindowDrawList()->AddRectFilled(corner, ImVec2(corner.x + width, corner.y + row), ImGui::GetColorU32(ImGuiCol_HeaderHovered));
        const ImU32 ink = Ink(pointed || s.backOpen ? style::Text : style::Dim);
        Arrow(ImVec2(corner.x + 7.0f * u, corner.y + pad + line * 0.5f), 8.0f * u, s.backOpen, ink);
        ImGui::GetWindowDrawList()->AddText(ImVec2(std::floor(corner.x + columns.route), std::floor(corner.y + pad)), ink, s.backLine.c_str());
        if (s.write && InSight(ImVec2(corner.x + width * 0.5f, corner.y + row * 0.5f)))
            LogCentre("ui: log: gone back on");
        const float start = top - row;
        if (s.backOpen) {
            int branch = -1;
            for (size_t i = 0; i < s.back.size(); ++i) {
                if (s.back[i].branch != branch) {
                    branch = s.back[i].branch;
                    const float room = ImGui::CalcTextSize(s.branches[At(branch)].c_str(), nullptr, false, width - columns.route).y + pad * 2.0f;
                    put(columns.route, room);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pad);
                    ImGui::PushTextWrapPos(width);
                    ImGui::TextDisabled("%s", s.branches[At(branch)].c_str());
                    ImGui::PopTextWrapPos();
                }
                draw(s.back, i);
            }
        }
        if (s.revealBack && s.backOpen) {
            openTop = start;
            openEnd = top;
        }
    }
    // How long the list is, for its scroll bar.
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(1.0f, top));
    if (openTop >= 0.0f) {
        // What was just opened is brought into sight, from its first line on.
        const float seen = ImGui::GetWindowSize().y, scrolled = ImGui::GetScrollY();
        if (openEnd > scrolled + seen)
            ImGui::SetScrollY(std::min(openTop, openEnd - seen));
        s.revealFlight = 0;
        s.revealFold.clear();
        s.revealBack = false;
    }
    ImGui::EndChild();
}

// --- the chart -------------------------------------------------------------------------------------------

// A mark on its axis: "2 h", "45 min".
std::string MarkText(double seconds)
{
    const long long minutes = static_cast<long long>(seconds / 60.0 + 0.5);
    return minutes % 60 == 0 && minutes > 0 ? fl::FormatNumber(static_cast<double>(minutes / 60)) + " h" : fl::PlayedText(seconds + 1.0);
}

void PointTooltip(const SavePoint& save, bool newest)
{
    if (!ImGui::BeginTooltip())
        return;
    HeadingText(save.title.c_str());
    ImGui::Text("%s credits after %s, level %d", fl::FormatNumber(save.credits).c_str(), fl::PlayedText(save.seconds).c_str(), save.level);
    ImGui::TextUnformatted(save.where.c_str());
    if (!save.more.empty())
        ImGui::TextUnformatted(save.more.c_str());
    ImGui::TextDisabled("%s, saved %s", save.file.c_str(), save.written.c_str());
    if (newest)
        ImGui::TextColored(style::Accent, "The newest: this window works from it.");
    ImGui::EndTooltip();
}

void Chart(const Frame& frame, float height)
{
    State& s = g_state;
    const float u = frame.scale, line = ImGui::GetTextLineHeight();
    const ImVec2 cursor = ImGui::GetCursorScreenPos(), corner(std::floor(cursor.x), std::floor(cursor.y));
    const ImVec2 size(std::floor(ImGui::GetContentRegionAvail().x), std::floor(height));
    if (size.x < 160.0f * u || size.y < line * 4.0f || s.saves.empty())
        return;

    // Room at the left for the credits, below for the hours, above for the levels.
    double richest = 0.0;
    for (const SavePoint& save : s.saves)
        richest = std::max(richest, save.credits);
    const float gutter = std::min(size.x * 0.4f, ImGui::CalcTextSize(fl::FormatNumber(richest * 2.0).c_str()).x + 10.0f * u);
    const fl::DrawBox plot{std::floor(gutter), std::floor(line + 10.0f * u), std::floor(size.x - 24.0f * u), std::floor(size.y - line - 6.0f * u)};
    if (s.chartStale || s.chartSize.x != size.x || s.chartSize.y != size.y) {
        std::vector<fl::ChartSave> saves;
        for (const SavePoint& save : s.saves)
            saves.push_back({save.seconds, save.credits, save.level});
        s.chart = fl::MakeCreditsChart(saves, plot, static_cast<int>(plot.Width() / (76.0f * u)), static_cast<int>(plot.Height() / (line * 1.1f)));
        s.chartDots = DotsToDraw(s.chart.points, 3.0f * u);
        s.chartSize = size;
        s.chartStale = false;
    }
    const fl::CreditsChart& chart = s.chart;
    const auto on = [&corner](float x, float y) { return ImVec2(corner.x + x, corner.y + y); };
    const auto middleOfPixel = [](float value) { return std::floor(value) + 0.5f; };
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const ImU32 grid = ImGui::GetColorU32(ImGuiCol_TableBorderLight), words = Ink(style::Dim);

    // The axes: a faint line for every mark on the credits' one, a tick for every mark on the hours' one.
    for (int i = 0; i * chart.creditsStep <= chart.credits * 1.0001; ++i) {
        const float y = middleOfPixel(plot.bottom - plot.Height() * static_cast<float>(i * chart.creditsStep / chart.credits));
        const std::string text = fl::FormatNumber(i * chart.creditsStep);
        canvas->AddLine(on(plot.left, y), on(plot.right, y), i == 0 ? ImGui::GetColorU32(ImGuiCol_Border) : grid);
        canvas->AddText(on(std::floor(plot.left - 6.0f * u - ImGui::CalcTextSize(text.c_str()).x), std::floor(y - line * 0.5f)), words, text.c_str());
    }
    for (int i = 0; i * chart.secondsStep <= chart.seconds * 1.0001; ++i) {
        const float x = middleOfPixel(plot.left + plot.Width() * static_cast<float>(i * chart.secondsStep / chart.seconds));
        const std::string text = i == 0 ? "0" : MarkText(i * chart.secondsStep);
        canvas->AddLine(on(x, plot.bottom), on(x, plot.bottom + 4.0f * u), ImGui::GetColorU32(ImGuiCol_Border));
        canvas->AddText(on(std::floor(x - ImGui::CalcTextSize(text.c_str()).x * 0.5f), std::floor(plot.bottom + 5.0f * u)), words, text.c_str());
    }

    // Where the level went up: a line down to the save that first shows it, with the level on top.
    // Where two come too close for both numbers, the later one stands.
    const char* const levelWord = "level";
    canvas->AddText(on(std::floor(plot.left - 6.0f * u - ImGui::CalcTextSize(levelWord).x), 0.0f), words, levelWord);
    float free = plot.right + 24.0f * u;
    for (size_t i = chart.levelUps.size(); i-- > 0;) {
        const fl::DrawPoint& point = chart.points[At(chart.levelUps[i].save)];
        const float x = middleOfPixel(point.x);
        canvas->AddLine(on(x, line + 2.0f * u), on(x, point.y), Ink(style::Dim, 0.45f));
        const std::string text = std::to_string(chart.levelUps[i].level);
        const float width = ImGui::CalcTextSize(text.c_str()).x, left = std::floor(x - width * 0.5f);
        if (left + width + 4.0f * u > free)
            continue;
        free = left;
        canvas->AddText(on(left, 0.0f), Ink(style::Text), text.c_str());
    }

    // The money: a line through the saves over a faint filling, and a dot for each of them that can be told apart.
    for (size_t i = 1; i < chart.points.size(); ++i) {
        const fl::DrawPoint &a = chart.points[i - 1], &b = chart.points[i];
        if (b.x > a.x)
            canvas->AddQuadFilled(on(a.x, a.y), on(b.x, b.y), on(b.x, plot.bottom), on(a.x, plot.bottom), Ink(style::Text, 0.09f));
    }
    for (size_t i = 1; i < chart.points.size(); ++i)
        canvas->AddLine(on(chart.points[i - 1].x, chart.points[i - 1].y), on(chart.points[i].x, chart.points[i].y), Ink(style::Text), 2.0f * u);
    const auto dot = [&](size_t save, float radius, const ImVec4& colour) {
        const ImVec2 at = on(middleOfPixel(chart.points[save].x), middleOfPixel(chart.points[save].y));
        canvas->AddCircleFilled(at, (radius + 1.6f) * u, ImGui::GetColorU32(ImGuiCol_WindowBg));  // keeps it apart from the line and its neighbours
        canvas->AddCircleFilled(at, radius * u, Ink(colour));
        return at;
    };
    for (const size_t i : s.chartDots)
        if (i + 1 < chart.points.size())
            dot(i, 3.0f, style::Text);
    const ImVec2 newest = dot(chart.points.size() - 1, 4.5f, style::Accent);  // a career's line ends with the save made last
    if (s.write) {
        Log("ui: log: chart: %u points, 0 to %s, 0 to %s credits, level went up %u times", static_cast<unsigned>(chart.points.size()), fl::PlayedText(chart.seconds).c_str(),
            fl::FormatNumber(chart.credits).c_str(), static_cast<unsigned>(chart.levelUps.size()));
        Log("ui: log: chart's newest point centre at %.0f, %.0f", std::floor(newest.x), std::floor(newest.y));
        Log("ui: log: chart begins at %.0f", corner.x + plot.left);
    }

    // The save nearest to the pointer.
    ImGui::Dummy(size);
    int shown = -1;
    if (ImGui::IsItemHovered()) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        float nearest = 0.0f;
        for (size_t i = 0; i < chart.points.size(); ++i) {
            // Along the line counts most; of several at the same time, the nearest in height.
            const float away = std::fabs(corner.x + chart.points[i].x - mouse.x) * 8.0f + std::fabs(corner.y + chart.points[i].y - mouse.y);
            if (i == 0 || away <= nearest) {
                nearest = away;
                shown = static_cast<int>(i);
            }
        }
    }
    if (shown >= 0) {
        const SavePoint& save = s.saves[At(shown)];
        const bool last = At(shown) + 1 == s.saves.size();
        PointTooltip(save, last);
        const ImVec2 at = on(middleOfPixel(chart.points[At(shown)].x), middleOfPixel(chart.points[At(shown)].y));
        canvas->AddLine(on(middleOfPixel(chart.points[At(shown)].x), plot.top), on(middleOfPixel(chart.points[At(shown)].x), plot.bottom), Ink(style::Bright, 0.5f));
        canvas->AddCircle(at, 7.0f * u, Ink(style::Bright), 0, 1.6f * u);
        if (frame.diagnostics && shown != s.pointed)
            Log("ui: log: chart: pointing at '%s', %s, level %d, %s credits, %s, %s%s", save.title.c_str(), fl::PlayedText(save.seconds).c_str(), save.level,
                fl::FormatNumber(save.credits).c_str(), save.where.c_str(), save.more.c_str(), last ? "; the newest" : "");
    }
    s.pointed = shown;
}

// --- the ledger -------------------------------------------------------------------------------------------

// In front of a figure that hangs on a guess: the saves do not show for certain where something was traded, or for how
// much (Ledger::Run::addsUp, Purpose::about). Said once in a row of the runs, and what it means above their table.
constexpr char kAbout[] = "about ";

float FigureTextWidth(const std::string& figure)
{
    ImGui::PushFont(style::FigureFont());
    const float width = ImGui::CalcTextSize(figure.c_str()).x;
    ImGui::PopFont();
    return width;
}

// A figure at the right-hand edge of its cell.
void GuessedFigure(const std::string& figure, bool guess)
{
    ImGui::BeginGroup();  // the pointer finds both
    if (guess) {
        const float free = ImGui::GetContentRegionAvail().x - FigureTextWidth(figure) - ImGui::CalcTextSize(kAbout).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, std::floor(free)));
        ImGui::TextDisabled("%s", kAbout);
        ImGui::SameLine(0.0f, 0.0f);
    }
    FigureRight(figure.c_str());
    ImGui::EndGroup();
}

void PurposeRow(const char* name, const char* note, const char* figure, const ImVec4& ink, const ImVec4& figureInk, bool about = false)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushStyleColor(ImGuiCol_Text, ink);
    ImGui::TextUnformatted(name);
    ImGui::PopStyleColor();
    if (note != nullptr)
        ImGui::SetItemTooltip("%s", note);
    ImGui::TableNextColumn();
    ImGui::PushStyleColor(ImGuiCol_Text, figureInk);
    GuessedFigure(figure, about);
    ImGui::PopStyleColor();
}

// From the first save to the last: what came in, what went out.
void Purposes(const data::History& history)
{
    const State& s = g_state;
    const fl::Ledger& ledger = history.ledger;
    SectionText("Credits in and out");
    if (ImGui::BeginTable("purposes", 2, kTableFlags & ~ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Credits", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("about +44,444,444").x);
        const auto day = [](const SavePoint& save) { return save.written.substr(0, save.written.find(' ')); };
        PurposeRow(("First save, " + day(s.saves.front())).c_str(), nullptr, fl::FormatNumber(ledger.first).c_str(), style::Bright, style::Bright);
        for (const fl::Purpose& purpose : s.purposes)
            PurposeRow(purpose.name, purpose.note, fl::ChangeText(purpose.credits).c_str(), style::Text, purpose.credits > 0.0 ? style::Good : style::Text, purpose.about);
        PurposeRow(("Newest save, " + day(s.saves.back())).c_str(), nullptr, fl::FormatNumber(ledger.last).c_str(), style::Bright, style::Bright);
        ImGui::EndTable();
    }
    if (!s.write)
        return;
    Log("ui: log: ledger: %s at first, %s at last, %s an hour; %u runs, %u goods", fl::FormatNumber(ledger.first).c_str(), fl::FormatNumber(ledger.last).c_str(),
        fl::FormatNumber(ledger.PerHour()).c_str(), static_cast<unsigned>(ledger.runs.size()), static_cast<unsigned>(ledger.goods.size()));
    for (const fl::Purpose& purpose : s.purposes)
        Log("ui: log: purpose: %s %s%s", purpose.name, purpose.about ? kAbout : "", fl::ChangeText(purpose.credits).c_str());
}

// What the figures above leave to be asked.
void Notes(const fl::Ledger& ledger)
{
    ImGui::PushTextWrapPos(0.0f);
    if (g_state.purposes.empty())
        ImGui::TextDisabled("%s", "Between the saves so far nothing has come in or gone out.");
    if (ledger.otherIncome > 0.0)
        ImGui::TextDisabled("%s", "Other income is what the saves cannot break down: usually loot sold along the way, and mission pay the saves do not name.");
    if (ledger.seconds > 0.0)
        ImGui::TextDisabled("%s credits an hour flown: on the low side, as ships and equipment are paid out of it and time on the bases counts.",
                            fl::FormatNumber(ledger.PerHour()).c_str());
    ImGui::PopTextWrapPos();
}

const char* OriginText(const fl::Ledger::Run& run)
{
    return run.origin == fl::Ledger::Run::Origin::PickedUp ? "picked up" : "aboard at the first save";
}

// "Paid about 3,000", or where it came from if it was not bought: that cost nothing, or nobody knows what.
std::string PaidText(const fl::Ledger::Run& run, const char* about)
{
    switch (run.origin) {
    case fl::Ledger::Run::Origin::PickedUp: return "Picked up";
    case fl::Ledger::Run::Origin::Unknown: return "Aboard at the first save";
    default: return std::string("Paid ") + about + fl::FormatNumber(run.spent);
    }
}

void Runs(const Frame& frame, const fl::Ledger& ledger)
{
    const State& s = g_state;
    const float u = frame.scale;
    SectionText("Best runs");
    if (ledger.runs.empty()) {
        ImGui::TextDisabled("Nothing carried from one base to another and sold yet.");
        if (s.write)
            Log("ui: log: no runs yet");
        return;
    }

    struct Row {
        const fl::Ledger::Run* run;
        bool bought, guess;
        std::string units, good, trips, from, to, profit, hour;
    };
    std::vector<Row> rows;
    float goods = 0.0f, froms = 0.0f, tos = 0.0f, profits = 0.0f, hours = 0.0f;
    bool guesses = false;
    const auto wide = [](const std::string& text) { return ImGui::CalcTextSize(text.c_str()).x; };
    const float icon = frame.iconSize > 0.0f ? frame.iconSize + std::floor(6.0f * u) : 0.0f;
    for (size_t i = 0; i < ledger.runs.size() && i < kRunsListed; ++i) {
        const fl::Ledger::Run& run = ledger.runs[i];
        Row row;
        row.run = &run;
        row.bought = run.origin == fl::Ledger::Run::Origin::Bought;
        row.guess = !run.addsUp;
        row.units = fl::FormatNumber(run.units) + " ";
        row.good = run.good.name.empty() ? "of something unknown" : run.good.name;
        row.trips = run.trips > 1 ? ", " + std::to_string(run.trips) + " trips" : std::string();
        row.from = row.bought ? run.from.baseName : OriginText(run);
        row.to = run.to.baseName;
        row.profit = fl::ChangeText(run.Profit());
        row.hour = run.seconds > 0.0 ? fl::FormatNumber(run.PerHour()) : "-";
        goods = std::max(goods, icon + wide(row.units) + wide(row.good) + wide(row.trips));
        froms = std::max(froms, wide(row.from));
        tos = std::max(tos, wide(row.to));
        profits = std::max(profits, (row.guess ? wide(kAbout) : 0.0f) + FigureTextWidth(row.profit));
        hours = std::max(hours, FigureTextWidth(row.hour));
        guesses = guesses || row.guess;
        rows.push_back(std::move(row));
    }
    if (guesses)
        DimText("Where it says \"about\", the saves do not show for certain where it was traded, or for how much.");
    if (ImGui::BeginTable("runs", 5, kTableFlags)) {
        // Where the names need the room, the credits an hour give way; the pointer has them.
        const std::vector<TableColumn> columns = {{"Goods", ImGuiTableColumnFlags_WidthStretch, 1.8f, goods},
                                                  {"From", ImGuiTableColumnFlags_WidthStretch, 1.7f, froms},
                                                  {"To", ImGuiTableColumnFlags_WidthStretch, 1.9f, tos},
                                                  {"Profit", ImGuiTableColumnFlags_WidthFixed, 76.0f * u, profits},
                                                  {"An hour", ImGuiTableColumnFlags_WidthFixed, 76.0f * u, hours, 1}};
        const ColumnFit fit = FitTable(columns, 1);
        SetUpTable(columns, fit, s.write ? "best runs" : nullptr);
        PushTallRows(frame);
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& row = rows[i];
            const fl::Ledger::Run& run = *row.run;
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            DrawIcon(frame, run.good.index, IconSpot(frame));
            ImGui::TextUnformatted(row.units.c_str());
            ImGui::SameLine(0.0f, 0.0f);
            NameCell(frame, row.good, Leads::Good, run.good.index);
            if (!row.trips.empty()) {
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::TextDisabled("%s", row.trips.c_str());
            }
            ImGui::TableNextColumn();
            if (row.bought)
                NameCell(frame, row.from, Leads::Base, run.from.base);
            else
                ImGui::TextDisabled("%s", row.from.c_str());
            ImGui::TableNextColumn();
            NameCell(frame, row.to, Leads::Base, run.to.base);
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, run.Profit() > 0.0 ? style::Good : style::Text);
            GuessedFigure(row.profit, row.guess);
            ImGui::PopStyleColor();
            const char* const about = row.guess ? kAbout : "";
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s, sold for %s%s.%s", PaidText(run, about).c_str(), about, fl::FormatNumber(run.earned).c_str(),
                                  fit.shown[4] || !(run.seconds > 0.0) ? "" : ("\nThat is " + std::string(about) + row.hour + " an hour.").c_str());
            if (ImGui::TableNextColumn()) {
                FigureRight(row.hour.c_str());
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Over %s, from the save before loading to the save after selling.", fl::PlayedText(run.seconds).c_str());
            }
            ImGui::PopID();
            if (s.write) {
                Log("ui: log: run %u: %d %s, %s > %s, %s%s, %s an hour", static_cast<unsigned>(i + 1), run.units, run.good.name.c_str(), row.from.c_str(), row.to.c_str(), about,
                    row.profit.c_str(), fl::FormatNumber(run.PerHour()).c_str());
            }
        }
        PopTallRows(frame);
        ImGui::EndTable();
    }
    DimText("At the listed prices. The time is that from one save to the next, so the credits an hour are on the low side.");
}

void Goods(const Frame& frame, const fl::Ledger& ledger)
{
    const State& s = g_state;
    const float u = frame.scale;
    if (ledger.goods.empty())
        return;
    SectionText("Goods traded");
    const auto guess = [&s](const fl::Ledger::GoodRecord& good) { return s.estimated.count(good.good.id) != 0; };
    float profits = 76.0f * u;
    bool guesses = false;
    for (const fl::Ledger::GoodRecord& good : ledger.goods) {
        guesses = guesses || guess(good);
        profits = std::max(profits, std::ceil((guess(good) ? ImGui::CalcTextSize(kAbout).x : 0.0f) + FigureTextWidth(fl::ChangeText(good.Profit()))));
    }
    if (guesses)
        DimText("Where it says \"about\", the profit is an estimate.");
    if (!ImGui::BeginTable("goods", 7, kTableFlags))
        return;
    ImGui::TableSetupColumn("Good", ImGuiTableColumnFlags_WidthStretch);
    for (const char* heading : {"Bought", "Picked up", "Sold", "Lost", "Aboard"})
        ImGui::TableSetupColumn(heading, ImGuiTableColumnFlags_WidthFixed, std::ceil(ImGui::CalcTextSize(heading).x * 1.15f + 4.0f * u));
    ImGui::TableSetupColumn("Profit", ImGuiTableColumnFlags_WidthFixed, profits);
    HeadersRow();
    PushTallRows(frame);
    for (size_t i = 0; i < ledger.goods.size(); ++i) {
        const fl::Ledger::GoodRecord& good = ledger.goods[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        DrawIcon(frame, good.good.index, IconSpot(frame));
        NameCell(frame, good.good.name.empty() ? "something unknown" : good.good.name, Leads::Good, good.good.index);
        for (const int count : {good.bought, good.pickedUp, good.sold, good.lost, good.held}) {
            ImGui::TableNextColumn();
            if (count != 0)
                NumberCell(count);
            else
                FigureRight("-");
        }
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, good.Profit() > 0.0 ? style::Good : style::Text);
        GuessedFigure(fl::ChangeText(good.Profit()), guess(good));
        ImGui::PopStyleColor();
        ImGui::PopID();
        if (s.write && i < 60)
            Log("ui: log: traded %u: %s, bought %d, picked up %d, sold %d, lost %d, aboard %d, %s%s", static_cast<unsigned>(i + 1), good.good.name.c_str(), good.bought, good.pickedUp,
                good.sold, good.lost, good.held, guess(good) ? kAbout : "", fl::ChangeText(good.Profit()).c_str());
    }
    PopTallRows(frame);
    ImGui::EndTable();
}

void LedgerView(const Frame& frame, const data::History& history, float below)
{
    State& s = g_state;
    const float u = frame.scale;
    ImGui::BeginChild("ledger", ImVec2(0.0f, -below));
    const float width = ImGui::GetContentRegionAvail().x, apart = 16.0f * u;
    // What came in and went out, with the chart beside it, as tall as that.
    const float left = std::floor(std::clamp(width * 0.4f, 250.0f * u, 400.0f * u));
    ImGui::BeginChild("purposes", ImVec2(left, 0.0f), ImGuiChildFlags_AutoResizeY);
    Purposes(history);
    ImGui::EndChild();
    const float height = std::max(ImGui::GetItemRectSize().y, 150.0f * u);
    ImGui::SameLine(0.0f, apart);
    ImGui::BeginChild("worth", ImVec2(0.0f, height), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    SectionText("Credits by time flown");
    Chart(frame, ImGui::GetContentRegionAvail().y - 2.0f * u);
    ImGui::EndChild();
    if (height != s.purposesHeight) {
        s.purposesHeight = height;  // it takes a frame or two to find its height
        Settle();
    }
    Notes(history.ledger);
    Runs(frame, history.ledger);
    Goods(frame, history.ledger);
    if (s.write && ImGui::GetScrollMaxY() > 0.0f) {
        const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
        Log("ui: log: ledger's bar at %.0f, %.0f to %.0f", at.x + size.x - ImGui::GetStyle().ScrollbarSize * 0.5f, at.y, at.y + size.y);
    }
    ImGui::EndChild();
}

// --- the page ---------------------------------------------------------------------------------------------

// What the line at the bottom has behind where all this comes from: a notice, and what is wrong.
struct FootNote {
    const char* text;
    const char* hint;  // at the pointer
    ImVec4 colour;
    bool beside;       // stands on the line of what is before it; else on one of its own
};

std::vector<FootNote> FootNotes(const Frame& frame)
{
    const State& s = g_state;
    const float width = ImGui::GetContentRegionAvail().x, space = ImGui::GetStyle().ItemSpacing.x + 8.0f * frame.scale;
    std::vector<FootNote> notes;
    float end = ImGui::CalcTextSize(s.foot.c_str()).x;  // of a foot of several lines this is past the edge
    for (const FootNote& note : {FootNote{s.without.c_str(), s.withoutHint.c_str(), style::Text, false}, FootNote{s.unread.c_str(), s.unreadHint.c_str(), style::Warning, false}}) {
        if (note.text[0] == '\0')
            continue;
        const float wide = ImGui::CalcTextSize(note.text).x;
        notes.push_back(note);
        notes.back().beside = end + space + wide < width;
        end = notes.back().beside ? end + space + wide : wide;
    }
    return notes;
}

float FootHeight(const Frame& frame)
{
    const float width = ImGui::GetContentRegionAvail().x, line = ImGui::GetTextLineHeight(), gap = ImGui::GetStyle().ItemSpacing.y;
    float height = ImGui::CalcTextSize(g_state.foot.c_str(), nullptr, false, width).y + gap;
    for (const FootNote& note : FootNotes(frame))
        height += note.beside ? 0.0f : line + gap;
    return height;
}

void Foot(const Frame& frame)
{
    const State& s = g_state;
    const std::vector<FootNote> notes = FootNotes(frame);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", s.foot.c_str());
    const ImVec2 from = ImGui::GetItemRectMin(), to = ImGui::GetItemRectMax();
    ImGui::SetItemTooltip("%s", s.footHint.c_str());
    std::string all = s.foot;
    for (const FootNote& note : notes) {
        if (note.beside)
            ImGui::SameLine();
        ImGui::TextColored(note.colour, "%s", note.text);
        if (s.write)
            LogCentre((std::string("ui: log: foot's note '") + note.text + "'").c_str());
        ImGui::SetItemTooltip("%s", note.hint);
        all += std::string(" ") + note.text;
    }
    ImGui::PopTextWrapPos();
    if (s.write) {
        Log("ui: log: foot: %s", all.c_str());
        Log("ui: log: foot from %.0f, %.0f to %.0f, %.0f", from.x, from.y, to.x, to.y);
    }
}

// The page's two views, each by its name. Returns where the last one ends.
float Views()
{
    State& s = g_state;
    float end = ImGui::GetCursorScreenPos().x;
    if (!ImGui::BeginTabBar("views"))
        return end;
    for (int i = 0; i < kViews; ++i) {
        const bool lit = i == s.view;  // its name is in the colour of what is selected
        if (lit)
            ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
        const bool up = ImGui::BeginTabItem(kViewNames[i]);
        if (lit)
            ImGui::PopStyleColor();
        if (s.write)
            LogCentre((std::string("ui: log: view '") + kViewNames[i] + "'").c_str());
        end = ImGui::GetItemRectMax().x;
        if (!up)
            continue;
        if (s.view != i) {
            s.view = i;
            Settle();
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    return end;
}

}  // namespace

void DrawLog(const Frame& frame)
{
    State& s = g_state;
    const data::Career* const career = frame.career;
    const data::History* const history = frame.history;
    const bool saves = (career != nullptr && !career->saves.empty()) || (history != nullptr && !history->moments.empty());
    if (!saves && career == nullptr && history == nullptr) {
        ImGui::TextDisabled("Reading the pilot's log...");
        return;
    }
    const int historyVersion = history != nullptr ? history->version : -1, careerVersion = career != nullptr ? career->version : -1;
    if (s.index != frame.index || s.historyVersion != historyVersion || s.careerVersion != careerVersion || s.knownVersion != frame.knownVersion)
        Rebuild(frame);
    if (frame.tabFrames == 1)
        Settle();
    s.write = s.settle > 0 && --s.settle == 0 && frame.diagnostics;

    if (!saves) {
        const bool unread = history != nullptr && !history->problems.empty();
        DimText(unread              ? "No save game could be read. The log starts when the game next saves."
                : frame.multiplayer ? "Multiplayer game: the server keeps your pilot, and the log is made from the saves on this computer. So it stays empty."
                                    : std::string(kNoSave) + " The log starts when the game first saves. In multiplayer it stays empty: it is made from the saves on this computer, "
                                                             "and the server keeps your pilot.");
        if (unread) {
            ImGui::TextColored(style::Warning, "%s", s.unread.c_str());
            for (const std::string& problem : history->problems)
                ImGui::TextWrapped("%s", problem.c_str());
        }
        if (history != nullptr && !history->withoutMemory.empty())
            ImGui::TextWrapped("%s", history->withoutMemory.c_str());
        if (s.write)
            Log("ui: log: there are no saved games to show");
        return;
    }
    const ImVec2 row = ImGui::GetCursorScreenPos();
    const float edge = row.x + ImGui::GetContentRegionAvail().x, viewsEnd = Views();
    if (career != nullptr && !career->saves.empty())
        Totals(frame, *career, viewsEnd, edge, row.y);
    if (s.write)
        Log("ui: log: shows the %s", s.view == kLedger ? "ledger" : "flights");
    if (history == nullptr) {
        ImGui::TextDisabled("Working out what happened between the saves...");
        return;
    }
    if (history->line.empty() || s.saves.empty()) {
        ImGui::TextDisabled("The saves tell of no career that can be followed.");
        return;
    }
    const float below = FootHeight(frame);
    if (s.view == kLedger)
        LedgerView(frame, *history, below);
    else
        Timeline(frame, *history, below);
    Foot(frame);
    s.write = false;
}

}  // namespace tv::ui
