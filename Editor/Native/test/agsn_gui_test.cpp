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
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "agsn_test_util.h"
#include "gtest/gtest.h"

using AgsnTest::ArgbOf;
using AgsnTest::Image;
using AgsnTest::ReadBytes;
using AgsnTest::TempFile;
using AgsnTest::WriteBytes;

namespace
{

Image SolidSprite(uint32_t argb, int width = 4, int height = 4)
{
    const std::vector<uint32_t> pixels(static_cast<size_t>(width) * height, argb);
    return Image(agsn_image_create(width, height, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(pixels.data()),
                                   static_cast<size_t>(width) * 4, nullptr, 0));
}

agsn_gui NormalGUI(int width, int height)
{
    agsn_gui gui{};
    gui.width = width;
    gui.height = height;
    gui.visible = 1;
    gui.clickable = 1;
    gui.opacity = 255;
    return gui;
}

agsn_gui_control Control(int type, int x, int y, int width, int height)
{
    agsn_gui_control control{};
    control.type = type;
    control.x = x;
    control.y = y;
    control.width = width;
    control.height = height;
    control.text_color = 0xFFFF; // a 16-bit color number: white
    control.handle_image = -1;
    control.bg_image = -1;
    return control;
}

class EditorNativeGUI : public ::testing::Test
{
protected:
    void SetUp() override
    {
        agsn_rgba palette[256] = {};
        ASSERT_EQ(agsn_game_setup(".", 32, 1, 1, palette), AGSN_OK) << agsn_last_error();
        WriteBytes(_wfn.Path(), ReadBytes(AGSN_TEST_WFN));
        agsn_font_info info{};
        info.size_multiplier = 1;
        ASSERT_EQ(agsn_font_set(0, _wfn.Path(), &info, 0), AGSN_OK) << agsn_last_error();
    }

    TempFile _wfn{"gui.wfn"};
};

uint32_t PixelAt(const std::vector<uint32_t> &pixels, int width, int x, int y)
{
    return pixels[static_cast<size_t>(y) * width + x];
}

bool HasColor(const std::vector<uint32_t> &pixels, uint32_t argb)
{
    return std::find(pixels.begin(), pixels.end(), argb) != pixels.end();
}

} // namespace

// A GUI's sprites are the draw's: two draws with different sprites under one number show each its own, and a draw
// without it shows no sprite of that number
TEST_F(EditorNativeGUI, SpritesAreTheDraws)
{
    agsn_gui gui = NormalGUI(16, 8);
    gui.bg_image = 5;
    Image red = SolidSprite(0xFFFF0000u);
    Image green = SolidSprite(0xFF00FF00u);
    const agsn_gui_sprite first[1] = {{5, red.get()}};
    Image image1(agsn_gui_draw(&gui, nullptr, 0, first, 1, -1, 255));
    ASSERT_TRUE(image1) << agsn_last_error();
    const agsn_gui_sprite second[1] = {{5, green.get()}};
    Image image2(agsn_gui_draw(&gui, nullptr, 0, second, 1, -1, 255));
    ASSERT_TRUE(image2) << agsn_last_error();
    Image image3(agsn_gui_draw(&gui, nullptr, 0, nullptr, 0, -1, 255));
    ASSERT_TRUE(image3) << agsn_last_error();
    EXPECT_EQ(PixelAt(ArgbOf(image1.get()), 16, 1, 1), 0xFFFF0000u);
    EXPECT_EQ(PixelAt(ArgbOf(image2.get()), 16, 1, 1), 0xFF00FF00u);
    // outside the sprite, and with no sprite at all: transparent
    EXPECT_EQ(PixelAt(ArgbOf(image1.get()), 16, 10, 1) >> 24, 0u);
    EXPECT_EQ(PixelAt(ArgbOf(image3.get()), 16, 1, 1) >> 24, 0u);
}

// Where Common's GUI code draws a sprite without asking whether the set has it (a slider's background image), a
// number that the sprites lack is drawn as sprite 0; without a sprite 0, as nothing
TEST_F(EditorNativeGUI, MissingSpriteIsSpriteZero)
{
    agsn_gui gui = NormalGUI(16, 16);
    agsn_gui_control slider = Control(AGSN_GUI_SLIDER, 2, 2, 12, 4);
    slider.max_value = 10;
    slider.bg_image = 9;
    Image blue = SolidSprite(0xFF0000FFu);
    const agsn_gui_sprite sprites[1] = {{0, blue.get()}};
    Image image(agsn_gui_draw(&gui, &slider, 1, sprites, 1, -1, 255));
    ASSERT_TRUE(image) << agsn_last_error();
    EXPECT_TRUE(HasColor(ArgbOf(image.get()), 0xFF0000FFu));
    Image empty(agsn_gui_draw(&gui, &slider, 1, nullptr, 0, -1, 255));
    ASSERT_TRUE(empty) << agsn_last_error();
    EXPECT_FALSE(HasColor(ArgbOf(empty.get()), 0xFF0000FFu));
}

// Every control type, a highlighted control and the controls' opacity, in each depth; the text of a label as the
// project has it, with its escapes
TEST_F(EditorNativeGUI, EveryControlType)
{
    std::vector<agsn_gui_control> controls;
    agsn_gui_control button = Control(AGSN_GUI_BUTTON, 4, 4, 60, 16);
    button.text = "Button";
    button.color_style = AGSN_BUTTON_COLORS_DYNAMIC;
    controls.push_back(button);
    agsn_gui_control label = Control(AGSN_GUI_LABEL, 4, 24, 120, 30);
    label.text = "A label \\[ with\\nescapes \\\"";
    controls.push_back(label);
    controls.push_back(Control(AGSN_GUI_TEXTBOX, 4, 56, 80, 14));
    agsn_gui_control list = Control(AGSN_GUI_LISTBOX, 90, 56, 70, 30);
    list.selected_bg_color = 0xF800;
    controls.push_back(list);
    agsn_gui_control slider = Control(AGSN_GUI_SLIDER, 4, 90, 100, 10);
    slider.max_value = 10;
    slider.value = 4;
    controls.push_back(slider);
    agsn_gui_control inventory = Control(AGSN_GUI_INVWINDOW, 130, 4, 40, 40);
    inventory.item_width = 20;
    inventory.item_height = 20;
    controls.push_back(inventory);
    Image sprite = SolidSprite(0xFF808080u, 6, 6);
    const agsn_gui_sprite sprites[1] = {{1, sprite.get()}};
    for (const int depth : {8, 16, 32})
    {
        agsn_rgba palette[256];
        for (int i = 0; i < 256; ++i)
            palette[i] = {static_cast<uint8_t>(i), static_cast<uint8_t>(255 - i), static_cast<uint8_t>(i / 2), 255};
        ASSERT_EQ(agsn_game_setup(".", depth, 1, 1, palette), AGSN_OK);
        agsn_font_info info{};
        info.size_multiplier = 1;
        ASSERT_EQ(agsn_font_set(0, _wfn.Path(), &info, 0), AGSN_OK) << agsn_last_error();
        agsn_gui gui = NormalGUI(180, 110);
        gui.bg_color = depth == 8 ? 20 : 0x0010;
        gui.fg_color = depth == 8 ? 40 : 0xFFE0;
        Image image(agsn_gui_draw(&gui, controls.data(), static_cast<int32_t>(controls.size()), sprites, 1, 1, 128));
        ASSERT_TRUE(image) << depth << ": " << agsn_last_error();
        agsn_image_info info_out{};
        agsn_image_get_info(image.get(), &info_out);
        EXPECT_EQ(info_out.width, 180);
        EXPECT_EQ(info_out.height, 110);
        EXPECT_EQ(info_out.format, AGSN_PXFMT_A8R8G8B8);
        if (const char *dir = std::getenv("AGSN_DUMP_DIR"))
        {
            const std::vector<uint32_t> argb = ArgbOf(image.get());
            const std::string path = std::string(dir) + "/gui-" + std::to_string(depth) + ".png";
            agsn_image_save(path.c_str(), 180, 110, AGSN_PXFMT_A8R8G8B8, reinterpret_cast<const uint8_t *>(argb.data()),
                            180 * 4, nullptr, 0);
        }
    }

    // A text window with its edges
    agsn_gui window = NormalGUI(40, 40);
    window.is_text_window = 1;
    window.padding = 3;
    std::vector<agsn_gui_control> edges;
    for (int i = 0; i < 8; ++i)
    {
        agsn_gui_control edge = Control(AGSN_GUI_TEXTWINDOWEDGE, (i % 3) * 16, (i / 3) * 16, 6, 6);
        edge.image = 1;
        edges.push_back(edge);
    }
    Image text_window(agsn_gui_draw(&window, edges.data(), 8, sprites, 1, -1, 255));
    EXPECT_TRUE(text_window) << agsn_last_error();
}

TEST_F(EditorNativeGUI, Errors)
{
    agsn_gui gui = NormalGUI(16, 16);
    agsn_gui_control button = Control(AGSN_GUI_BUTTON, 0, 0, 8, 8);
    Image sprite = SolidSprite(0xFF0000FFu);
    const agsn_gui_sprite sprites[2] = {{3, sprite.get()}, {3, sprite.get()}};
    EXPECT_EQ(agsn_gui_draw(nullptr, nullptr, 0, nullptr, 0, -1, 255), nullptr);
    EXPECT_EQ(agsn_gui_draw(&gui, nullptr, 1, nullptr, 0, -1, 255), nullptr);
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, nullptr, 0, 1, 255), nullptr);
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, nullptr, 0, -1, 256), nullptr);
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, sprites, 2, -1, 255), nullptr);
    EXPECT_EQ(std::string(agsn_last_error()), "Sprite 3 is given twice.");
    const agsn_gui_sprite no_image[1] = {{3, nullptr}};
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, no_image, 1, -1, 255), nullptr);
    const uint8_t pixels24[12] = {};
    Image deep(agsn_image_create(2, 2, AGSN_PXFMT_R8G8B8, pixels24, 6, nullptr, 0));
    const agsn_gui_sprite wrong_format[1] = {{3, deep.get()}};
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, wrong_format, 1, -1, 255), nullptr);
    const agsn_gui_sprite beyond[2] = {{-1, sprite.get()}, {INT32_MAX, sprite.get()}};
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, &beyond[0], 1, -1, 255), nullptr);
    EXPECT_EQ(agsn_gui_draw(&gui, &button, 1, &beyond[1], 1, -1, 255), nullptr);
    EXPECT_STREQ(agsn_last_error(), "Unknown sprite number.");
    // a font that is not set
    agsn_gui_control label = Control(AGSN_GUI_LABEL, 0, 0, 8, 8);
    label.font = 4;
    EXPECT_EQ(agsn_gui_draw(&gui, &label, 1, nullptr, 0, -1, 255), nullptr);
    EXPECT_STREQ(agsn_last_error(), "Font 4 is not set.");
    agsn_gui_control unknown = Control(42, 0, 0, 8, 8);
    EXPECT_EQ(agsn_gui_draw(&gui, &unknown, 1, nullptr, 0, -1, 255), nullptr);
    agsn_gui empty = NormalGUI(0, 16);
    EXPECT_EQ(agsn_gui_draw(&empty, nullptr, 0, nullptr, 0, -1, 255), nullptr);
    // the sprites of a failed draw are not kept
    gui.bg_image = 3;
    const agsn_gui_sprite one[1] = {{3, sprite.get()}};
    EXPECT_EQ(agsn_gui_draw(&gui, &unknown, 1, one, 1, -1, 255), nullptr);
    Image image(agsn_gui_draw(&gui, nullptr, 0, nullptr, 0, -1, 255));
    ASSERT_TRUE(image) << agsn_last_error();
    EXPECT_EQ(ArgbOf(image.get())[0] >> 24, 0u);
}
