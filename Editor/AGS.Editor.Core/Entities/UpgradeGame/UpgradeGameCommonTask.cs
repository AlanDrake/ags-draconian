using System;
using System.Collections.Generic;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// UpgradeGameCommonTask performs any routinely updates to the Game data
    /// that do not require user's attention. This task is run implicitly
    /// whenever AGS Editor loads an older project.
    /// </summary>
    public class UpgradeGameCommonTask : UpgradeGameTaskBase
    {
        public UpgradeGameCommonTask() : base("UpgradeGameCommon")
        {
            Title = "Update Game to the new version";
            Implicit = true; // executed unconditionally
            Optional = false;
            AllowToSkipIfHadErrors = true; // ignore, but will report errors after
            RequestConfirmationOnErrors = false;
            Enabled = true;
        }

        struct CursorDefinition
        {
            public CursorRole Role;
            public bool CreateEvent;
            public string EventLabel;
            public string FunctionName;

            public CursorDefinition(CursorRole role, bool createEvt, string evtLabel, string functionName)
            {
                Role = role;
                CreateEvent = createEvt;
                EventLabel = evtLabel;
                FunctionName = functionName;
            }
        };

        /// <summary>
        /// Execute the upgrade task over the given Game project.
        /// Fills any errors or warnings into the provided "errors" collection.
        /// </summary>
        public override void Execute(Game game, IWorkProgress progress, CompileMessages errors)
        {
#pragma warning disable 0612, 0618
            int xmlVersionIndex = 0;
            if (game.SavedXmlVersionIndex.HasValue)
            {
                xmlVersionIndex = game.SavedXmlVersionIndex.Value;
            }

            if (xmlVersionIndex < 3060200 || (xmlVersionIndex >= 3999900 && xmlVersionIndex < 4000010))
            {
                game.Settings.UseOldVoiceClipNaming = true;
            }

            if (xmlVersionIndex < 3060206 || (xmlVersionIndex >= 3999900 && xmlVersionIndex < 4000014))
            {
                game.Settings.GameFPS = 40; // 40 was historical default FPS
            }

            if ((xmlVersionIndex < 3060303) || (xmlVersionIndex >= 3999900 && xmlVersionIndex < 4000024))
            {
                // HeightDefinedBy moved from global setting to a per-Font individual setting
                foreach (Font font in game.Fonts)
                {
                    font.HeightDefinedBy = game.Settings.TTFHeightDefinedBy;
                }
            }

            if ((xmlVersionIndex < 3060304) || (xmlVersionIndex >= 3999900 && xmlVersionIndex < 4000026))
            {
                // Default GUI colors are set as palette indexes. If we are upgrading from
                // the project version where we already have 32-bit colors, then remap them
                // to proper colors right away.
                bool remapNow = xmlVersionIndex >= ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_COLORS_32BIT;

                foreach (GUI gui in game.GUIs)
                {
                    foreach (GUIControl gc in gui.Controls)
                    {
                        SetDefaultColorsForGUIControls(game, gc, remapNow);

                        // Special case: buttons that had NO graphic and NO text were not drawn previously.
                        // Now they are. In order to emulate same behavior, we disable their background and border
                        if (gc is GUIButton)
                        {
                            GUIButton button = gc as GUIButton;
                            if (button.Image == 0 && string.IsNullOrEmpty(button.Text))
                            {
                                button.SolidBackground = false;
                                button.ShowBorder = false;
                            }
                        }
                    }
                }
            }

            if ((xmlVersionIndex < 3060310) || (xmlVersionIndex >= 3999900 && xmlVersionIndex < 4000029))
            {
                game.Settings.GameTextLanguage = string.Empty;

                // Removed implicit disabling of Labels in the engine, so they should be disabled
                // in the project when importing from older versions.
                foreach (GUI gui in game.GUIs)
                {
                    foreach (GUIControl gc in gui.Controls)
                    {
                        if (gc is GUILabel)
                        {
                            gc.Clickable = false;
                        }
                    }
                }

                foreach (InventoryItem item in game.InventoryItems)
                {
                    // Assign hotspot alignment depending on the old HotspotX/Y
                    item.HotspotAlignment = (item.HotspotX == 0 && item.HotspotY == 0) ?
                        FrameAlignment.MiddleCenter : FrameAlignment.TopLeft;
                }
            }       

            // Fix default border width for Labels and InventoryWindows with hidden border
            // in early 3.6.3 Beta with revamped GUI controls
            if ((xmlVersionIndex >= 3060304 && xmlVersionIndex < 3060316) ||
                    (xmlVersionIndex >= 4000026 && xmlVersionIndex < 4000031))
            {
                foreach (GUI gui in game.GUIs)
                {
                    foreach (GUIControl gc in gui.Controls)
                    {
                        if (!gc.ShowBorder && (gc is GUILabel || gc is GUIInventory))
                        {
                            gc.BorderWidth = 0;
                        }
                    }
                }
            }

            //-----------------------------------------------------------------
            // v4.0 updates
            //-----------------------------------------------------------------

            // The ScriptCompiler selection is checked at the end: there's one compiler since the
            // legacy one was removed, whatever an older project selected

            // Update all the ColorNumber property values in game
            if (xmlVersionIndex < ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_COLORS_32BIT)
            {
                RemapLegacyColorProperties(game);
            }
            else if (xmlVersionIndex < 4000014)
            {
                RemapOpaqueColorProperties(game);
            }

            // Update viewframes
            if (xmlVersionIndex < 4000012)
            {
                foreach (AGS.Types.View view in game.ViewFlatList)
                {
                    foreach (ViewLoop loop in view.Loops)
                    {
                        foreach (ViewFrame frame in loop.Frames)
                        {
                            frame.Flip = frame.Flipped ? SpriteFlipStyle.Horizontal : SpriteFlipStyle.None;
                        }
                    }
                }
            }

            // Update cursors
            if (xmlVersionIndex < 4000024)
            {
                // This is nasty, but certain standard cursors meanings and function suffixes
                // have been hardcoded by their INDEX in the object Interactions.
                // Although the labels were not hardcoded, and taken from the cursor's Name.
                CursorDefinition[] cursorDefs = new CursorDefinition[]
                {
                    new CursorDefinition(CursorRole.Walk, false, string.Empty, string.Empty), // Walk to
                    new CursorDefinition(CursorRole.Look, true, string.Empty, "Look"),
                    new CursorDefinition(CursorRole.Interact, true, string.Empty, "Interact"),
                    new CursorDefinition(CursorRole.None, true, string.Empty, "Talk"),
                    new CursorDefinition(CursorRole.UseInv, true, "Use inventory on", "UseInv"),
                    new CursorDefinition(CursorRole.None, true, string.Empty, "PickUp"),
                    new CursorDefinition(CursorRole.Pointer, false, string.Empty, string.Empty), // Pointer
                    new CursorDefinition(CursorRole.Wait, false, string.Empty, string.Empty), // Wait
                    new CursorDefinition(CursorRole.None, true, string.Empty, "Mode8"),
                    new CursorDefinition(CursorRole.None, true, string.Empty, "Mode9"),
                };

                foreach (var cursor in game.Cursors)
                {
                    if (cursor.ID < cursorDefs.Length)
                    {
                        cursor.StandardRole = cursorDefs[cursor.ID].Role;
                        cursor.CreateEvent = cursorDefs[cursor.ID].CreateEvent;
                        cursor.EventUID = game.GetNextCursorEventUID();
                        cursor.EventLabel = cursorDefs[cursor.ID].EventLabel;
                        cursor.EventFunctionName = cursorDefs[cursor.ID].FunctionName;
                    }
                }

                // Script Modules were added to object classes directly
                // (previously were in Interactions class)
                foreach (Character c in game.Characters)
                {
                    c.ScriptModule = c.Interactions.ScriptModule;
                }
                foreach (InventoryItem i in game.InventoryItems)
                {
                    i.ScriptModule = i.Interactions.ScriptModule;
                }
                // GUIs already had ScriptModule in their class, so no update is necessary
            }

            if (xmlVersionIndex < 4000033)
            {
                // We need to convert a 1-based inventory list to 0-based list.
                // But if we shift all IDs down, that might break scripts.
                // The only idea i have is to insert a dummy item with ID 0,
                // and let user decide what to do with it.
                InventoryItem dummy = new InventoryItem();
                dummy.ID = 0;
                dummy.ScriptName = ScriptNames.GetFirstAvailableScriptName(game, "iDummy");
                game.InventoryItems.Insert(0, dummy);
            }

            // The script compiler setting is obsolete (there is one compiler, agscc); a project that
            // selected another one, the legacy "AGS SCOM 3 EXT" of older projects, is told
            if (!string.IsNullOrEmpty(game.Settings.ScriptCompiler) && game.Settings.ScriptCompiler != "AGS SCOM 4")
            {
                errors.Add(new CompileWarning($"The project selected the script compiler \"{game.Settings.ScriptCompiler}\", " +
                    "which this Editor no longer has; it now uses agscc, the AGS 4 compiler. " +
                    "Scripts that only the old compiler accepted may need changes."));
            }

            System.Version editorVersion = new System.Version(AGS.Types.Version.AGS_EDITOR_VERSION);
            System.Version projectVersion = game.SavedXmlEditorVersion;
#pragma warning restore 0612, 0618

            if (projectVersion == null)
                errors.Add(new CompileInformation($"Upgraded game from an older version to {AGS.Types.Version.AGS_EDITOR_VERSION}"));
            else if (projectVersion < editorVersion)
                errors.Add(new CompileInformation($"Upgraded game from {projectVersion} to {AGS.Types.Version.AGS_EDITOR_VERSION}"));
        }

        /// <summary>
        /// Remaps historical 16-bit R6G5B6 values to proper 32-bit ARGB.
        /// </summary>
        private static void RemapLegacyColorProperties(Game game)
        {
            GameColors.RemapColorProperty remapColor = (color, isBg) => {
                return GameColors.RemapFromLegacyColorNumber(color, game.Palette, game.Settings.ColorDepth, isBg);
            };
            GameColors.RemapColorProperties(game, remapColor);
        }

        /// <summary>
        /// Remaps 32-bit RGB color number to proper 32-bit ARGB.
        /// This method has a nuance: the background colors of value 0 are treated as "transparent",
        /// while foreground colors of value 0 are treated as "black".
        /// </summary>
        private static void RemapOpaqueColorProperties(Game game)
        {
            GameColors.RemapColorProperty remapColor = (color, isBg) => {
                if (isBg && (color == 0))
                    return 0;
                return GameColors.MakeOpaque(color, game.Settings.ColorDepth);
            };
            GameColors.RemapColorProperties(game, remapColor);
        }

        /// <summary>
        /// Set default colors and control frame properties for GUI controls.
        /// </summary>
        private static void SetDefaultColorsForGUIControls(Game game, GUIControl control, bool remapOldColors)
        {
#pragma warning disable 0612, 0618
            // Remap is only necessary if we have a non palette based game
            remapOldColors &= game.Settings.ColorDepth != GameColorDepth.Palette;
            var palette = game.Palette;

            if (control is GUIButton)
            {
                GUIButton but = control as GUIButton;
                but.SolidBackground = true;
                but.ShowBorder = true;
                but.BorderWidth = 1;
                but.BackgroundColor = 7;
                but.BorderColor = 15;
                but.BorderShadeColor = 8;
                but.PaddingX = 1;
                but.PaddingY = 1;

                if (remapOldColors)
                {
                    but.BackgroundColor = GameColors.PaletteToToAgsColorNumberDirect(palette, but.BackgroundColor);
                    but.BorderColor = GameColors.PaletteToToAgsColorNumberDirect(palette, but.BorderColor);
                    but.BorderShadeColor = GameColors.PaletteToToAgsColorNumberDirect(palette, but.BorderShadeColor);
                }
            }
            else if (control is GUIListBox)
            {
                GUIListBox lbox = control as GUIListBox;
                lbox.BorderColor = lbox.TextColor;
                lbox.BorderWidth = 1;
            }
            else if (control is GUISlider)
            {
                GUISlider slider = control as GUISlider;
                slider.ShowBorder = true;
                slider.SolidBackground = true;
                slider.BorderWidth = 1;
                slider.BackgroundColor = 16;
                slider.BorderColor = 15;
                slider.HandleColor = 7;
                slider.BorderShadeColor = 8;

                if (remapOldColors)
                {
                    slider.BackgroundColor = GameColors.PaletteToToAgsColorNumberDirect(palette, slider.BackgroundColor);
                    slider.BorderColor = GameColors.PaletteToToAgsColorNumberDirect(palette, slider.BorderColor);
                    slider.HandleColor = GameColors.PaletteToToAgsColorNumberDirect(palette, slider.HandleColor);
                    slider.BorderShadeColor = GameColors.PaletteToToAgsColorNumberDirect(palette, slider.BorderShadeColor);
                }
            }
            else if (control is GUITextBox)
            {
                GUITextBox tbox = control as GUITextBox;
                tbox.BorderColor = tbox.TextColor;
                tbox.BorderWidth = 1;
                tbox.PaddingX = 1;
                tbox.PaddingY = 1;
            }
#pragma warning restore 0612, 0618
        }
    }
}
