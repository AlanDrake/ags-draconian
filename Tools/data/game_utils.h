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
#pragma once

#include <map>
#include <memory>
#include <vector>

#include "game/customproperties.h"
#include "game/game_struct_defines.h"
#include "game/mouse_cursor_def.h"
#include "gfx/gfx_def.h"
#include "gfx/sprite_file.h"
#include "gui/guidefines.h"
#include "util/error.h"
#include "util/geometry.h"
#include "util/ini_util.h"
#include "util/string_utils.h"

namespace AGS
{
namespace DataUtil
{

using AGS::Common::String;
using AGS::Common::GuiDisableStyle;
using AGS::Common::PropertyType;
using AGS::Common::SpriteCompression;
using ::DialogOptionNumbering;
using ::RenderAtScreenRes;
using ::ScreenTransitionStyle;

enum GameColorDepth
{
    kGameColorDepth_Undefined = 0,
    kGameColorDepth_Palette = 1,
    kGameColorDepth_HighColor = 2,
    kGameColorDepth_TrueColor = 4
};

enum AndroidBuildFormat
{
    kAndroidBuild_ApkEmbedded = 0,
    kAndroidBuild_AabEmbedded = 1,
    kAndroidBuild_Aab = 2
};

enum FontHeightDefinition
{
    kFontHeight_NominalHeight = 0,
    kFontHeight_PixelHeight = 1,
    kFontHeight_CustomValue = 2
};

enum FontMetricsFixup
{
    kFontMetrics_None = 0,
    kFontMetrics_SetAscenderToHeight = 1
};

enum GUIPopupStyle
{
    kGUIPopupStyle_Normal = 0,
    kGUIPopupStyle_MouseYPos = 1,
    kGUIPopupStyle_PopupModal = 2,
    kGUIPopupStyle_Persistent = 3
};

enum PaletteColorType
{
    kPaletteColorType_Gamewide = 0,
    kPaletteColorType_Locked = 1, // commonly unused
    kPaletteColorType_Background = 2
};

enum SkipSpeechStyle
{
    kSkipSpeech_MouseOrKeyboardOrTimer = 0,
    kSkipSpeech_KeyboardOrTimer = 1,
    kSkipSpeech_TimerOnly = 2,
    kSkipSpeech_MouseOrKeyboard = 3,
    kSkipSpeech_MouseOrTimer = 4,
    kSkipSpeech_KeyboardOnly = 5,
    kSkipSpeech_MouseOnly = 6
};

enum SpeechPortraitSide
{
    kSpeechPortrait_Left = 0,
    kSpeechPortrait_Right = 1,
    kSpeechPortrait_Alternate = 2,
    kSpeechPortrait_BasedOnCharacterPosition = 3
};

enum SpeechStyle
{
    kSpeechStyle_Lucasarts = 0,
    kSpeechStyle_SierraTransparent = 1,
    kSpeechStyle_SierraWithBackground = 2,
    kSpeechStyle_WholeScreen = 3
};

enum InventoryHotspotMarkerStyle
{
    kInventoryHotspot_None = 0,
    kInventoryHotspot_Crosshair = 1,
    kInventoryHotspot_Sprite = 2
};

// EntityRef is a parent struct for a game object data;
// contains common fields such as a numeric ID (aka index) and script name.
struct EntityRef
{
    String TypeName; // name of type, for the reference when necessary
    int ID = -1;
    String ScriptName;
};

typedef EntityRef CharacterRef;

// A room of the project's list (Game.agf, Rooms)
struct RoomRef
{
    int Number = -1;
    String Description;
    // The room, or a room folder that holds it, is marked Debug only: a release build leaves it out
    bool DebugOnly = false;
};

struct CustomPropertyValue
{
    String Name;
    String Value;
};

enum FontOutlineStyle
{
    kFontOutline_None = 0,
    kFontOutline_Automatic = 1,
    kFontOutline_UseOutlineFont = 2
};

enum FontAutoOutlineStyle
{
    kFontAutoOutline_Squared = 0,
    kFontAutoOutline_Rounded = 1
};

enum SpriteImportResolution
{
    kSpriteImport_Real = -1,
    kSpriteImport_LowRes = 0,
    kSpriteImport_HighRes = 1
};

enum SpriteImportTransparency
{
    // Pixels of palette index 0 will be transparent (256-color games only)
    kSpriteImport_PaletteIndex0 = 0,
    // The top-left pixel will be the transparent color for this sprite
    kSpriteImport_TopLeft,
    // The bottom-left pixel will be the transparent color for this sprite
    kSpriteImport_BottomLeft,
    // The top-right pixel will be the transparent color for this sprite
    kSpriteImport_TopRight,
    // The bottom-right pixel will be the transparent color for this sprite
    kSpriteImport_BottomRight,
    // AGS will leave the sprite's pixels as they are. Any pixels that match the AGS Transparent Color will be invisible.
    kSpriteImport_LeaveAsIs,
    // AGS will remove all transparent pixels by changing them to a very similar non-transparent color
    kSpriteImport_NoTransparency,
    // Pixels of chosen palette index will be transparent (256-color games only)
    kSpriteImport_PaletteIndex
};

enum AudioFileBundlingType
{
    kAudioBundling_InMainData = 1,
    kAudioBundling_InSeparateVOX = 2
};

enum AudioClipFileType
{
    kAudioFile_Undefined = 0,
    kAudioFile_OGG = 1,
    kAudioFile_MP3 = 2,
    kAudioFile_WAV = 3,
    kAudioFile_VOC = 4,
    kAudioFile_MIDI = 5,
    kAudioFile_MOD = 6,
    kAudioFile_FLAC = 7
};

enum CrossfadeSpeed
{
    kCrossfade_No = 0,
    kCrossfade_Slow = 1,
    kCrossfade_Slowish = 2,
    kCrossfade_Medium = 3,
    kCrossfade_Fast = 4
};

enum ButtonColorStyle
{
    kButtonColor_Default = 0,
    kButtonColor_Dynamic = 1,
    kButtonColor_DynamicFlat = 2
};

enum CharacterTurnOrderPriority
{
    kTurnOrder_Clockwise = 0,
    kTurnOrder_CounterClockwise = 1,
    kTurnOrder_Random = 2,
    kTurnOrder_FaceDown = 3
};

enum GUITextBoxKeyClaimStyle
{
    kTextBoxKeyClaim_All = 0,
    kTextBoxKeyClaim_Handled = 1,
    kTextBoxKeyClaim_TextOnly = 2
};

enum LipSyncType
{
    kLipSync_None = 0,
    kLipSync_Text = 1,
    kLipSync_PamelaVoiceFiles = 2,
};

struct CharacterData : EntityRef
{
    bool AdjustSpeedWithScaling{};
    bool AdjustVolumeWithScaling{};
    int AnimationDelay{};
    int Baseline{};
    int BlinkingView{};
    int BlockingX{};
    int BlockingY{};
    int BlockingWidth{};
    int BlockingHeight{};
    bool Clickable = true;
    bool DiagonalLoops = true;
    int IdleAnimationDelay{};
    int IdleDelay{};
    int IdleView{};
    bool MovementLinkedToAnimation{};
    int MovementSpeed{};
    int MovementSpeedX{};
    int MovementSpeedY{};
    int NormalView{};
    String RealName;
    bool Solid = true;
    bool Enabled = true;
    bool Visible = true;
    int SpeechAnimationDelay{};
    int SpeechColor{};
    int SpeechView{};
    int StartX{};
    int StartY{};
    int StartingRoom = -1;
    int ThinkingView{};
    int Opacity = 255;
    bool TurnBeforeWalking = true;
    bool TurnWhenFacing = true;
    bool UniformMovementSpeed = true;
    bool UseRoomAreaLighting = true;
    bool UseRoomAreaScaling = true;
    Common::BlendMode BlendMode = Common::kBlend_Normal;
    Pointf GraphicAnchor = Pointf(0.5f, 1.f);
    Point GraphicOffset;
    String OnAnyClick;
    String OnFrameEvent;
    String ScriptModule = "GlobalScript.asc"; // the editor's default
    std::vector<String> InteractionEvents;
    std::vector<CustomPropertyValue> Properties;
};

struct ViewFrameData
{
    int Delay{};
    String EventName;
    Common::GraphicFlip Flip = Common::kFlip_None;
    int Image{};
    int Sound{}; // stable audio clip index in the AGF
    int XOffset{};
    int YOffset{};
};

struct ViewLoopData
{
    bool RunNextLoop{};
    std::vector<ViewFrameData> Frames;
};

struct ViewData : EntityRef
{
    std::vector<ViewLoopData> Loops;
};

struct FontData : EntityRef
{
    // NOTE: We are using the ScriptName property as the ScriptID from Font.cs
    String Name;
    int AutoOutlineThickness{};
    FontAutoOutlineStyle AutoOutlineStyle = kFontAutoOutline_Squared;
    int CharacterSpacing{};
    int CustomHeightValue{};
    FontHeightDefinition HeightDefinedBy = kFontHeight_NominalHeight;
    int LineSpacing{};
    int OutlineFont{};
    FontOutlineStyle OutlineStyle = kFontOutline_None;
    int PointSize{};
    int SizeMultiplier = 1;
    FontMetricsFixup MetricsFixup = kFontMetrics_None;
    int VerticalOffset{};
    String FontFileName;
};

struct SpriteData
{
    int Slot = -1;
    // TODO: Width, Height, ColorDepth, Resolution and AlphaChannel are read from the <Sprite> attributes, but
    // no tool uses them (spriteimport reads ImportWidth and ImportHeight)
    int Width = 0;
    int Height = 0;
    int ColorDepth = 0; // bits per pixel
    SpriteImportResolution Resolution = kSpriteImport_Real;
    // This is a reference to where it actually has one, but ImportAlphaChannel
    // is one that controls sprite import.
    bool AlphaChannel = false;
    // Import settings
    String SourceFile;
    bool ImportAlphaChannel = false;
    int ColorsLockedToRoom = -1;
    int ImportOffsetX = 0;
    int ImportOffsetY = 0;
    int ImportWidth = 0;
    int ImportHeight = 0;
    bool ImportAsTile = false;
    int ImportFrame = 0;
    SpriteImportTransparency TransparentColor = kSpriteImport_LeaveAsIs;
    int TransparentColorIndex = 0;
    bool RemapToGamePalette = false;
    bool RemapToRoomPalette = false;
    // SpriteImportColorDepth: 0 converts to the game's depth, 8 keeps the image 8-bit
    int ImportColorDepth = 0;
    // The name a script may use for the slot, empty for none; declared in _AutoGenerated.ash
    String ScriptName;
};

struct PaletteEntryData
{
    PaletteColorType ColorType = kPaletteColorType_Gamewide;
    int Red{};
    int Green{};
    int Blue{};
};

struct TextParserWordData
{
    String Word;
    int WordGroup{};
};

struct AudioTypeData : EntityRef
{
    // NOTE: We are using the ScriptName property as the ScriptID from AudioClipType.cs
    String Name;
    int MaxChannels{};
    int VolumeReductionWhileSpeechPlaying{};
    CrossfadeSpeed Crossfade = kCrossfade_No;
};

struct AudioClipData : EntityRef
{
    int Index{};
    String SourceFileName;
    String CacheFileName;
    AudioFileBundlingType BundlingType = kAudioBundling_InMainData;
    int Type{};
    AudioClipFileType FileType = kAudioFile_Undefined;
    bool Repeat{};
    int Priority = 50;
    int Volume = 100;
    std::vector<CustomPropertyValue> Properties;
};

struct PluginData
{
    String Name;
    std::vector<uint8_t> Data;
};

struct DialogOptionData
{
    String Text;
    bool Say = true;
    bool Show = true;
};

struct DialogRef : EntityRef
{
    int OptionCount = 0;
    bool ShowTextParser = false;
    std::vector<CustomPropertyValue> Properties;
    std::vector<DialogOptionData> Options;
};

struct GUIControlData : EntityRef
{
    virtual ~GUIControlData() = default;
    int Height{};
    int Width{};
    int Left{};
    int Top{};
    int ZOrder{};
    bool Clickable{};
    bool Enabled{};
    bool Visible{};
    bool Translated = true;
    bool ShowBorder{};
    bool SolidBackground{};
    int BackgroundColor{};
    int BorderColor{};
    int BorderWidth{};
    int PaddingX{};
    int PaddingY{};
    int Opacity = 255;
    Common::BlendMode BlendMode = Common::kBlend_Normal;
    std::vector<CustomPropertyValue> Properties;
};

struct GUIButtonData : GUIControlData
{
    String ClickAction;
    bool ClipImage{};
    bool WrapText{};
    int Font{};
    int Image{};
    int MouseoverImage{};
    int NewModeNumber{};
    String OnClick;
    String OnFrameEvent;
    bool IsTextWindowEdge{}; // a text window's edge, which the editor writes as a button
    int PushedImage{};
    String Text;
    FrameAlignment TextAlignment = kAlignTopCenter;
    int TextColor{};
    ButtonColorStyle ColorStyle = kButtonColor_Default;
    int BorderShadeColor{};
    int MouseOverBackgroundColor{};
    int PushedBackgroundColor{};
    int MouseOverBorderColor{};
    int PushedBorderColor{};
    int MouseOverTextColor{};
    int PushedTextColor{};
    int TextOutlineColor{};
};

struct GUIInventoryData : GUIControlData
{
    int CharacterID{};
    int ItemHeight{};
    int ItemWidth{};
};

struct GUISliderData : GUIControlData
{
    int BackgroundImage{};
    int HandleImage{};
    int HandleOffset{};
    int MaxValue{};
    int MinValue{};
    String OnChange;
    int Value{};
    int HandleColor{};
    int BorderShadeColor{};
};

struct GUILabelData : GUIControlData
{
    int Font{};
    String Text;
    FrameAlignment TextAlignment = kAlignTopLeft;
    int TextColor{};
    int TextOutlineColor{};
};

struct GUITextBoxData : GUIControlData
{
    int Font{};
    String OnActivate;
    String Text;
    FrameAlignment TextAlignment = kAlignTopLeft;
    int TextColor{};
    int TextOutlineColor{};
};

struct GUIListBoxData : GUIControlData
{
    int Font{};
    String OnSelectionChanged;
    int SelectedBackgroundColor{};
    int SelectedTextColor{};
    bool ShowScrollArrows{};
    HorAlignment TextAlignment = kHAlignLeft;
    int TextColor{};
    int TextOutlineColor{};
};

// Lightweight GUI data used by script generation. GUIData is the full form
// used when serializing a compiled game.
struct GUIRef : EntityRef
{
    std::vector<EntityRef> Controls;
};

struct GUIData : EntityRef
{
    bool IsTextWindow{};
    int BackgroundColor{};
    int BackgroundImage{};
    int BorderColor{};
    bool Clickable{};
    int Height{};
    int Left{};
    String Name;
    String OnClick;
    String ScriptModule = "GlobalScript.asc"; // the editor's default
    GUIPopupStyle PopupStyle = kGUIPopupStyle_Normal;
    int PopupYPos{};
    int Top{};
    int Opacity = 255;
    bool Visible{};
    int Width{};
    int ZOrder{};
    int Padding = TEXTWINDOW_PADDING_DEFAULT;
    int TextColor{};
    Common::BlendMode BlendMode = Common::kBlend_Normal;
    std::vector<CustomPropertyValue> Properties;
    std::vector<std::shared_ptr<GUIControlData>> Controls;
};

enum VariableArrayType
{
    kVariable_Single, // not an array
    kVariable_Array,  // fixed size array
    kVariable_DynamicArray
};

// Game variable (for variables defined in the game project)
struct Variable
{
    String Type;
    String Name;
    String Value;
    VariableArrayType ArrayType = kVariable_Single;
    int ArraySize = 0;
};

struct GameSettings
{
    bool AllowRelativeAssetResolutions = false;
    bool AlwaysDisplayTextAsSpeech = false;
    int AndroidAppVersionCode = 1;
    String AndroidAppVersionName;
    String AndroidApplicationId;
    DataUtil::AndroidBuildFormat AndroidBuildFormat = kAndroidBuild_ApkEmbedded;
    bool AntiAliasFonts = false;
    bool AntiGlideMode = false;
    bool AttachDataToExe = false;
    int AudioIndexer = 1;
    bool AutoMoveInWalkMode = true;
    bool BackwardsText = false;
    String BuildTargets;
    bool ClipGUIControls = true;
    GameColorDepth ColorDepth = kGameColorDepth_TrueColor;
    SpriteCompression CompressSpritesType = AGS::Common::kSprCompress_None;
    String CustomDataDir;
    String CustomResolution;
    bool DebugMode = false;
    int DefaultRoomMaskResolution = 1;
    String Description;
    String DeveloperErrorText;
    float FaceDirectionRatio = 1.0f;
    String DeveloperName;
    String DeveloperURL;
    bool DialogOptionsBackwards = false;
    int DialogOptionsBullet = 0;
    int DialogOptionsGUI = 0;
    int DialogOptionsGap = 0;
    String DialogScriptNarrateFunction; // Custom narrate function name
    String DialogScriptSayFunction;     // Custom speech function name
    bool DisplayMultipleInventory = false;
    bool DisplaySingleDialogOption = false;
    bool EnforceNewAudio = true;
    bool EnforceNewStrings = true;
    bool EnforceObjectBasedScript = true;
    bool GUIHandleOnlyLeftMouseButton = false;
    String GUIDAsString;
    String GameFileName;
    String GameName;
    int GameFPS = 60;
    String GameTextEncoding;
    String GameTextLanguage;
    String Genre;
    int GlobalSpeechAnimationDelay = 5;
    bool HandleInvClicksInScript = true;
    bool InventoryCursors = true;
    int InventoryHotspotMarkerCrosshairColor = 0;
    int InventoryHotspotMarkerDotColor = 0;
    int InventoryHotspotMarkerSprite = 0;
    DataUtil::InventoryHotspotMarkerStyle InventoryHotspotMarkerStyle = kInventoryHotspot_None;
    bool LeftToRightPrecedence = false;
    bool LetterboxMode = false;
    int MaximumScore = 0;
    bool MouseWheelEnabled = true;
    DialogOptionNumbering NumberDialogOptions = ::kDlgOptKeysOnly;
    bool OptimizeSpriteStorage = true;
    bool PixelPerfect = true;
    int PlaySoundOnScore = 0;
    String ReleaseDate;
    RenderAtScreenRes RenderAtScreenResolution = ::kRenderAtScreenRes_UserDefined;
    ScreenTransitionStyle RoomTransition = ::kScrTran_Fade;
    bool RunGameLoopsWhileDialogOptionsDisplayed = true;
    String SaveGameFileExtension;
    String SaveGameFolderName;
    bool SaveScreenshots = false;
    bool ScaleCharacterSpriteOffsets = true;
    bool ScaleMovementSpeedWithMaskResolution = false;
    String ScriptAPIVersion;
    String ScriptCompatLevel;
    SkipSpeechStyle SkipSpeech = kSkipSpeech_MouseOrKeyboardOrTimer;
    DataUtil::SpeechPortraitSide SpeechPortraitSide = kSpeechPortrait_Left;
    DataUtil::SpeechStyle SpeechStyle = kSpeechStyle_Lucasarts;
    String SplitResources;
    FontHeightDefinition TTFHeightDefinedBy = kFontHeight_NominalHeight;
    FontMetricsFixup TTFMetricsFixup = kFontMetrics_None;
    int TextWindowGUI = 0;
    int ThoughtGUI = 0;
    bool TurnBeforeFacing = false;
    bool TurnBeforeWalking = false;
    int UniqueID = 0;
    bool UseGlobalSpeechAnimationDelay = false;
    bool UseLowResCoordinatesInScript = false;
    bool UseOldCustomDialogOptionsAPI = false;
    bool UseOldKeyboardHandling = false;
    bool UseOldVoiceClipNaming = false;
    CharacterTurnOrderPriority TurnOrderPriority = kTurnOrder_Clockwise;
    GUITextBoxKeyClaimStyle TextBoxKeyClaimStyle = kTextBoxKeyClaim_All;
    String Version;
    bool WalkInLookMode = false;
    GuiDisableStyle WhenInterfaceDisabled = AGS::Common::kGuiDis_Greyout;
};

struct RuntimeSetup
{
    // TODO: consider turning enum-like string fields into actual enum fields? see notes below
    String GraphicsDriver;
    bool Windowed = false;
    bool FullscreenDesktop = false;
    String FullscreenGameScaling; // enum-like field
    String WindowGameScaling;     // enum-like field
    int GameScalingMultiplier = 0;
    String GraphicsFilter;
    bool VSync = false;
    bool AAScaledSprites = false;
    bool RenderAtScreenResolution = false;
    String Rotation;    // enum-like field
    String AudioDriver; // enum-like field
    bool UseVoicePack = false;
    String Translation;
    bool AutoLockMouse = false;
    float MouseSpeed = 0.f;
    String TouchToMouseEmulation;  // enum-like field
    String TouchToMouseMotionMode; // enum-like field
    bool ShowFPS = false;
    int SpriteCacheSize = 0;
    int TextureCacheSize = 0;
    int SoundCacheSize = 0;
    bool CompressSaves = false;
    bool UseCustomSavePath = false;
    String CustomSavePath;
    bool UseCustomAppDataPath = false;
    String CustomAppDataPath;
    String TitleText;
};

struct CustomPropertySchemaItem
{
    String Name;
    String Description;
    String DefaultValue;
    PropertyType Type = AGS::Common::kPropertyUndefined;
    bool AppliesToCharacters = true;
    bool AppliesToHotspots = true;
    bool AppliesToObjects = true;
    bool AppliesToInvItems = true;
    bool AppliesToRooms = true;
    bool Translated = false;
};

struct InventoryItemData : EntityRef
{
    String Description;
    int Image = 0;
    int CursorImage = 0;
    int HotspotX = 0;
    int HotspotY = 0;
    FrameAlignment HotspotAlignment = kAlignNone;
    bool PlayerStartsWith = false;
    String OnAnyClick;
    String ScriptModule = "GlobalScript.asc"; // the editor's default
    std::vector<String> InteractionEvents;
    std::vector<CustomPropertyValue> Properties;
};

struct CursorData : EntityRef
{
    // NOTE: We are using the ScriptName property as the ScriptID from MouseCursor.cs
    String Name;
    int Image = 0;
    int HotspotX = 0;
    int HotspotY = 0;
    bool Animate = false;
    int View = -1;
    bool AnimateOnlyOnHotspots = false;
    bool AnimateOnlyWhenMoving = false;
    bool StandardMode = false;
    int AnimationDelay = 5;
    CursorRole StandardRole = kCursorRole_None;
    bool CreateEvent = false; // the cursor has an interaction event
};

// Lightweight game data used by script generation and dialog conversion.
// GameData derives from this and adds the data required for serialization.
struct GameRef
{
    std::vector<EntityRef> AudioClips;
    std::vector<EntityRef> AudioTypes;
    std::vector<CharacterRef> Characters;
    std::vector<EntityRef> Cursors;
    std::vector<DialogRef> Dialogs;
    std::vector<EntityRef> Fonts;
    std::vector<GUIRef> GUI;
    std::vector<EntityRef> Inventory;
    std::vector<EntityRef> Views;
    // The sprites that have a script name, by slot (the ID)
    std::vector<EntityRef> NamedSprites;
    std::vector<RoomRef> Rooms;

    std::vector<Variable> GlobalVars;
    std::vector<CustomPropertySchemaItem> PropertySchema;

    int PlayerCharacter = -1;
    GameSettings Settings;
};

// Full game data required for serializing a compiled game. The base GameRef
// remains the lightweight representation used by the other data tools.
struct GameData : GameRef
{
    std::vector<AudioClipData> AudioClips;
    std::vector<AudioTypeData> AudioTypes;
    std::vector<CharacterData> Characters;
    std::vector<CursorData> Cursors;
    std::vector<FontData> Fonts;
    std::vector<GUIData> GUI;
    std::vector<InventoryItemData> Inventory;
    std::vector<ViewData> Views;
    std::vector<SpriteData> Sprites;
    std::vector<PaletteEntryData> Palette;
    std::vector<TextParserWordData> ParserWords;
    std::vector<String> LipSyncFrames;
    int LipSyncDefaultFrame = 0;
    LipSyncType LipSync = kLipSync_None;
    std::vector<PluginData> Plugins;
    String EditorVersion;
};

// The build mode given on a tool's command line (--build-debug, --build-release) wins over the
// project's DebugMode, as in agsbuild: release before debug
inline void ApplyBuildMode(GameSettings &settings, bool build_debug, bool build_release)
{
    settings.DebugMode = (settings.DebugMode || build_debug) && !build_release;
}

// Whether a build holds the room: a release build leaves out the debug-only rooms
inline bool IsRoomInBuild(const RoomRef &room, bool debug_build)
{
    return debug_build || !room.DebugOnly;
}

// Fails a build that leaves out the room the player character starts in (IsRoomInBuild)
AGS::Common::HError CheckPlayerRoomInBuild(const GameData &game);

// Resolves the escapes in a text of the game project that the player sees
inline String TextProperty(const String &text)
{
    return AGS::Common::StrUtil::Unescape(text);
}

// Fills ConfigTree with contents of RuntimeSetup, in accordance to the AGS config format.
// Optionally uses GameSettings to adjust certain config options.
void WriteConfig(const RuntimeSetup &setup, const GameSettings *settings, AGS::Common::ConfigTree &cfg);

// Writes the graphics driver of a build target into the config instead of the project's (agfexport game-cfg
// --gfx-driver): one of the engine's names Software, D3D11 and OGL. False, and the config unchanged, for
// another name.
bool SetGfxDriverConfig(AGS::Common::ConfigTree &cfg, const String &driver);

} // namespace DataUtil
} // namespace AGS
