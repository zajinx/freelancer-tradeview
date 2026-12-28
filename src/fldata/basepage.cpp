#include "basepage.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace fl {
namespace {

// The description's two cards come joined by an empty line. The first one is where they part:
// an empty line inside the story stays in it.
std::vector<std::string> PartsOf(const std::string& description)
{
    std::vector<std::string> parts;
    const size_t gap = description.find("\n\n");
    for (std::string_view part : {std::string_view(description).substr(0, gap),
                                  gap != std::string::npos ? std::string_view(description).substr(gap) : std::string_view()}) {
        while (!part.empty() && part.front() == '\n')
            part.remove_prefix(1);
        while (!part.empty() && part.back() == '\n')
            part.remove_suffix(1);
        if (!part.empty())
            parts.emplace_back(part);
    }
    return parts;
}

// What the missions say of a base that stands in no system's file, or why it cannot be said whose it is.
void AddFromTheStory(const Index& index, const Lore* lore, size_t base, BasePage* page)
{
    if (base >= index.baseOwner.size())
        return;
    const auto nameless = [&index](int faction) { return index.factionNames[static_cast<size_t>(faction)].empty(); };
    if (index.baseOwner[base] >= 0) {
        page->ownerUnread = nameless(index.baseOwner[base]);
        return;
    }
    const Base& here = index.universe.bases[base];
    if (!here.owner.empty() || !index.universe.systems[static_cast<size_t>(here.system)].read) {
        page->ownerUnread = true;
        return;
    }
    if (!here.doors.empty() || lore == nullptr)
        return;  // it stands there, and nobody is named; or the missions have not been looked at yet
    const StoryBase* const story = lore->FindStoryBase(here.nickname);
    if (story == nullptr || story->faction.empty()) {
        page->ownerUnread = !lore->missionsRead;
    } else {
        page->storyOwner = index.factions.Find(story->faction);
        if (page->storyOwner >= 0 && nameless(page->storyOwner))
            page->storyOwner = -1;
        page->ownerUnread = page->storyOwner < 0;
    }
    if (story != nullptr && page->description.empty())
        page->description = PartsOf(index.CardText(story->idsInfo));
}

}  // namespace

BasePage MakeBasePage(const Index& index, const Lore* lore, int base, int storyReached)
{
    BasePage page;
    if (base < 0 || static_cast<size_t>(base) >= index.universe.bases.size())
        return page;
    page.description = PartsOf(index.BaseDescription(base));
    AddFromTheStory(index, lore, static_cast<size_t>(base), &page);

    const BaseLore* here = lore != nullptr ? lore->Find(index.universe.bases[static_cast<size_t>(base)].nickname) : nullptr;
    if (here == nullptr || index.resources == nullptr)
        return page;

    for (const int which : here->news) {
        if (which < 0 || static_cast<size_t>(which) >= lore->news.size())
            continue;
        const NewsItem& item = lore->news[static_cast<size_t>(which)];
        if (!OnShow(item.from, item.to, storyReached)) {
            ++page.newsHeldBack;
            continue;
        }
        BasePage::News news{NewsHeadline(*index.resources, item), NewsText(*index.resources, item)};
        if (news.headline.empty() && news.text.empty())
            continue;
        page.news.push_back(std::move(news));
        page.latestStart = std::max(page.latestStart, StoryPoint(item.from));
    }

    for (const Rumour& told : here->rumours) {
        if (!OnShow(told.from, told.to, storyReached)) {
            ++page.rumoursHeldBack;
            continue;
        }
        BasePage::Rumour rumour{RumourText(*index.resources, told), index.factions.Find(told.faction)};
        if (rumour.text.empty())
            continue;
        page.rumours.push_back(std::move(rumour));
        page.latestStart = std::max(page.latestStart, StoryPoint(told.from));
    }
    return page;
}

}  // namespace fl
