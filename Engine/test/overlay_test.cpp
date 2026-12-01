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
// Overlay layout as the engine computes it: where a ScreenOverlay's graphic
// lands for its position, sprite offset, anchor, size, scale and rotation, and
// where speech is placed above a character (autoposition_overlay), including
// the clamping at the screen edges and the camera scroll; the tables of an
// overlay's and an animation's states, and the live objects made of them.
// PLAN.md 5.10's pins, as they are: an overlay's tint, light, scale and flip
// through its script functions, and an animated overlay's view animation.
//
//=============================================================================
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/anim_flow.h"
#include "game/dynobj/script_overlay.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/render/viewport.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "gfx/bitmap.h"
#include "gfx/sprite_cache.h"
#include "gtest/gtest.h"
#include "platform/base/engine_services.h"
#include "test_game.h"
#include "util/field_table.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// Sprites of the fixture: number, width, height
const int kSprite20x10 = 1;
const int kSprite21x11 = 2;
const int kSprite41x21 = 3;
const int kCharacterSprite = 4; // 30 x 50
const int kSpeechSprite = 5;    // 40 x 20

const int kScreenWidth = 320;
const int kScreenHeight = 200;
const int kRoom = 7;

// The lines of DiffFields, one text
std::string FieldLines(const std::vector<String> &lines)
{
    std::string text;
    for (const String &line : lines)
        text += std::string(line.GetCStr()) + "\n";
    return text;
}

} // namespace

// Fixture for the overlay layout. The engine globals it touches, all reset in TearDown:
// - EngineServices::Sprites and game.SpriteInfos: the sprites above; the cache is given the game's sprite table
//   (init_sprite_cache), which stays attached, as in the engine
// - game.Play: the main and UI viewports (320x200), one room viewport and its camera
// - Room::Current(): the room size (640x400, so the camera can scroll)
// - Game::Characters, game.CharacterCount, Game::Views: one character standing in room kRoom,
//   with a one-frame view
// - Game::DisplayedRoom: kRoom
class OverlayLayout : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Game &game = Game::Current();
        Room &room = Room::Current();
        init_sprite_cache();
        AddSprite(kSprite20x10, 20, 10);
        AddSprite(kSprite21x11, 21, 11);
        AddSprite(kSprite41x21, 41, 21);
        AddSprite(kCharacterSprite, 30, 50);
        AddSprite(kSpeechSprite, 40, 20);

        room.Width = 640;
        room.Height = 400;
        game.Viewports.SetMainViewport(RectWH(0, 0, kScreenWidth, kScreenHeight));
        game.Viewports.SetUIViewport(RectWH(0, 0, kScreenWidth, kScreenHeight));
        auto viewport = game.Viewports.CreateRoomViewport();
        auto camera = game.Viewports.CreateRoomCamera();
        viewport->LinkCamera(camera);
        camera->LinkToViewport(viewport);

        game.Views.resize(1);
        game.Views[0].Initialize(1);
        game.Views[0].Loops[0].Initialize(1);
        game.Views[0].Loops[0].Frames[0].Sprite = kCharacterSprite;
        game.Characters.resize(1);
        game.MutableDef().CharacterCount = 1;
        game.Characters[0].View = 0;
        game.Characters[0].Loop = 0;
        game.Characters[0].Room = kRoom;
        game.DisplayedRoom = kRoom;
    }

    void TearDown() override
    {
        EngineServices &services = EngineServices::Current();
        Game &game = Game::Current();
        Room &room = Room::Current();
        game.DisplayedRoom = -10;
        game.Characters.clear();
        game.MutableDef().CharacterCount = 0;
        game.Views.clear();
        game.Viewports.FreeViewportsAndCameras();
        game.Viewports.SetUIViewport(Rect());
        game.Viewports.SetMainViewport(Rect());
        room.Width = 0;
        room.Height = 0;
        services.Sprites.Reset();
        game.SpriteInfos.clear();
    }

    static void AddSprite(int index, int width, int height)
    {
        ASSERT_TRUE(EngineServices::Current().Sprites.SetSprite(index, std::make_unique<Bitmap>(width, height, 32)));
    }

    // A speech overlay for the character, placed as the engine places it
    static Point AutoPosition(int char_x, int char_y)
    {
        Game &game = Game::Current();
        game.Characters[0].X = char_x;
        game.Characters[0].Y = char_y;
        ScreenOverlay over(1);
        over.SetSpriteNum(kSpeechSprite);
        over.SetAutoPosition(0);
        autoposition_overlay(over);
        return Point(over.GetX(), over.GetY());
    }
};

TEST_F(OverlayLayout, SpriteAtTheOverlayPosition)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite20x10);
    over.SetFixedPosition(50, 40);
    over.UpdateGraphicSpace(EngineServices::Current());
    EXPECT_EQ(Size(20, 10), over.GetGraphicSize());
    EXPECT_EQ(Size(20, 10), over.GetDestinationSize());
    EXPECT_EQ(Size(20, 10), over.GetScaledSize());
    EXPECT_EQ(Point(50, 40), over.GetGraphicSpace().TopLeft());
    EXPECT_EQ(Rect(50, 40, 69, 49), over.GetGraphicSpace().AABB());
}

TEST_F(OverlayLayout, SpriteOffsetMovesTheGraphicNotThePosition)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite20x10, 3, -2);
    over.SetFixedPosition(50, 40);
    over.UpdateGraphicSpace(EngineServices::Current());
    EXPECT_EQ(50, over.GetX());
    EXPECT_EQ(40, over.GetY());
    EXPECT_EQ(Point(53, 38), over.GetDrawPos());
    EXPECT_EQ(Rect(53, 38, 72, 47), over.GetGraphicSpace().AABB());
}

TEST_F(OverlayLayout, AnchorAlignsTheSpriteToThePosition)
{
    EngineServices &services = EngineServices::Current();
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite21x11);
    over.SetFixedPosition(100, 100);
    // bottom centre
    over.SetSpriteAnchor(Pointf(0.5f, 1.f));
    over.UpdateGraphicSpace(services);
    EXPECT_EQ(Rect(90, 90, 110, 100), over.GetGraphicSpace().AABB());
    // bottom right
    over.SetSpriteAnchor(Pointf(1.f, 1.f));
    over.UpdateGraphicSpace(services);
    EXPECT_EQ(Rect(80, 90, 100, 100), over.GetGraphicSpace().AABB());
    // the anchor is clamped to the sprite
    over.SetSpriteAnchor(Pointf(2.f, -1.f));
    EXPECT_EQ(Pointf(1.f, 0.f), over.GetSpriteAnchor());
}

TEST_F(OverlayLayout, ScaleMultipliesTheSize)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite20x10);
    over.SetFixedPosition(50, 40);
    over.SetScale(2.f, 3.f);
    over.UpdateGraphicSpace(EngineServices::Current());
    EXPECT_EQ(Size(20, 10), over.GetDestinationSize());
    EXPECT_EQ(Size(40, 30), over.GetScaledSize());
    // the box is the transformed corner pixels: the last pixel's origin, 19 * 2 and 9 * 3 away
    EXPECT_EQ(Rect(50, 40, 88, 67), over.GetGraphicSpace().AABB());
}

TEST_F(OverlayLayout, ScaleWithAnAnchor)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite21x11);
    over.SetFixedPosition(100, 100);
    over.SetSpriteAnchor(Pointf(0.5f, 1.f));
    over.SetScale(2.f, 2.f);
    over.UpdateGraphicSpace(EngineServices::Current());
    EXPECT_EQ(Size(42, 22), over.GetScaledSize());
    // the anchor point stays at the position: (42 - 1) / 2 to the left, 22 - 1 up
    const Rect &aabb = over.GetGraphicSpace().AABB();
    EXPECT_EQ(79, aabb.Left);
    EXPECT_EQ(79, aabb.Top);
    EXPECT_EQ(119, aabb.Right);
    EXPECT_EQ(99, aabb.Bottom);
}

TEST_F(OverlayLayout, DestinationSizeTurnsAutoSizeOff)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite20x10);
    EXPECT_TRUE(over.IsAutoSize());
    // auto size follows the sprite
    over.SetSpriteNum(kSprite41x21);
    EXPECT_EQ(Size(41, 21), over.GetDestinationSize());
    // a fixed size does not
    over.SetDestinationSize(30, 15);
    EXPECT_FALSE(over.IsAutoSize());
    over.SetSpriteNum(kSprite20x10);
    EXPECT_EQ(Size(30, 15), over.GetDestinationSize());
    over.SetScale(2.f, 2.f);
    EXPECT_EQ(Size(60, 30), over.GetScaledSize());
    // turning auto size back on takes the sprite's size again
    over.SetAutoSize(true);
    EXPECT_EQ(Size(20, 10), over.GetDestinationSize());
    EXPECT_EQ(Size(40, 20), over.GetScaledSize());
}

TEST_F(OverlayLayout, StretchedSpriteFillsTheDestinationSize)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite20x10);
    over.SetFixedPosition(0, 0);
    over.SetDestinationSize(60, 20);
    over.UpdateGraphicSpace(EngineServices::Current());
    EXPECT_EQ(Rect(0, 0, 57, 18), over.GetGraphicSpace().AABB());
}

TEST_F(OverlayLayout, RotationTurnsTheBoxAroundTheCentre)
{
    EngineServices &services = EngineServices::Current();
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite21x11);
    over.SetFixedPosition(100, 100);
    over.SetRotation(90.f);
    over.UpdateGraphicSpace(services);
    const Rect &aabb = over.GetGraphicSpace().AABB();
    // a 21x11 box turned by a quarter is 11x21, around the same centre
    EXPECT_NEAR(10, aabb.GetWidth() - 1, 1);
    EXPECT_NEAR(20, aabb.GetHeight() - 1, 1);
    EXPECT_NEAR(110, (aabb.Left + aabb.Right) / 2, 1);
    EXPECT_NEAR(105, (aabb.Top + aabb.Bottom) / 2, 1);
    // half a turn keeps the box
    over.SetRotation(180.f);
    over.UpdateGraphicSpace(services);
    EXPECT_NEAR(20, over.GetGraphicSpace().AABB().GetWidth() - 1, 1);
    EXPECT_NEAR(10, over.GetGraphicSpace().AABB().GetHeight() - 1, 1);
}

TEST_F(OverlayLayout, PivotOffsetIsRelativeToTheScaledSize)
{
    ScreenOverlay over(1);
    over.SetSpriteNum(kSprite20x10);
    over.SetPivotOffset(Point(5, -5));
    EXPECT_EQ(Pointf(0.75f, 0.f), over.GetEffectivePivot());
    over.SetScale(2.f, 2.f);
    EXPECT_EQ(Pointf(0.625f, 0.25f), over.GetEffectivePivot());
}

TEST_F(OverlayLayout, SpeechIsCentredAboveTheCharacter)
{
    // the character's sprite is 30x50 and its feet at (100,150): the head is at y 100;
    // the 40x20 speech goes 5 pixels above the head, centred on the character
    EXPECT_EQ(Point(80, 75), AutoPosition(100, 150));
}

TEST_F(OverlayLayout, SpeechStaysOnTheScreen)
{
    // left edge
    EXPECT_EQ(Point(0, 75), AutoPosition(5, 150));
    // right edge: one pixel off the edge
    EXPECT_EQ(Point(kScreenWidth - 40 - 1, 75), AutoPosition(kScreenWidth - 5, 150));
    // top: at least 5 pixels down
    EXPECT_EQ(Point(80, 5), AutoPosition(100, 60));
}

TEST_F(OverlayLayout, SpeechFollowsTheCamera)
{
    Game::Current().Viewports.GetRoomCamera(0)->SetAt(60, 30);
    EXPECT_EQ(Point(80 - 60, 75 - 30), AutoPosition(100, 150));
}

TEST_F(OverlayLayout, SpeechUsesTheCharacterHeightAndZ)
{
    Game &game = Game::Current();
    // a character's height, when known, is used instead of its sprite's
    game.Characters[0].Height = 80;
    EXPECT_EQ(Point(80, 45), AutoPosition(100, 150));
    game.Characters[0].Height = 0;
    // a flying character
    game.Characters[0].Z = 30;
    EXPECT_EQ(Point(80, 45), AutoPosition(100, 150));
    game.Characters[0].Z = 0;
}

TEST_F(OverlayLayout, SpeechOfACharacterInAnotherRoomIsCentred)
{
    Game::Current().Characters[0].Room = kRoom + 1;
    EXPECT_EQ(Point(kScreenWidth / 2 - 20, kScreenHeight / 2 - 10), AutoPosition(100, 150));
}

// The tables of an overlay's state and of an animation's state name each member once
TEST(OverlayState, EveryRowNamesItsOwnMember)
{
    EXPECT_TRUE(FieldsAreDistinct(ScreenOverlayState()));
    EXPECT_TRUE(FieldsAreDistinct(AnimatedOverlayState()));
}

// An overlay made of a state has the state's fields and the scaled size derived from them, as an overlay read from a
// save has it (ReadOverlaysBlock, savegame_blocks.cpp); so has an animation made of a state
TEST(OverlayState, OverlayOfAStateDerivesTheScaledSize)
{
    ScreenOverlayState state;
    AlterFields(state);
    // a shared sprite, which the overlay does not free when it is destroyed
    state.Flags |= kOver_SpriteShared;
    state.DestSize = Size(20, 10);
    state.Scale = Pointf(1.5f, 2.f);
    const ScreenOverlay over(state);
    EXPECT_EQ("", FieldLines(DiffFields(state, over.GetState(), false)));
    EXPECT_TRUE(Size(30, 20) == over.GetScaledSize());

    AnimatedOverlayState anim_state;
    AlterFields(anim_state);
    const AnimatedOverlay anim(anim_state);
    EXPECT_EQ("", FieldLines(DiffFields(anim_state, anim.GetState())));
    EXPECT_EQ(anim_state.OverlayID, anim.GetOverID());
    EXPECT_EQ(anim_state.Loop, anim.GetLoop());
}

//=============================================================================
// PLAN.md 5.10: an overlay's tint, light, scale and flip through its script functions, and an animated overlay's view
// animation, pinned as they are; the characters', buttons' and GUIs' are in game_entities_test.cpp, the room objects'
// in room_state_test.cpp. The differences between the types are numbered D<n> as PLAN.md 5.10 lists them.
//=============================================================================

namespace
{

// An overlay of sprite kSprite20x10 in the screen layer of the current game; its script object is one of the test's,
// not in the managed pool
int AddScriptOverlay()
{
    return static_cast<int>(add_screen_overlay(false, 10, 10, OVER_CUSTOM, kSprite20x10));
}

} // namespace

// Overlay.Tint takes each of its five values in 0..255; a value just outside (-1, 256) makes it ignore the call: a
// warning, no flag changed. The same rule for characters and objects (their tests).
TEST_F(OverlayLayout, OverlayTintIgnoresAValueOutside0To255)
{
    ScriptOverlay script_over(AddScriptOverlay());
    for (int arg = 0; arg < 5; ++arg)
    {
        SCOPED_TRACE(testing::Message() << "argument " << arg);
        for (int value : {-1, 256})
        {
            Overlay_RemoveTint(&script_over);
            int args[5] = {10, 20, 30, 40, 50};
            args[arg] = value;
            Overlay_Tint(&script_over, args[0], args[1], args[2], args[3], args[4]);
            EXPECT_FALSE(Overlay_GetHasTint(&script_over)) << value;
            EXPECT_FALSE(Overlay_GetHasLight(&script_over)) << value;
        }
        for (int value : {0, 255})
        {
            Overlay_RemoveTint(&script_over);
            int args[5] = {10, 20, 30, 40, 50};
            args[arg] = value;
            Overlay_Tint(&script_over, args[0], args[1], args[2], args[3], args[4]);
            EXPECT_TRUE(Overlay_GetHasTint(&script_over)) << value;
            const int stored[5] = {Overlay_GetTintRed(&script_over), Overlay_GetTintGreen(&script_over),
                                   Overlay_GetTintBlue(&script_over), Overlay_GetTintSaturation(&script_over),
                                   Overlay_GetTintLuminance(&script_over)};
            EXPECT_EQ(value, stored[arg]);
        }
    }
    remove_all_overlays();
}

// Overlay.Tint stores the five values, sets the tint's flag and clears the light's; the getters give the values while
// the tint is on, LightLevel 0
TEST_F(OverlayLayout, OverlayTintStoresTheValuesAndTakesTheTintFlag)
{
    ScriptOverlay script_over(AddScriptOverlay());
    Overlay_SetLightLevel(&script_over, 60);
    Overlay_Tint(&script_over, 1, 2, 3, 4, 5);
    EXPECT_TRUE(Overlay_GetHasTint(&script_over));
    EXPECT_FALSE(Overlay_GetHasLight(&script_over));
    EXPECT_EQ(1, Overlay_GetTintRed(&script_over));
    EXPECT_EQ(2, Overlay_GetTintGreen(&script_over));
    EXPECT_EQ(3, Overlay_GetTintBlue(&script_over));
    EXPECT_EQ(4, Overlay_GetTintSaturation(&script_over));
    EXPECT_EQ(5, Overlay_GetTintLuminance(&script_over));
    EXPECT_EQ(0, Overlay_GetLightLevel(&script_over));
    remove_all_overlays();
}

// D16: Overlay.SetLightLevel sets the light's flag, clears the tint's, and zeroes the tint's color and level, which the
// character and the object keep; through the getters the two look the same (0 without the tint's flag)
TEST_F(OverlayLayout, OverlayLightLevelZeroesTheTintValues)
{
    const int over_id = AddScriptOverlay();
    ScriptOverlay script_over(over_id);
    Overlay_Tint(&script_over, 1, 2, 3, 4, 5);
    Overlay_SetLightLevel(&script_over, 60);
    EXPECT_FALSE(Overlay_GetHasTint(&script_over));
    EXPECT_TRUE(Overlay_GetHasLight(&script_over));
    EXPECT_EQ(60, Overlay_GetLightLevel(&script_over));
    const ScreenOverlay &over = *get_overlay(over_id);
    EXPECT_EQ(0, over.GetTintR());
    EXPECT_EQ(0, over.GetTintG());
    EXPECT_EQ(0, over.GetTintB());
    EXPECT_EQ(0, over.GetTintLevel());
    EXPECT_EQ(60, over.GetTintLight());
    EXPECT_EQ(0, Overlay_GetTintRed(&script_over));
    EXPECT_EQ(0, Overlay_GetTintLuminance(&script_over));
    remove_all_overlays();
}

// D15: Overlay.SetLightLevel clamps to -255..255, as the character, the object and the region do
TEST_F(OverlayLayout, OverlayLightLevelIsClamped)
{
    ScriptOverlay script_over(AddScriptOverlay());
    const std::pair<int, int> cases[] = {{-256, -255}, {-255, -255}, {255, 255}, {256, 255}, {300, 255}, {70000, 255}};
    for (const auto &c : cases)
    {
        Overlay_SetLightLevel(&script_over, c.first);
        EXPECT_EQ(c.second, Overlay_GetLightLevel(&script_over)) << c.first;
    }
    remove_all_overlays();
}

// Overlay.RemoveTint clears the tint's and the light's flags, also on an overlay without either (no warning, unlike
// the character and the object)
TEST_F(OverlayLayout, OverlayRemoveTintClearsBothFlags)
{
    ScriptOverlay script_over(AddScriptOverlay());
    Overlay_Tint(&script_over, 1, 2, 3, 4, 5);
    Overlay_RemoveTint(&script_over);
    EXPECT_FALSE(Overlay_GetHasTint(&script_over));
    EXPECT_FALSE(Overlay_GetHasLight(&script_over));
    Overlay_SetLightLevel(&script_over, 60);
    Overlay_RemoveTint(&script_over);
    EXPECT_FALSE(Overlay_GetHasTint(&script_over));
    EXPECT_FALSE(Overlay_GetHasLight(&script_over));
    Overlay_RemoveTint(&script_over);
    EXPECT_FALSE(Overlay_GetHasTint(&script_over));
    remove_all_overlays();
}

// D17: an overlay's scale takes any factor, 0 and negatives included, with no check; the character and the object
// refuse a scaling without ManualScaling and clamp it to 1..32767 percent
TEST_F(OverlayLayout, OverlayScaleTakesAnyFactor)
{
    const int over_id = AddScriptOverlay();
    ScriptOverlay script_over(over_id);
    for (float factor : {2.f, 0.f, -1.5f})
    {
        Overlay_SetScale(&script_over, factor, factor);
        EXPECT_EQ(factor, Overlay_GetScaleX(&script_over));
        EXPECT_EQ(factor, Overlay_GetScaleY(&script_over));
    }
    // a negative factor gives a negative scaled size
    EXPECT_EQ(Size(-30, -15), get_overlay(over_id)->GetScaledSize());
    remove_all_overlays();
}

// D19: Overlay.Flip warns and takes none for a value outside the enum, as Button.GraphicFlip does
TEST_F(OverlayLayout, OverlayFlipOutsideTheEnumIsNone)
{
    ScriptOverlay script_over(AddScriptOverlay());
    const std::pair<int, int> cases[] = {
        {kFlip_Vertical, kFlip_Vertical}, {7, kFlip_None}, {4, kFlip_None}, {kFlip_Both, kFlip_Both}, {-1, kFlip_None}};
    for (const auto &c : cases)
    {
        Overlay_SetFlip(&script_over, c.first);
        EXPECT_EQ(c.second, Overlay_GetFlip(&script_over)) << c.first;
    }
    remove_all_overlays();
}

// Fixture: OverlayLayout with view 1, the animation view of the 5.10 tests (MakeAnimationView on the fixture's sprites
// 1 to 3), and an animated overlay of the current game with its script object (one of the test's, not in the managed
// pool). The engine globals it touches besides OverlayLayout's, reset in TearDown: the game's overlays and their
// animations, the definition's view count.
class OverlayAnimation : public OverlayLayout
{
protected:
    static constexpr int kView = 1;
    static constexpr int kFirstSprite = kSprite20x10;
    // The game loops from the start of an animation of loop 0 with no delay of its own to its end: the first frame's
    // wait, the step, the second frame's wait, the step that ends it
    static constexpr int kLoopsToTheEnd = kAnimFrameDelay0 + 1 + kAnimFrameDelay1 + 1;

    void SetUp() override
    {
        OverlayLayout::SetUp();
        Game &game = Game::Current();
        game.Views.resize(2);
        MakeAnimationView(game.Views[kView], kFirstSprite);
        _wasViewCount = game.Def().ViewCount;
        game.MutableDef().ViewCount = 2;
        _overID = AddScriptOverlay();
        CreateAnimatedOverlay(_overID, false);
        _scriptOver = std::make_unique<ScriptAnimatedOverlay>(_overID);
    }

    void TearDown() override
    {
        remove_all_overlays();
        Game::Current().MutableDef().ViewCount = _wasViewCount;
        OverlayLayout::TearDown();
    }

    void Animate(int loop, int delay, AnimFlowStyle flow)
    {
        AnimatedOverlay_Animate(_scriptOver.get(), kView + 1, loop, delay, flow, 0 /* not blocking */, kAnimDirForward,
                                0, 100);
    }

    // n game loops of the overlays' animations, as GameUpdatePersistentAnimations runs them
    static void Tick(int n)
    {
        for (int i = 0; i < n; ++i)
            UpdateOverlayAnimations();
    }

    int Wait() const { return GetOverlayAnimation(_overID)->GetState().AnimWait; }
    int Sprite() const { return get_overlay(_overID)->GetSpriteNum(); }

    int _overID = -1;
    std::unique_ptr<ScriptAnimatedOverlay> _scriptOver;
    int _wasViewCount = 0;
};

// The start of an overlay's animation: the first frame, its wait (the delay plus the frame's, an int: D9) and its
// sprite
TEST_F(OverlayAnimation, StartsOnItsFirstFrame)
{
    Animate(0, 2, kAnimFlow_Once);
    EXPECT_TRUE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(kView + 1, AnimatedOverlay_GetView(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetLoop(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(2 + kAnimFrameDelay0, Wait());
    EXPECT_EQ(kFirstSprite, Sprite());
    Animate(0, 40000, kAnimFlow_Once);
    EXPECT_EQ(40000 + kAnimFrameDelay0, Wait());
}

// A game loop of an overlay's animation counts the wait down; at 0 the next loop steps to the next frame, sets the
// next wait and shows the frame
TEST_F(OverlayAnimation, WaitsThenSteps)
{
    Animate(0, 0, kAnimFlow_Once);
    Tick(kAnimFrameDelay0);
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(0, Wait());
    Tick(1);
    EXPECT_EQ(1, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(kAnimFrameDelay1, Wait());
    EXPECT_EQ(kFirstSprite + 1, Sprite());
}

// D1: at the end of an overlay's Once animation the animation is reset: View reads 0, Loop and Frame 0; the overlay
// keeps the last frame's sprite
TEST_F(OverlayAnimation, OnceEndsOnTheLastFrame)
{
    Animate(0, 0, kAnimFlow_Once);
    Tick(kLoopsToTheEnd - 1);
    EXPECT_TRUE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    Tick(1);
    EXPECT_FALSE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetView(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetLoop(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(kFirstSprite + 1, Sprite());
}

// D1: an overlay's OnceAndReset animation ends on its first frame, which is shown, as a character's, an object's and a
// button's; the animation is reset as at the end of Once (View reads 0, Loop and Frame 0)
TEST_F(OverlayAnimation, OnceAndResetEndsOnTheFirstFrame)
{
    Animate(0, 0, kAnimFlow_OnceAndReset);
    Tick(kLoopsToTheEnd);
    EXPECT_FALSE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetView(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(kFirstSprite, Sprite());
}

// D1: a backward OnceAndReset animation starts on the loop's last frame and ends there, which is shown
TEST_F(OverlayAnimation, BackwardOnceAndResetEndsOnTheLastFrame)
{
    AnimatedOverlay_Animate(_scriptOver.get(), kView + 1, 0, 0, kAnimFlow_OnceAndReset, 0 /* not blocking */,
                            kAnimDirBackward, 0, 100);
    EXPECT_EQ(1, AnimatedOverlay_GetFrame(_scriptOver.get()));
    Tick(kLoopsToTheEnd - 1);
    EXPECT_TRUE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(kFirstSprite, Sprite());
    Tick(1);
    EXPECT_FALSE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(kFirstSprite + 1, Sprite());
}

// An overlay's Repeat animation goes on from the first frame, with its wait and its sprite
TEST_F(OverlayAnimation, RepeatStartsAgain)
{
    Animate(0, 0, kAnimFlow_Repeat);
    Tick(kLoopsToTheEnd);
    EXPECT_TRUE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(kAnimFrameDelay0, Wait());
    EXPECT_EQ(kFirstSprite, Sprite());
}

// D2: an overlay's repeating animation of a one-frame loop stays on the frame; it asks for the frame's sound only at
// the start, as every type (no frame event: the overlay has none), which only the audio system would show: not pinned
TEST_F(OverlayAnimation, OneFrameLoopStaysOnItsFrame)
{
    Animate(1, 0, kAnimFlow_Repeat);
    Tick(3);
    EXPECT_TRUE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(1, AnimatedOverlay_GetLoop(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(0, Wait());
    EXPECT_EQ(kFirstSprite + 2, Sprite());
}

// D2: a step from a one-frame loop into the next loop (RunNextLoop) keeps the frame number 0: the overlay shows the
// next loop's frame (its sound is not asked for, as for every type: not pinned)
TEST_F(OverlayAnimation, StepIntoTheNextLoopOnTheSameFrameNumberShowsItsFrame)
{
    auto &first_loop = Game::Current().Views[kView].Loops[0];
    first_loop.FrameCount = 1;
    first_loop.Flags = LOOPFLAG_RUNNEXTLOOP;
    Animate(0, 0, kAnimFlow_Once);
    Tick(kAnimFrameDelay0 + 1);
    EXPECT_TRUE(AnimatedOverlay_GetAnimating(_scriptOver.get()));
    EXPECT_EQ(1, AnimatedOverlay_GetLoop(_scriptOver.get()));
    EXPECT_EQ(0, AnimatedOverlay_GetFrame(_scriptOver.get()));
    EXPECT_EQ(kFirstSprite + 2, Sprite());
}
