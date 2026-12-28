#include "testing.h"

#include "fixture_install.h"
#include "fldata/resources.h"

#include <algorithm>

namespace {

std::vector<std::filesystem::path> Dlls()
{
    return {MiniExe() / "resources.dll", MiniExe() / "Names.dll", MiniExe() / "Cards.dll", MiniExe() / "Missing.dll"};
}

uint32_t Id(uint32_t dll, uint32_t entry)
{
    return (dll << 16) | entry;
}

}  // namespace

TEST(resources_names_come_from_the_dll_the_id_points_at)
{
    fl::Resources resources;
    std::vector<std::string> warnings;
    resources.Load(Dlls(), &warnings);
    CHECK_EQ(resources.Name(Id(1, 1)), std::string("Planet Alpha"));
    CHECK_EQ(resources.Name(Id(1, 22)), std::string("Engine Components"));
    CHECK_EQ(resources.Name(Id(1, 40)), std::string("Test Fighter"));
    CHECK_EQ(resources.Name(5), std::string("Zero"));  // DLL 0 is resources.dll
}

TEST(resources_names_are_utf8)
{
    fl::Resources resources;
    resources.Load(Dlls(), nullptr);
    CHECK_EQ(resources.Name(Id(1, 50)), std::string("Caf\xC3\xA9 Gate"));
}

TEST(resources_a_missing_string_is_empty)
{
    fl::Resources resources;
    resources.Load(Dlls(), nullptr);
    CHECK_EQ(resources.Name(Id(1, 9)), std::string());     // same block of 16 as existing ones
    CHECK_EQ(resources.Name(Id(1, 900)), std::string());   // no such block
    CHECK_EQ(resources.Name(Id(9, 1)), std::string());     // no such DLL
    CHECK_EQ(resources.Name(0), std::string());
}

TEST(resources_a_dll_that_cannot_be_opened_is_reported_and_skipped)
{
    fl::Resources resources;
    std::vector<std::string> warnings;
    resources.Load(Dlls(), &warnings);
    CHECK_EQ(warnings.size(), size_t(1));
    CHECK(!warnings.empty() && warnings[0].find("Missing.dll") != std::string::npos);
    CHECK_EQ(resources.Name(Id(3, 1)), std::string());
    CHECK_EQ(resources.Name(Id(1, 2)), std::string("Beta Station"));  // the others still work
}

TEST(resources_infocards_come_out_as_plain_text)
{
    fl::Resources resources;
    resources.Load(Dlls(), nullptr);
    CHECK_EQ(resources.Infocard(Id(2, 1)), std::string("ALPHA SYSTEM\nAlpha is a quiet system.\nGates & holes: 1 < 2."));
    CHECK_EQ(resources.Infocard(Id(2, 2)), std::string("Beta, home of Caf\xC3\xA9 Station."));
    CHECK_EQ(resources.Infocard(Id(2, 3)), std::string("Gold is heavy."));
    CHECK_EQ(resources.Infocard(Id(2, 77)), std::string());
    CHECK_EQ(resources.Infocard(Id(1, 1)), std::string());  // a name, not an infocard
}

TEST(resources_nothing_loaded_gives_nothing)
{
    fl::Resources resources;
    CHECK_EQ(resources.Name(Id(1, 1)), std::string());
    CHECK_EQ(resources.Infocard(Id(2, 1)), std::string());
}

TEST(infocard_xml_tags_go_and_paragraphs_become_lines)
{
    CHECK_EQ(fl::InfocardXmlToText(L"<RDL><PUSH/><TEXT>One</TEXT><PARA/><TEXT>Two</TEXT><PARA/><POP/></RDL>"), std::string("One\nTwo"));
    CHECK_EQ(fl::InfocardXmlToText(L"<?xml version=\"1.0\" encoding=\"UTF-16\"?><RDL><TEXT>Only</TEXT></RDL>"), std::string("Only"));
    CHECK_EQ(fl::InfocardXmlToText(L""), std::string());
}

TEST(infocard_xml_entities_are_decoded)
{
    CHECK_EQ(fl::InfocardXmlToText(L"<TEXT>a &amp; b &lt;c&gt; &quot;d&quot; &apos;e&apos; &#65;&#x42;</TEXT>"),
             std::string("a & b <c> \"d\" 'e' AB"));
    CHECK_EQ(fl::InfocardXmlToText(L"<TEXT>R&amp;D &unknown; x</TEXT>"), std::string("R&D &unknown; x"));
}

TEST(infocard_xml_blank_paragraphs_in_the_middle_are_kept_once)
{
    CHECK_EQ(fl::InfocardXmlToText(L"<TEXT>One</TEXT><PARA/><PARA/><PARA/><TEXT>Two</TEXT><PARA/><PARA/>"), std::string("One\n\nTwo"));
}
