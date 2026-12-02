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
#include "data/tra_file.h"

#include <cstring>

#include "data/data_ext.h"
#include "data/data_helpers.h"
#include "debug/out.h"
#include "game/game_version.h"
#include "util/string_compat.h"
#include "util/string_utils.h"

namespace AGS
{
namespace Common
{

const char *TRASignature = "AGSTranslation";


String GetTraFileErrorText(TraFileErrorType err)
{
    switch (err)
    {
    case kTraFileErr_NoError: return "No error.";
    case kTraFileErr_SignatureFailed: return "Not an AGS translation file or an unsupported format.";
    case kTraFileErr_FormatNotSupported: return "Format version not supported.";
    case kTraFileErr_GameIDMismatch: return "Game ID does not match, translation is meant for a different game.";
    case kTraFileErr_UnexpectedEOF: return "Unexpected end of file.";
    case kTraFileErr_UnknownBlockType: return "Unknown block type.";
    case kTraFileErr_BlockDataOverlapping: return "Block data overlapping.";
    default: return "Unknown error.";
    }
}

String GetTraBlockName(TraFileBlock id)
{
    switch (id)
    {
    case kTraFblk_Dict: return "Dictionary";
    case kTraFblk_GameID: return "GameID";
    case kTraFblk_TextOpts: return "TextOpts";
    default: return "unknown";
    }
}

HError OpenTraFile(Stream *in)
{
    // Test the file signature
    char signature_buf[16] = {0};
    in->Read(signature_buf, 15);
    if (ags_stricmp(TRASignature, signature_buf) != 0)
        return new TraFileError(kTraFileErr_SignatureFailed);
    return HError::None();
}

static HError ReadFontOverrides(Translation &tra, Stream *in)
{
    const uint32_t override_count = static_cast<uint32_t>(in->ReadInt32());
    // The following font data corresponds to particular game data version;
    // this value may be used to know how many font info extensions to read
    [[maybe_unused]] const GameDataVersion data_ver = static_cast<GameDataVersion>(in->ReadInt32());

    for (uint32_t i = 0; i < override_count; ++i)
    {
        FontDef font_def;
        const int override_index = in->ReadInt32();
        // ID >= 0 means a replacement is based on another game font
        // ID < 0 means a replacement is based on a font file
        font_def.ID = in->ReadInt32();
        FontFieldFlags fields = static_cast<FontFieldFlags>(in->ReadInt32());
        in->ReadInt32(); // reserved

        // This corresponds to the standard font info format in game data
        uint32_t flags = in->ReadInt32();
        font_def.Size = in->ReadInt32();
        font_def.Outline = in->ReadInt32();
        font_def.OffsetY = in->ReadInt32();
        font_def.LineSpacing = std::max(0, in->ReadInt32());
        font_def.SetFlags(flags);
        // This corresponds to the "v360_fonts" extension in game data
        font_def.AutoOutlineThickness = in->ReadInt32();
        font_def.AutoOutlineStyle = static_cast<enum FontDef::AutoOutlineStyle>(in->ReadInt32());
        font_def.CharacterSpacing = in->ReadInt32();
        font_def.CustomHeight = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
        // This is matching the 4.* font extension ("v400_fontfiles" ext)
        font_def.AssetFileName = StrUtil::ReadString(in);

        tra.FontOverrides[override_index] = FontOverride(font_def, fields);
    }
    return HError::None();
}

HError ReadTraBlock(Translation &tra, Stream *in, TraFileBlock block, const String &ext_id, soff_t block_len)
{
    switch (block)
    {
    case kTraFblk_Dict:
    {
        std::vector<char> buf;
        // Read lines until we find zero-length key & value
        while (true)
        {
            String src_line = ReadStringDecrypt(in, buf);
            String dst_line = ReadStringDecrypt(in, buf);
            if (src_line.IsEmpty() && dst_line.IsEmpty())
                break;
            // Skip empty keys, skip key repeats
            if (src_line.IsEmpty() || (tra.Dict.find(src_line) != tra.Dict.end()))
                continue;
            tra.Dict.insert(std::make_pair(src_line, dst_line));
        }
    }
        return HError::None();
    case kTraFblk_GameID:
    {
        tra.GameUid = in->ReadInt32();
        tra.GameName = ReadStringDecrypt(in);
    }
        return HError::None();
    case kTraFblk_TextOpts:
        tra.NormalFont = in->ReadInt32();
        tra.SpeechFont = in->ReadInt32();
        tra.RightToLeft = static_cast<TextDirectionMode>(in->ReadInt32());
        // 3.6.3.10 expansion
        if (block_len > (3 * sizeof(int32_t)))
        {
            tra.OptFlags = in->ReadInt32();
        }
        return HError::None();
    case kTraFblk_None:
        // continue reading extensions with string ID
        break;
    default:
        return new TraFileError(kTraFileErr_UnknownBlockType, "Type: %d, known range: %d - %d.", block, kTraFblk_Dict,
                                kTraFblk_TextOpts);
    }

    if (ext_id.CompareNoCase("ext_sopts") == 0)
    {
        StrUtil::ReadStringMap(tra.StrOptions, in);
        tra.GameEncodingHint = tra.StrOptions["gameencoding"];
        tra.EncodingHint = tra.StrOptions["encoding"];
        tra.LanguageHint = tra.StrOptions["language"];
        return HError::None();
    }
    else if (ext_id.CompareNoCase("ext_fonts") == 0)
    {
        return ReadFontOverrides(tra, in);
    }
    else if (ext_id.CompareNoCase("ext_parserdict") == 0)
    {
        tra.ParserDict.ReadFromFile(in);
        return HError::None();
    }
    else if (ext_id.CompareNoCase("ext_parsersrcref") == 0)
    {
        uint32_t word_count = static_cast<uint32_t>(in->ReadInt32());
        for (uint32_t i = 0; i < word_count; ++i)
        {
            uint16_t word_id = static_cast<uint16_t>(in->ReadInt16());
            String word = ReadStringDecrypt(in);
            tra.ParserDictSourceRef[word_id] = word;
        }
        return HError::None();
    }

    return new TraFileError(kTraFileErr_UnknownBlockType, "Type: %s", ext_id.GetCStr());
}


// TRABlockReader reads whole TRA data, block by block
class TRABlockReader : public DataExtReader
{
public:
    TRABlockReader(Translation &tra, std::unique_ptr<Stream> &&in)
        : DataExtReader(std::move(in), kDataExt_NumID32 | kDataExt_File32),
          _tra(tra)
    {
    }

    // Reads only the Game ID block and stops
    HError ReadGameID()
    {
        HError err = FindOne(kTraFblk_GameID);
        if (!err)
            return err;
        return ReadTraBlock(_tra, _in.get(), kTraFblk_GameID, "", _block.Length);
    }

private:
    String GetOldBlockName(int block_id) const override { return GetTraBlockName((TraFileBlock)block_id); }
    soff_t GetOverLeeway(int block_id) const override
    {
        // TRA files made by pre-3.0 editors have a block length miscount by 1 byte
        if (block_id == kTraFblk_GameID)
            return 1;
        return 0;
    }
    HError ReadBlock(Stream *in, int block_id, const String &ext_id, soff_t block_len, bool &read_next) override
    {
        read_next = true;
        return ReadTraBlock(_tra, _in.get(), (TraFileBlock)block_id, ext_id, block_len);
    }

    Translation &_tra;
};


HError TestTraGameID(int game_uid, const String &game_name, std::unique_ptr<Stream> &&in)
{
    HError err = OpenTraFile(in.get());
    if (!err)
        return err;

    Translation tra;
    TRABlockReader reader(tra, std::move(in));
    err = reader.ReadGameID();
    if (!err)
        return err;
    // Test the identifiers, if they are not present then skip the test
    if ((tra.GameUid != 0 && (game_uid != tra.GameUid)) || (!tra.GameName.IsEmpty() && (game_name != tra.GameName)))
        return new TraFileError(kTraFileErr_GameIDMismatch, "The translation is designed for '%s'",
                                tra.GameName.GetCStr());
    return HError::None();
}

HError ReadTraData(Translation &tra, std::unique_ptr<Stream> &&in)
{
    HError err = OpenTraFile(in.get());
    if (!err)
        return err;

    TRABlockReader reader(tra, std::move(in));
    return reader.Read();
}

} // namespace Common
} // namespace AGS
