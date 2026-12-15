using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The preview of a GUI as the editor's GUI pane shows it at scale 1, drawn by ags_editor_native for the game of
    /// NativeFonts.Setup: the GUI and its controls flattened as the editor's native bridge converts them
    /// (ConvertGUIToBinaryFormat), the sprites that they show given by the caller. A failed call throws an
    /// AGSEditorException with the library's text.
    /// </summary>
    public static class NativeGUIPreview
    {
        /// <summary>
        /// The numbers of the sprites that the GUI and its controls show: the GUI's background image, a button's three
        /// images, a slider's handle and background images, a text window's edges; and sprite 0, which a missing sprite
        /// is drawn as where the engine's GUI code does not ask whether a sprite exists. Negative numbers are left out.
        /// </summary>
        public static SortedSet<int> SpritesOf(GUI gui)
        {
            var numbers = new SortedSet<int> { 0, gui.BackgroundImage };
            foreach (GUIControl control in gui.Controls)
            {
                var button = control as GUIButton;
                var slider = control as GUISlider;
                var edge = control as GUITextWindowEdge;
                if (button != null)
                {
                    numbers.Add(button.Image);
                    numbers.Add(button.MouseoverImage);
                    numbers.Add(button.PushedImage);
                }
                else if (slider != null)
                {
                    numbers.Add(slider.HandleImage);
                    numbers.Add(slider.BackgroundImage);
                }
                else if (edge != null)
                {
                    numbers.Add(edge.Image);
                }
            }
            numbers.RemoveWhere(n => n < 0);
            return numbers;
        }

        /// <summary>
        /// Draws the GUI: an A8R8G8B8 image of its size with alpha, before the pane's background. sprites are the
        /// sprites that it shows, by number, as the front end holds them (one that is not saved yet too): Indexed8 of
        /// the game's palette, R5G6B5 or A8R8G8B8. Where the engine's GUI code draws a sprite without asking whether it
        /// exists (a slider's background image), a number missing from sprites is drawn as sprite 0, if sprites has
        /// it. highlightControl is an index of gui.Controls or -1; controlOpacity (0 to 255) is the controls'. Every
        /// font that a control uses must be set (NativeFonts.Set). The caller disposes the result.
        /// </summary>
        public static NativeImage Draw(GUI gui, IDictionary<int, NativeImage> sprites, int highlightControl,
            int controlOpacity)
        {
            AgsnGui desc = Flatten(gui);
            AgsnGuiControl[] controls = FlattenControls(gui);
            var spriteRows = new AgsnGuiSprite[sprites != null ? sprites.Count : 0];
            var held = new List<NativeImageHandle>();
            try
            {
                int i = 0;
                foreach (KeyValuePair<int, NativeImage> sprite in sprites ?? new Dictionary<int, NativeImage>())
                {
                    if (sprite.Value == null)
                    {
                        throw new ArgumentException("Sprite " + sprite.Key + " has no image.");
                    }
                    // The struct holds the image's address: the handle is kept alive and open for the call
                    NativeImageHandle handle = sprite.Value.Handle;
                    bool added = false;
                    handle.DangerousAddRef(ref added);
                    if (added)
                    {
                        held.Add(handle);
                    }
                    spriteRows[i++] = new AgsnGuiSprite { Number = sprite.Key, Image = handle.DangerousGetHandle() };
                }
                return new NativeImage(NativeApi.Check(NativeApi.agsn_gui_draw(ref desc, controls, controls.Length,
                    spriteRows, spriteRows.Length, highlightControl, controlOpacity)));
            }
            finally
            {
                foreach (NativeImageHandle handle in held)
                {
                    handle.DangerousRelease();
                }
                FreeTexts(controls);
            }
        }

        private static void FreeTexts(AgsnGuiControl[] controls)
        {
            foreach (AgsnGuiControl control in controls)
            {
                if (control.Text != IntPtr.Zero)
                {
                    Marshal.FreeHGlobal(control.Text);
                }
            }
        }

        internal static AgsnGui Flatten(GUI gui)
        {
            var desc = new AgsnGui { BgColor = gui.BackgroundColor, BgImage = gui.BackgroundImage };
            var normal = gui as NormalGUI;
            if (normal != null)
            {
                desc.X = normal.Left;
                desc.Y = normal.Top;
                desc.Width = normal.Width;
                desc.Height = normal.Height;
                desc.Clickable = normal.Clickable ? 1 : 0;
                desc.Visible = normal.Visible ? 1 : 0;
                desc.PopupY = normal.PopupYPos;
                desc.PopupStyle = (int)normal.PopupStyle;
                desc.ZOrder = normal.ZOrder;
                desc.FgColor = normal.BorderColor;
                desc.Opacity = normal.Opacity;
            }
            else
            {
                var window = (TextWindowGUI)gui;
                desc.IsTextWindow = 1;
                desc.Width = window.EditorWidth;
                desc.Height = window.EditorHeight;
                desc.Padding = window.Padding;
                desc.FgColor = window.TextColor;
            }
            return desc;
        }

        // The controls in the GUI's order; a text is copied into unmanaged memory, which Draw frees
        internal static AgsnGuiControl[] FlattenControls(GUI gui)
        {
            var controls = new AgsnGuiControl[gui.Controls.Count];
            try
            {
                for (int i = 0; i < controls.Length; ++i)
                {
                    controls[i] = FlattenControl(gui.Controls[i]);
                }
            }
            catch
            {
                FreeTexts(controls);
                throw;
            }
            return controls;
        }

        private static AgsnGuiControl FlattenControl(GUIControl control)
        {
            var c = new AgsnGuiControl
            {
                Id = control.ID, ZOrder = control.ZOrder, X = control.Left, Y = control.Top,
                Width = control.Width, Height = control.Height,
                SolidBackground = control.SolidBackground ? 1 : 0, ShowBorder = control.ShowBorder ? 1 : 0,
                BackColor = control.BackgroundColor, BorderColor = control.BorderColor,
                BorderWidth = control.BorderWidth, PaddingX = control.PaddingX, PaddingY = control.PaddingY,
            };
            var button = control as GUIButton;
            var label = control as GUILabel;
            var textBox = control as GUITextBox;
            var listBox = control as GUIListBox;
            var slider = control as GUISlider;
            var inventory = control as GUIInventory;
            var edge = control as GUITextWindowEdge;
            if (button != null)
            {
                c.Type = NativeApi.AGSN_GUI_BUTTON;
                c.BorderShadeColor = button.BorderShadeColor;
                c.TextColor = button.TextColor;
                c.TextOutlineColor = button.TextOutlineColor;
                c.MouseoverBackColor = button.MouseOverBackgroundColor;
                c.PushedBackColor = button.PushedBackgroundColor;
                c.MouseoverBorderColor = button.MouseOverBorderColor;
                c.PushedBorderColor = button.PushedBorderColor;
                c.MouseoverTextColor = button.MouseOverTextColor;
                c.PushedTextColor = button.PushedTextColor;
                c.ColorStyle = (int)button.ColorStyle;
                c.Font = button.Font;
                c.Image = button.Image;
                c.MouseoverImage = button.MouseoverImage;
                c.PushedImage = button.PushedImage;
                c.TextAlignment = (int)button.TextAlignment;
                c.WrapText = button.WrapText ? 1 : 0;
                c.ClipImage = button.ClipImage ? 1 : 0;
                c.Text = NativeApi.ToUtf8(button.Text);
            }
            else if (label != null)
            {
                c.Type = NativeApi.AGSN_GUI_LABEL;
                c.TextColor = label.TextColor;
                c.TextOutlineColor = label.TextOutlineColor;
                c.Font = label.Font;
                c.TextAlignment = (int)label.TextAlignment;
                c.Text = NativeApi.ToUtf8(label.Text);
            }
            else if (textBox != null)
            {
                c.Type = NativeApi.AGSN_GUI_TEXTBOX;
                c.TextColor = textBox.TextColor;
                c.TextOutlineColor = textBox.TextOutlineColor;
                c.Font = textBox.Font;
                c.TextAlignment = (int)textBox.TextAlignment;
            }
            else if (listBox != null)
            {
                c.Type = NativeApi.AGSN_GUI_LISTBOX;
                c.TextColor = listBox.TextColor;
                c.TextOutlineColor = listBox.TextOutlineColor;
                c.Font = listBox.Font;
                c.SelectedTextColor = listBox.SelectedTextColor;
                c.SelectedBgColor = listBox.SelectedBackgroundColor;
                c.TextAlignment = (int)listBox.TextAlignment;
                c.Translated = listBox.Translated ? 1 : 0;
                c.ShowArrows = listBox.ShowScrollArrows ? 1 : 0;
            }
            else if (slider != null)
            {
                c.Type = NativeApi.AGSN_GUI_SLIDER;
                c.MinValue = slider.MinValue;
                c.MaxValue = slider.MaxValue;
                c.Value = slider.Value;
                c.HandleImage = slider.HandleImage;
                c.HandleOffset = slider.HandleOffset;
                c.HandleColor = slider.HandleColor;
                c.BorderShadeColor = slider.BorderShadeColor;
                c.BgImage = slider.BackgroundImage;
            }
            else if (inventory != null)
            {
                c.Type = NativeApi.AGSN_GUI_INVWINDOW;
                c.CharacterId = inventory.CharacterID;
                c.ItemWidth = inventory.ItemWidth;
                c.ItemHeight = inventory.ItemHeight;
            }
            else if (edge != null)
            {
                c.Type = NativeApi.AGSN_GUI_TEXTWINDOWEDGE;
                c.Image = edge.Image;
            }
            else
            {
                throw new ArgumentException("Unknown GUI control " + control.GetType().Name + ".");
            }
            return c;
        }
    }
}
