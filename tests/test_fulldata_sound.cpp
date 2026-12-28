// The game's own interface sounds, read from a real install (see fulldata.h). Most of them are
// MPEG Layer 3, so these are also the tests of that decoder. Nothing here plays anything.
#include "testing.h"
#include "fulldata.h"

#include "fldata/ini_reader.h"
#include "fldata/sound.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

namespace {

namespace fs = std::filesystem;

constexpr size_t kNotThere = std::string::npos;

// The ones the trade window is to use, with their lengths in samples as the files state them
// (read off the install by a separate script). news_vendor_open lasts 7.1 seconds.
const struct {
    const char* nickname;
    size_t samples;
} kUsed[] = {
    {"ui_item_select", 3189},    {"ui_rollover", 4337},    {"ui_select_confirm", 3956}, {"ui_select_reject", 7488},   {"ui_open_infocard", 18745},
    {"ui_close_infocard", 5551}, {"map_tabs_open", 16559}, {"map_tabs_close", 13215},   {"news_vendor_open", 157247}, {"ui_filter_select", 3232},
};

// Null (after reporting the skip) when there is no install to read.
const fl::SoundNames* Names()
{
    static fl::SoundNames names;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return nullptr;
    if (names.files.empty())
        fl::LoadSoundNames(index->files, &names);
    return &names;
}

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

double Milliseconds(std::chrono::steady_clock::time_point since)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

// A WAV file cut at `length`, with its data chunk's size put right: whole as a WAV file, so that it
// is the MP3 decoder that meets the cut.
std::string CutInsideTheData(const std::string& whole, size_t data, size_t length)
{
    std::string cut = whole.substr(0, length);
    const uint32_t size = static_cast<uint32_t>(length - data);
    std::memcpy(&cut[data - 4], &size, sizeof(size));
    return cut;
}

}  // namespace

TEST(full_data_the_interface_sounds_are_found_and_decode)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    CHECK(names->warnings.empty());
    CHECK(names->files.size() > 1500);

    size_t bytes = 0;
    double total = 0.0;
    std::string lengths;
    for (const auto& used : kUsed) {
        const fs::path file = names->Find(used.nickname);
        CHECK(!file.empty() && fs::exists(file));
        fl::Sound sound;
        std::string error;
        const auto start = std::chrono::steady_clock::now();
        const bool ok = fl::LoadWav(file, &sound, &error);
        total += Milliseconds(start);
        if (!ok) {
            testing::Fail(__FILE__, __LINE__, std::string(used.nickname) + ": " + error);
            continue;
        }
        CHECK_EQ(sound.rate, 22050);
        CHECK_EQ(sound.channels, 1);
        CHECK(sound.Seconds() >= 0.02 && sound.Seconds() <= 4.0);
        CHECK_EQ(sound.samples.size(), std::min(used.samples, size_t(4 * 22050)));
        CHECK(std::any_of(sound.samples.begin(), sound.samples.end(), [](int16_t sample) { return sample > 1000 || sample < -1000; }));
        bytes += sound.samples.size() * sizeof(int16_t);
        char text[64];
        std::snprintf(text, sizeof(text), " %.3f", sound.Seconds());
        lengths += text;
    }
    std::printf("    ten sounds in %.1f ms, %zu bytes of samples; seconds:%s\n", total, bytes, lengths.c_str());
}

TEST(full_data_the_interface_sounds_have_the_lists_attenuations)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    for (const auto& used : kUsed) {
        const std::string nickname = used.nickname;
        const double expected = nickname == "ui_rollover" ? -25.0 : nickname == "ui_filter_select" ? -6.0 : nickname == "news_vendor_open" ? -5.0 : -8.0;
        CHECK_EQ(names->Attenuation(nickname), expected);
    }
    CHECK_NEAR(fl::VolumeFor(names->Attenuation("ui_rollover")), 0.0562, 0.0001);
}

// Why an attenuation is taken for decibels: nothing is above 0, and nothing is below the -96 at
// which the game puts silence.
TEST(full_data_attenuations_lie_where_decibels_would)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    CHECK(names->attenuation.size() > 1500);
    for (const auto& sound : names->attenuation)
        CHECK(sound.second <= 0.0 && sound.second >= -96.0);
}

TEST(full_data_a_click_starts_without_the_encoders_silence)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    for (const char* nickname : {"ui_item_select", "ui_rollover", "ui_select_confirm", "ui_filter_select", "ui_close_infocard", "map_tabs_open"}) {
        fl::Sound sound;
        std::string error;
        CHECK(fl::LoadWav(names->Find(nickname), &sound, &error));
        size_t first = 0;
        while (first < sound.samples.size() && sound.samples[first] < 500 && sound.samples[first] > -500)
            ++first;
        CHECK(first < 220);  // a hundredth of a second; with the silence left in it is about 1,100
    }
}

TEST(full_data_every_interface_sound_file_decodes_or_says_why_not)
{
    if (Names() == nullptr)
        return;
    int files = 0, decoded = 0;
    std::map<std::string, int> reasons;
    for (const fs::directory_entry& entry : fs::directory_iterator(fs::path(fulldata::Variable("FLHDE_DIR")) / "DATA" / "AUDIO" / "SOUNDS" / "UI")) {
        if (!fl::EqualsNoCase(entry.path().extension().string(), ".wav"))
            continue;
        ++files;
        fl::Sound sound;
        std::string error;
        if (fl::LoadWav(entry.path(), &sound, &error, 60.0)) {
            ++decoded;
            CHECK(error.empty());
            CHECK_EQ(sound.rate, 22050);
            CHECK_EQ(sound.channels, 1);
            CHECK(!sound.samples.empty());
        } else {
            CHECK(!error.empty());
            CHECK(sound.samples.empty());
            ++reasons[error];
        }
    }
    CHECK_EQ(files, 44);
    CHECK_EQ(decoded, 44);
    std::printf("    %d of %d files decoded\n", decoded, files);
    for (const auto& reason : reasons)
        std::printf("    refused: %s (%d)\n", reason.first.c_str(), reason.second);
}

TEST(full_data_an_mp3_sound_cut_short_does_no_harm)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    const std::string whole = Bytes(names->Find("ui_rollover"));
    const size_t mark = whole.find("data");
    CHECK(mark != kNotThere);
    if (mark == kNotThere)
        return;
    const size_t data = mark + 8;
    fl::Sound sound;
    std::string error;
    CHECK(fl::DecodeWav(whole, &sound, &error));
    const size_t all = sound.samples.size();

    // Cut as a failed copy would leave it: the data chunk says more than is there.
    for (size_t length = 0; length < whole.size(); length += 13) {
        CHECK(!fl::DecodeWav(whole.substr(0, length), &sound, &error));
        CHECK(!error.empty() && sound.samples.empty());
    }
    // Cut as a WAV file that is whole but holds less MP3.
    int shorter = 0;
    for (size_t length = data + 1; length < whole.size(); length += 13) {
        if (fl::DecodeWav(CutInsideTheData(whole, data, length), &sound, &error)) {
            CHECK(!sound.samples.empty() && sound.samples.size() <= all);
            shorter += sound.samples.size() < all;
        } else {
            CHECK(!error.empty() && sound.samples.empty());
        }
    }
    CHECK(shorter > 10);
}

TEST(full_data_a_damaged_mp3_sound_does_no_harm)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    const std::string whole = Bytes(names->Find("ui_select_confirm"));
    CHECK(whole.size() > 1000);
    if (whole.size() <= 1000)
        return;
    // Four bytes changed at a time, anywhere in the file: header, format, frames. Always the same
    // ones, so that a failure can be repeated.
    uint32_t random = 20261226;
    const auto next = [&random](size_t below) {
        random = random * 1664525u + 1013904223u;
        return static_cast<size_t>(random >> 8) % below;
    };
    int decoded = 0;
    for (int round = 0; round < 1000; ++round) {
        std::string damaged = whole;
        for (int i = 0; i < 4; ++i)
            damaged[next(round % 2 == 0 ? damaged.size() : 82)] = static_cast<char>(next(256));
        fl::Sound sound;
        std::string error;
        if (fl::DecodeWav(damaged, &sound, &error)) {
            ++decoded;
            CHECK(sound.rate > 0 && (sound.channels == 1 || sound.channels == 2));
            CHECK(!sound.samples.empty() && sound.Seconds() <= 4.0);
        } else {
            CHECK(!error.empty() && sound.samples.empty());
        }
    }
    CHECK(decoded > 100);
}

TEST(full_data_a_stereo_mp3_sound_is_cut_at_the_length_asked_for)
{
    const fl::SoundNames* names = Names();
    if (names == nullptr)
        return;
    const fs::path file = names->Find("music_bar_br02");
    CHECK(!file.empty() && fs::exists(file));
    fl::Sound sound;
    std::string error;
    CHECK(fl::LoadWav(file, &sound, &error, 1.25));
    CHECK_EQ(sound.channels, 2);
    CHECK_NEAR(sound.Seconds(), 1.25, 0.001);
}
