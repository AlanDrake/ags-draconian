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
#include "data/room_build.h"

#include <algorithm>

#include "data/agfreader.h"
#include "data/sprite_utils.h"
#include "data/xml_fields.h"
#include "game/common_defines.h"
#include "gfx/image_file.h"
#include "util/file.h"
#include "util/path.h"

using namespace AGS::Common;
using namespace AGS::AGF;

namespace AGS
{
namespace DataUtil
{

//-----------------------------------------------------------------------------
// Game settings
//-----------------------------------------------------------------------------

// The parts of MouseCursor that make the interaction schema
struct CursorEventXml
{
    int ID = 0;
    bool CreateEvent = false;
    String EventUID;
};

static const XmlField<CursorEventXml> kCursorEventFields[] = {
    {"CreateEvent", Read<&CursorEventXml::CreateEvent>},
    {"EventUID", Read<&CursorEventXml::EventUID>},
    {"ID", Read<&CursorEventXml::ID>},
};

HError ReadRoomBuildGame(AGFReader &reader, RoomBuildGame &game)
{
    game = {};
    GameSettings opts;
    ReadGameSettings(opts, reader.GetGameRoot());
    game.UniqueID = opts.UniqueID;
    game.DefaultRoomMaskResolution = opts.DefaultRoomMaskResolution;
    game.ColorDepth = static_cast<int>(opts.ColorDepth) * 8;
    ReadGamePalette(game.Palette, reader.GetGameRoot());
    ReadCustomPropertySchema(game.PropertySchema, reader.GetGameRoot());

    // Tasks.SyncCursorsWithInteractionSchema
    Cursors cursors;
    std::vector<DocElem> cursor_elems;
    cursors.GetAll(reader.GetGameRoot(), cursor_elems);
    for (const auto *elem : cursor_elems)
    {
        CursorEventXml cursor;
        HError err = ReadFields(elem, cursor, kCursorEventFields, UnknownElements::Skip);
        if (!err)
            return err;
        if (cursor.CreateEvent)
            game.InteractionEvents.emplace_back(cursor.ID, cursor.EventUID);
    }
    return HError::None();
}

// Appends a value to the key: a string with its length first, so no two lists of values make the
// same text
static void AppendKey(String &key, const String &value)
{
    key.AppendFmt("%zu:%s;", value.GetLength(), value.GetCStr());
}

static void AppendKey(String &key, int value)
{
    key.AppendFmt("%d;", value);
}

String MakeRoomBuildGameKey(const RoomBuildGame &game)
{
    // Structured bindings name every member: a member added to these structs fails to compile
    // here until it is written into the key, or a room build that depends on it would be kept
    const auto &[unique_id, mask_resolution, color_depth, palette, events, schema] = game;
    String key;
    AppendKey(key, unique_id);
    AppendKey(key, mask_resolution);
    AppendKey(key, color_depth);
    AppendKey(key, static_cast<int>(palette.size()));
    for (const auto &entry : palette)
    {
        const auto &[color_type, red, green, blue] = entry;
        AppendKey(key, static_cast<int>(color_type));
        AppendKey(key, red);
        AppendKey(key, green);
        AppendKey(key, blue);
    }
    AppendKey(key, static_cast<int>(events.size()));
    for (const auto &evt : events)
    {
        AppendKey(key, evt.first);
        AppendKey(key, evt.second);
    }
    AppendKey(key, static_cast<int>(schema.size()));
    for (const auto &item : schema)
    {
        const auto &[name, description, default_value, type, for_characters, for_hotspots, for_objects, for_inventory,
                     for_rooms, translated] = item;
        AppendKey(key, name);
        AppendKey(key, description);
        AppendKey(key, default_value);
        AppendKey(key, static_cast<int>(type));
        AppendKey(key, (for_characters ? 1 : 0) | (for_hotspots ? 2 : 0) | (for_objects ? 4 : 0) |
                           (for_inventory ? 8 : 0) | (for_rooms ? 16 : 0) | (translated ? 32 : 0));
    }
    return key;
}

//-----------------------------------------------------------------------------
// Script names
//-----------------------------------------------------------------------------

RoomScriptNames GetRoomScriptNames(const RoomXml &room)
{
    RoomScriptNames names;
    for (const auto &obj : room.Objects)
        if (!obj.ScriptName.IsEmpty())
            names.ObjectNames.push_back(obj.ScriptName);
    for (const auto &hotspot : room.Hotspots)
        if (!hotspot.ScriptName.IsEmpty())
            names.HotspotNames.push_back(hotspot.ScriptName);
    for (const auto &region : room.Regions)
        if (!region.ScriptName.IsEmpty())
            names.RegionNames.push_back(region.ScriptName);
    for (const auto &area : room.WalkableAreas)
        if (!area.ScriptName.IsEmpty())
            names.WalkableAreaNames.push_back(area.ScriptName);
    for (const auto &area : room.WalkBehinds)
        if (!area.ScriptName.IsEmpty())
            names.WalkBehindNames.push_back(area.ScriptName);
    return names;
}

//-----------------------------------------------------------------------------
// Room data
//-----------------------------------------------------------------------------

// Keeps only properties that the game's schema defines, with the schema's spelling of the name
// (CustomProperties.SyncWithSchema)
static void SyncWithSchema(std::vector<CustomPropertyValue> &props, const std::vector<CustomPropertySchemaItem> &schema)
{
    std::vector<CustomPropertyValue> synced;
    for (const auto &p : props)
    {
        auto def = std::find_if(schema.begin(), schema.end(), [&p](const CustomPropertySchemaItem &item)
                                { return item.Name.CompareNoCase(p.Name) == 0; });
        if (def != schema.end())
            synced.push_back({def->Name, p.Value});
    }
    props = std::move(synced);
}

// AGS.Native CompileCustomProperties
static void CompileProperties(const std::vector<CustomPropertyValue> &props, StringIMap &dst)
{
    dst.clear();
    for (const auto &p : props)
        dst[p.Name] = TextProperty(p.Value);
}

// Writes the cursor interaction functions as a table indexed by cursor ID, keeping empty slots
// (AGS.Native convert_interaction_scripts_to_native)
static void ConvertInteractions(const InteractionsXml &inter, const RoomBuildGame &game, ScriptEventHandlers &dst)
{
    dst.SetScriptModule(inter.ScriptModule);
    // Functions of older formats are indexed by cursor ID; find them their event UID
    // (Interactions.ResolveIndexedFunctions)
    std::map<String, String> by_uid = inter.ByUID;
    for (const auto &fn : inter.ByIndex)
    {
        for (const auto &evt : game.InteractionEvents)
        {
            if (evt.first == fn.first)
            {
                by_uid.emplace(evt.second, fn.second);
                break;
            }
        }
    }
    if (by_uid.empty())
        return; // no assigned functions, nothing to write

    const auto &events = game.InteractionEvents;
    std::vector<ScriptEventHandler> handlers;
    for (int index = 0, evt = 0; static_cast<size_t>(evt) < events.size(); ++index)
    {
        if (events[evt].first < index)
        {
            ++evt; // out of order; the editor's cursors are always sorted by ID
            --index;
        }
        else if (events[evt].first == index)
        {
            auto fn = by_uid.find(events[evt].second);
            handlers.push_back(fn != by_uid.end() ? ScriptEventHandler(fn->second) : ScriptEventHandler());
            ++evt;
        }
        else
        {
            handlers.push_back(ScriptEventHandler()); // empty slot
        }
    }
    dst.SetHandlers(std::move(handlers));
}

// The fixups of RoomsComponent: SyncRoomWithGame when loading, PerformPreSaveChecks when saving
static void FixupRoom(RoomXml &room, const RoomBuildGame &game)
{
    SyncWithSchema(room.Properties, game.PropertySchema);
    for (auto &hotspot : room.Hotspots)
        SyncWithSchema(hotspot.Properties, game.PropertySchema);
    for (auto &obj : room.Objects)
        SyncWithSchema(obj.Properties, game.PropertySchema);
    for (auto &region : room.Regions)
        SyncWithSchema(region.Properties, game.PropertySchema);

    for (auto &area : room.WalkableAreas)
    {
        if (area.UseContinuousScaling && area.MaxScalingLevel < area.MinScalingLevel)
            std::swap(area.MaxScalingLevel, area.MinScalingLevel);
    }

    // A room taken from another game gets the game's default mask resolution; LoadRoomImages
    // scales its masks to it
    if (room.GameID != game.UniqueID)
    {
        room.GameID = game.UniqueID;
        room.MaskResolution = game.DefaultRoomMaskResolution;
    }
}

HError ConvertRoomXml(RoomXml room, const RoomBuildGame &game, RoomDef &data)
{
    FixupRoom(room, game);

    // AGS.Native convert_room_to_native
    data = RoomDef();
    data.Name = TextProperty(room.Description);
    data.ScriptName = ""; // reserved
    data.MaskResolution = room.MaskResolution;
    data.GameID = room.GameID;
    data.Edges.Bottom = room.BottomEdgeY;
    data.Edges.Left = room.LeftEdgeX;
    data.Edges.Right = room.RightEdgeX;
    data.Edges.Top = room.TopEdgeY;
    data.BackgroundBPP = (room.ColorDepth + 7) / 8;
    data.Width = room.Width;
    data.Height = room.Height;
    data.BgAnimDelay = room.BackgroundAnimationDelay;
    data.Options.Flags = 0;
    data.Options.ShowPlayerCharacter = room.ShowPlayerCharacter;
    data.Options.PlayerView = room.PlayerCharacterView;
    if (!room.BackgroundAnimationEnabled)
        data.Options.Flags |= kRoomFlag_BkgFrameLocked;
    data.Options.FaceDirectionRatio = room.FaceDirectionRatio;

    data.Objects.resize(room.Objects.size());
    for (size_t i = 0; i < room.Objects.size(); ++i)
    {
        const auto &obj = room.Objects[i];
        auto &dst = data.Objects[i];
        dst.ID = static_cast<int>(i);
        dst.ScriptName = obj.ScriptName;
        dst.Sprite = obj.Image;
        dst.Opacity = obj.Opacity;
        dst.BlendMode = obj.BlendMode;
        dst.X = obj.StartX;
        dst.Y = obj.StartY;
        dst.Baseline = obj.Baseline;
        dst.Name = TextProperty(obj.DisplayName);
        dst.Flags = (OBJF_ENABLED * obj.Enabled) | (OBJF_VISIBLE * obj.Visible) |
                    (OBJF_USEROOMSCALING * obj.UseRoomAreaScaling) | (OBJF_USEREGIONTINTS * obj.UseRoomAreaLighting) |
                    (OBJF_NOINTERACT * (!obj.Clickable)) | (OBJF_SOLID * obj.Solid);
        dst.BlockingRect = RectWH(obj.BlockingRectangle.X, obj.BlockingRectangle.Y, obj.BlockingRectangle.Width,
                                  obj.BlockingRectangle.Height);
        dst.GraphicAnchor = obj.GraphicAnchor;
        dst.GraphicOffset = obj.GraphicOffset;
        CompileProperties(obj.Properties, dst.Properties);
        ConvertInteractions(obj.Interactions, game, dst.Interactions);
        dst.GetEvents().SetHandlers(StringMap{{"OnAnyClick", obj.OnAnyClick}, {"OnFrameEvent", obj.OnFrameEvent}});
    }

    data.HotspotCount = static_cast<uint32_t>(std::min<size_t>(room.Hotspots.size(), MAX_ROOM_HOTSPOTS));
    for (uint32_t i = 0; i < data.HotspotCount; ++i)
    {
        const auto &hotspot = room.Hotspots[i];
        auto &dst = data.Hotspots[i];
        dst.ID = static_cast<int>(i);
        dst.Name = TextProperty(hotspot.DisplayName);
        dst.ScriptName = hotspot.ScriptName;
        dst.WalkTo = hotspot.WalkToPoint;
        CompileProperties(hotspot.Properties, dst.Properties);
        ConvertInteractions(hotspot.Interactions, game, dst.Interactions);
        dst.GetEvents().SetHandlers(StringMap{
            {"OnAnyClick", hotspot.OnAnyClick}, {"OnMouseMove", hotspot.OnMouseMove}, {"OnWalkOn", hotspot.OnWalkOn}});
    }

    data.WalkAreaCount = static_cast<uint32_t>(std::min<size_t>(room.WalkableAreas.size(), MAX_WALK_AREAS));
    for (uint32_t i = 0; i < data.WalkAreaCount; ++i)
    {
        const auto &area = room.WalkableAreas[i];
        auto &dst = data.WalkAreas[i];
        dst.ID = static_cast<int>(i);
        dst.ScriptName = area.ScriptName;
        dst.PlayerView = area.AreaSpecificView;
        dst.FaceDirectionRatio = area.FaceDirectionRatio;
        if (area.UseContinuousScaling)
        {
            dst.ScalingFar = area.MinScalingLevel - 100;
            dst.ScalingNear = area.MaxScalingLevel - 100;
        }
        else
        {
            dst.ScalingFar = area.ScalingLevel - 100;
            dst.ScalingNear = NOT_VECTOR_SCALED;
        }
        CompileProperties(area.Properties, dst.Properties);
    }

    data.WalkBehindCount = static_cast<uint32_t>(std::min<size_t>(room.WalkBehinds.size(), MAX_WALK_BEHINDS));
    for (uint32_t i = 0; i < data.WalkBehindCount; ++i)
    {
        data.WalkBehinds[i].ID = static_cast<int>(i);
        data.WalkBehinds[i].ScriptName = room.WalkBehinds[i].ScriptName;
        data.WalkBehinds[i].Baseline = room.WalkBehinds[i].Baseline;
    }

    data.RegionCount = static_cast<uint32_t>(std::min<size_t>(room.Regions.size(), MAX_ROOM_REGIONS));
    for (uint32_t i = 0; i < data.RegionCount; ++i)
    {
        const auto &region = room.Regions[i];
        auto &dst = data.Regions[i];
        dst.ID = static_cast<int>(i);
        dst.ScriptName = region.ScriptName;
        if (region.UseColourTint)
        {
            dst.Tint =
                region.RedTint | (region.GreenTint << 8) | (region.BlueTint << 16) | (region.TintSaturation << 24);
            dst.Light = region.TintLuminance;
        }
        else
        {
            dst.Tint = 0;
            dst.Light = region.LightLevel;
        }
        CompileProperties(region.Properties, dst.Properties);
        dst.GetEvents().SetHandlers(StringMap{
            {"OnStanding", region.OnStanding}, {"OnWalksOff", region.OnWalksOff}, {"OnWalksOnto", region.OnWalksOnto}});
    }

    CompileProperties(room.Properties, data.Properties);
    data.GetEvents().SetHandlers(StringMap{
        {"OnAfterFadeIn", room.OnAfterFadeIn},
        {"OnFirstTimeEnter", room.OnFirstTimeEnter},
        {"OnLeave", room.OnLeave},
        {"OnLeaveBottom", room.OnLeaveBottom},
        {"OnLeaveLeft", room.OnLeaveLeft},
        {"OnLeaveRight", room.OnLeaveRight},
        {"OnLeaveTop", room.OnLeaveTop},
        {"OnLoad", room.OnLoad},
        {"OnRepExec", room.OnRepExec},
        {"OnUnload", room.OnUnload},
    });

    // Encoding hint: the room's text is UTF-8
    data.StringOptions["textencoding"] = "65001";
    return HError::None();
}

//-----------------------------------------------------------------------------
// Images
//-----------------------------------------------------------------------------

static HError LoadImageFile(const String &filename, PixelBuffer &image, Palette &pal)
{
    if (!File::IsFile(filename))
        return new Error(String::FromFormat("File not found: %s", filename.GetCStr()));
    image = ImageFile::LoadImage(filename, nullptr, pal.data());
    if (!image)
        return new Error(String::FromFormat("Failed to read image %s", filename.GetCStr()));
    return HError::None();
}

// Scales an 8-bit mask to the given size, taking the nearest pixel
static PixelBuffer ScaleMask(const PixelBuffer &mask, int width, int height)
{
    PixelBuffer scaled(width, height, kPxFmt_Indexed8);
    for (int y = 0; y < height; ++y)
    {
        const uint8_t *src = mask.GetLine(y * mask.GetHeight() / height);
        uint8_t *dst = scaled.GetLine(y);
        for (int x = 0; x < width; ++x)
            dst[x] = src[x * mask.GetWidth() / width];
    }
    return scaled;
}

// Loads an area mask: an 8-bit image whose pixel values are area numbers. Values that no area
// has are cleared to 0, as the editor does (RoomsComponent.ValidateMask). A mask of another size
// than the given one is scaled to it.
static HError LoadMask(const String &room_dir, const char *name, int max_areas, int width, int height,
                       PixelBuffer &mask, std::vector<String> &warnings)
{
    const String filename = Path::ConcatPaths(room_dir, String::FromFormat("%s.png", name));
    Palette pal;
    HError err = LoadImageFile(filename, mask, pal);
    if (!err)
        return err;
    if (mask.GetFormat() != kPxFmt_Indexed8)
        return new Error(String::FromFormat("%s must be an 8-bit image (indexed palette)", filename.GetCStr()));

    bool invalid = false;
    for (int y = 0; y < mask.GetHeight(); ++y)
    {
        uint8_t *line = mask.GetLine(y);
        for (int x = 0; x < mask.GetWidth(); ++x)
        {
            if (line[x] >= max_areas)
            {
                line[x] = 0;
                invalid = true;
            }
        }
    }
    if (invalid)
        warnings.push_back(String::FromFormat("%s uses colors beyond the first %d palette entries; those pixels "
                                              "were cleared to no area",
                                              filename.GetCStr(), max_areas));
    if (mask.GetWidth() != width || mask.GetHeight() != height)
    {
        warnings.push_back(String::FromFormat("%s is %dx%d; scaled to %dx%d, the size the room's mask resolution needs",
                                              filename.GetCStr(), mask.GetWidth(), mask.GetHeight(), width, height));
        mask = ScaleMask(mask, width, height);
    }
    return HError::None();
}

// The number of colors in a PNG file's palette; 0 if it has none or is not a PNG file
static size_t ReadPngPaletteLength(const String &filename)
{
    static const uint8_t png_signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    auto in = File::OpenFileRead(filename);
    uint8_t signature[8];
    if (!in || in->Read(signature, sizeof(signature)) != sizeof(signature) ||
        !std::equal(std::begin(signature), std::end(signature), std::begin(png_signature)))
    {
        return 0;
    }
    // Chunks: length, type, data, CRC; the palette comes before the image data
    for (;;)
    {
        const uint32_t length = static_cast<uint32_t>(in->ReadInt32BE());
        char type[4];
        if (in->Read(type, sizeof(type)) != sizeof(type))
        {
            return 0;
        }
        if (std::equal(std::begin(type), std::end(type), "PLTE"))
        {
            return std::min<size_t>(length / 3, PAL_SIZE);
        }
        // The image data, or the end: no palette, or a file cut short
        if (std::equal(std::begin(type), std::end(type), "IDAT") ||
            std::equal(std::begin(type), std::end(type), "IEND") ||
            in->Seek(static_cast<soff_t>(length) + 4, kSeekCurrent) < 0)
        {
            return 0;
        }
    }
}

// Gives the background of an 8-bit room the game-wide colors of the game palette, as the editor
// does when it loads one (RoomsComponent.LoadBackground, PaletteUtilities.RemapBackground with the
// exact palette); the other slots keep the image's colors. Only the slots the image's palette has
// are set: the ones past it stay black.
static void SetGamewideColors(Palette &pal, size_t pal_length, const std::vector<PaletteEntryData> &game_pal)
{
    const size_t count = std::min({pal_length, game_pal.size(), pal.size()});
    for (size_t i = 0; i < count; ++i)
    {
        if (game_pal[i].ColorType == kPaletteColorType_Gamewide)
        {
            pal[i].r = static_cast<uint8_t>(game_pal[i].Red);
            pal[i].g = static_cast<uint8_t>(game_pal[i].Green);
            pal[i].b = static_cast<uint8_t>(game_pal[i].Blue);
            pal[i].a = 255;
        }
    }
}

HError LoadRoomImages(const String &room_dir, const RoomXml &room, const RoomBuildGame &game, RoomDef &data,
                      std::vector<String> &warnings)
{
    // Backgrounds: the editor uses the ones it finds (RoomsComponent.LoadImageCache)
    std::vector<RoomBgFrame> backgrounds;
    for (int i = 0; i < room.BackgroundCount; ++i)
    {
        const String filename = Path::ConcatPaths(room_dir, String::FromFormat("background%d.png", i));
        if (i > 0 && !File::IsFile(filename))
            continue;
        PixelBuffer image;
        Palette pal, converted_pal;
        HError err = LoadImageFile(filename, image, pal);
        if (!err)
            return err;
        if (room.ColorDepth == 8 && PixelFormatIndexed(image.GetFormat()))
        {
            SetGamewideColors(pal, ReadPngPaletteLength(filename), game.Palette);
        }
        RoomBgFrame frame;
        err = ConvertRoomBackgroundForGame(image, &pal, frame.GraphicBuf, converted_pal, game.ColorDepth);
        if (!err)
            return new Error(err, String::FromFormat("Failed to convert %s", filename.GetCStr()));
        // An 8-bit background keeps its palette (AGS.Native SetNativeRoomBackground)
        if (frame.GraphicBuf.GetColorDepth() == 8)
        {
            std::copy(converted_pal.begin(), converted_pal.end(), std::begin(frame.Palette));
        }
        backgrounds.push_back(std::move(frame));
    }
    if (backgrounds.empty())
        return new Error(
            String::FromFormat("File not found: %s", Path::ConcatPaths(room_dir, "background0.png").GetCStr()));

    data.BgFrameCount = static_cast<uint32_t>(backgrounds.size());
    data.BgFrames = std::move(backgrounds);
    // the room's color depth and palette are the first background's
    data.BackgroundBPP = data.BgFrames[0].GraphicBuf.GetBytesPerPixel();
    std::copy(std::begin(data.BgFrames[0].Palette), std::end(data.BgFrames[0].Palette), std::begin(data.Palette));

    // Masks (RoomAreaMaskType names, lowercase): walk-behinds have the room's size, the others
    // are smaller by the mask resolution (Room.GetMaskScale)
    const int width = data.BgFrames[0].GraphicBuf.GetWidth();
    const int height = data.BgFrames[0].GraphicBuf.GetHeight();
    const int mask_res = std::max(data.MaskResolution, 1);
    HError err = LoadMask(room_dir, "hotspots", MAX_ROOM_HOTSPOTS, width / mask_res, height / mask_res,
                          data.HotspotMaskBuf, warnings);
    if (err)
        err = LoadMask(room_dir, "walkbehinds", MAX_WALK_BEHINDS, width, height, data.WalkBehindMaskBuf, warnings);
    if (err)
        err = LoadMask(room_dir, "walkableareas", MAX_WALK_AREAS, width / mask_res, height / mask_res,
                       data.WalkAreaMaskBuf, warnings);
    if (err)
        err = LoadMask(room_dir, "regions", MAX_ROOM_REGIONS, width / mask_res, height / mask_res, data.RegionMaskBuf,
                       warnings);
    return err;
}

void FinishRoomData(RoomDef &data)
{
    // AGS.Native calculate_walkable_areas
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        data.WalkAreas[i].Top = data.Height;
        data.WalkAreas[i].Bottom = 0;
    }
    const PixelBuffer &mask = data.WalkAreaMaskBuf;
    for (int x = 0; x < mask.GetWidth(); ++x)
    {
        for (int y = 0; y < mask.GetHeight(); ++y)
        {
            const int area = mask.GetLine(y)[x];
            if (area >= MAX_WALK_AREAS)
                continue;
            data.WalkAreas[area].Top = std::min(data.WalkAreas[area].Top, y);
            data.WalkAreas[area].Bottom = std::max(data.WalkAreas[area].Bottom, y);
        }
    }
}

} // namespace DataUtil
} // namespace AGS
