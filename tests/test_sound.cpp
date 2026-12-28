// Sounds: reading WAV files, finding the file a nickname stands for, and the WAV that is handed to
// Windows to play. Nothing here plays anything. The fixtures are written by
// tests/fixtures/sounds/make_sounds.py; MPEG Layer 3 sounds are tested on the game's own files, in
// test_fulldata_sound.cpp.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>

#include "fixture_install.h"
#include "fldata/sound.h"

namespace {

namespace fs = std::filesystem;

// What make_sounds.py puts in its files.
const std::vector<int16_t> kMono = {0, 1000, -1000, 32767, -32768, 2, -2, 300};
const std::vector<int16_t> kStereo = {100, -100, 200, -200, 32767, -32768, 0, 4};
const std::vector<int16_t> kFromBytes = {0, 127 * 256, -128 * 256, 256, -256};

fs::path Sounds()
{
    return fs::path(TV_FIXTURE_DIR) / "sounds";
}

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Decodes a fixture, reporting why if it is refused.
fl::Sound Decoded(const char* name, double maxSeconds = 4.0)
{
    fl::Sound sound;
    std::string error;
    if (!fl::DecodeWav(Bytes(Sounds() / name), &sound, &error, maxSeconds))
        testing::Fail(__FILE__, __LINE__, std::string(name) + " was refused: " + error);
    return sound;
}

bool Has(const std::string& text, const char* part)
{
    return text.find(part) != std::string::npos;
}

bool Has(const std::vector<std::string>& texts, const char* part)
{
    return std::any_of(texts.begin(), texts.end(), [&](const std::string& text) { return Has(text, part); });
}

fl::Sound Made(int rate, int channels, std::vector<int16_t> samples)
{
    fl::Sound sound;
    sound.rate = rate;
    sound.channels = channels;
    sound.samples = std::move(samples);
    return sound;
}

// The sound MakeWav makes, read back.
std::vector<int16_t> AtVolume(const fl::Sound& sound, double volume)
{
    fl::Sound back;
    std::string error;
    if (!fl::DecodeWav(fl::MakeWav(sound, volume), &back, &error))
        testing::Fail(__FILE__, __LINE__, "what MakeWav made was refused: " + error);
    CHECK_EQ(back.rate, sound.rate);
    CHECK_EQ(back.channels, sound.channels);
    return back.samples;
}

fl::SoundNames NamesIn(const fs::path& exeDir)
{
    fl::SoundNames names;
    fl::GameFiles files;
    std::string error;
    if (!fl::LocateGameFiles(exeDir, &files, &error))
        testing::Fail(__FILE__, __LINE__, error);
    fl::LoadSoundNames(files, &names);
    return names;
}

}  // namespace

// ------------------------------------------------------------------------------- reading WAV files

TEST(wav_reads_16_bit_mono)
{
    const fl::Sound sound = Decoded("pcm16-mono.wav");
    CHECK_EQ(sound.rate, 22050);
    CHECK_EQ(sound.channels, 1);
    CHECK(sound.samples == kMono);
    CHECK_NEAR(sound.Seconds(), 8.0 / 22050, 1e-9);
}

TEST(wav_reads_16_bit_stereo)
{
    const fl::Sound sound = Decoded("pcm16-stereo.wav");
    CHECK_EQ(sound.rate, 44100);
    CHECK_EQ(sound.channels, 2);
    CHECK(sound.samples == kStereo);
    CHECK_NEAR(sound.Seconds(), 4.0 / 44100, 1e-9);
}

TEST(wav_reads_8_bit_as_16_bit)
{
    const fl::Sound sound = Decoded("pcm8-mono.wav");
    CHECK_EQ(sound.rate, 11025);
    CHECK_EQ(sound.channels, 1);
    CHECK(sound.samples == kFromBytes);
}

TEST(wav_skips_chunks_it_has_no_use_for)
{
    // One of them is a "fact" that says three samples: for plain PCM the data itself decides.
    CHECK(Decoded("extra-chunks.wav").samples == kMono);
    CHECK(Decoded("fmt18.wav").samples == kMono);
}

TEST(wav_steps_over_the_byte_that_pads_an_odd_chunk)
{
    CHECK(Decoded("odd-chunk.wav").samples == kMono);
}

TEST(wav_leaves_out_a_last_frame_that_is_not_whole)
{
    const std::vector<int16_t> firstFrame = {7, 8};
    CHECK(Decoded("half-a-sample.wav").samples == firstFrame);
}

TEST(wav_cuts_a_sound_at_the_longest_length_asked_for)
{
    CHECK_EQ(Decoded("five-seconds.wav").samples.size(), size_t(4000));  // four seconds unless told otherwise
    CHECK_EQ(Decoded("five-seconds.wav", 60.0).samples.size(), size_t(5000));
    CHECK_EQ(Decoded("five-seconds.wav", 1e300).samples.size(), size_t(5000));
    const fl::Sound sound = Decoded("five-seconds.wav", 1.5);
    CHECK_EQ(sound.samples.size(), size_t(1500));
    CHECK_NEAR(sound.Seconds(), 1.5, 1e-9);
    if (sound.samples.size() == 1500) {
        CHECK_EQ(sound.samples[0], int16_t(10 * 256));
        CHECK_EQ(sound.samples[1499], int16_t(20 * 256));
    }
}

TEST(wav_refuses_to_decode_no_time_at_all)
{
    for (const double seconds : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN()}) {
        fl::Sound sound;
        std::string error;
        CHECK(!fl::DecodeWav(Bytes(Sounds() / "pcm16-mono.wav"), &sound, &error, seconds));
        CHECK(Has(error, "no length"));
        CHECK(sound.samples.empty());
    }
}

TEST(wav_refuses_what_it_cannot_read_and_says_why)
{
    const struct {
        const char* file;
        const char* reason;
    } cases[] = {
        {"data-too-long.wav", "cut short"},
        {"data-far-too-long.wav", "cut short"},
        {"chunk-too-long.wav", "cut short"},
        {"truncated-header.wav", "cut short"},
        {"not-riff.wav", "not a WAV file"},
        {"not-wave.wav", "not a WAV file"},
        {"no-such-file.wav", "not a WAV file"},  // no bytes at all
        {"adpcm.wav", "format 2"},
        {"pcm24.wav", "24 bits"},
        {"zero-channels.wav", "0 channels"},
        {"six-channels.wav", "6 channels"},
        {"zero-rate.wav", "0 samples a second"},
        {"huge-rate.wav", "2147483647 samples a second"},
        {"bad-align.wav", "does not add up"},
        {"short-fmt.wav", "format is cut short"},
        {"no-fmt.wav", "without saying its format"},
        {"no-data.wav", "no sound data"},
        {"empty-data.wav", "no sound data"},
        {"mp3-short-fmt.wav", "format is cut short"},
    };
    for (const auto& c : cases) {
        fl::Sound sound = Made(7, 7, {7});
        std::string error;
        CHECK(!fl::DecodeWav(Bytes(Sounds() / c.file), &sound, &error));
        if (!Has(error, c.reason))
            testing::Fail(__FILE__, __LINE__, std::string(c.file) + ": the reason is \"" + error + "\", expected it to mention \"" + c.reason + "\"");
        CHECK_EQ(sound.rate, 0);
        CHECK_EQ(sound.channels, 0);
        CHECK(sound.samples.empty());
        CHECK(!fl::DecodeWav(Bytes(Sounds() / c.file), &sound, nullptr));  // the reason is optional
    }
}

TEST(wav_refuses_a_file_cut_short_anywhere)
{
    const std::string whole = Bytes(Sounds() / "pcm16-mono.wav");
    CHECK_EQ(whole.size(), size_t(60));
    for (size_t length = 0; length < whole.size(); ++length) {
        fl::Sound sound;
        std::string error;
        CHECK(!fl::DecodeWav(std::string_view(whole).substr(0, length), &sound, &error));
        CHECK(!error.empty() && error != "not written yet");
    }
}

TEST(wav_with_mp3_that_is_not_mp3_is_refused)
{
    // The reason depends on whether this Windows has an MP3 decoder; the refusal does not.
    fl::Sound sound;
    std::string error;
    CHECK(!fl::DecodeWav(Bytes(Sounds() / "mp3-not-really.wav"), &sound, &error));
    CHECK(!error.empty() && error != "not written yet");
    CHECK(sound.samples.empty());
}

TEST(wav_loads_from_a_file)
{
    fl::Sound sound;
    std::string error = "left over";
    CHECK(fl::LoadWav(Sounds() / "pcm16-mono.wav", &sound, &error));
    CHECK(sound.samples == kMono);
    CHECK(error.empty());
    CHECK(fl::LoadWav(Sounds() / "five-seconds.wav", &sound, &error, 0.5));
    CHECK_EQ(sound.samples.size(), size_t(500));
}

TEST(wav_that_cannot_be_loaded_is_named_in_the_reason)
{
    fl::Sound sound;
    std::string error;
    CHECK(!fl::LoadWav(Sounds() / "no-such-file.wav", &sound, &error));
    CHECK(Has(error, "cannot open"));
    CHECK(Has(error, "no-such-file.wav"));
    CHECK(!fl::LoadWav(Sounds() / "zero-channels.wav", &sound, &error));
    CHECK(Has(error, "zero-channels.wav: "));
    CHECK(Has(error, "0 channels"));
    CHECK(!fl::LoadWav(Sounds(), &sound, &error));  // a folder
    CHECK(!error.empty() && error != "not written yet");
    CHECK(sound.samples.empty());
}

TEST(sound_without_a_rate_or_channels_has_no_length)
{
    CHECK_EQ(fl::Sound().Seconds(), 0.0);
    CHECK_EQ(Made(0, 1, {1, 2}).Seconds(), 0.0);
    CHECK_EQ(Made(22050, 0, {1, 2}).Seconds(), 0.0);
}

// ------------------------------------------------------------------------------- the WAV to be played

TEST(makewav_writes_a_whole_wav_file)
{
    const std::string expected("RIFF\x2C\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\x44\xAC\0\0\x10\xB1\x02\0\x04\0\x10\0data\x08\0\0\0\x01\0\xFF\xFF\xFF\x7F\0\x80", 52);
    CHECK(fl::MakeWav(Made(44100, 2, {1, -1, 32767, -32768}), 1.0) == expected);
}

TEST(makewav_at_full_volume_is_the_sound_as_recorded)
{
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), 1.0) == kMono);
    CHECK(AtVolume(Decoded("pcm16-stereo.wav"), 1.0) == kStereo);
}

TEST(makewav_scales_the_samples_by_the_volume)
{
    const std::vector<int16_t> half = {0, 500, -500, 16384, -16384, 1, -1, 150};  // 32767 / 2, rounded
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), 0.5) == half);
}

TEST(makewav_at_volume_0_is_silence_of_the_same_length)
{
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), 0.0) == std::vector<int16_t>(kMono.size(), int16_t(0)));
}

TEST(makewav_keeps_the_volume_between_0_and_1)
{
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), 7.5) == kMono);
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), std::numeric_limits<double>::infinity()) == kMono);
    const std::vector<int16_t> silence(kMono.size(), int16_t(0));
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), -0.5) == silence);
    CHECK(AtVolume(Decoded("pcm16-mono.wav"), std::numeric_limits<double>::quiet_NaN()) == silence);
}

TEST(makewav_of_nothing)
{
    CHECK(fl::MakeWav(fl::Sound(), 1.0).empty());
    CHECK(fl::MakeWav(Made(22050, 0, {1}), 1.0).empty());
    CHECK_EQ(fl::MakeWav(Made(22050, 1, {}), 1.0).size(), size_t(44));             // a header, no samples
    CHECK_EQ(fl::MakeWav(Made(22050, 2, {1, 2, 3}), 1.0).size(), size_t(44 + 4));  // whole frames only
}

// ------------------------------------------------------------------------------- nicknames

TEST(sound_names_come_from_the_lists_in_freelancer_ini)
{
    const fl::SoundNames names = NamesIn(MiniExe());
    CHECK_EQ(names.files.size(), size_t(7));
    CHECK(names.warnings.empty());
    const fs::path file = names.Find("ui_item_select");
    CHECK_EQ(file.filename().string(), std::string("select.wav"));
    CHECK(fs::exists(file));
    fl::Sound sound;
    std::string error;
    CHECK(fl::LoadWav(file, &sound, &error));
    CHECK_EQ(sound.samples.size(), size_t(441));
    CHECK_NEAR(sound.Seconds(), 0.02, 1e-9);
}

TEST(sound_names_are_found_whatever_the_letter_case)
{
    const fl::SoundNames names = NamesIn(MiniExe());
    CHECK_EQ(names.Find("UI_ITEM_Select").filename().string(), std::string("select.wav"));
    CHECK_EQ(names.Find("ui_select_confirm").filename().string(), std::string("confirm.wav"));  // written UI_Select_Confirm
}

TEST(sound_names_that_no_list_has_give_an_empty_path)
{
    const fl::SoundNames names = NamesIn(MiniExe());
    CHECK(names.Find("ui_no_such_sound").empty());
    CHECK(names.Find("").empty());
    CHECK(fl::SoundNames().Find("ui_item_select").empty());
}

TEST(sound_names_the_first_list_wins)
{
    const fl::SoundNames names = NamesIn(Sounds() / "lists");
    CHECK_EQ(names.Find("shared").filename().string(), std::string("first.wav"));
    CHECK_EQ(names.Find("twice").filename().string(), std::string("once.wav"));
    CHECK(names.Find("only_in_second") == (Sounds() / "lists" / "deeper" / "second.wav").lexically_normal());
}

TEST(sound_names_only_from_data_sounds_and_only_sound_sections)
{
    const fl::SoundNames names = NamesIn(Sounds() / "lists");
    CHECK(!names.files.empty());
    CHECK(names.Find("not_listed").empty());
    CHECK(names.Find("not_a_sound").empty());
}

TEST(sound_names_a_list_that_cannot_be_read_is_a_warning)
{
    const fl::SoundNames names = NamesIn(Sounds() / "lists");
    CHECK(Has(names.warnings, "missing.ini"));
    CHECK(Has(names.warnings, "damaged.ini"));
    CHECK(Has(names.warnings, "No_File"));  // a sound that names no file
    CHECK_EQ(names.warnings.size(), size_t(3));
    CHECK(!names.Find("only_in_second").empty());  // the lists after them are still read
}

TEST(sound_names_carry_the_attenuation_as_written)
{
    const fl::SoundNames names = NamesIn(Sounds() / "lists");
    CHECK_EQ(names.Attenuation("half_steps"), -20.5);
    CHECK_EQ(names.Attenuation("HALF_Steps"), -20.5);
    CHECK_EQ(names.Attenuation("only_in_second"), 4.0);
    CHECK_EQ(NamesIn(MiniExe()).Attenuation("ui_select_confirm"), -8.0);
}

TEST(sound_names_without_an_attenuation_have_0)
{
    const fl::SoundNames names = NamesIn(Sounds() / "lists");
    CHECK_EQ(names.Attenuation("in_words"), 0.0);
    CHECK_EQ(names.Attenuation("not_a_number"), 0.0);  // written "nan"
    CHECK_EQ(names.Attenuation("no_such_sound"), 0.0);
    CHECK_EQ(names.Attenuation(""), 0.0);
    CHECK_EQ(fl::SoundNames().Attenuation("shared"), 0.0);
    CHECK_EQ(NamesIn(MiniExe()).Attenuation("ui_select_reject"), 0.0);  // the list gives none
}

TEST(sound_names_the_first_list_wins_for_the_attenuation_too)
{
    const fl::SoundNames names = NamesIn(Sounds() / "lists");
    CHECK_EQ(names.Attenuation("shared"), -12.0);
    CHECK_EQ(names.Attenuation("twice"), 0.0);  // the first gives none; the -9 belongs to the one that is not used
}

TEST(volume_for_an_attenuation)
{
    CHECK_EQ(fl::VolumeFor(0.0), 1.0);
    CHECK_NEAR(fl::VolumeFor(-6.0), 0.501187, 1e-6);
    CHECK_NEAR(fl::VolumeFor(-20.0), 0.1, 1e-12);
    CHECK_NEAR(fl::VolumeFor(-40.0), 0.01, 1e-12);
}

TEST(volume_for_stays_between_0_and_1)
{
    CHECK_EQ(fl::VolumeFor(4.0), 1.0);
    CHECK_EQ(fl::VolumeFor(1e300), 1.0);
    CHECK_EQ(fl::VolumeFor(std::numeric_limits<double>::quiet_NaN()), 1.0);  // no number counts as 0
    for (const double attenuation : {-1000.0, -1e300, -std::numeric_limits<double>::infinity()})
        CHECK(fl::VolumeFor(attenuation) >= 0.0 && fl::VolumeFor(attenuation) < 1e-9);
}

TEST(sound_names_without_freelancer_ini_are_none_and_a_warning)
{
    fl::GameFiles files;
    files.exeDir = Sounds();
    files.dataDir = Sounds();
    fl::SoundNames names;
    names.files["left_over"] = "left_over.wav";
    names.attenuation["left_over"] = -5.0;
    fl::LoadSoundNames(files, &names);
    CHECK(names.files.empty());
    CHECK(names.attenuation.empty());
    CHECK_EQ(names.warnings.size(), size_t(1));
    CHECK(Has(names.warnings, "freelancer.ini"));
}
