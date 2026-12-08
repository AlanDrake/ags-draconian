//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <new>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <tinyxml2.h>

#include "data/agfreader.h"
#include "data/room_xml.h"
#include "data/scriptgen.h"
#include "data/xml_fields.h"
#include "gtest/gtest.h"
#include "util/directory.h"
#include "util/file.h"
#include "util/path.h"

using namespace AGS;

// Writes a minimal Game.agf with the given root attributes and tries to open it. The file is named after
// the running test: ctest runs the tests of this file in parallel, in the same directory
static Common::HError OpenAgfWithRoot(const char *root_attributes)
{
    const std::string path =
        std::string("agfreader_test_") + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".agf";
    {
        std::ofstream f(path);
        f << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<AGSEditorDocument " << root_attributes
          << ">\n  <Game><Settings /></Game>\n</AGSEditorDocument>\n";
    }
    AGF::AGFReader reader;
    Common::HError err = reader.Open(path.c_str());
    reader.Close();
    std::remove(path.c_str());
    return err;
}

// The Version attribute for a project format: the given one with a step added to one of its four
// numbers, so the tests follow the versions the reader is built with
static std::string VersionAttribute(const char *version, int number = 3, int step = 0)
{
    int v[4] = {};
    EXPECT_EQ(4, sscanf(version, "%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3])) << version;
    v[number] += step;
    for (int i = number + 1; step != 0 && i < 4; ++i)
    {
        v[i] = 0;
    }
    char attribute[64];
    snprintf(attribute, sizeof(attribute), "Version=\"%d.%d.%d.%d\"", v[0], v[1], v[2], v[3]);
    return attribute;
}

// A Game.agf without <Settings>: reported by Open, not a crash in the readers of the settings
TEST(AGFReader, OpenReportsMissingSettings)
{
    const std::string path =
        std::string("agfreader_test_") + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".agf";
    {
        std::ofstream f(path);
        f << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<AGSEditorDocument "
          << VersionAttribute(AGF::LATEST_XML_VERSION) << ">\n  <Game />\n</AGSEditorDocument>\n";
    }
    AGF::AGFReader reader;
    const Common::HError err = reader.Open(path.c_str());
    ASSERT_FALSE(err);
    EXPECT_NE(nullptr, strstr(err->FullMessage().GetCStr(), "<Settings>")) << err->FullMessage().GetCStr();

    // The readers given the missing element leave the defaults
    tinyxml2::XMLDocument doc;
    ASSERT_EQ(tinyxml2::XML_SUCCESS, doc.Parse("<Game />"));
    DataUtil::GameSettings settings;
    AGF::ReadGameSettings(settings, doc.RootElement());
    std::vector<Common::String> dirs;
    AGF::ReadCustomDataDirectories(dirs, doc.RootElement());
    EXPECT_TRUE(dirs.empty());

    reader.Close();
    std::remove(path.c_str());
}

TEST(AGFReader, OpenAcceptsCurrentProjectFormat)
{
    Common::HError err = OpenAgfWithRoot(VersionAttribute(AGF::LATEST_XML_VERSION).c_str());
    EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
    err = OpenAgfWithRoot(VersionAttribute(AGF::OLDEST_READABLE_XML_VERSION).c_str());
    EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
}

TEST(AGFReader, OpenRejectsFormatsThatNeedAnUpgrade)
{
    // Legacy tag (Editor up to 4.0.0.19), and a version-string format older than the readable minimum:
    // both have to be opened and saved in the Editor first
    EXPECT_FALSE(OpenAgfWithRoot("Version=\"3.0.3.2\" VersionIndex=\"26\""));
    EXPECT_FALSE(OpenAgfWithRoot(VersionAttribute(AGF::OLDEST_READABLE_XML_VERSION, 3, -1).c_str()));
}

TEST(AGFReader, OpenRejectsNewerFormats)
{
    EXPECT_FALSE(OpenAgfWithRoot(VersionAttribute(AGF::LATEST_XML_VERSION, 3, +1).c_str()));
    EXPECT_FALSE(OpenAgfWithRoot(VersionAttribute(AGF::LATEST_XML_VERSION, 1, +1).c_str()));
}

// Parses a single XML element and reads its script name with the given parser
static Common::String ReadScriptNameOf(AGF::EntityParser &parser, const char *xml)
{
    tinyxml2::XMLDocument doc;
    if (doc.Parse(xml) != tinyxml2::XML_SUCCESS)
        return "<parse error>";
    return parser.ReadScriptName(doc.RootElement());
}

TEST(AGFReader, AudioClipInheritsFolderSettings)
{
    // A folder keeps its settings in a child element of its own name (AudioClipFolder(XmlNode))
    const char *xml = "<AudioClipFolder Name=\"Music\"><SubFolders /><AudioClips><AudioClip>"
                      "<DefaultPriority>Inherit</DefaultPriority><DefaultRepeat>Inherit</DefaultRepeat>"
                      "<DefaultVolume>-1</DefaultVolume><ID>0</ID><ScriptName>aTheme</ScriptName>"
                      "</AudioClip></AudioClips>"
                      "<AudioClipFolder><DefaultPriority>High</DefaultPriority><DefaultRepeat>True</DefaultRepeat>"
                      "<DefaultVolume>70</DefaultVolume></AudioClipFolder></AudioClipFolder>";
    tinyxml2::XMLDocument doc;
    ASSERT_EQ(tinyxml2::XML_SUCCESS, doc.Parse(xml));
    AGF::AudioClip parser;
    DataUtil::AudioClipData clip;
    parser.ReadAllData(doc.RootElement()->FirstChildElement("AudioClips")->FirstChildElement("AudioClip"), clip);
    EXPECT_TRUE(clip.Repeat);
    EXPECT_EQ(70, clip.Volume);
    EXPECT_EQ(75, clip.Priority); // High
}

TEST(AGFReader, GUIsAreInIDOrder)
{
    // Folders may list GUIs in any order; game data and the script header index them by ID
    const char *path = "agfreader_test_guis.agf";
    {
        std::ofstream f(path);
        f << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
             "<AGSEditorDocument "
          << VersionAttribute(AGF::LATEST_XML_VERSION)
          << "><Game><Settings /><GUIs>"
             "<GUIFolder Name=\"Main\"><SubFolders><GUIFolder Name=\"Sub\"><SubFolders /><GUIs>"
             "<GUIMain><NormalGUI><ID>1</ID><Name>gSecond</Name><Controls /></NormalGUI></GUIMain>"
             "</GUIs></GUIFolder></SubFolders><GUIs>"
             "<GUIMain><NormalGUI><ID>0</ID><Name>gFirst</Name><Controls /></NormalGUI></GUIMain>"
             "</GUIs></GUIFolder></GUIs></Game></AGSEditorDocument>\n";
    }
    AGF::AGFReader reader;
    ASSERT_TRUE(reader.Open(path));
    DataUtil::GameRef game;
    AGF::ReadGameRef(game, reader);
    reader.Close();
    std::remove(path);
    ASSERT_EQ(2u, game.GUI.size());
    EXPECT_STREQ("gFirst", game.GUI[0].ScriptName.GetCStr());
    EXPECT_STREQ("gSecond", game.GUI[1].ScriptName.GetCStr());
}

TEST(AGFReader, ScriptHeaderDeclaresNamedSprites)
{
    // F.6: a sprite with a script name is a macro of its slot; the others are not declared
    const char *path = "agfreader_test_sprite_names.agf";
    {
        std::ofstream f(path);
        f << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
             "<AGSEditorDocument "
          << VersionAttribute(AGF::LATEST_XML_VERSION)
          << "><Game><Settings /><Sprites><SpriteFolder Name=\"Main\"><SubFolders>"
             "<SpriteFolder Name=\"Backgrounds\"><SubFolders /><Sprites>"
             "<Sprite Slot=\"83\" Width=\"8\" Height=\"8\" ColorDepth=\"32\"><ScriptName>GFX_OPTIONS_BG</ScriptName>"
             "</Sprite></Sprites></SpriteFolder></SubFolders><Sprites>"
             "<Sprite Slot=\"1\" Width=\"8\" Height=\"8\" ColorDepth=\"32\" />"
             "<Sprite Slot=\"5\" Width=\"8\" Height=\"8\" ColorDepth=\"32\"><ScriptName>gfx_icon</ScriptName></Sprite>"
             "</Sprites></SpriteFolder></Sprites></Game></AGSEditorDocument>\n";
    }
    AGF::AGFReader reader;
    ASSERT_TRUE(reader.Open(path));
    DataUtil::GameRef game;
    AGF::ReadGameRef(game, reader);
    reader.Close();
    std::remove(path);

    ASSERT_EQ(2u, game.NamedSprites.size());
    EXPECT_EQ(5, game.NamedSprites[0].ID);
    EXPECT_EQ(83, game.NamedSprites[1].ID);

    // after the views; a name edited by hand in lower case is declared in upper case, as the editor stores it
    const std::string header = DataUtil::MakeGameAutoScriptHeader(game).GetCStr();
    const std::string sprites = "#define GFX_ICON 5\n#define GFX_OPTIONS_BG 83\n";
    ASSERT_GE(header.size(), sprites.size());
    EXPECT_EQ(sprites, header.substr(header.size() - sprites.size())) << header;
    EXPECT_EQ(std::string::npos, header.find(" 1\n")) << header;
}

TEST(AGFReader, EntityScriptNames)
{
    // These entities are saved with a <ScriptName> element since the AGS 4 project format;
    // the script header generator declares them by it
    AGF::Dialog dialog;
    AGF::GUIControl control;
    AGF::InventoryItem item;
    AGF::View view;
    EXPECT_STREQ("dDialog1",
                 ReadScriptNameOf(dialog, "<Dialog><ID>0</ID><ScriptName>dDialog1</ScriptName></Dialog>").GetCStr());
    EXPECT_STREQ(
        "Button2",
        ReadScriptNameOf(control, "<GUIButton><ID>1</ID><ScriptName>Button2</ScriptName></GUIButton>").GetCStr());
    EXPECT_STREQ("iKey", ReadScriptNameOf(item, "<InventoryItem><ID>1</ID><DisplayName /><ScriptName>iKey</ScriptName>"
                                                "</InventoryItem>")
                             .GetCStr());
    EXPECT_STREQ("VWALK", ReadScriptNameOf(view, "<View><ID>2</ID><ScriptName>VWALK</ScriptName></View>").GetCStr());
}

TEST(AGFReader, EnumReadSkipSpeech)
{
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOrKeyboardOrTimer, AGF::ReadSkipSpeech("MouseOrKeyboardOrTimer"));
    EXPECT_EQ(DataUtil::kSkipSpeech_KeyboardOrTimer, AGF::ReadSkipSpeech("KeyboardOnly"));
    EXPECT_EQ(DataUtil::kSkipSpeech_TimerOnly, AGF::ReadSkipSpeech("TimerOnly"));
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOrKeyboard, AGF::ReadSkipSpeech("MouseOrKeyboard"));
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOrTimer, AGF::ReadSkipSpeech("MouseOnly"));
    EXPECT_EQ(DataUtil::kSkipSpeech_KeyboardOnly, AGF::ReadSkipSpeech("KeyboardOnlyStrict"));
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOnly, AGF::ReadSkipSpeech("MouseOnlyStrict"));
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOrKeyboardOrTimer, AGF::ReadSkipSpeech("NotARealValue"));
}

TEST(AGFReader, EnumReadLipSyncType)
{
    EXPECT_EQ(DataUtil::kLipSync_None, AGF::ReadLipSyncType("None"));
    EXPECT_EQ(DataUtil::kLipSync_Text, AGF::ReadLipSyncType("Text"));
    EXPECT_EQ(DataUtil::kLipSync_PamelaVoiceFiles, AGF::ReadLipSyncType("PamelaVoiceFiles"));
    EXPECT_EQ(DataUtil::kLipSync_None, AGF::ReadLipSyncType("NotARealValue"));
}

// Parses the XML text; keeps the document for as long as its elements are used
static tinyxml2::XMLElement *ParseXml(tinyxml2::XMLDocument &doc, const char *xml)
{
    EXPECT_EQ(tinyxml2::XML_SUCCESS, doc.Parse(xml));
    return doc.RootElement();
}

TEST(AGFReader, TablesReportWhatTheyDoNotKnow)
{
    tinyxml2::XMLDocument doc;
    tinyxml2::XMLElement *elem = ParseXml(
        doc,
        "<Character><Enabled>False</Enabled><Visible>False</Visible><Brand>New</Brand><StartX>x</StartX></Character>");
    AGF::XmlProblems::Clear();
    DataUtil::CharacterData data;
    AGF::Character().ReadAllData(elem, data);

    // what is known gets read, what is not is reported and does not stop the rest
    EXPECT_FALSE(data.Enabled);
    EXPECT_FALSE(data.Visible);
    ASSERT_EQ(2u, AGF::XmlProblems::Get().size());
    EXPECT_NE(std::string::npos, std::string(AGF::XmlProblems::Get()[0].GetCStr()).find("<Brand>"));
    EXPECT_NE(std::string::npos, std::string(AGF::XmlProblems::Get()[1].GetCStr()).find("<StartX>"));
    AGF::XmlProblems::Clear();
}

TEST(AGFReader, GlobalVariablesMayBeArrays)
{
    tinyxml2::XMLDocument doc;
    tinyxml2::XMLElement *elem = ParseXml(
        doc, "<Game><GlobalVariables><Variables>"
             "<GlobalVariable><ArraySize>0</ArraySize><ArrayType>None</ArrayType><DefaultValue>True</DefaultValue>"
             "<Name>flag</Name><Type>bool</Type></GlobalVariable>"
             "<GlobalVariable><ArraySize>5</ArraySize><ArrayType>Array</ArrayType><DefaultValue></DefaultValue>"
             "<Name>list</Name><Type>int</Type></GlobalVariable>"
             "<GlobalVariable><ArraySize>0</ArraySize><ArrayType>DynamicArray</ArrayType><DefaultValue>x</DefaultValue>"
             "<Name>names</Name><Type>String</Type></GlobalVariable>"
             "</Variables></GlobalVariables></Game>");
    std::vector<DataUtil::Variable> vars;
    AGF::ReadGlobalVariables(vars, elem);
    ASSERT_EQ(3u, vars.size());

    // as the editor's GlobalVariablesComponent writes them
    EXPECT_STREQ("import bool flag;\nimport int list[5];\nimport String names[];\n",
                 DataUtil::MakeVariablesScriptHeader(vars).GetCStr());
    EXPECT_STREQ("bool flag = true;\nexport flag;\nint list[5];\nexport list;\nString names[];\nexport names;\n"
                 "function game_start() {\n}\n",
                 DataUtil::MakeVariablesScriptBody(vars).GetCStr());
}

// The drift guard (7.1g): Tools/data/agf_elements.txt lists the XML elements that the editor writes
// for each class of AGS.Types (it is kept current by AgfElementsTests in the editor's tests). Each
// of them must have a row in a table of the reader, or the tools would ignore a project property.

static std::string FindElementsFile()
{
#ifdef AGF_ELEMENTS_FILE
    return AGF_ELEMENTS_FILE;
#else
    // from the working directory up to the checkout
    std::string dir = ".";
    for (int depth = 0; depth < 8; ++depth, dir += "/..")
    {
        std::string path = dir + "/Tools/data/agf_elements.txt";
        if (std::ifstream(path).good())
            return path;
    }
    return "Tools/data/agf_elements.txt";
#endif
}

TEST(AgfElements, TablesReadEverythingTheEditorWrites)
{
    std::ifstream list(FindElementsFile());
    ASSERT_TRUE(list.good()) << "cannot open " << FindElementsFile();

    size_t classes = 0;
    std::string line;
    while (std::getline(list, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        const size_t colon = line.find(':');
        ASSERT_NE(std::string::npos, colon) << line;
        const std::string class_name = line.substr(0, colon);
        ++classes;

        const auto &known = AGF::GetKnownElements();
        const auto table = std::find_if(known.begin(), known.end(),
                                        [&](const AGF::KnownElements &k) { return class_name == k.ClassName; });
        if (table == known.end())
        {
            ADD_FAILURE() << class_name << " has no table in agfreader.cpp (see GetKnownElements)";
            continue;
        }

        std::istringstream elements(line.substr(colon + 1));
        std::string element;
        while (elements >> element)
        {
            const bool found = std::any_of(table->Elements.begin(), table->Elements.end(),
                                           [&](const char *name) { return element == name; });
            EXPECT_TRUE(found) << "The editor writes <" << element << "> in " << class_name
                               << ", but its table has no row for it. Read it, or add a row without a reader "
                                  "(nullptr) if building a game does not need it.";
        }
    }
    EXPECT_GT(classes, 0u);
}

//-----------------------------------------------------------------------------
// Tests of the readers for each block of a Game.agf (issue #3147).
//
// Each test passes a piece of XML, written the way the Editor writes it, to the
// reader of one kind of entity, and checks the data that comes out. The tests do
// not open a file, so they do not depend on the project format version.
//
// Notes on the XML used here:
// - Colors are written in decimal, not as the 0xAARRGGBB of the Editor.
// - Opacity is 0-255 (the Editor of this fork writes <Opacity> and not <Transparency>).
//-----------------------------------------------------------------------------

namespace
{

class AGFReaderBlocks : public ::testing::Test
{
protected:
    // Parses the XML text; the elements are valid until the next call
    AGF::DocElem Parse(const char *xml)
    {
        _doc.reset(new tinyxml2::XMLDocument());
        EXPECT_EQ(tinyxml2::XML_SUCCESS, _doc->Parse(xml)) << xml;
        return _doc->RootElement();
    }

private:
    std::unique_ptr<tinyxml2::XMLDocument> _doc;
};

// Reads the entity references of a list the way the tools do
std::vector<DataUtil::EntityRef> ReadRefs(AGF::EntityListParser &list_parser, AGF::EntityParser &parser,
                                          AGF::DocElem root)
{
    std::vector<DataUtil::EntityRef> refs;
    AGF::ReadAllEntityRefs(refs, list_parser, parser, root);
    return refs;
}

// A game object may keep its custom properties and interactions in the same elements
const char *kPropertiesAndInteractions = R"xml(
    <Properties>
      <CustomProperty><Name>mood</Name><Value>happy</Value></CustomProperty>
      <CustomProperty><Name>level</Name><Value>7</Value></CustomProperty>
    </Properties>
    <ScriptModule>GlobalScript.asc</ScriptModule>
    <Interactions Version="4.0.0.24">
      <ScriptModule>GlobalScript.asc</ScriptModule>
      <Event Index="1" Name="Look_at" UID="Curs0002">on_look</Event>
      <Event Index="3" Name="Talk_to" UID="Curs0004">on_talk</Event>
    </Interactions>
)xml";

template <typename TData>
void ExpectPropertiesAndInteractions(const TData &data)
{
    ASSERT_EQ(2u, data.Properties.size());
    EXPECT_STREQ("mood", data.Properties[0].Name.GetCStr());
    EXPECT_STREQ("happy", data.Properties[0].Value.GetCStr());
    EXPECT_STREQ("level", data.Properties[1].Name.GetCStr());
    EXPECT_STREQ("7", data.Properties[1].Value.GetCStr());
    EXPECT_STREQ("GlobalScript.asc", data.ScriptModule.GetCStr());
    // Events are stored by their index, the unused indexes are empty
    ASSERT_EQ(4u, data.InteractionEvents.size());
    EXPECT_STREQ("", data.InteractionEvents[0].GetCStr());
    EXPECT_STREQ("on_look", data.InteractionEvents[1].GetCStr());
    EXPECT_STREQ("", data.InteractionEvents[2].GetCStr());
    EXPECT_STREQ("on_talk", data.InteractionEvents[3].GetCStr());
}

} // namespace

//
// Game settings and runtime setup
//

TEST_F(AGFReaderBlocks, GameSettings)
{
    AGF::DocElem game = Parse(R"xml(<Game><Settings>
        <AlwaysDisplayTextAsSpeech>True</AlwaysDisplayTextAsSpeech>
        <AndroidAppVersionCode>3</AndroidAppVersionCode>
        <AndroidAppVersionName>2.5.1</AndroidAppVersionName>
        <AndroidApplicationId>org.example.game</AndroidApplicationId>
        <AndroidBuildFormat>Aab</AndroidBuildFormat>
        <AntiAliasFonts>True</AntiAliasFonts>
        <AntiGlideMode>True</AntiGlideMode>
        <AttachDataToExe>True</AttachDataToExe>
        <AudioIndexer>9</AudioIndexer>
        <AutoMoveInWalkMode>True</AutoMoveInWalkMode>
        <BackwardsText>True</BackwardsText>
        <BuildTargets>Windows,Linux</BuildTargets>
        <ClipGUIControls>True</ClipGUIControls>
        <ColorDepth>HighColor</ColorDepth>
        <CompressSpritesType>LZW</CompressSpritesType>
        <CustomDataDir>Extra,More</CustomDataDir>
        <CustomResolution>640x400</CustomResolution>
        <DebugMode>True</DebugMode>
        <DefaultRoomMaskResolution>2</DefaultRoomMaskResolution>
        <Description xml:space="preserve">A test game</Description>
        <DeveloperName>Dev Name</DeveloperName>
        <DeveloperURL>http://example.org</DeveloperURL>
        <DialogOptionsBackwards>True</DialogOptionsBackwards>
        <DialogOptionsBullet>11</DialogOptionsBullet>
        <DialogOptionsGUI>3</DialogOptionsGUI>
        <DialogOptionsGap>7</DialogOptionsGap>
        <DialogScriptNarrateFunction>MyNarrate</DialogScriptNarrateFunction>
        <DialogScriptSayFunction>MySay</DialogScriptSayFunction>
        <DisplayMultipleInventory>True</DisplayMultipleInventory>
        <DisplaySingleDialogOption>True</DisplaySingleDialogOption>
        <GUIDAsString>1234-5678</GUIDAsString>
        <GUIHandleOnlyLeftMouseButton>True</GUIHandleOnlyLeftMouseButton>
        <GameFPS>25</GameFPS>
        <GameFileName>testgame</GameFileName>
        <GameName>Test Game</GameName>
        <GameTextEncoding>UTF-8</GameTextEncoding>
        <GameTextLanguage>Italian</GameTextLanguage>
        <Genre>Adventure</Genre>
        <GlobalSpeechAnimationDelay>6</GlobalSpeechAnimationDelay>
        <HandleInvClicksInScript>True</HandleInvClicksInScript>
        <InventoryCursors>True</InventoryCursors>
        <InventoryHotspotMarkerCrosshairColor>255</InventoryHotspotMarkerCrosshairColor>
        <InventoryHotspotMarkerDotColor>16</InventoryHotspotMarkerDotColor>
        <InventoryHotspotMarkerSprite>15</InventoryHotspotMarkerSprite>
        <InventoryHotspotMarkerStyle>Sprite</InventoryHotspotMarkerStyle>
        <NumberDialogOptions>Normal</NumberDialogOptions>
        <OptimizeSpriteStorage>True</OptimizeSpriteStorage>
        <PixelPerfect>True</PixelPerfect>
        <ReleaseDate>2026-01-02</ReleaseDate>
        <RenderAtScreenResolution>True</RenderAtScreenResolution>
        <RoomTransition>Dissolve</RoomTransition>
        <RunGameLoopsWhileDialogOptionsDisplayed>True</RunGameLoopsWhileDialogOptionsDisplayed>
        <SaveGameFileExtension>tst</SaveGameFileExtension>
        <SaveGameFolderName>TestGame</SaveGameFolderName>
        <SaveScreenshots>True</SaveScreenshots>
        <ScaleCharacterSpriteOffsets>True</ScaleCharacterSpriteOffsets>
        <ScriptAPIVersion>v363</ScriptAPIVersion>
        <ScriptCompatLevel>v321</ScriptCompatLevel>
        <SkipSpeech>MouseOnly</SkipSpeech>
        <SpeechPortraitSide>Alternate</SpeechPortraitSide>
        <SpeechStyle>SierraWithBackground</SpeechStyle>
        <SplitResources>100</SplitResources>
        <TextBoxKeyClaimStyle>TextOnly</TextBoxKeyClaimStyle>
        <TextWindowGUI>2</TextWindowGUI>
        <ThoughtGUI>4</ThoughtGUI>
        <TurnBeforeFacing>True</TurnBeforeFacing>
        <TurnBeforeWalking>True</TurnBeforeWalking>
        <TurnOrderPriority>Random</TurnOrderPriority>
        <UniqueID>123456</UniqueID>
        <UseGlobalSpeechAnimationDelay>True</UseGlobalSpeechAnimationDelay>
        <Version>1.2.3</Version>
        <WalkInLookMode>True</WalkInLookMode>
        <WhenInterfaceDisabled>GoBlack</WhenInterfaceDisabled>
    </Settings></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    DataUtil::GameSettings s;
    AGF::ReadGameSettings(s, game);

    EXPECT_TRUE(s.AlwaysDisplayTextAsSpeech);
    EXPECT_EQ(3, s.AndroidAppVersionCode);
    EXPECT_STREQ("2.5.1", s.AndroidAppVersionName.GetCStr());
    EXPECT_STREQ("org.example.game", s.AndroidApplicationId.GetCStr());
    EXPECT_EQ(DataUtil::kAndroidBuild_Aab, s.AndroidBuildFormat);
    EXPECT_TRUE(s.AntiAliasFonts);
    EXPECT_TRUE(s.AntiGlideMode);
    EXPECT_TRUE(s.AttachDataToExe);
    EXPECT_EQ(9, s.AudioIndexer);
    EXPECT_TRUE(s.AutoMoveInWalkMode);
    EXPECT_TRUE(s.BackwardsText);
    EXPECT_STREQ("Windows,Linux", s.BuildTargets.GetCStr());
    EXPECT_TRUE(s.ClipGUIControls);
    EXPECT_EQ(DataUtil::kGameColorDepth_HighColor, s.ColorDepth);
    EXPECT_EQ(Common::kSprCompress_LZW, s.CompressSpritesType);
    EXPECT_STREQ("Extra,More", s.CustomDataDir.GetCStr());
    EXPECT_STREQ("640x400", s.CustomResolution.GetCStr());
    EXPECT_TRUE(s.DebugMode);
    EXPECT_EQ(2, s.DefaultRoomMaskResolution);
    EXPECT_STREQ("A test game", s.Description.GetCStr());
    EXPECT_STREQ("Dev Name", s.DeveloperName.GetCStr());
    EXPECT_STREQ("http://example.org", s.DeveloperURL.GetCStr());
    EXPECT_TRUE(s.DialogOptionsBackwards);
    EXPECT_EQ(11, s.DialogOptionsBullet);
    EXPECT_EQ(3, s.DialogOptionsGUI);
    EXPECT_EQ(7, s.DialogOptionsGap);
    EXPECT_STREQ("MyNarrate", s.DialogScriptNarrateFunction.GetCStr());
    EXPECT_STREQ("MySay", s.DialogScriptSayFunction.GetCStr());
    EXPECT_TRUE(s.DisplayMultipleInventory);
    EXPECT_TRUE(s.DisplaySingleDialogOption);
    EXPECT_STREQ("1234-5678", s.GUIDAsString.GetCStr());
    EXPECT_TRUE(s.GUIHandleOnlyLeftMouseButton);
    EXPECT_EQ(25, s.GameFPS);
    EXPECT_STREQ("testgame", s.GameFileName.GetCStr());
    EXPECT_STREQ("Test Game", s.GameName.GetCStr());
    EXPECT_STREQ("UTF-8", s.GameTextEncoding.GetCStr());
    EXPECT_STREQ("Italian", s.GameTextLanguage.GetCStr());
    EXPECT_STREQ("Adventure", s.Genre.GetCStr());
    EXPECT_EQ(6, s.GlobalSpeechAnimationDelay);
    EXPECT_TRUE(s.HandleInvClicksInScript);
    EXPECT_TRUE(s.InventoryCursors);
    EXPECT_EQ(255u, s.InventoryHotspotMarkerCrosshairColor);
    EXPECT_EQ(16u, s.InventoryHotspotMarkerDotColor);
    EXPECT_EQ(15, s.InventoryHotspotMarkerSprite);
    EXPECT_EQ(DataUtil::kInventoryHotspot_Sprite, s.InventoryHotspotMarkerStyle);
    EXPECT_EQ(kDlgOptNumbering, s.NumberDialogOptions);
    EXPECT_TRUE(s.OptimizeSpriteStorage);
    EXPECT_TRUE(s.PixelPerfect);
    EXPECT_STREQ("2026-01-02", s.ReleaseDate.GetCStr());
    EXPECT_EQ(kRenderAtScreenRes_Enabled, s.RenderAtScreenResolution);
    EXPECT_EQ(kScrTran_Dissolve, s.RoomTransition);
    EXPECT_TRUE(s.RunGameLoopsWhileDialogOptionsDisplayed);
    EXPECT_STREQ("tst", s.SaveGameFileExtension.GetCStr());
    EXPECT_STREQ("TestGame", s.SaveGameFolderName.GetCStr());
    EXPECT_TRUE(s.SaveScreenshots);
    EXPECT_TRUE(s.ScaleCharacterSpriteOffsets);
    EXPECT_STREQ("v363", s.ScriptAPIVersion.GetCStr());
    EXPECT_STREQ("v321", s.ScriptCompatLevel.GetCStr());
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOrTimer, s.SkipSpeech);
    EXPECT_EQ(DataUtil::kSpeechPortrait_Alternate, s.SpeechPortraitSide);
    EXPECT_EQ(DataUtil::kSpeechStyle_SierraWithBackground, s.SpeechStyle);
    EXPECT_STREQ("100", s.SplitResources.GetCStr());
    EXPECT_EQ(DataUtil::kTextBoxKeyClaim_TextOnly, s.TextBoxKeyClaimStyle);
    EXPECT_EQ(2, s.TextWindowGUI);
    EXPECT_EQ(4, s.ThoughtGUI);
    EXPECT_TRUE(s.TurnBeforeFacing);
    EXPECT_TRUE(s.TurnBeforeWalking);
    EXPECT_EQ(DataUtil::kTurnOrder_Random, s.TurnOrderPriority);
    EXPECT_EQ(123456, s.UniqueID);
    EXPECT_TRUE(s.UseGlobalSpeechAnimationDelay);
    EXPECT_STREQ("1.2.3", s.Version.GetCStr());
    EXPECT_TRUE(s.WalkInLookMode);
    EXPECT_EQ(Common::kGuiDis_Blackout, s.WhenInterfaceDisabled);
}

// The scalar defaults of AGS.Types.Settings (Editor), which a default-constructed GameSettings must have too
static void ExpectEditorScalarDefaults(const DataUtil::GameSettings &s)
{
    EXPECT_FALSE(s.AllowRelativeAssetResolutions);
    EXPECT_FALSE(s.AlwaysDisplayTextAsSpeech);
    EXPECT_EQ(1, s.AndroidAppVersionCode);
    EXPECT_FALSE(s.AntiAliasFonts);
    EXPECT_FALSE(s.AntiGlideMode);
    EXPECT_FALSE(s.AttachDataToExe);
    EXPECT_EQ(1, s.AudioIndexer); // AudioClip.FixedIndexBase
    EXPECT_TRUE(s.AutoMoveInWalkMode);
    EXPECT_FALSE(s.BackwardsText);
    EXPECT_TRUE(s.ClipGUIControls);
    EXPECT_FALSE(s.DebugMode);
    EXPECT_EQ(1, s.DefaultRoomMaskResolution);
    EXPECT_FALSE(s.DialogOptionsBackwards);
    EXPECT_EQ(0, s.DialogOptionsBullet);
    EXPECT_EQ(0, s.DialogOptionsGUI);
    EXPECT_EQ(0, s.DialogOptionsGap);
    EXPECT_FALSE(s.DisplayMultipleInventory);
    EXPECT_FALSE(s.DisplaySingleDialogOption);
    EXPECT_TRUE(s.EnforceNewAudio);
    EXPECT_TRUE(s.EnforceNewStrings);
    EXPECT_TRUE(s.EnforceObjectBasedScript);
    EXPECT_FLOAT_EQ(1.0f, s.FaceDirectionRatio);
    EXPECT_FALSE(s.GUIHandleOnlyLeftMouseButton);
    EXPECT_EQ(5, s.GlobalSpeechAnimationDelay);
    EXPECT_TRUE(s.HandleInvClicksInScript);
    EXPECT_TRUE(s.InventoryCursors);
    EXPECT_EQ(0, s.InventoryHotspotMarkerCrosshairColor);
    EXPECT_EQ(0, s.InventoryHotspotMarkerDotColor);
    EXPECT_EQ(0, s.InventoryHotspotMarkerSprite);
    EXPECT_FALSE(s.LeftToRightPrecedence);
    EXPECT_FALSE(s.LetterboxMode);
    EXPECT_EQ(0, s.MaximumScore);
    EXPECT_TRUE(s.MouseWheelEnabled);
    EXPECT_TRUE(s.OptimizeSpriteStorage);
    EXPECT_TRUE(s.PixelPerfect);
    EXPECT_EQ(0, s.PlaySoundOnScore);
    EXPECT_TRUE(s.RunGameLoopsWhileDialogOptionsDisplayed);
    EXPECT_FALSE(s.SaveScreenshots);
    EXPECT_TRUE(s.ScaleCharacterSpriteOffsets);
    EXPECT_FALSE(s.ScaleMovementSpeedWithMaskResolution);
    EXPECT_EQ(0, s.TextWindowGUI);
    EXPECT_EQ(0, s.ThoughtGUI);
    EXPECT_FALSE(s.TurnBeforeFacing);
    EXPECT_FALSE(s.TurnBeforeWalking);
    EXPECT_EQ(0, s.UniqueID);
    EXPECT_FALSE(s.UseGlobalSpeechAnimationDelay);
    EXPECT_FALSE(s.UseLowResCoordinatesInScript);
    EXPECT_FALSE(s.UseOldCustomDialogOptionsAPI);
    EXPECT_FALSE(s.UseOldKeyboardHandling);
    EXPECT_FALSE(s.UseOldVoiceClipNaming);
    EXPECT_FALSE(s.WalkInLookMode);
}

TEST_F(AGFReaderBlocks, GameSettingsDefaultConstructed)
{
    // not value-initialized: members without an initializer would be indeterminate here
    alignas(DataUtil::GameSettings) unsigned char storage[sizeof(DataUtil::GameSettings)];
    memset(storage, 0xA5, sizeof(storage));
    DataUtil::GameSettings *s = new (storage) DataUtil::GameSettings;
    ExpectEditorScalarDefaults(*s);
    s->~GameSettings();
}

TEST_F(AGFReaderBlocks, GameSettingsDefaults)
{
    // Absent elements give the defaults of the Editor: this is what a project of an older Editor gets
    AGF::DocElem game = Parse("<Game><Settings /></Game>");
    ASSERT_TRUE(game != nullptr);
    DataUtil::GameSettings s;
    AGF::ReadGameSettings(s, game);

    ExpectEditorScalarDefaults(s);
    EXPECT_TRUE(s.PixelPerfect);
    EXPECT_STREQ("", s.GameName.GetCStr());
    EXPECT_EQ(60, s.GameFPS);
    EXPECT_EQ(DataUtil::kAndroidBuild_ApkEmbedded, s.AndroidBuildFormat);
    EXPECT_EQ(DataUtil::kGameColorDepth_TrueColor, s.ColorDepth);
    EXPECT_EQ(Common::kSprCompress_None, s.CompressSpritesType);
    EXPECT_EQ(DataUtil::kInventoryHotspot_None, s.InventoryHotspotMarkerStyle);
    EXPECT_EQ(kRenderAtScreenRes_UserDefined, s.RenderAtScreenResolution);
    EXPECT_EQ(kScrTran_Fade, s.RoomTransition);
    EXPECT_EQ(DataUtil::kSkipSpeech_MouseOrKeyboardOrTimer, s.SkipSpeech);
    EXPECT_EQ(DataUtil::kSpeechPortrait_Left, s.SpeechPortraitSide);
    EXPECT_EQ(DataUtil::kSpeechStyle_Lucasarts, s.SpeechStyle);
    EXPECT_EQ(DataUtil::kTextBoxKeyClaim_All, s.TextBoxKeyClaimStyle);
    EXPECT_EQ(DataUtil::kTurnOrder_Clockwise, s.TurnOrderPriority);
    EXPECT_EQ(Common::kGuiDis_Greyout, s.WhenInterfaceDisabled);
}

TEST_F(AGFReaderBlocks, GameSettingsUnknownEnumNamesGiveTheDefault)
{
    AGF::DocElem game = Parse(R"xml(<Game><Settings>
        <ColorDepth>Lots</ColorDepth><RoomTransition>Spin</RoomTransition>
        <SpeechStyle>Mime</SpeechStyle><WhenInterfaceDisabled>Explode</WhenInterfaceDisabled>
        <GameFPS>fast</GameFPS>
    </Settings></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    DataUtil::GameSettings s;
    AGF::ReadGameSettings(s, game);
    EXPECT_EQ(DataUtil::kGameColorDepth_TrueColor, s.ColorDepth);
    EXPECT_EQ(kScrTran_Fade, s.RoomTransition);
    EXPECT_EQ(DataUtil::kSpeechStyle_Lucasarts, s.SpeechStyle);
    EXPECT_EQ(Common::kGuiDis_Greyout, s.WhenInterfaceDisabled);
    EXPECT_EQ(60, s.GameFPS);
}

TEST_F(AGFReaderBlocks, CustomDataDirectories)
{
    AGF::DocElem game = Parse("<Game><Settings><CustomDataDir>Extra,,More</CustomDataDir></Settings></Game>");
    ASSERT_TRUE(game != nullptr);
    std::vector<AGS::Common::String> dirs;
    AGF::ReadCustomDataDirectories(dirs, game);
    ASSERT_EQ(2u, dirs.size());
    EXPECT_STREQ("Extra", dirs[0].GetCStr());
    EXPECT_STREQ("More", dirs[1].GetCStr());
}

TEST_F(AGFReaderBlocks, RuntimeSetup)
{
    AGF::DocElem game = Parse(R"xml(<Game><RuntimeSetup>
        <AAScaledSprites>True</AAScaledSprites>
        <AutoLockMouse>True</AutoLockMouse>
        <CompressSaves>True</CompressSaves>
        <CustomAppDataPath>appdata</CustomAppDataPath>
        <CustomSavePath>saves</CustomSavePath>
        <DigitalSound>wasapi</DigitalSound>
        <FullscreenDesktop>True</FullscreenDesktop>
        <FullscreenGameScaling>proportional</FullscreenGameScaling>
        <GameScaling>integer</GameScaling>
        <GameScalingMultiplier>3</GameScalingMultiplier>
        <GraphicsDriver>D3D9</GraphicsDriver>
        <GraphicsFilter>Linear</GraphicsFilter>
        <MouseSpeed>1.5</MouseSpeed>
        <RenderAtScreenResolution>True</RenderAtScreenResolution>
        <Rotation>unlocked</Rotation>
        <ShowFPS>True</ShowFPS>
        <SoundCacheSize>16</SoundCacheSize>
        <SpriteCacheSize>128</SpriteCacheSize>
        <TextureCacheSize>64</TextureCacheSize>
        <TitleText>The Title</TitleText>
        <TouchToMouseEmulation>one_finger</TouchToMouseEmulation>
        <TouchToMouseMotionMode>relative</TouchToMouseMotionMode>
        <Translation>Italiano</Translation>
        <UseCustomAppDataPath>True</UseCustomAppDataPath>
        <UseCustomSavePath>True</UseCustomSavePath>
        <UseVoicePack>True</UseVoicePack>
        <VSync>True</VSync>
        <Windowed>True</Windowed>
    </RuntimeSetup></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    DataUtil::RuntimeSetup rs;
    AGF::ReadRuntimeSetup(rs, game);

    EXPECT_TRUE(rs.AAScaledSprites);
    EXPECT_TRUE(rs.AutoLockMouse);
    EXPECT_TRUE(rs.CompressSaves);
    EXPECT_STREQ("appdata", rs.CustomAppDataPath.GetCStr());
    EXPECT_STREQ("saves", rs.CustomSavePath.GetCStr());
    EXPECT_STREQ("wasapi", rs.AudioDriver.GetCStr()); // <DigitalSound>
    EXPECT_TRUE(rs.FullscreenDesktop);
    EXPECT_STREQ("proportional", rs.FullscreenGameScaling.GetCStr());
    EXPECT_STREQ("integer", rs.WindowGameScaling.GetCStr()); // <GameScaling>
    EXPECT_EQ(3, rs.GameScalingMultiplier);
    EXPECT_STREQ("D3D9", rs.GraphicsDriver.GetCStr());
    EXPECT_STREQ("Linear", rs.GraphicsFilter.GetCStr());
    EXPECT_FLOAT_EQ(1.5f, rs.MouseSpeed);
    EXPECT_TRUE(rs.RenderAtScreenResolution);
    EXPECT_STREQ("unlocked", rs.Rotation.GetCStr());
    EXPECT_TRUE(rs.ShowFPS);
    EXPECT_EQ(16, rs.SoundCacheSize);
    EXPECT_EQ(128, rs.SpriteCacheSize);
    EXPECT_EQ(64, rs.TextureCacheSize);
    EXPECT_STREQ("The Title", rs.TitleText.GetCStr());
    EXPECT_STREQ("one_finger", rs.TouchToMouseEmulation.GetCStr());
    EXPECT_STREQ("relative", rs.TouchToMouseMotionMode.GetCStr());
    EXPECT_STREQ("Italiano", rs.Translation.GetCStr());
    EXPECT_TRUE(rs.UseCustomAppDataPath);
    EXPECT_TRUE(rs.UseCustomSavePath);
    EXPECT_TRUE(rs.UseVoicePack);
    EXPECT_TRUE(rs.VSync);
    EXPECT_TRUE(rs.Windowed);
}

//
// Characters, inventory items, cursors
//

TEST_F(AGFReaderBlocks, Character)
{
    const std::string xml = std::string(R"xml(<Character>
        <AdjustSpeedWithScaling>True</AdjustSpeedWithScaling>
        <AdjustVolumeWithScaling>True</AdjustVolumeWithScaling>
        <AnimationDelay>6</AnimationDelay>
        <Baseline>12</Baseline>
        <BlinkingView>5</BlinkingView>
        <BlockingRectangle>1,2,30,40</BlockingRectangle>
        <Clickable>False</Clickable>
        <DiagonalLoops>False</DiagonalLoops>
        <DisplayName>Mr. Test</DisplayName>
        <ID>3</ID>
        <IdleAnimationDelay>9</IdleAnimationDelay>
        <IdleDelay>21</IdleDelay>
        <IdleView>7</IdleView>
        <MovementLinkedToAnimation>False</MovementLinkedToAnimation>
        <MovementSpeed>4</MovementSpeed>
        <MovementSpeedX>5</MovementSpeedX>
        <MovementSpeedY>6</MovementSpeedY>
        <NormalView>2</NormalView>
        <ScriptName>cTest</ScriptName>
        <Solid>False</Solid>
        <SpeechAnimationDelay>8</SpeechAnimationDelay>
        <SpeechColor>13</SpeechColor>
        <SpeechView>10</SpeechView>
        <StartX>100</StartX>
        <StartY>150</StartY>
        <StartingRoom>4</StartingRoom>
        <ThinkingView>11</ThinkingView>
        <Opacity>200</Opacity>
        <TurnBeforeWalking>False</TurnBeforeWalking>
        <TurnWhenFacing>False</TurnWhenFacing>
        <UniformMovementSpeed>False</UniformMovementSpeed>
        <UseRoomAreaLighting>False</UseRoomAreaLighting>
        <UseRoomAreaScaling>False</UseRoomAreaScaling>)xml") +
                            kPropertiesAndInteractions + "</Character>";
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::Character parser;
    DataUtil::CharacterData c;
    AGF::ReadEntityRef(c, parser, elem);
    parser.ReadAllData(elem, c);

    EXPECT_STREQ("Character", c.TypeName.GetCStr());
    EXPECT_EQ(3, c.ID);
    EXPECT_STREQ("cTest", c.ScriptName.GetCStr());
    EXPECT_TRUE(c.AdjustSpeedWithScaling);
    EXPECT_TRUE(c.AdjustVolumeWithScaling);
    EXPECT_EQ(6, c.AnimationDelay);
    EXPECT_EQ(12, c.Baseline);
    EXPECT_EQ(5, c.BlinkingView);
    EXPECT_EQ(1, c.BlockingX);
    EXPECT_EQ(2, c.BlockingY);
    EXPECT_EQ(30, c.BlockingWidth);
    EXPECT_EQ(40, c.BlockingHeight);
    EXPECT_FALSE(c.Clickable);
    EXPECT_FALSE(c.DiagonalLoops);
    EXPECT_STREQ("Mr. Test", c.RealName.GetCStr());
    EXPECT_EQ(9, c.IdleAnimationDelay);
    EXPECT_EQ(21, c.IdleDelay);
    EXPECT_EQ(7, c.IdleView);
    EXPECT_FALSE(c.MovementLinkedToAnimation);
    EXPECT_EQ(4, c.MovementSpeed);
    EXPECT_EQ(5, c.MovementSpeedX);
    EXPECT_EQ(6, c.MovementSpeedY);
    EXPECT_EQ(2, c.NormalView);
    EXPECT_FALSE(c.Solid);
    EXPECT_EQ(8, c.SpeechAnimationDelay);
    EXPECT_EQ(13, c.SpeechColor);
    EXPECT_EQ(10, c.SpeechView);
    EXPECT_EQ(100, c.StartX);
    EXPECT_EQ(150, c.StartY);
    EXPECT_EQ(4, c.StartingRoom);
    EXPECT_EQ(11, c.ThinkingView);
    EXPECT_EQ(200, c.Opacity);
    EXPECT_FALSE(c.TurnBeforeWalking);
    EXPECT_FALSE(c.TurnWhenFacing);
    EXPECT_FALSE(c.UniformMovementSpeed);
    EXPECT_FALSE(c.UseRoomAreaLighting);
    EXPECT_FALSE(c.UseRoomAreaScaling);
    ExpectPropertiesAndInteractions(c);
}

TEST_F(AGFReaderBlocks, CharacterDefaults)
{
    AGF::DocElem elem = Parse("<Character><ID>0</ID><ScriptName>cEgo</ScriptName></Character>");
    ASSERT_TRUE(elem != nullptr);
    DataUtil::CharacterData c;
    AGF::Character().ReadAllData(elem, c);

    // A new character is clickable, solid, turns before walking, and so on
    EXPECT_TRUE(c.Clickable);
    EXPECT_TRUE(c.DiagonalLoops);
    EXPECT_TRUE(c.Solid);
    EXPECT_TRUE(c.TurnBeforeWalking);
    EXPECT_TRUE(c.TurnWhenFacing);
    EXPECT_TRUE(c.UniformMovementSpeed);
    EXPECT_TRUE(c.UseRoomAreaLighting);
    EXPECT_TRUE(c.UseRoomAreaScaling);
    EXPECT_FALSE(c.AdjustSpeedWithScaling);
    EXPECT_EQ(-1, c.StartingRoom);
    EXPECT_EQ(0, c.BlockingWidth);
    EXPECT_EQ(0u, c.Properties.size());
    EXPECT_EQ(0u, c.InteractionEvents.size());
}

TEST_F(AGFReaderBlocks, InventoryItem)
{
    const std::string xml = std::string(R"xml(<InventoryItem>
        <CursorImage>21</CursorImage>
        <DisplayName>Old key</DisplayName>
        <HotspotAlignment>MiddleCenter</HotspotAlignment>
        <HotspotX>4</HotspotX>
        <HotspotY>5</HotspotY>
        <ID>2</ID>
        <Image>20</Image>
        <PlayerStartsWithItem>True</PlayerStartsWithItem>
        <ScriptName>iKey</ScriptName>)xml") +
                            kPropertiesAndInteractions + "</InventoryItem>";
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::InventoryItem parser;
    DataUtil::InventoryItemData item;
    AGF::ReadEntityRef(item, parser, elem);
    parser.ReadAllData(elem, item);

    EXPECT_STREQ("InventoryItem", item.TypeName.GetCStr());
    EXPECT_EQ(2, item.ID);
    EXPECT_STREQ("iKey", item.ScriptName.GetCStr());
    EXPECT_STREQ("Old key", item.Description.GetCStr());
    EXPECT_EQ(20, item.Image);
    EXPECT_EQ(21, item.CursorImage);
    EXPECT_EQ(4, item.HotspotX);
    EXPECT_EQ(5, item.HotspotY);
    EXPECT_TRUE(item.PlayerStartsWith);
}

TEST_F(AGFReaderBlocks, InventoryItemDefaults)
{
    AGF::DocElem elem = Parse("<InventoryItem><ID>1</ID></InventoryItem>");
    ASSERT_TRUE(elem != nullptr);
    DataUtil::InventoryItemData item;
    AGF::InventoryItem().ReadAllData(elem, item);
    EXPECT_STREQ("", item.Description.GetCStr());
    EXPECT_EQ(0, item.Image);
    EXPECT_FALSE(item.PlayerStartsWith);
}

TEST_F(AGFReaderBlocks, EmptyScriptModuleIsNoModule)
{
    // Without the element the events are in the global script; an empty element names no module
    DataUtil::CharacterData missing;
    AGF::Character().ReadAllData(Parse("<Character><ID>0</ID></Character>"), missing);
    EXPECT_STREQ("GlobalScript.asc", missing.ScriptModule.GetCStr());

    DataUtil::CharacterData empty;
    AGF::Character().ReadAllData(Parse("<Character><ID>0</ID><ScriptModule /><Interactions Version=\"4.0.0.24\">"
                                       "<Event Index=\"1\" UID=\"Curs0002\">cEgo_Look</Event></Interactions>"
                                       "</Character>"),
                                 empty);
    EXPECT_STREQ("", empty.ScriptModule.GetCStr());
    ASSERT_EQ(2u, empty.InteractionEvents.size());
    EXPECT_STREQ("cEgo_Look", empty.InteractionEvents[1].GetCStr());

    // An older format kept the module inside the interactions: that one wins
    DataUtil::CharacterData older;
    AGF::Character().ReadAllData(Parse("<Character><ID>0</ID><ScriptModule /><Interactions>"
                                       "<ScriptModule>Other.asc</ScriptModule></Interactions></Character>"),
                                 older);
    EXPECT_STREQ("Other.asc", older.ScriptModule.GetCStr());
}

TEST_F(AGFReaderBlocks, Cursor)
{
    AGF::DocElem elem = Parse(R"xml(<MouseCursor>
        <Animate>True</Animate>
        <AnimateOnlyOnHotspots>True</AnimateOnlyOnHotspots>
        <AnimateOnlyWhenMoving>True</AnimateOnlyWhenMoving>
        <AnimationDelay>9</AnimationDelay>
        <HotspotX>3</HotspotX>
        <HotspotY>4</HotspotY>
        <ID>2</ID>
        <Image>30</Image>
        <Name xml:space="preserve">Walk to</Name>
        <StandardMode>True</StandardMode>
        <View>8</View>
    </MouseCursor>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::Cursor parser;
    DataUtil::CursorData cursor;
    AGF::ReadEntityRef(cursor, parser, elem);
    parser.ReadAllData(elem, cursor);

    EXPECT_EQ(2, cursor.ID);
    // The script name of a cursor is made of its name, with the prefix
    EXPECT_STREQ("eModeWalkto", cursor.ScriptName.GetCStr());
    EXPECT_STREQ("Walk to", cursor.Name.GetCStr());
    EXPECT_EQ(30, cursor.Image);
    EXPECT_EQ(3, cursor.HotspotX);
    EXPECT_EQ(4, cursor.HotspotY);
    EXPECT_TRUE(cursor.Animate);
    EXPECT_EQ(8, cursor.View);
    EXPECT_TRUE(cursor.AnimateOnlyOnHotspots);
    EXPECT_TRUE(cursor.AnimateOnlyWhenMoving);
    EXPECT_TRUE(cursor.StandardMode);
    EXPECT_EQ(9, cursor.AnimationDelay);
}

TEST_F(AGFReaderBlocks, CursorDefaults)
{
    AGF::DocElem elem = Parse("<MouseCursor><ID>0</ID><Name>Look</Name></MouseCursor>");
    ASSERT_TRUE(elem != nullptr);
    DataUtil::CursorData cursor;
    AGF::Cursor().ReadAllData(elem, cursor);
    EXPECT_EQ(-1, cursor.View);
    EXPECT_EQ(5, cursor.AnimationDelay);
    EXPECT_FALSE(cursor.Animate);
    EXPECT_FALSE(cursor.StandardMode);
}

//
// Views, fonts, audio
//

TEST_F(AGFReaderBlocks, View)
{
    AGF::DocElem elem = Parse(R"xml(<View>
        <ID>4</ID>
        <ScriptName>VWALK</ScriptName>
        <Loops>
          <Loop>
            <ID>0</ID>
            <RunNextLoop>True</RunNextLoop>
            <Frames>
              <ViewFrame>
                <Delay>3</Delay>
                <EventName />
                <Flip>None</Flip>
                <ID>0</ID>
                <Image>100</Image>
                <Sound>5</Sound>
              </ViewFrame>
              <ViewFrame>
                <Delay>4</Delay>
                <EventName />
                <Flip>Horizontal</Flip>
                <ID>1</ID>
                <Image>101</Image>
                <Sound>-1</Sound>
              </ViewFrame>
            </Frames>
          </Loop>
          <Loop>
            <ID>1</ID>
            <RunNextLoop>False</RunNextLoop>
            <Frames />
          </Loop>
        </Loops>
    </View>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::View parser;
    DataUtil::ViewData view;
    AGF::ReadEntityRef(view, parser, elem);
    parser.ReadAllData(elem, view);

    EXPECT_EQ(4, view.ID);
    EXPECT_STREQ("VWALK", view.ScriptName.GetCStr());
    ASSERT_EQ(2u, view.Loops.size());
    EXPECT_TRUE(view.Loops[0].RunNextLoop);
    EXPECT_FALSE(view.Loops[1].RunNextLoop);
    EXPECT_EQ(0u, view.Loops[1].Frames.size());
    ASSERT_EQ(2u, view.Loops[0].Frames.size());
    EXPECT_EQ(3, view.Loops[0].Frames[0].Delay);
    EXPECT_EQ(Common::kFlip_None, view.Loops[0].Frames[0].Flip);
    EXPECT_EQ(100, view.Loops[0].Frames[0].Image);
    EXPECT_EQ(5, view.Loops[0].Frames[0].Sound);
    EXPECT_EQ(4, view.Loops[0].Frames[1].Delay);
    EXPECT_EQ(Common::kFlip_Horizontal, view.Loops[0].Frames[1].Flip);
    EXPECT_EQ(101, view.Loops[0].Frames[1].Image);
    EXPECT_EQ(-1, view.Loops[0].Frames[1].Sound);
}

TEST_F(AGFReaderBlocks, ViewWithoutLoops)
{
    AGF::DocElem elem = Parse("<View><ID>1</ID><ScriptName>VEMPTY</ScriptName><Loops /></View>");
    ASSERT_TRUE(elem != nullptr);
    DataUtil::ViewData view;
    AGF::View().ReadAllData(elem, view);
    EXPECT_EQ(0u, view.Loops.size());
}

TEST_F(AGFReaderBlocks, Font)
{
    AGF::DocElem elem = Parse(R"xml(<Font>
        <AutoOutlineStyle>Rounded</AutoOutlineStyle>
        <AutoOutlineThickness>2</AutoOutlineThickness>
        <CharacterSpacing>1</CharacterSpacing>
        <CustomHeightValue>18</CustomHeightValue>
        <FontFileName>speech.ttf</FontFileName>
        <HeightDefinedBy>CustomValue</HeightDefinedBy>
        <ID>3</ID>
        <LineSpacing>4</LineSpacing>
        <Name xml:space="preserve">Speech font</Name>
        <OutlineFont>2</OutlineFont>
        <OutlineStyle>UseOutlineFont</OutlineStyle>
        <PointSize>14</PointSize>
        <SizeMultiplier>2</SizeMultiplier>
        <VerticalOffset>-1</VerticalOffset>
    </Font>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::Font parser;
    DataUtil::FontData font;
    AGF::ReadEntityRef(font, parser, elem);
    parser.ReadAllData(elem, font);

    EXPECT_EQ(3, font.ID);
    EXPECT_STREQ("eFontSpeechfont", font.ScriptName.GetCStr());
    EXPECT_STREQ("Speech font", font.Name.GetCStr());
    EXPECT_EQ(DataUtil::kFontAutoOutline_Rounded, font.AutoOutlineStyle);
    EXPECT_EQ(2, font.AutoOutlineThickness);
    EXPECT_EQ(1, font.CharacterSpacing);
    EXPECT_EQ(18, font.CustomHeightValue);
    EXPECT_EQ(DataUtil::kFontHeight_CustomValue, font.HeightDefinedBy);
    EXPECT_EQ(4, font.LineSpacing);
    EXPECT_EQ(2, font.OutlineFont);
    EXPECT_EQ(DataUtil::kFontOutline_UseOutlineFont, font.OutlineStyle);
    EXPECT_EQ(14, font.PointSize);
    EXPECT_EQ(2, font.SizeMultiplier);
    EXPECT_EQ(-1, font.VerticalOffset);
}

TEST_F(AGFReaderBlocks, FontDefaults)
{
    AGF::DocElem elem = Parse("<Font><ID>0</ID><Name>Font 0</Name></Font>");
    ASSERT_TRUE(elem != nullptr);
    DataUtil::FontData font;
    AGF::Font().ReadAllData(elem, font);
    EXPECT_EQ(DataUtil::kFontAutoOutline_Squared, font.AutoOutlineStyle);
    EXPECT_EQ(DataUtil::kFontHeight_NominalHeight, font.HeightDefinedBy);
    EXPECT_EQ(DataUtil::kFontOutline_None, font.OutlineStyle);
    EXPECT_EQ(1, font.SizeMultiplier);
}

TEST_F(AGFReaderBlocks, AudioClip)
{
    AGF::DocElem elem = Parse(R"xml(<AudioClip>
        <BundlingType>InSeparateVOX</BundlingType>
        <DefaultPriority>VeryHigh</DefaultPriority>
        <DefaultRepeat>True</DefaultRepeat>
        <DefaultVolume>65</DefaultVolume>
        <FileType>MP3</FileType>
        <ID>6</ID>
        <Index>10</Index>
        <Properties />
        <ScriptName>aTheme</ScriptName>
        <SourceFileName>Music/theme.mp3</SourceFileName>
        <Type>2</Type>
    </AudioClip>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::AudioClip parser;
    DataUtil::AudioClipData clip;
    AGF::ReadEntityRef(clip, parser, elem);
    parser.ReadAllData(elem, clip);

    EXPECT_EQ(6, clip.ID);
    EXPECT_STREQ("aTheme", clip.ScriptName.GetCStr());
    EXPECT_EQ(10, clip.Index);
    EXPECT_STREQ("Music/theme.mp3", clip.SourceFileName.GetCStr());
    // The file is stored under the name made of the index, and keeps the extension
    EXPECT_STREQ("au00000A.mp3", clip.CacheFileName.GetCStr());
    EXPECT_EQ(DataUtil::kAudioBundling_InSeparateVOX, clip.BundlingType);
    EXPECT_EQ(2, clip.Type);
    EXPECT_EQ(DataUtil::kAudioFile_MP3, clip.FileType);
    EXPECT_TRUE(clip.Repeat);
    EXPECT_EQ(100, clip.Priority); // VeryHigh
    EXPECT_EQ(65, clip.Volume);
}

TEST_F(AGFReaderBlocks, SourcePathsAreReadWithSlashes)
{
    // A project that an older editor wrote on Windows may hold a relative source path with '\\', which names
    // nothing on another system: it is read as the editor holds it after a load (ProjectPaths.MakeStoredPath).
    // An absolute path stays as it is.
    AGF::AudioClip parser;
    DataUtil::AudioClipData relative, absolute;
    parser.ReadAllData(
        Parse(R"xml(<AudioClip><Index>3</Index><SourceFileName>Music\Night\theme.ogg</SourceFileName></AudioClip>)xml"),
        relative);
    parser.ReadAllData(
        Parse(R"xml(<AudioClip><Index>4</Index><SourceFileName>C:\Music\theme.ogg</SourceFileName></AudioClip>)xml"),
        absolute);
    EXPECT_STREQ("Music/Night/theme.ogg", relative.SourceFileName.GetCStr());
    EXPECT_STREQ("au000003.ogg", relative.CacheFileName.GetCStr());
    EXPECT_STREQ("C:\\Music\\theme.ogg", absolute.SourceFileName.GetCStr());

    std::vector<DataUtil::SpriteData> sprites;
    AGF::ReadSpriteList(sprites, Parse(R"xml(<Game><Sprites><SpriteFolder Name="Main"><SubFolders /><Sprites>
        <Sprite Slot="2" Width="16" Height="24" ColorDepth="32"><Source><FileName>Sprites\hero.png</FileName></Source></Sprite>
        </Sprites></SpriteFolder></Sprites></Game>)xml"));
    ASSERT_EQ(1u, sprites.size());
    EXPECT_STREQ("Sprites/hero.png", sprites[0].SourceFile.GetCStr());
}

TEST_F(AGFReaderBlocks, AudioClipTakesDefaultsFromFolder)
{
    // A clip that does not set a property inherits it from the folder it is in.
    // The Editor writes the settings of a folder in a child element of the same name.
    AGF::DocElem root = Parse(R"xml(<AudioClipFolder Name="Music">
        <SubFolders />
        <AudioClips>
          <AudioClip>
            <DefaultPriority>Inherit</DefaultPriority>
            <DefaultRepeat>Inherit</DefaultRepeat>
            <DefaultVolume>-1</DefaultVolume>
            <ID>0</ID>
            <ScriptName>aInherits</ScriptName>
          </AudioClip>
          <AudioClip>
            <DefaultPriority>Low</DefaultPriority>
            <DefaultRepeat>False</DefaultRepeat>
            <DefaultVolume>20</DefaultVolume>
            <ID>1</ID>
            <ScriptName>aOwn</ScriptName>
          </AudioClip>
        </AudioClips>
        <AudioClipFolder>
          <DefaultPriority>High</DefaultPriority>
          <DefaultRepeat>True</DefaultRepeat>
          <DefaultVolume>70</DefaultVolume>
        </AudioClipFolder>
    </AudioClipFolder>)xml");
    ASSERT_TRUE(root != nullptr);
    AGF::DocElem clips = root->FirstChildElement("AudioClips");
    ASSERT_TRUE(clips != nullptr);

    AGF::AudioClip parser;
    DataUtil::AudioClipData inherits;
    parser.ReadAllData(clips->FirstChildElement("AudioClip"), inherits);
    EXPECT_TRUE(inherits.Repeat);
    EXPECT_EQ(75, inherits.Priority); // High
    EXPECT_EQ(70, inherits.Volume);

    DataUtil::AudioClipData own;
    parser.ReadAllData(clips->FirstChildElement("AudioClip")->NextSiblingElement("AudioClip"), own);
    EXPECT_FALSE(own.Repeat);
    EXPECT_EQ(25, own.Priority); // Low
    EXPECT_EQ(20, own.Volume);
}

TEST_F(AGFReaderBlocks, AudioClipWithoutAnyDefaults)
{
    AGF::DocElem elem = Parse("<AudioClip><ID>0</ID><Index>1</Index><ScriptName>aX</ScriptName></AudioClip>");
    ASSERT_TRUE(elem != nullptr);
    DataUtil::AudioClipData clip;
    AGF::AudioClip().ReadAllData(elem, clip);
    EXPECT_FALSE(clip.Repeat);
    EXPECT_EQ(50, clip.Priority);
    EXPECT_EQ(100, clip.Volume);
}

TEST_F(AGFReaderBlocks, AudioType)
{
    AGF::DocElem elem = Parse(R"xml(<AudioClipType>
        <BackwardsCompatibilityType>False</BackwardsCompatibilityType>
        <CrossfadeClips>SlowishFade</CrossfadeClips>
        <MaxChannels>3</MaxChannels>
        <Name>Ambient</Name>
        <TypeID>4</TypeID>
        <VolumeReductionWhileSpeechPlaying>35</VolumeReductionWhileSpeechPlaying>
    </AudioClipType>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::AudioType parser;
    DataUtil::AudioTypeData type;
    AGF::ReadEntityRef(type, parser, elem);
    parser.ReadAllData(elem, type);

    EXPECT_EQ(4, type.ID);
    EXPECT_STREQ("eAudioTypeAmbient", type.ScriptName.GetCStr());
    EXPECT_STREQ("Ambient", type.Name.GetCStr());
    EXPECT_EQ(3, type.MaxChannels);
    EXPECT_EQ(35, type.VolumeReductionWhileSpeechPlaying);
    EXPECT_EQ(DataUtil::kCrossfade_Slowish, type.Crossfade);
}

//
// GUIs and their controls
//

TEST_F(AGFReaderBlocks, GUI)
{
    AGF::DocElem elem = Parse(R"xml(<GUIMain>
        <NormalGUI>
          <BackgroundColor>5</BackgroundColor>
          <BackgroundImage>12</BackgroundImage>
          <BorderColor>6</BorderColor>
          <Clickable>False</Clickable>
          <Height>180</Height>
          <ID>2</ID>
          <Left>10</Left>
          <Name>gInventory</Name>
          <OnClick>gInventory_OnClick</OnClick>
          <PopupStyle>MouseYPos</PopupStyle>
          <PopupYPos>30</PopupYPos>
          <ScriptModule>GlobalScript.asc</ScriptModule>
          <ScriptName>gInventory</ScriptName>
          <Top>20</Top>
          <Opacity>180</Opacity>
          <Visible>True</Visible>
          <Width>300</Width>
          <ZOrder>7</ZOrder>
        </NormalGUI>
        <Controls />
    </GUIMain>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIMain parser;
    DataUtil::GUIData gui;
    AGF::ReadEntityRef(gui, parser, elem);
    parser.ReadAllData(elem, gui);

    EXPECT_STREQ("GUI", gui.TypeName.GetCStr());
    EXPECT_EQ(2, gui.ID);
    EXPECT_STREQ("gInventory", gui.ScriptName.GetCStr());
    EXPECT_FALSE(gui.IsTextWindow);
    EXPECT_EQ(5, gui.BackgroundColor);
    EXPECT_EQ(12, gui.BackgroundImage);
    EXPECT_EQ(6, gui.BorderColor);
    EXPECT_FALSE(gui.Clickable);
    EXPECT_EQ(180, gui.Height);
    EXPECT_EQ(10, gui.Left);
    EXPECT_STREQ("gInventory_OnClick", gui.OnClick.GetCStr());
    EXPECT_EQ(DataUtil::kGUIPopupStyle_MouseYPos, gui.PopupStyle);
    EXPECT_EQ(30, gui.PopupYPos);
    EXPECT_STREQ("GlobalScript.asc", gui.ScriptModule.GetCStr());
    EXPECT_EQ(20, gui.Top);
    EXPECT_EQ(180, gui.Opacity);
    EXPECT_EQ(1, gui.Visible);
    EXPECT_EQ(300, gui.Width);
    EXPECT_EQ(7, gui.ZOrder);
}

TEST_F(AGFReaderBlocks, TextWindowGUI)
{
    AGF::DocElem elem = Parse(R"xml(<GUIMain>
        <TextWindowGUI>
          <BackgroundColor>5</BackgroundColor>
          <BackgroundImage>12</BackgroundImage>
          <ID>3</ID>
          <Name>gTextWindow</Name>
          <Padding>8</Padding>
          <ScriptName>gTextWindow</ScriptName>
          <TextColor>14</TextColor>
        </TextWindowGUI>
        <Controls />
    </GUIMain>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIMain parser;
    DataUtil::GUIData gui;
    AGF::ReadEntityRef(gui, parser, elem);
    parser.ReadAllData(elem, gui);

    EXPECT_EQ(3, gui.ID);
    EXPECT_STREQ("gTextWindow", gui.ScriptName.GetCStr());
    EXPECT_TRUE(gui.IsTextWindow);
    EXPECT_EQ(5, gui.BackgroundColor);
    EXPECT_EQ(12, gui.BackgroundImage);
    EXPECT_EQ(8, gui.Padding);
    EXPECT_EQ(14, gui.TextColor);
}

namespace
{

// A control element with the properties that all the controls have, and the given specific ones
std::string Control(const char *tag, const char *name, const char *specific)
{
    return std::string("<") + tag + R"xml(>
        <BackgroundColor>7</BackgroundColor>
        <BorderColor>8</BorderColor>
        <BorderWidth>2</BorderWidth>
        <Clickable>False</Clickable>
        <Enabled>False</Enabled>
        <Height>40</Height>
        <ID>6</ID>
        <Opacity>77</Opacity>
        <Left>10</Left>
        <PaddingX>4</PaddingX>
        <PaddingY>5</PaddingY>
        <ShowBorder>True</ShowBorder>
        <SolidBackground>True</SolidBackground>
        <Top>20</Top>
        <Translated>False</Translated>
        <Visible>False</Visible>
        <Width>30</Width>
        <ZOrder>3</ZOrder>
        <ScriptName>)xml" +
           name + "</ScriptName>" + specific + "</" + tag + ">";
}

void ExpectCommonControlData(const DataUtil::GUIControlData &data, const char *name)
{
    EXPECT_EQ(6, data.ID);
    EXPECT_STREQ(name, data.ScriptName.GetCStr());
    EXPECT_EQ(7, data.BackgroundColor);
    EXPECT_EQ(8, data.BorderColor);
    EXPECT_EQ(2, data.BorderWidth);
    EXPECT_FALSE(data.Clickable);
    EXPECT_FALSE(data.Enabled);
    EXPECT_EQ(40, data.Height);
    EXPECT_EQ(77, data.Opacity);
    EXPECT_EQ(10, data.Left);
    EXPECT_EQ(4, data.PaddingX);
    EXPECT_EQ(5, data.PaddingY);
    EXPECT_TRUE(data.ShowBorder);
    EXPECT_TRUE(data.SolidBackground);
    EXPECT_EQ(20, data.Top);
    EXPECT_FALSE(data.Translated);
    EXPECT_FALSE(data.Visible);
    EXPECT_EQ(30, data.Width);
    EXPECT_EQ(3, data.ZOrder);
}

} // namespace

TEST_F(AGFReaderBlocks, GUIButton)
{
    const std::string xml = Control("GUIButton", "btnOk", R"xml(
        <BorderShadeColor>9</BorderShadeColor>
        <ClickAction>RunScript</ClickAction>
        <ClipImage>True</ClipImage>
        <ColorStyle>DynamicFlat</ColorStyle>
        <Font>2</Font>
        <Image>50</Image>
        <MouseOverBackgroundColor>10</MouseOverBackgroundColor>
        <MouseOverBorderColor>11</MouseOverBorderColor>
        <MouseOverTextColor>12</MouseOverTextColor>
        <MouseoverImage>51</MouseoverImage>
        <NewModeNumber>4</NewModeNumber>
        <OnClick>btnOk_OnClick</OnClick>
        <PushedBackgroundColor>13</PushedBackgroundColor>
        <PushedBorderColor>14</PushedBorderColor>
        <PushedImage>52</PushedImage>
        <PushedTextColor>15</PushedTextColor>
        <Text>OK</Text>
        <TextAlignment>MiddleRight</TextAlignment>
        <TextColor>16</TextColor>
        <TextOutlineColor>17</TextOutlineColor>
        <WrapText>True</WrapText>)xml");
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIControl parser;
    EXPECT_STREQ("Button", parser.ReadType(elem).GetCStr());
    DataUtil::GUIButtonData btn;
    AGF::ReadEntityRef(btn, parser, elem);
    parser.ReadAllData(elem, btn);
    parser.ReadButtonData(elem, btn);

    ExpectCommonControlData(btn, "btnOk");
    EXPECT_STREQ("RunScript", btn.ClickAction.GetCStr());
    EXPECT_TRUE(btn.ClipImage);
    EXPECT_TRUE(btn.WrapText);
    EXPECT_EQ(2, btn.Font);
    EXPECT_EQ(50, btn.Image);
    EXPECT_EQ(51, btn.MouseoverImage);
    EXPECT_EQ(52, btn.PushedImage);
    EXPECT_EQ(4, btn.NewModeNumber);
    EXPECT_STREQ("btnOk_OnClick", btn.OnClick.GetCStr());
    EXPECT_STREQ("OK", btn.Text.GetCStr());
    EXPECT_EQ(kAlignMiddleRight, btn.TextAlignment);
    EXPECT_EQ(16, btn.TextColor);
    EXPECT_EQ(DataUtil::kButtonColor_DynamicFlat, btn.ColorStyle);
    EXPECT_EQ(9, btn.BorderShadeColor);
    EXPECT_EQ(10, btn.MouseOverBackgroundColor);
    EXPECT_EQ(13, btn.PushedBackgroundColor);
    EXPECT_EQ(11, btn.MouseOverBorderColor);
    EXPECT_EQ(14, btn.PushedBorderColor);
    EXPECT_EQ(12, btn.MouseOverTextColor);
    EXPECT_EQ(15, btn.PushedTextColor);
    EXPECT_EQ(17, btn.TextOutlineColor);
}

TEST_F(AGFReaderBlocks, GUITextWindowEdgeIsAButton)
{
    AGF::DocElem elem = Parse("<GUITextWindowEdge><ID>1</ID><ScriptName>Edge1</ScriptName><Image>9</Image>"
                              "</GUITextWindowEdge>");
    ASSERT_TRUE(elem != nullptr);
    EXPECT_STREQ("Button", AGF::GUIControl().ReadType(elem).GetCStr());
}

TEST_F(AGFReaderBlocks, GUILabel)
{
    const std::string xml = Control("GUILabel", "lblTitle", R"xml(
        <Font>3</Font>
        <Text>Hello [world</Text>
        <TextAlignment>BottomLeft</TextAlignment>
        <TextColor>18</TextColor>
        <TextOutlineColor>19</TextOutlineColor>)xml");
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIControl parser;
    EXPECT_STREQ("Label", parser.ReadType(elem).GetCStr());
    DataUtil::GUILabelData label;
    AGF::ReadEntityRef(label, parser, elem);
    parser.ReadAllData(elem, label);
    parser.ReadLabelData(elem, label);

    ExpectCommonControlData(label, "lblTitle");
    EXPECT_EQ(3, label.Font);
    EXPECT_STREQ("Hello [world", label.Text.GetCStr());
    EXPECT_EQ(kAlignBottomLeft, label.TextAlignment);
    EXPECT_EQ(18, label.TextColor);
    EXPECT_EQ(19, label.TextOutlineColor);
}

TEST_F(AGFReaderBlocks, GUISlider)
{
    const std::string xml = Control("GUISlider", "sldVolume", R"xml(
        <BackgroundImage>60</BackgroundImage>
        <BorderShadeColor>9</BorderShadeColor>
        <HandleColor>20</HandleColor>
        <HandleImage>61</HandleImage>
        <HandleOffset>3</HandleOffset>
        <MaxValue>200</MaxValue>
        <MinValue>-10</MinValue>
        <OnChange>sldVolume_OnChange</OnChange>
        <Value>50</Value>)xml");
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIControl parser;
    EXPECT_STREQ("Slider", parser.ReadType(elem).GetCStr());
    DataUtil::GUISliderData slider;
    AGF::ReadEntityRef(slider, parser, elem);
    parser.ReadAllData(elem, slider);
    parser.ReadSliderData(elem, slider);

    ExpectCommonControlData(slider, "sldVolume");
    EXPECT_EQ(60, slider.BackgroundImage);
    EXPECT_EQ(9, slider.BorderShadeColor);
    EXPECT_EQ(20, slider.HandleColor);
    EXPECT_EQ(61, slider.HandleImage);
    EXPECT_EQ(3, slider.HandleOffset);
    EXPECT_EQ(200, slider.MaxValue);
    EXPECT_EQ(-10, slider.MinValue);
    EXPECT_STREQ("sldVolume_OnChange", slider.OnChange.GetCStr());
    EXPECT_EQ(50, slider.Value);
}

TEST_F(AGFReaderBlocks, GUIInventoryWindow)
{
    const std::string xml = Control("GUIInventory", "invMain", R"xml(
        <CharacterID>2</CharacterID>
        <ItemHeight>22</ItemHeight>
        <ItemWidth>33</ItemWidth>)xml");
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIControl parser;
    EXPECT_STREQ("InvWindow", parser.ReadType(elem).GetCStr());
    DataUtil::GUIInventoryData inv;
    AGF::ReadEntityRef(inv, parser, elem);
    parser.ReadAllData(elem, inv);
    parser.ReadInventoryData(elem, inv);

    ExpectCommonControlData(inv, "invMain");
    EXPECT_EQ(2, inv.CharacterID);
    EXPECT_EQ(22, inv.ItemHeight);
    EXPECT_EQ(33, inv.ItemWidth);
}

TEST_F(AGFReaderBlocks, GUITextBox)
{
    const std::string xml = Control("GUITextBox", "txtName", R"xml(
        <Font>1</Font>
        <OnActivate>txtName_Activate</OnActivate>
        <Text>Player</Text>
        <TextAlignment>TopRight</TextAlignment>
        <TextColor>21</TextColor>
        <TextOutlineColor>22</TextOutlineColor>)xml");
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIControl parser;
    EXPECT_STREQ("TextBox", parser.ReadType(elem).GetCStr());
    DataUtil::GUITextBoxData txt;
    AGF::ReadEntityRef(txt, parser, elem);
    parser.ReadAllData(elem, txt);
    parser.ReadTextBoxData(elem, txt);

    ExpectCommonControlData(txt, "txtName");
    EXPECT_EQ(1, txt.Font);
    EXPECT_STREQ("txtName_Activate", txt.OnActivate.GetCStr());
    EXPECT_STREQ("Player", txt.Text.GetCStr());
    EXPECT_EQ(kAlignTopRight, txt.TextAlignment);
    EXPECT_EQ(21, txt.TextColor);
    EXPECT_EQ(22, txt.TextOutlineColor);
}

TEST_F(AGFReaderBlocks, GUIListBox)
{
    const std::string xml = Control("GUIListBox", "lstSaves", R"xml(
        <Font>1</Font>
        <OnSelectionChanged>lstSaves_Changed</OnSelectionChanged>
        <SelectedBackgroundColor>23</SelectedBackgroundColor>
        <SelectedTextColor>24</SelectedTextColor>
        <ShowScrollArrows>True</ShowScrollArrows>
        <TextAlignment>TopCenter</TextAlignment>
        <TextColor>25</TextColor>
        <TextOutlineColor>26</TextOutlineColor>)xml");
    AGF::DocElem elem = Parse(xml.c_str());
    ASSERT_TRUE(elem != nullptr);

    AGF::GUIControl parser;
    EXPECT_STREQ("ListBox", parser.ReadType(elem).GetCStr());
    DataUtil::GUIListBoxData list;
    AGF::ReadEntityRef(list, parser, elem);
    parser.ReadAllData(elem, list);
    parser.ReadListBoxData(elem, list);

    ExpectCommonControlData(list, "lstSaves");
    EXPECT_EQ(1, list.Font);
    EXPECT_STREQ("lstSaves_Changed", list.OnSelectionChanged.GetCStr());
    EXPECT_EQ(23, list.SelectedBackgroundColor);
    EXPECT_EQ(24, list.SelectedTextColor);
    EXPECT_TRUE(list.ShowScrollArrows);
    EXPECT_EQ(kHAlignCenter, list.TextAlignment);
    EXPECT_EQ(25, list.TextColor);
    EXPECT_EQ(26, list.TextOutlineColor);
}

TEST_F(AGFReaderBlocks, GUIControlDefaults)
{
    AGF::DocElem elem = Parse("<GUILabel><ID>0</ID><ScriptName>Label1</ScriptName></GUILabel>");
    ASSERT_TRUE(elem != nullptr);
    AGF::GUIControl parser;
    DataUtil::GUILabelData label;
    parser.ReadAllData(elem, label);
    parser.ReadLabelData(elem, label);
    // Controls are translated by default; labels and text boxes align to the left
    EXPECT_TRUE(label.Translated);
    EXPECT_EQ(kAlignTopLeft, label.TextAlignment);
}

TEST_F(AGFReaderBlocks, GUIControlTextAlignmentNames)
{
    // The readers accept both the current and the older names of alignments
    struct AlignmentCase
    {
        const char *Name;
        FrameAlignment Expected;
    };
    const AlignmentCase cases[] = {
        {"TopLeft", kAlignTopLeft},       {"TopCenter", kAlignTopCenter},       {"TopRight", kAlignTopRight},
        {"MiddleLeft", kAlignMiddleLeft}, {"MiddleCenter", kAlignMiddleCenter}, {"MiddleRight", kAlignMiddleRight},
        {"BottomLeft", kAlignBottomLeft}, {"BottomCenter", kAlignBottomCenter}, {"BottomRight", kAlignBottomRight},
        {"Left", kAlignTopLeft},          {"Center", kAlignTopCenter},          {"Right", kAlignTopRight},
        {"Centre", kAlignMiddleCenter},
    };
    AGF::GUIControl parser;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        const std::string xml =
            std::string("<GUILabel><TextAlignment>") + cases[i].Name + "</TextAlignment></GUILabel>";
        AGF::DocElem elem = Parse(xml.c_str());
        ASSERT_TRUE(elem != nullptr);
        DataUtil::GUILabelData label;
        parser.ReadLabelData(elem, label);
        EXPECT_EQ(cases[i].Expected, label.TextAlignment) << cases[i].Name;
    }
}

//
// Dialogs
//

TEST_F(AGFReaderBlocks, Dialog)
{
    AGF::DocElem elem = Parse(R"xml(<Dialog>
        <ID>2</ID>
        <ScriptName>dTalk</ScriptName>
        <ShowTextParser>True</ShowTextParser>
        <Script>@S
return;</Script>
        <DialogOptions>
          <DialogOption><ID>1</ID><Say>True</Say><Show>True</Show><Text>Hello</Text></DialogOption>
          <DialogOption><ID>2</ID><Say>False</Say><Show>False</Show><Text>Bye</Text></DialogOption>
          <DialogOption><ID>3</ID><Say>True</Say><Show>False</Show><Text>?</Text></DialogOption>
        </DialogOptions>
    </Dialog>)xml");
    ASSERT_TRUE(elem != nullptr);

    AGF::Dialog parser;
    DataUtil::EntityRef ref;
    AGF::ReadEntityRef(ref, parser, elem);
    EXPECT_STREQ("Dialog", ref.TypeName.GetCStr());
    EXPECT_EQ(2, ref.ID);
    EXPECT_STREQ("dTalk", ref.ScriptName.GetCStr());
}

//
// Game-wide lists: variables, custom properties, palette, sprites and so on
//

TEST_F(AGFReaderBlocks, GlobalVariables)
{
    AGF::DocElem game = Parse(R"xml(<Game><GlobalVariables><Variables>
        <GlobalVariable>
          <ArraySize>0</ArraySize>
          <ArrayType>None</ArrayType>
          <DefaultValue>True</DefaultValue>
          <Name>doorOpen</Name>
          <Type>bool</Type>
        </GlobalVariable>
        <GlobalVariable>
          <ArraySize>0</ArraySize>
          <ArrayType>None</ArrayType>
          <DefaultValue />
          <Name>playerName</Name>
          <Type>String</Type>
        </GlobalVariable>
    </Variables></GlobalVariables></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::Variable> vars;
    AGF::ReadGlobalVariables(vars, game);

    ASSERT_EQ(2u, vars.size());
    EXPECT_STREQ("bool", vars[0].Type.GetCStr());
    EXPECT_STREQ("doorOpen", vars[0].Name.GetCStr());
    EXPECT_STREQ("True", vars[0].Value.GetCStr());
    EXPECT_STREQ("String", vars[1].Type.GetCStr());
    EXPECT_STREQ("playerName", vars[1].Name.GetCStr());
    EXPECT_STREQ("", vars[1].Value.GetCStr());
}

TEST_F(AGFReaderBlocks, NoGlobalVariables)
{
    AGF::DocElem game = Parse("<Game><GlobalVariables><Variables /></GlobalVariables></Game>");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::Variable> vars;
    AGF::ReadGlobalVariables(vars, game);
    EXPECT_EQ(0u, vars.size());
    AGF::DocElem none = Parse("<Game />");
    ASSERT_TRUE(none != nullptr);
    AGF::ReadGlobalVariables(vars, none);
    EXPECT_EQ(0u, vars.size());
}

TEST_F(AGFReaderBlocks, CustomPropertySchema)
{
    AGF::DocElem game = Parse(R"xml(<Game><PropertyDefinitions>
        <CustomPropertySchemaItem>
          <AppliesToCharacters>False</AppliesToCharacters>
          <AppliesToHotspots>False</AppliesToHotspots>
          <AppliesToInvItems>False</AppliesToInvItems>
          <AppliesToObjects>False</AppliesToObjects>
          <AppliesToRooms>False</AppliesToRooms>
          <DefaultValue>3</DefaultValue>
          <Description xml:space="preserve">How heavy it is</Description>
          <Name>Weight</Name>
          <Translated>True</Translated>
          <Type>Number</Type>
        </CustomPropertySchemaItem>
        <CustomPropertySchemaItem>
          <DefaultValue>False</DefaultValue>
          <Description />
          <Name>Fragile</Name>
          <Type>Boolean</Type>
        </CustomPropertySchemaItem>
        <CustomPropertySchemaItem>
          <DefaultValue />
          <Description />
          <Name>Comment</Name>
          <Type>Text</Type>
        </CustomPropertySchemaItem>
    </PropertyDefinitions></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::CustomPropertySchemaItem> schema;
    AGF::ReadCustomPropertySchema(schema, game);

    ASSERT_EQ(3u, schema.size());
    EXPECT_STREQ("Weight", schema[0].Name.GetCStr());
    EXPECT_STREQ("How heavy it is", schema[0].Description.GetCStr());
    EXPECT_STREQ("3", schema[0].DefaultValue.GetCStr());
    EXPECT_EQ(Common::kPropertyInteger, schema[0].Type);
    EXPECT_FALSE(schema[0].AppliesToCharacters);
    EXPECT_FALSE(schema[0].AppliesToHotspots);
    EXPECT_FALSE(schema[0].AppliesToInvItems);
    EXPECT_FALSE(schema[0].AppliesToObjects);
    EXPECT_FALSE(schema[0].AppliesToRooms);
    EXPECT_TRUE(schema[0].Translated);
    EXPECT_STREQ("Fragile", schema[1].Name.GetCStr());
    EXPECT_EQ(Common::kPropertyBoolean, schema[1].Type);
    // A property applies to every kind of object unless the schema says otherwise
    EXPECT_TRUE(schema[1].AppliesToCharacters);
    EXPECT_TRUE(schema[1].AppliesToHotspots);
    EXPECT_TRUE(schema[1].AppliesToInvItems);
    EXPECT_TRUE(schema[1].AppliesToObjects);
    EXPECT_TRUE(schema[1].AppliesToRooms);
    EXPECT_FALSE(schema[1].Translated);
    EXPECT_STREQ("Comment", schema[2].Name.GetCStr());
    EXPECT_EQ(Common::kPropertyString, schema[2].Type);
}

TEST_F(AGFReaderBlocks, GamePalette)
{
    AGF::DocElem game = Parse(R"xml(<Game><Palette>
        <PaletteEntry Index="0" Type="Gamewide" Red="0" Green="0" Blue="0" />
        <PaletteEntry Index="2" Type="Background" Red="168" Green="84" Blue="42" />
        <PaletteEntry Index="300" Type="Gamewide" Red="1" Green="1" Blue="1" />
    </Palette></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::PaletteEntryData> pal;
    pal.resize(4);
    AGF::ReadGamePalette(pal, game);

    // The entry out of the 256 colors is ignored
    ASSERT_EQ(4u, pal.size());
    EXPECT_EQ(DataUtil::kPaletteColorType_Gamewide, pal[0].ColorType);
    EXPECT_EQ(DataUtil::kPaletteColorType_Background, pal[2].ColorType);
    EXPECT_EQ(168, pal[2].Red);
    EXPECT_EQ(84, pal[2].Green);
    EXPECT_EQ(42, pal[2].Blue);
}

TEST_F(AGFReaderBlocks, Sprites)
{
    AGF::DocElem game = Parse(R"xml(<Game><Sprites>
      <SpriteFolder Name="Main">
        <SubFolders>
          <SpriteFolder Name="Backgrounds">
            <SubFolders />
            <Sprites>
              <Sprite Slot="7" Width="320" Height="200" ColorDepth="24" AlphaChannel="False">
                <ScriptName>GFX_TOWN</ScriptName>
                <Source>
                  <FileName>Sprites/Backgrounds/town.png</FileName>
                  <OffsetX>0</OffsetX>
                  <OffsetY>0</OffsetY>
                  <ImportHeight>200</ImportHeight>
                  <ImportWidth>320</ImportWidth>
                  <ImportAsTile>False</ImportAsTile>
                  <Frame>0</Frame>
                  <RemapToGamePalette>False</RemapToGamePalette>
                  <RemapToRoomPalette>False</RemapToRoomPalette>
                  <ImportMethod>LeaveAsIs</ImportMethod>
                  <TransparentColorIndex>0</TransparentColorIndex>
                </Source>
              </Sprite>
            </Sprites>
          </SpriteFolder>
        </SubFolders>
        <Sprites>
          <Sprite Slot="2" Width="16" Height="24" ColorDepth="32" AlphaChannel="True">
            <Source>
              <FileName>Sprites/hero.png</FileName>
              <OffsetX>8</OffsetX>
              <OffsetY>16</OffsetY>
              <ImportHeight>24</ImportHeight>
              <ImportWidth>16</ImportWidth>
              <ImportAsTile>True</ImportAsTile>
              <Frame>3</Frame>
              <RemapToGamePalette>True</RemapToGamePalette>
              <RemapToRoomPalette>True</RemapToRoomPalette>
              <ImportMethod>TopLeft</ImportMethod>
              <TransparentColorIndex>5</TransparentColorIndex>
            </Source>
          </Sprite>
          <Sprite Slot="3" Width="8" Height="8" ColorDepth="8" AlphaChannel="False" />
        </Sprites>
      </SpriteFolder>
    </Sprites></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::SpriteData> sprites;
    AGF::ReadSpriteList(sprites, game);

    // Find the sprites by slot, the tests do not depend on how the folders are walked
    ASSERT_EQ(3u, sprites.size());
    const DataUtil::SpriteData *town = nullptr;
    const DataUtil::SpriteData *hero = nullptr;
    const DataUtil::SpriteData *bare = nullptr;
    for (size_t i = 0; i < sprites.size(); ++i)
    {
        if (sprites[i].Slot == 7)
            town = &sprites[i];
        if (sprites[i].Slot == 2)
            hero = &sprites[i];
        if (sprites[i].Slot == 3)
            bare = &sprites[i];
    }
    ASSERT_TRUE(town != nullptr && hero != nullptr && bare != nullptr);

    EXPECT_EQ(320, town->Width);
    EXPECT_EQ(200, town->Height);
    EXPECT_EQ(24, town->ColorDepth);
    EXPECT_FALSE(town->AlphaChannel);
    EXPECT_STREQ("GFX_TOWN", town->ScriptName.GetCStr());
    EXPECT_STREQ("Sprites/Backgrounds/town.png", town->SourceFile.GetCStr());
    EXPECT_EQ(DataUtil::kSpriteImport_LeaveAsIs, town->TransparentColor);

    EXPECT_EQ(16, hero->Width);
    EXPECT_EQ(24, hero->Height);
    EXPECT_EQ(32, hero->ColorDepth);
    EXPECT_TRUE(hero->AlphaChannel);
    EXPECT_STREQ("Sprites/hero.png", hero->SourceFile.GetCStr());
    EXPECT_EQ(8, hero->ImportOffsetX);
    EXPECT_EQ(16, hero->ImportOffsetY);
    EXPECT_EQ(16, hero->ImportWidth);
    EXPECT_EQ(24, hero->ImportHeight);
    EXPECT_TRUE(hero->ImportAsTile);
    EXPECT_EQ(3, hero->ImportFrame);
    EXPECT_TRUE(hero->RemapToGamePalette);
    EXPECT_TRUE(hero->RemapToRoomPalette);
    EXPECT_EQ(DataUtil::kSpriteImport_TopLeft, hero->TransparentColor);
    EXPECT_EQ(5, hero->TransparentColorIndex);

    // A sprite without a source has the defaults
    EXPECT_STREQ("", bare->SourceFile.GetCStr());
    EXPECT_STREQ("", bare->ScriptName.GetCStr());
    EXPECT_STREQ("", hero->ScriptName.GetCStr());
    EXPECT_EQ(DataUtil::kSpriteImport_LeaveAsIs, bare->TransparentColor);
}

TEST_F(AGFReaderBlocks, Plugins)
{
    AGF::DocElem game = Parse(R"xml(<Game><Plugins>
        <Plugin><FileName>agsflashlight.dll</FileName><Data>AAEC</Data></Plugin>
        <Plugin><FileName>ags_snowrain.dll</FileName><Data /></Plugin>
    </Plugins></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<AGS::Common::String> plugins;
    AGF::ReadPluginList(plugins, game);
    ASSERT_EQ(2u, plugins.size());
    EXPECT_STREQ("agsflashlight.dll", plugins[0].GetCStr());
    EXPECT_STREQ("ags_snowrain.dll", plugins[1].GetCStr());
}

TEST_F(AGFReaderBlocks, Rooms)
{
    AGF::DocElem game = Parse(R"xml(<Game><Rooms Version="4.0.0.33">
      <UnloadedRoomFolder Name="Main">
        <SubFolders>
          <UnloadedRoomFolder Name="Cellar">
            <SubFolders />
            <UnloadedRooms>
              <UnloadedRoom><Description xml:space="preserve">the cellar</Description><Number>1</Number></UnloadedRoom>
            </UnloadedRooms>
          </UnloadedRoomFolder>
        </SubFolders>
        <UnloadedRooms>
          <UnloadedRoom><Description xml:space="preserve">the tower</Description><Number>2</Number></UnloadedRoom>
          <UnloadedRoom><Number>3</Number></UnloadedRoom>
        </UnloadedRooms>
      </UnloadedRoomFolder>
    </Rooms></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::RoomRef> rooms;
    AGF::ReadRoomList(rooms, game);
    ASSERT_EQ(3u, rooms.size());
    EXPECT_EQ(1, rooms[0].Number);
    EXPECT_STREQ("the cellar", rooms[0].Description.GetCStr());
    EXPECT_EQ(2, rooms[1].Number);
    EXPECT_STREQ("the tower", rooms[1].Description.GetCStr());
    EXPECT_EQ(3, rooms[2].Number);
    EXPECT_STREQ("", rooms[2].Description.GetCStr());
    for (const auto &room : rooms)
        EXPECT_FALSE(room.DebugOnly) << room.Number;
}

// A room is debug-only when it is marked so (an element written only when set), or a folder at
// any depth above it is (an attribute of the folder)
TEST_F(AGFReaderBlocks, RoomsDebugOnlyFromRoomOrFolder)
{
    AGF::DocElem game = Parse(R"xml(<Game><Rooms Version="4.0.0.33">
      <UnloadedRoomFolder Name="Main">
        <SubFolders>
          <UnloadedRoomFolder Name="Tests" DebugOnly="True">
            <SubFolders>
              <UnloadedRoomFolder Name="Deeper">
                <SubFolders />
                <UnloadedRooms><UnloadedRoom><Number>11</Number></UnloadedRoom></UnloadedRooms>
              </UnloadedRoomFolder>
            </SubFolders>
            <UnloadedRooms><UnloadedRoom><Number>10</Number></UnloadedRoom></UnloadedRooms>
          </UnloadedRoomFolder>
          <UnloadedRoomFolder Name="Shipped" DebugOnly="False">
            <SubFolders />
            <UnloadedRooms><UnloadedRoom><Number>2</Number></UnloadedRoom></UnloadedRooms>
          </UnloadedRoomFolder>
        </SubFolders>
        <UnloadedRooms>
          <UnloadedRoom><DebugOnly>True</DebugOnly><Number>1</Number></UnloadedRoom>
          <UnloadedRoom><Number>3</Number></UnloadedRoom>
        </UnloadedRooms>
      </UnloadedRoomFolder>
    </Rooms></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    AGF::XmlProblems::Clear();
    std::vector<DataUtil::RoomRef> rooms;
    AGF::ReadRoomList(rooms, game);
    EXPECT_TRUE(AGF::XmlProblems::Get().empty());
    ASSERT_EQ(5u, rooms.size());
    std::map<int, bool> debug_only;
    for (const auto &room : rooms)
        debug_only[room.Number] = room.DebugOnly;
    EXPECT_EQ((std::map<int, bool>{{1, true}, {2, false}, {3, false}, {10, true}, {11, true}}), debug_only);
}

TEST_F(AGFReaderBlocks, RoomFolderDebugOnlyOfAnotherValueIsReported)
{
    AGF::DocElem game = Parse(R"xml(<Game><Rooms Version="4.0.0.33">
      <UnloadedRoomFolder Name="Main" DebugOnly="yes">
        <SubFolders />
        <UnloadedRooms><UnloadedRoom><Number>1</Number></UnloadedRoom></UnloadedRooms>
      </UnloadedRoomFolder>
    </Rooms></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    AGF::XmlProblems::Clear();
    std::vector<DataUtil::RoomRef> rooms;
    AGF::ReadRoomList(rooms, game);
    ASSERT_EQ(1u, AGF::XmlProblems::Get().size());
    EXPECT_NE(std::string::npos, std::string(AGF::XmlProblems::Get()[0].GetCStr()).find("\"yes\""));
    AGF::XmlProblems::Clear();
    // a value that cannot be read leaves the room in the build
    ASSERT_EQ(1u, rooms.size());
    EXPECT_FALSE(rooms[0].DebugOnly);
}

TEST_F(AGFReaderBlocks, Translations)
{
    AGF::DocElem game = Parse(R"xml(<Game><Translations>
        <Translation><Name>Italiano</Name></Translation>
        <Translation><Name>Deutsch</Name></Translation>
    </Translations></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<AGS::Common::String> names;
    AGF::ReadTranslationList(names, game);
    ASSERT_EQ(2u, names.size());
    EXPECT_STREQ("Italiano", names[0].GetCStr());
    EXPECT_STREQ("Deutsch", names[1].GetCStr());
}

TEST_F(AGFReaderBlocks, Scripts)
{
    AGF::DocElem game = Parse(R"xml(<Game><Scripts>
      <ScriptFolder Name="Main">
        <SubFolders>
          <ScriptFolder Name="modules">
            <SubFolders />
            <ScriptAndHeaders>
              <ScriptAndHeader>
                <ScriptAndHeader_Header>
                  <Script><FileName>tap.ash</FileName><Name /><IsHeader>True</IsHeader></Script>
                </ScriptAndHeader_Header>
                <ScriptAndHeader_Script>
                  <Script><FileName>tap.asc</FileName><Name>tap</Name><IsHeader>False</IsHeader></Script>
                </ScriptAndHeader_Script>
              </ScriptAndHeader>
            </ScriptAndHeaders>
          </ScriptFolder>
        </SubFolders>
        <ScriptAndHeaders>
          <ScriptAndHeader>
            <ScriptAndHeader_Header>
              <Script><FileName>GlobalScript.ash</FileName><Name /><IsHeader>True</IsHeader></Script>
            </ScriptAndHeader_Header>
            <ScriptAndHeader_Script>
              <Script><FileName>GlobalScript.asc</FileName><Name /><IsHeader>False</IsHeader></Script>
            </ScriptAndHeader_Script>
          </ScriptAndHeader>
          <ScriptAndHeader>
            <ScriptAndHeader_Script>
              <Script><FileName>NoHeader.asc</FileName><Name /><IsHeader>False</IsHeader></Script>
            </ScriptAndHeader_Script>
          </ScriptAndHeader>
        </ScriptAndHeaders>
      </ScriptFolder>
    </Scripts></Game>)xml");
    ASSERT_TRUE(game != nullptr);

    // Modules of subfolders come first, then the modules of the folder itself
    std::vector<AGS::Common::String> scripts;
    AGF::ReadScriptList(scripts, game);
    ASSERT_EQ(3u, scripts.size());
    EXPECT_STREQ("tap.asc", scripts[0].GetCStr());
    EXPECT_STREQ("GlobalScript.asc", scripts[1].GetCStr());
    EXPECT_STREQ("NoHeader.asc", scripts[2].GetCStr());

    // The module with no header does not give one
    std::vector<AGS::Common::String> headers;
    AGF::ReadScriptHeaderList(headers, game);
    ASSERT_EQ(2u, headers.size());
    EXPECT_STREQ("tap.ash", headers[0].GetCStr());
    EXPECT_STREQ("GlobalScript.ash", headers[1].GetCStr());
}

//
// Lists of entities: folders, nesting, and the order of items
//

TEST_F(AGFReaderBlocks, FolderListsAreReadSubfoldersFirst)
{
    AGF::DocElem game = Parse(R"xml(<Game><Characters>
      <CharacterFolder Name="Main">
        <SubFolders>
          <CharacterFolder Name="Npcs">
            <SubFolders>
              <CharacterFolder Name="Deep">
                <SubFolders />
                <Characters>
                  <Character><ID>3</ID><ScriptName>cDeep</ScriptName></Character>
                </Characters>
              </CharacterFolder>
            </SubFolders>
            <Characters>
              <Character><ID>2</ID><ScriptName>cNpc</ScriptName></Character>
            </Characters>
          </CharacterFolder>
        </SubFolders>
        <Characters>
          <Character><ID>0</ID><ScriptName>cEgo</ScriptName></Character>
          <Character><ID>1</ID><ScriptName>cFriend</ScriptName></Character>
        </Characters>
      </CharacterFolder>
    </Characters></Game>)xml");
    ASSERT_TRUE(game != nullptr);

    AGF::Characters list;
    AGF::Character parser;
    std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
    ASSERT_EQ(4u, refs.size());
    EXPECT_STREQ("cDeep", refs[0].ScriptName.GetCStr());
    EXPECT_EQ(3, refs[0].ID);
    EXPECT_STREQ("cNpc", refs[1].ScriptName.GetCStr());
    EXPECT_STREQ("cEgo", refs[2].ScriptName.GetCStr());
    EXPECT_STREQ("cFriend", refs[3].ScriptName.GetCStr());
    EXPECT_STREQ("Character", refs[0].TypeName.GetCStr());
}

TEST_F(AGFReaderBlocks, EntityListsReadTheirOwnElements)
{
    AGF::DocElem game = Parse(R"xml(<Game>
      <AudioClips><AudioClipFolder Name="Main"><SubFolders />
        <AudioClips><AudioClip><ID>1</ID><ScriptName>aBell</ScriptName></AudioClip></AudioClips>
      </AudioClipFolder></AudioClips>
      <AudioClipTypes>
        <AudioClipType><TypeID>1</TypeID><Name>Sound</Name></AudioClipType>
        <AudioClipType><TypeID>2</TypeID><Name>Music</Name></AudioClipType>
      </AudioClipTypes>
      <Cursors>
        <MouseCursor><ID>0</ID><Name>Walk</Name></MouseCursor>
        <MouseCursor><ID>1</ID><Name>Look</Name></MouseCursor>
      </Cursors>
      <Dialogs><DialogFolder Name="Main"><SubFolders />
        <Dialogs><Dialog><ID>0</ID><ScriptName>dChat</ScriptName></Dialog></Dialogs>
      </DialogFolder></Dialogs>
      <Fonts>
        <Font><ID>0</ID><Name>Normal</Name></Font>
        <Font><ID>1</ID><Name>Speech</Name></Font>
      </Fonts>
      <InventoryItems><InventoryItemFolder Name="Main"><SubFolders />
        <InventoryItems>
          <InventoryItem><ID>1</ID><ScriptName>iKey</ScriptName></InventoryItem>
          <InventoryItem><ID>2</ID><ScriptName>iCoin</ScriptName></InventoryItem>
        </InventoryItems>
      </InventoryItemFolder></InventoryItems>
      <Views><ViewFolder Name="Default"><SubFolders />
        <Views><View><ID>1</ID><ScriptName>VWALK</ScriptName></View></Views>
      </ViewFolder></Views>
    </Game>)xml");
    ASSERT_TRUE(game != nullptr);

    {
        AGF::AudioClips list;
        AGF::AudioClip parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(1u, refs.size());
        EXPECT_EQ(1, refs[0].ID);
        EXPECT_STREQ("aBell", refs[0].ScriptName.GetCStr());
        EXPECT_STREQ("AudioClip", refs[0].TypeName.GetCStr());
    }
    {
        AGF::AudioTypes list;
        AGF::AudioType parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(2u, refs.size());
        EXPECT_EQ(1, refs[0].ID);
        EXPECT_STREQ("eAudioTypeSound", refs[0].ScriptName.GetCStr());
        EXPECT_EQ(2, refs[1].ID);
        EXPECT_STREQ("eAudioTypeMusic", refs[1].ScriptName.GetCStr());
    }
    {
        AGF::Cursors list;
        AGF::Cursor parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(2u, refs.size());
        EXPECT_STREQ("eModeWalk", refs[0].ScriptName.GetCStr());
        EXPECT_STREQ("eModeLook", refs[1].ScriptName.GetCStr());
    }
    {
        AGF::Dialogs list;
        AGF::Dialog parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(1u, refs.size());
        EXPECT_STREQ("dChat", refs[0].ScriptName.GetCStr());
        EXPECT_STREQ("Dialog", refs[0].TypeName.GetCStr());
    }
    {
        AGF::Fonts list;
        AGF::Font parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(2u, refs.size());
        EXPECT_STREQ("eFontNormal", refs[0].ScriptName.GetCStr());
        EXPECT_STREQ("eFontSpeech", refs[1].ScriptName.GetCStr());

        std::vector<int> ids;
        AGF::ReadFontList(ids, game);
        ASSERT_EQ(2u, ids.size());
        EXPECT_EQ(0, ids[0]);
        EXPECT_EQ(1, ids[1]);
    }
    {
        AGF::Inventory list;
        AGF::InventoryItem parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(2u, refs.size());
        EXPECT_EQ(1, refs[0].ID);
        EXPECT_STREQ("iKey", refs[0].ScriptName.GetCStr());
        EXPECT_STREQ("iCoin", refs[1].ScriptName.GetCStr());
        EXPECT_STREQ("InventoryItem", refs[0].TypeName.GetCStr());
    }
    {
        AGF::Views list;
        AGF::View parser;
        std::vector<DataUtil::EntityRef> refs = ReadRefs(list, parser, game);
        ASSERT_EQ(1u, refs.size());
        EXPECT_EQ(1, refs[0].ID);
        EXPECT_STREQ("VWALK", refs[0].ScriptName.GetCStr());
    }
}

TEST_F(AGFReaderBlocks, GUIListGivesGUIsAndControls)
{
    AGF::DocElem game = Parse(R"xml(<Game><GUIs>
      <GUIFolder Name="Main"><SubFolders /><GUIs>
        <GUIMain>
          <NormalGUI><ID>0</ID><Name>gMain</Name><ScriptName>gMain</ScriptName></NormalGUI>
          <Controls>
            <GUIButton><ID>0</ID><ScriptName>btnPlay</ScriptName></GUIButton>
            <GUILabel><ID>1</ID><ScriptName>lblInfo</ScriptName></GUILabel>
            <GUIInventory><ID>2</ID><ScriptName>invAll</ScriptName></GUIInventory>
            <GUIListBox><ID>3</ID><ScriptName>lstGames</ScriptName></GUIListBox>
            <GUISlider><ID>4</ID><ScriptName>sldVol</ScriptName></GUISlider>
            <GUITextBox><ID>5</ID><ScriptName>txtName</ScriptName></GUITextBox>
          </Controls>
        </GUIMain>
        <GUIMain>
          <TextWindowGUI><ID>1</ID><Name>gText</Name><ScriptName>gText</ScriptName></TextWindowGUI>
          <Controls>
            <GUITextWindowEdge><ID>0</ID><ScriptName>Edge0</ScriptName></GUITextWindowEdge>
          </Controls>
        </GUIMain>
      </GUIs></GUIFolder>
    </GUIs></Game>)xml");
    ASSERT_TRUE(game != nullptr);

    AGF::GUIs list;
    AGF::GUIMain parser;
    std::vector<AGF::DocElem> elems;
    list.GetAll(game, elems);
    ASSERT_EQ(2u, elems.size());

    std::vector<DataUtil::EntityRef> guis = ReadRefs(list, parser, game);
    ASSERT_EQ(2u, guis.size());
    EXPECT_EQ(0, guis[0].ID);
    EXPECT_STREQ("gMain", guis[0].ScriptName.GetCStr());
    EXPECT_EQ(1, guis[1].ID);
    EXPECT_STREQ("gText", guis[1].ScriptName.GetCStr());

    AGF::GUIControls controls;
    AGF::GUIControl control;
    std::vector<DataUtil::EntityRef> refs = ReadRefs(controls, control, elems[0]);
    ASSERT_EQ(6u, refs.size());
    const char *names[] = {"btnPlay", "lblInfo", "invAll", "lstGames", "sldVol", "txtName"};
    const char *types[] = {"Button", "Label", "InvWindow", "ListBox", "Slider", "TextBox"};
    for (size_t i = 0; i < refs.size(); ++i)
    {
        EXPECT_EQ(static_cast<int>(i), refs[i].ID);
        EXPECT_STREQ(names[i], refs[i].ScriptName.GetCStr());
        EXPECT_STREQ(types[i], refs[i].TypeName.GetCStr());
    }

    refs = ReadRefs(controls, control, elems[1]);
    ASSERT_EQ(1u, refs.size());
    EXPECT_STREQ("Edge0", refs[0].ScriptName.GetCStr());
    EXPECT_STREQ("Button", refs[0].TypeName.GetCStr());
}

TEST_F(AGFReaderBlocks, ScriptNamesAreMadeOfValidCharacters)
{
    AGF::DocElem elem = Parse("<MouseCursor><ID>0</ID><Name>Use-this, now!</Name></MouseCursor>");
    ASSERT_TRUE(elem != nullptr);
    AGF::Cursor parser;
    DataUtil::EntityRef ref;
    AGF::ReadEntityRef(ref, parser, elem);
    EXPECT_STREQ("eModeUsethisnow", ref.ScriptName.GetCStr());
}

TEST_F(AGFReaderBlocks, MissingListsGiveNoEntities)
{
    AGF::DocElem game = Parse("<Game><Settings /></Game>");
    ASSERT_TRUE(game != nullptr);
    AGF::Characters characters;
    AGF::Character character;
    EXPECT_EQ(0u, ReadRefs(characters, character, game).size());
    AGF::Views views;
    AGF::View view;
    EXPECT_EQ(0u, ReadRefs(views, view, game).size());
    std::vector<DataUtil::RoomRef> rooms;
    AGF::ReadRoomList(rooms, game);
    EXPECT_EQ(0u, rooms.size());
    std::vector<DataUtil::SpriteData> sprites;
    AGF::ReadSpriteList(sprites, game);
    EXPECT_EQ(0u, sprites.size());
}

TEST_F(AGFReaderBlocks, AudioClipList)
{
    AGF::DocElem game = Parse(R"xml(<Game><AudioClips>
      <AudioClipFolder Name="Main"><SubFolders />
        <AudioClips>
          <AudioClip><ID>0</ID><Index>1</Index><ScriptName>aOne</ScriptName>
            <SourceFileName>Sounds/one.ogg</SourceFileName><FileType>OGG</FileType></AudioClip>
          <AudioClip><ID>1</ID><Index>2</Index><ScriptName>aTwo</ScriptName>
            <SourceFileName>Sounds/two.wav</SourceFileName><FileType>WAV</FileType></AudioClip>
        </AudioClips>
        <AudioClipFolder><DefaultPriority>Normal</DefaultPriority><DefaultRepeat>False</DefaultRepeat>
          <DefaultVolume>90</DefaultVolume></AudioClipFolder>
      </AudioClipFolder>
    </AudioClips></Game>)xml");
    ASSERT_TRUE(game != nullptr);
    std::vector<DataUtil::AudioClipData> clips;
    AGF::ReadAudioClips(clips, game);
    ASSERT_EQ(2u, clips.size());
    EXPECT_EQ(1, clips[0].Index);
    EXPECT_EQ(0, clips[0].ID);
    EXPECT_STREQ("aOne", clips[0].ScriptName.GetCStr());
    EXPECT_STREQ("aTwo", clips[1].ScriptName.GetCStr());
    EXPECT_STREQ("Sounds/one.ogg", clips[0].SourceFileName.GetCStr());
    EXPECT_STREQ("au000001.ogg", clips[0].CacheFileName.GetCStr());
    EXPECT_EQ(DataUtil::kAudioFile_OGG, clips[0].FileType);
    EXPECT_EQ(DataUtil::kAudioFile_WAV, clips[1].FileType);
    EXPECT_STREQ("au000002.wav", clips[1].CacheFileName.GetCStr());
    EXPECT_FALSE(clips[0].Repeat);
    EXPECT_EQ(50, clips[0].Priority);
    EXPECT_EQ(90, clips[0].Volume);
}

// Contract C5 (docs/refactor/PLAN.md): Game.agf has two readers, the editor and these tools. The sample
// Tools/test/data/Game.agf is a small project saved by the editor (the editor's test
// GameXmlRoundTripTests checks that it is what the editor writes). The tools must read all of it:
// an element they do not know is a property of the project that a build would silently lose.

static std::string FindSampleFile()
{
#ifdef AGF_SAMPLE_FILE
    return AGF_SAMPLE_FILE;
#else
    std::string dir = ".";
    for (int depth = 0; depth < 8; ++depth, dir += "/..")
    {
        std::string path = dir + "/Tools/test/data/Game.agf";
        if (std::ifstream(path).good())
            return path;
    }
    return "Tools/test/data/Game.agf";
#endif
}

static std::string Join(const std::vector<Common::String> &messages)
{
    std::string text;
    for (const Common::String &message : messages)
        text += "\n  " + std::string(message.GetCStr());
    return text;
}

TEST(AGFReaderSample, ReadsTheEditorSampleWithoutUnknownElements)
{
    AGF::AGFReader reader;
    const Common::HError err = reader.Open(FindSampleFile().c_str());
    ASSERT_TRUE(err) << FindSampleFile() << ": " << (err ? "" : err->FullMessage().GetCStr());

    DataUtil::GameData game;
    AGF::XmlProblems::Clear();
    AGF::ReadGameData(game, reader);
    const std::vector<Common::String> problems = AGF::XmlProblems::Get();
    AGF::XmlProblems::Clear();
    EXPECT_TRUE(problems.empty()) << "agf2dta --strict would fail on:" << Join(problems);

    AGF::ReadGameRef(game, reader);
    EXPECT_TRUE(AGF::XmlProblems::Get().empty()) << Join(AGF::XmlProblems::Get());
    AGF::XmlProblems::Clear();
}

TEST(AGFReaderSample, ReadsWhatTheSampleHolds)
{
    AGF::AGFReader reader;
    ASSERT_TRUE(reader.Open(FindSampleFile().c_str()));
    DataUtil::GameData game;
    AGF::XmlProblems::Clear();
    AGF::ReadGameData(game, reader);
    AGF::XmlProblems::Clear();

    // The counts are those of the sample
    EXPECT_EQ(3u, game.Characters.size());
    EXPECT_EQ(3u, game.Inventory.size());
    EXPECT_EQ(3u, game.Cursors.size());
    EXPECT_EQ(2u, game.Fonts.size());
    EXPECT_EQ(2u, game.GUI.size());
    EXPECT_EQ(2u, game.Dialogs.size());
    EXPECT_EQ(2u, game.AudioClips.size());
    EXPECT_EQ(2u, game.AudioTypes.size());
    EXPECT_EQ(2u, game.Rooms.size());
    EXPECT_EQ(4u, game.Sprites.size());
    EXPECT_EQ(1u, game.Plugins.size());
    EXPECT_EQ(5u, game.GlobalVars.size());
    EXPECT_EQ(3u, game.PropertySchema.size());
    EXPECT_EQ(256u, game.Palette.size());
    EXPECT_EQ(2u, game.Views.size());
    EXPECT_FALSE(game.Settings.GameName.IsEmpty());

    // the one sprite with a script name (F.6)
    DataUtil::GameRef ref;
    AGF::ReadGameRef(ref, reader);
    ASSERT_EQ(1u, ref.NamedSprites.size());
    EXPECT_EQ(1, ref.NamedSprites[0].ID);
    EXPECT_STREQ("SPR_CIRCLE", ref.NamedSprites[0].ScriptName.GetCStr());
}

// A dialog's data is in Dialogs/<name>.xml beside Game.agf, in the form the editor writes: its custom
// properties in a <Properties> element, which the editor writes only for a dialog with a value, between
// ShowTextParser and DialogOptions. The sample has no dialog files: the project is the sample's Game.agf
// copied into a folder named after the test (ctest runs the tests of this file in parallel).
TEST(AGFReaderSample, ReadsADialogsPropertiesFromItsFile)
{
    const Common::String dir =
        (std::string("agfreader_test_") + ::testing::UnitTest::GetInstance()->current_test_info()->name()).c_str();
    const Common::String dialogs_dir = Common::Path::ConcatPaths(dir, "Dialogs");
    const Common::String game_file = Common::Path::ConcatPaths(dir, "Game.agf");
    const Common::String dialog_file = Common::Path::ConcatPaths(dialogs_dir, "dDialog1.xml");
    ASSERT_TRUE(Common::Directory::CreateAllDirectories(".", dialogs_dir));
    ASSERT_TRUE(Common::File::CopyFile(FindSampleFile().c_str(), game_file));
    {
        std::ofstream f(dialog_file.GetCStr());
        f << R"xml(<?xml version="1.0" encoding="utf-8"?>
<Dialog Version="4.0.0.33">
  <ID>0</ID>
  <ScriptName>dDialog1</ScriptName>
  <ShowTextParser>True</ShowTextParser>
  <Properties>
    <CustomProperty>
      <Name>Weight</Name>
      <Value>7731</Value>
    </CustomProperty>
  </Properties>
  <DialogOptions>
    <DialogOption>
      <ID>1</ID>
      <Say>True</Say>
      <Show>True</Show>
      <Text>Hello</Text>
    </DialogOption>
  </DialogOptions>
</Dialog>)xml";
    }

    AGF::AGFReader reader;
    ASSERT_TRUE(reader.Open(game_file.GetCStr()));
    DataUtil::GameData game;
    AGF::XmlProblems::Clear();
    AGF::ReadGameData(game, reader);
    const std::vector<Common::String> problems = AGF::XmlProblems::Get();
    AGF::XmlProblems::Clear();
    reader.Close();
    Common::File::DeleteFile(dialog_file);
    Common::File::DeleteFile(game_file);
    Common::Directory::DeleteDirectory(dialogs_dir);
    Common::Directory::DeleteDirectory(dir);

    EXPECT_TRUE(problems.empty()) << Join(problems);
    ASSERT_EQ(2u, game.Dialogs.size());
    ASSERT_EQ(1u, game.Dialogs[0].Properties.size());
    EXPECT_STREQ("Weight", game.Dialogs[0].Properties[0].Name.GetCStr());
    EXPECT_STREQ("7731", game.Dialogs[0].Properties[0].Value.GetCStr());
    EXPECT_TRUE(game.Dialogs[0].ShowTextParser);
    EXPECT_EQ(1, game.Dialogs[0].OptionCount);
    EXPECT_TRUE(game.Dialogs[1].Properties.empty()) << "a dialog without a file";
}

// The room counterpart: Rooms/1/data.xml beside the sample is room 1 of the sample game, saved by the editor
// (the editor's test RoomXmlRoundTripTests). The room reader refuses an element it does not know.
TEST(RoomXmlSample, ReadsTheEditorSample)
{
    const Common::String path =
        Common::Path::ConcatPaths(Common::Path::GetParent(FindSampleFile().c_str()), "Rooms/1/data.xml");
    DataUtil::RoomXml room;
    const Common::HError err = DataUtil::ReadRoomXmlFile(path, room);
    ASSERT_TRUE(err) << path.GetCStr() << ": " << (err ? "" : err->FullMessage().GetCStr());

    EXPECT_STREQ(DataUtil::ROOM_XML_LATEST_VERSION, room.Version.GetCStr());
    EXPECT_EQ(1, room.Number);
    EXPECT_EQ(2, room.MaskResolution);
    EXPECT_STREQ("room_Load", room.OnLoad.GetCStr());
    EXPECT_EQ(2u, room.Properties.size());
    ASSERT_EQ(2u, room.Objects.size());
    EXPECT_STREQ("oDoor", room.Objects[0].ScriptName.GetCStr());
    EXPECT_EQ(200, room.Objects[0].Opacity);
    EXPECT_EQ(2u, room.Objects[0].Interactions.ByUID.size());
    ASSERT_EQ(50u, room.Hotspots.size());
    EXPECT_STREQ("hWindow", room.Hotspots[1].ScriptName.GetCStr());
    ASSERT_EQ(16u, room.WalkableAreas.size());
    EXPECT_EQ(50, room.WalkableAreas[1].MinScalingLevel);
    ASSERT_EQ(16u, room.WalkBehinds.size());
    EXPECT_EQ(170, room.WalkBehinds[1].Baseline);
    ASSERT_EQ(16u, room.Regions.size());
    EXPECT_EQ(-40, room.Regions[1].LightLevel);
    EXPECT_STREQ("rShadow_WalksOff", room.Regions[1].OnWalksOff.GetCStr());
}
