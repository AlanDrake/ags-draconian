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
//
// AGS::AGF namespace contains utilities for reading and parsing AGS game
// project format (AGF), which is essentially an XML.
//
// AGFReader opens the file and makes basic check for validity.
//
// EntityListParser and its subclasses parse lists of game entities and return
// collection of their document nodes.
//
// EntityParser and its subclasses parse entity itself. There's a number of
// common properties which may be accessed using EntityParser interface, but
// most of the data is only retrieved by a specific parser subtype.
//
// All the above classes use DocElem: a simple copyable type which references
// particular AGF node. DocElem instances are allocated by AGFReader internally
// and persist as long as AGFReader object does. They do not have to be deleted
// by the user.
//
//=============================================================================
#pragma once

#include <map>
#include <memory>

#include "data/game_utils.h"
#include "util/error.h"

namespace tinyxml2
{
class XMLDocument;
class XMLElement;
} // namespace tinyxml2

namespace AGS
{
namespace AGF
{

using AGS::Common::String;
typedef tinyxml2::XMLDocument Document;
typedef tinyxml2::XMLElement *DocElem;

// The oldest and the newest project format AGFReader opens, as the Version attribute of Game.agf
// names them
extern const char *const OLDEST_READABLE_XML_VERSION;
extern const char *const LATEST_XML_VERSION;

// AGFReader opens AGF document and checks it for validity.
// Provides a Game data root node.
class AGFReader
{
public:
    AGFReader();
    ~AGFReader();

    AGS::Common::HError Open(const char *filename);
    void Close();

    inline DocElem GetGameRoot() const { return _gameRoot; }
    inline const String &GetEditorVersion() const { return _editorVersion; }

    // AGS 4 projects keep each dialog's data and script in their own files,
    // Dialogs/<name>.xml and Dialogs/<name>.dasc; the <Dialog> elements in
    // Game.agf only tell the ID and script name.
    // Returns the <Dialog> element of the dialog's data file, or null if it cannot be read.
    DocElem GetDialogData(DocElem dialog_ref);
    // Reads the dialog's script; returns an empty string if there is none
    String ReadDialogScript(DocElem dialog_ref);

private:
    // The base name of the dialog's files (Dialog.DialogFileNameBase)
    String GetDialogFileBase(DocElem dialog_ref) const;

    std::unique_ptr<Document> _doc;
    DocElem _gameRoot;
    String _editorVersion;
    String _projectDir;
    std::map<String, std::unique_ptr<Document>> _dialogDocs;
};

// Reads values from a doc element
class ValueParser
{
protected:
    ValueParser() = default;
    ~ValueParser() = default;

public:
    // All return def_value when the element or the field is missing or cannot be read
    static const char *ReadString(DocElem elem, const char *field, const char *def_value = "");
    static int ReadInt(DocElem elem, const char *field, int def_value = 0);

    // Read values stored as XML attributes rather than child elements.
    static const char *ReadAttributeString(DocElem elem, const char *field, const char *def_value = "");
    static int ReadAttributeInt(DocElem elem, const char *field, int def_value = 0);
    static bool ReadAttributeBool(DocElem elem, const char *field, bool def_value = false);
};

class EntityParser : public ValueParser
{
public:
    EntityParser() = default;
    virtual ~EntityParser() = default;

    virtual String ReadType(DocElem elem) = 0;
    // The numeric ID (aka index)
    virtual int ReadID(DocElem elem) = 0;
    // May be empty
    virtual String ReadScriptName(DocElem elem) = 0;
};

// EntityListParser: parent class meant for parsing a list of game entities
// and returning a collection of their document nodes.
// In AGF document lists may contain subfolders with (theoretically) unlimited
// nesting. List parser takes care of that. The returned nodes are all pointing
// directly to the object data, skipping folders.
class EntityListParser
{
public:
    EntityListParser() = default;
    virtual ~EntityListParser() = default;

    virtual void GetAll(DocElem root, std::vector<DocElem> &elems) = 0;

protected:
    // Parses a list or tree of nodes;
    // folder_elem - name of the folder element; pass null if entity list
    //     does not support subfolders;
    // list_elem - name of the list element, cannot be null;
    // type_elem - name of the object element; pass null if exact name should
    //     be ignored: this is useful if the list contains multiple types;
    void GetAllElems(DocElem game_root, std::vector<DocElem> &elems, const char *folder_elem, const char *list_elem,
                     const char *type_elem);
    // Special case of above: when the root elem and list elem have different names;
    // root_elem - name of the topmost list element, cannot be null;
    void GetAllElems(DocElem game_root, std::vector<DocElem> &elems, const char *root_elem, const char *folder_elem,
                     const char *list_elem, const char *type_elem);

private:
    void GetElemsRecursive(DocElem folder, std::vector<DocElem> &elems, const char *folder_elem, const char *list_elem,
                           const char *type_elem);
};


// AudioClip data parser
class AudioClip : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "AudioClip"; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override { return ReadString(elem, "ScriptName"); }
    void ReadAllData(DocElem elem, DataUtil::AudioClipData &data);
};

// AudioType data parser
class AudioType : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return ""; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "TypeID"); }
    String ReadScriptName(DocElem elem) override;
    void ReadAllData(DocElem elem, DataUtil::AudioTypeData &data);
};

// Character data parser
class Character : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "Character"; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override { return ReadString(elem, "ScriptName"); }
    void ReadAllData(DocElem elem, DataUtil::CharacterData &data);
};

// Cursor data parser
class Cursor : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return ""; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override;
    void ReadAllData(DocElem elem, DataUtil::CursorData &data);
};

// Dialog data parser
class Dialog : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "Dialog"; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override { return ReadString(elem, "ScriptName"); }
};

// Font data parser
class Font : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return ""; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override;
    void ReadAllData(DocElem elem, DataUtil::FontData &data);
};

// GUI Control data parser
class GUIControl : public EntityParser
{
public:
    String ReadType(DocElem elem) override;
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override { return ReadString(elem, "ScriptName"); }
    void ReadAllData(DocElem elem, DataUtil::GUIControlData &data);
    void ReadButtonData(DocElem elem, DataUtil::GUIButtonData &data);
    void ReadLabelData(DocElem elem, DataUtil::GUILabelData &data);
    void ReadSliderData(DocElem elem, DataUtil::GUISliderData &data);
    void ReadInventoryData(DocElem elem, DataUtil::GUIInventoryData &data);
    void ReadTextBoxData(DocElem elem, DataUtil::GUITextBoxData &data);
    void ReadListBoxData(DocElem elem, DataUtil::GUIListBoxData &data);
};

// GUI data parser
class GUIMain : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "GUI"; }
    int ReadID(DocElem elem) override;
    String ReadScriptName(DocElem elem) override;
    void ReadAllData(DocElem elem, DataUtil::GUIData &gui_data);

private:
    DocElem GetNormalGUI(DocElem elem);
    DocElem GetTextWindow(DocElem elem);
};

// Inventory Item data parser
class InventoryItem : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "InventoryItem"; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override { return ReadString(elem, "ScriptName"); }
    void ReadAllData(DocElem elem, DataUtil::InventoryItemData &data);
};

// View data parser
class View : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return ""; }
    int ReadID(DocElem elem) override { return ReadInt(elem, "ID", -1); }
    String ReadScriptName(DocElem elem) override { return ReadString(elem, "ScriptName"); }
    void ReadAllData(DocElem elem, DataUtil::ViewData &data);
};


// Audio Clip list parser
class AudioClips : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "AudioClipFolder", "AudioClips", "AudioClip");
    }
};

// Audio Type list parser
class AudioTypes : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, nullptr, "AudioClipTypes", "AudioClipType");
    }
};

// Character list parser
class Characters : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "CharacterFolder", "Characters", "Character");
    }
};

// Cursor list parser
class Cursors : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, nullptr, "Cursors", "MouseCursor");
    }
};

// Dialog list parser
class Dialogs : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "DialogFolder", "Dialogs", "Dialog");
    }
};

// Font list parser
class Fonts : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, nullptr, "Fonts", "Font");
    }
};

// GUI list parser
class GUIs : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "GUIFolder", "GUIs", "GUIMain");
    }
};

// GUI Control list parser
class GUIControls : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, nullptr, "Controls", nullptr);
    }
};

// Inventory Item list parser
class Inventory : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "InventoryItemFolder", "InventoryItems", "InventoryItem");
    }
};

// View list parser
class Views : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "ViewFolder", "Views", "View");
    }
};

class GlobalVariable : public EntityParser
{
public:
    String ReadType(DocElem elem) override;
    int ReadID(DocElem elem) override { return -1; }
    String ReadScriptName(DocElem elem) override;

    String ReadDefaultValue(DocElem elem);
    DataUtil::VariableArrayType ReadArrayType(DocElem elem);
    int ReadArraySize(DocElem elem);
};

class GlobalVariables : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override;
};

class CustomPropertySchemaItem : public ValueParser
{
public:
    void ReadAllData(DocElem elem, DataUtil::CustomPropertySchemaItem &data);
};

class CustomPropertySchema : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override;
};

class Game : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "Game"; }
    int ReadID(DocElem elem) override { return -1; }
    String ReadScriptName(DocElem elem) override { return ""; }

    DocElem GetSettings(DocElem elem);
    DocElem GetDefaultSetup(DocElem elem);
};

class GameSettings : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "GameSettings"; }
    int ReadID(DocElem elem) override { return -1; }
    String ReadScriptName(DocElem elem) override { return ""; }
    void ReadAllData(DocElem elem, DataUtil::GameSettings &s);
};

class RuntimeSetup : public EntityParser
{
public:
    String ReadType(DocElem elem) override { return "RuntimeSetup"; }
    int ReadID(DocElem elem) override { return -1; }
    String ReadScriptName(DocElem elem) override { return ""; }
    void ReadAllData(DocElem elem, DataUtil::RuntimeSetup &setup);
};

// Parses a description of an individual script file (header or body)
class ScriptElem : public ValueParser
{
public:
    String ReadFilename(DocElem elem);
};

// Parses a description of a script module with header
class ScriptWithHeader : public ValueParser
{
public:
    DocElem GetHeader(DocElem elem);
    DocElem GetBody(DocElem elem);
};

// Parses a list of script modules
class ScriptModules : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "Scripts", "ScriptFolder", "ScriptAndHeaders", "ScriptAndHeader");
    }
};

// Parses a description of a game plugin
class Plugin : public ValueParser
{
public:
    String ReadFileName(DocElem elem);
    String ReadData(DocElem elem);
};

// Parses a list of game plugins
class Plugins : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, nullptr, "Plugins", "Plugin");
    }
};

// Parses a description of a room
class Room : public ValueParser
{
public:
    int ReadNumber(DocElem elem);
    String ReadDescription(DocElem elem);
};

// Parses a list of rooms
class Rooms : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, "Rooms", "UnloadedRoomFolder", "UnloadedRooms", "UnloadedRoom");
    }
};

// Parses a description of a translation
class Translation : public ValueParser
{
public:
    String ReadName(DocElem elem);
};

// Parses a list of translations
class Translations : public EntityListParser
{
public:
    void GetAll(DocElem root, std::vector<DocElem> &elems) override
    {
        GetAllElems(root, elems, nullptr, "Translations", "Translation");
    }
};


//
// Drift guard
//

// The XML elements that the tables of this reader know, for one class of AGS.Types
struct KnownElements
{
    const char *ClassName;
    std::vector<const char *> Elements;
};
// Lists the tables by the name of the AGS.Types class that the editor serializes them from.
// Tools/data/agf_elements.txt lists what the editor writes; a test checks that every element
// there is in a table here (7.1g). A table row without a reader means that the tools do not
// need the element to build a game.
const std::vector<KnownElements> &GetKnownElements();

//
// Helper functions
//

// Convert serialized (string) enum names to their internal values (ints); exposed for the tests
DataUtil::SkipSpeechStyle ReadSkipSpeech(const String &value);
DataUtil::LipSyncType ReadLipSyncType(const String &value);

void ReadEntityRef(DataUtil::EntityRef &ent, EntityParser &parser, DocElem elem);
void ReadAllEntityRefs(std::vector<DataUtil::EntityRef> &ents, EntityListParser &list_parser, EntityParser &parser,
                       DocElem root);
void ReadGlobalVariables(std::vector<DataUtil::Variable> &vars, DocElem root);
void ReadCustomPropertySchema(std::vector<DataUtil::CustomPropertySchemaItem> &schema, DocElem root);
void ReadGameSettings(DataUtil::GameSettings &opt, DocElem root);
// Reads only the entity references, not the entities' data
void ReadGameRef(DataUtil::GameRef &game, AGFReader &reader);
void ReadGameData(DataUtil::GameData &game, AGFReader &reader);
void ReadRuntimeSetup(DataUtil::RuntimeSetup &setup, DocElem root);
void ReadAudioClips(std::vector<DataUtil::AudioClipData> &clips, DocElem root);
void ReadCustomDataDirectories(std::vector<String> &dirs, DocElem root);
// Reads the IDs of the fonts; ReadFontFileList reads their files
void ReadFontList(std::vector<int> &font_list, DocElem root);
// Reads the names of the font files, which AGS 4 projects keep in the Fonts folder
void ReadFontFileList(std::vector<String> &font_files, DocElem root);
void ReadPluginList(std::vector<String> &plugin_list, DocElem root);
// Reads the room numbers and descriptions, in the order of the numbers
void ReadRoomList(std::vector<std::pair<int, String>> &room_list, DocElem root);
// The order of the modules determines their dependencies
void ReadScriptList(std::vector<String> &script_list, DocElem root);
// The order of the headers determines their dependencies
void ReadScriptHeaderList(std::vector<String> &header_list, DocElem root);
void ReadGamePalette(std::vector<DataUtil::PaletteEntryData> &pal_data, DocElem root);
void ReadSpriteList(std::vector<DataUtil::SpriteData> &sprites, DocElem root);
void ReadTranslationList(std::vector<String> &translation_list, DocElem root);

} // namespace AGF
} // namespace AGS
