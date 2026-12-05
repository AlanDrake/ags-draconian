using AGS.Types;
using NUnit.Framework;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// Pins of UpgradeGameCommonTask, the upgrade that the editor runs on every project it opens
    /// (docs/refactor/PLAN.md 6.6): the safety net before the editor's load and upgrade logic moves out
    /// of its UI classes.
    ///
    /// Each test takes the sample game (Tools/test/data/Game.agf), gives it the state of an older
    /// project where the step under test reads one, and sets the version index that the editor gives
    /// the project (AGSEditor.LoadGameFile: from 4.0.0.20 on, derived from the format version, 4.0.0.31
    /// giving 4000031); then checks what the step changed, and that a project at the version that
    /// brought the change is left alone. The editor opens projects from index 3999901 on
    /// (ProjectVersion.LOWEST_SUPPORTED_VERSION_INDEX): the task's steps for older projects cannot run
    /// and are not tested.
    ///
    /// Static state: a project older than 4.0.0.33 makes AGSEditor.Instance (the step that inserts an
    /// inventory item names it through it), whose static constructor registers the build targets and
    /// sets the invariant culture for the process; loading the game sets the interaction schema and
    /// Script.TextEncoding.
    /// </summary>
    [TestFixture]
    public class UpgradeGameCommonTaskTests
    {
        // 4.0.0.34, the format of the sample
        private const int CurrentIndex = 4000034;

        private class NoProgress : IWorkProgress
        {
            public int? Total { get; set; }
            public int? Current { get; set; }
            public string Message { get; set; }
            public bool AutoFormatProgress { get; set; }

            public void SetProgress(int current, string message)
            {
            }

            public void SetProgress(int total, int current, string message, bool autoFormatProgress)
            {
            }
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        private static int Argb(uint color) => unchecked((int)color);

        // The sample game, as a project saved at the given version index by the editor of that version
        private static Game LoadSample(int versionIndex)
        {
            Game game = ProjectSamples.LoadGame();
            game.SavedXmlVersionIndex = versionIndex;
            game.SavedXmlEditorVersion = new System.Version(versionIndex / 1000000, versionIndex / 10000 % 100,
                versionIndex / 100 % 100, versionIndex % 100);
            return game;
        }

        private static CompileMessages Upgrade(Game game)
        {
            var messages = new CompileMessages();
            new UpgradeGameCommonTask().Execute(game, new NoProgress(), messages);
            return messages;
        }

        // The steps tested here report nothing; the task tells only that it upgraded the project
        private static void UpgradeWithoutWarnings(Game game)
        {
            CompileMessages messages = Upgrade(game);
            Assert.That(messages.Where(m => !(m is CompileInformation)), Is.Empty);
        }

        private static T Control<T>(Game game) where T : GUIControl
        {
            return game.GUIs.SelectMany(g => g.Controls).OfType<T>().First();
        }

#pragma warning disable 0612, 0618 // the obsolete properties that older projects set

        //-----------------------------------------------------------------
        // Every project
        //-----------------------------------------------------------------

        [Test]
        public void ACurrentProjectComesOutAsItWentIn()
        {
            Game game = ProjectSamples.LoadGame();
            // as AGSEditor.LoadGameFile gives it
            game.SavedXmlVersionIndex = ProjectVersion.Check(game.SavedXmlVersion, null, game.SavedXmlEditorVersion.ToString());
            Assert.AreEqual(CurrentIndex, game.SavedXmlVersionIndex);
            string before = ProjectSamples.WriteIndented(w => game.ToXml(w));

            CompileMessages messages = Upgrade(game);

            Assert.That(messages, Is.Empty);
            string after = ProjectSamples.WriteIndented(w => game.ToXml(w));
            if (before != after)
            {
                Assert.Fail("The upgrade changed a project of the current format:\n"
                    + ProjectSamples.FirstDifferences(before, after));
            }
        }

        [Test]
        public void AnotherScriptCompilerIsWarnedAbout()
        {
            Game game = LoadSample(CurrentIndex);
            game.Settings.ScriptCompiler = "AGS SCOM 3 EXT";

            CompileMessages messages = Upgrade(game);

            Assert.AreEqual(1, messages.Count);
            Assert.IsInstanceOf<CompileWarning>(messages[0]);
            StringAssert.Contains("\"AGS SCOM 3 EXT\"", messages[0].Message);
            Assert.AreEqual("AGS SCOM 3 EXT", game.Settings.ScriptCompiler);
        }

        [TestCase(null)]
        [TestCase("")]
        [TestCase("AGS SCOM 4")]
        public void TheAgs4ScriptCompilerIsNotWarnedAbout(string compiler)
        {
            Game game = LoadSample(CurrentIndex);
            game.Settings.ScriptCompiler = compiler;

            Assert.That(Upgrade(game), Is.Empty);
        }

        [Test]
        public void AnUpgradeFromAnOlderEditorIsReported()
        {
            Game game = LoadSample(CurrentIndex);
            game.SavedXmlEditorVersion = new System.Version(4, 0, 0, 20);

            CompileMessages messages = Upgrade(game);

            Assert.AreEqual(1, messages.Count);
            Assert.IsInstanceOf<CompileInformation>(messages[0]);
            Assert.AreEqual("Upgraded game from 4.0.0.20 to " + AGS.Types.Version.AGS_EDITOR_VERSION, messages[0].Message);
        }

        [Test]
        public void AnUpgradeFromAnUnknownEditorIsReported()
        {
            Game game = LoadSample(CurrentIndex);
            game.SavedXmlEditorVersion = null;

            CompileMessages messages = Upgrade(game);

            Assert.AreEqual(1, messages.Count);
            Assert.IsInstanceOf<CompileInformation>(messages[0]);
            Assert.AreEqual("Upgraded game from an older version to " + AGS.Types.Version.AGS_EDITOR_VERSION,
                messages[0].Message);
        }

        [TestCase("4.0.0.34")]
        [TestCase("4.0.1.0")]
        public void AProjectOfThisOrANewerEditorIsNotReported(string editorVersion)
        {
            Game game = LoadSample(CurrentIndex);
            game.SavedXmlEditorVersion = new System.Version(editorVersion);

            Assert.That(Upgrade(game), Is.Empty);
        }

        //-----------------------------------------------------------------
        // Settings
        //-----------------------------------------------------------------

        [TestCase(3999901)]
        [TestCase(4000009)]
        public void OldVoiceClipNamingIsKeptBefore4_0_0_10(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            Assert.IsFalse(game.Settings.UseOldVoiceClipNaming);

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(game.Settings.UseOldVoiceClipNaming);
        }

        [TestCase(4000010)]
        [TestCase(CurrentIndex)]
        public void NewVoiceClipNamingIsKeptFrom4_0_0_10(int versionIndex)
        {
            Game game = LoadSample(versionIndex);

            UpgradeWithoutWarnings(game);

            Assert.IsFalse(game.Settings.UseOldVoiceClipNaming);
        }

        [TestCase(3999901)]
        [TestCase(4000013)]
        public void GameSpeedBecomesTheHistorical40FpsBefore4_0_0_14(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            Assert.AreEqual(60, game.Settings.GameFPS);

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(40, game.Settings.GameFPS);
        }

        [Test]
        public void GameSpeedIsKeptFrom4_0_0_14()
        {
            Game game = LoadSample(4000014);

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(60, game.Settings.GameFPS);
        }

        [TestCase(3999901)]
        [TestCase(4000023)]
        public void FontsTakeTheGameWideHeightDefinitionBefore4_0_0_24(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            game.Settings.TTFHeightDefinedBy = FontHeightDefinition.PixelHeight;
            Assert.IsTrue(game.Fonts.All(f => f.HeightDefinedBy == FontHeightDefinition.NominalHeight));

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(game.Fonts.All(f => f.HeightDefinedBy == FontHeightDefinition.PixelHeight));
        }

        [Test]
        public void FontsKeepTheirHeightDefinitionFrom4_0_0_24()
        {
            Game game = LoadSample(4000024);
            game.Settings.TTFHeightDefinedBy = FontHeightDefinition.PixelHeight;

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(game.Fonts.All(f => f.HeightDefinedBy == FontHeightDefinition.NominalHeight));
        }

        [TestCase(3999901)]
        [TestCase(4000028)]
        public void GameTextLanguageIsClearedBefore4_0_0_29(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            Assert.AreEqual("en_US", game.Settings.GameTextLanguage);

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(string.Empty, game.Settings.GameTextLanguage);
        }

        //-----------------------------------------------------------------
        // GUI controls
        //-----------------------------------------------------------------

        // The sample's palette: entry 7 is 168,168,168, entry 8 84,84,84, entry 15 252,252,252, entry 16
        // 0,0,0; at index 4000009 and later the step writes them as opaque ARGB at once, below it they
        // are palette indexes that the legacy color remap turns into the same ARGB

        [TestCase(3999901)]
        [TestCase(4000008)]
        [TestCase(4000009)]
        [TestCase(4000025)]
        public void ButtonsGetTheOldDefaultLookBefore4_0_0_26(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUIButton button = Control<GUIButton>(game);
            Assert.IsNotEmpty(button.Text);
            button.SolidBackground = false;
            button.ShowBorder = false;
            button.BorderWidth = 3;
            button.BackgroundColor = Argb(0xFF102030);
            button.BorderColor = Argb(0xFF102030);
            button.BorderShadeColor = Argb(0xFF102030);
            button.PaddingX = 4;
            button.PaddingY = 5;

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(button.SolidBackground);
            Assert.IsTrue(button.ShowBorder);
            Assert.AreEqual(1, button.BorderWidth);
            Assert.AreEqual(Argb(0xFFA8A8A8), button.BackgroundColor);
            Assert.AreEqual(Argb(0xFFFCFCFC), button.BorderColor);
            Assert.AreEqual(Argb(0xFF545454), button.BorderShadeColor);
            Assert.AreEqual(1, button.PaddingX);
            Assert.AreEqual(1, button.PaddingY);
        }

        [TestCase(3999901)]
        [TestCase(4000025)]
        public void ButtonsWithNeitherImageNorTextLoseBackgroundAndBorderBefore4_0_0_26(int versionIndex)
        {
            // Such buttons were not drawn before; the step keeps them invisible
            Game game = LoadSample(versionIndex);
            GUIButton button = Control<GUIButton>(game);
            Assert.AreEqual(0, button.Image);
            button.Text = string.Empty;

            UpgradeWithoutWarnings(game);

            Assert.IsFalse(button.SolidBackground);
            Assert.IsFalse(button.ShowBorder);
            Assert.AreEqual(1, button.BorderWidth);
        }

        [TestCase(4000025)]
        public void ButtonsWithAnImageKeepBackgroundAndBorderBefore4_0_0_26(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUIButton button = Control<GUIButton>(game);
            button.Text = string.Empty;
            button.Image = 1;

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(button.SolidBackground);
            Assert.IsTrue(button.ShowBorder);
        }

        [TestCase(4000008)]
        [TestCase(4000025)]
        public void ListBoxesAndTextBoxesGetABorderOfTheirTextColorBefore4_0_0_26(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUIListBox listBox = Control<GUIListBox>(game);
            listBox.TextColor = Argb(0xFF102030);
            listBox.BorderColor = Argb(0xFF000000);
            listBox.BorderWidth = 3;
            GUITextBox textBox = Control<GUITextBox>(game);
            textBox.TextColor = Argb(0xFF405060);
            textBox.BorderColor = Argb(0xFF000000);
            textBox.BorderWidth = 3;
            textBox.PaddingX = 4;
            textBox.PaddingY = 5;

            UpgradeWithoutWarnings(game);

            // below 4000009 the legacy color remap then changes both colors alike
            Assert.AreEqual(listBox.TextColor, listBox.BorderColor);
            Assert.AreEqual(1, listBox.BorderWidth);
            Assert.AreEqual(textBox.TextColor, textBox.BorderColor);
            Assert.AreEqual(1, textBox.BorderWidth);
            Assert.AreEqual(1, textBox.PaddingX);
            Assert.AreEqual(1, textBox.PaddingY);
        }

        [TestCase(4000009)]
        [TestCase(4000025)]
        public void SlidersGetTheOldDefaultLookBefore4_0_0_26(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUISlider slider = Control<GUISlider>(game);
            slider.ShowBorder = false;
            slider.SolidBackground = false;
            slider.BorderWidth = 3;
            slider.BackgroundColor = Argb(0xFF102030);
            slider.BorderColor = Argb(0xFF102030);
            slider.HandleColor = Argb(0xFF102030);
            slider.BorderShadeColor = Argb(0xFF102030);

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(slider.ShowBorder);
            Assert.IsTrue(slider.SolidBackground);
            Assert.AreEqual(1, slider.BorderWidth);
            Assert.AreEqual(Argb(0xFF000000), slider.BackgroundColor);
            Assert.AreEqual(Argb(0xFFFCFCFC), slider.BorderColor);
            Assert.AreEqual(Argb(0xFFA8A8A8), slider.HandleColor);
            Assert.AreEqual(Argb(0xFF545454), slider.BorderShadeColor);
        }

        [TestCase(4000008)]
        [TestCase(4000025)]
        public void PaletteGamesGetTheOldDefaultColorsAsPaletteIndexes(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            game.Settings.ColorDepth = GameColorDepth.Palette;
            GUIButton button = Control<GUIButton>(game);
            GUISlider slider = Control<GUISlider>(game);

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(7, button.BackgroundColor);
            Assert.AreEqual(15, button.BorderColor);
            Assert.AreEqual(8, button.BorderShadeColor);
            Assert.AreEqual(16, slider.BackgroundColor);
            Assert.AreEqual(15, slider.BorderColor);
            Assert.AreEqual(7, slider.HandleColor);
            Assert.AreEqual(8, slider.BorderShadeColor);
        }

        [TestCase(4000026)]
        [TestCase(CurrentIndex)]
        public void GuiControlsKeepTheirLookFrom4_0_0_26(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUIButton button = Control<GUIButton>(game);
            button.Text = string.Empty;
            button.BorderWidth = 3;
            button.BackgroundColor = Argb(0xFF102030);
            button.PaddingX = 4;
            GUIListBox listBox = Control<GUIListBox>(game);
            listBox.BorderColor = Argb(0xFF405060);
            listBox.BorderWidth = 3;
            GUITextBox textBox = Control<GUITextBox>(game);
            textBox.BorderWidth = 3;
            textBox.PaddingY = 5;
            GUISlider slider = Control<GUISlider>(game);
            slider.HandleColor = Argb(0xFF102030);
            slider.ShowBorder = false;

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(button.SolidBackground);
            Assert.IsTrue(button.ShowBorder);
            Assert.AreEqual(3, button.BorderWidth);
            Assert.AreEqual(Argb(0xFF102030), button.BackgroundColor);
            Assert.AreEqual(4, button.PaddingX);
            Assert.AreEqual(Argb(0xFF405060), listBox.BorderColor);
            Assert.AreEqual(3, listBox.BorderWidth);
            Assert.AreEqual(3, textBox.BorderWidth);
            Assert.AreEqual(5, textBox.PaddingY);
            Assert.AreEqual(Argb(0xFF102030), slider.HandleColor);
            Assert.IsFalse(slider.ShowBorder);
        }

        [TestCase(3999901)]
        [TestCase(4000028)]
        public void LabelsStopBeingClickableBefore4_0_0_29(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUILabel label = Control<GUILabel>(game);
            Assert.IsTrue(label.Clickable);
            GUIButton button = Control<GUIButton>(game);

            UpgradeWithoutWarnings(game);

            Assert.IsFalse(label.Clickable);
            Assert.IsTrue(button.Clickable);
        }

        [TestCase(4000026)]
        [TestCase(4000030)]
        public void HiddenBordersOfLabelsAndInventoryWindowsGetNoWidthFrom4_0_0_26To4_0_0_30(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUILabel label = Control<GUILabel>(game);
            label.ShowBorder = false;
            label.BorderWidth = 2;
            GUIInventory inventory = Control<GUIInventory>(game);
            inventory.ShowBorder = false;
            inventory.BorderWidth = 2;
            GUITextBox textBox = Control<GUITextBox>(game);
            textBox.ShowBorder = false;
            textBox.BorderWidth = 2;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(0, label.BorderWidth);
            Assert.AreEqual(0, inventory.BorderWidth);
            Assert.AreEqual(2, textBox.BorderWidth, "only labels and inventory windows");
        }

        [TestCase(4000026)]
        [TestCase(4000030)]
        public void ShownBordersOfLabelsAndInventoryWindowsKeepTheirWidth(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUILabel label = Control<GUILabel>(game);
            label.ShowBorder = true;
            label.BorderWidth = 2;
            GUIInventory inventory = Control<GUIInventory>(game);
            inventory.ShowBorder = true;
            inventory.BorderWidth = 2;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(2, label.BorderWidth);
            Assert.AreEqual(2, inventory.BorderWidth);
        }

        [TestCase(4000025)]
        [TestCase(4000031)]
        public void HiddenBordersKeepTheirWidthOutside4_0_0_26To4_0_0_30(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            GUILabel label = Control<GUILabel>(game);
            label.ShowBorder = false;
            label.BorderWidth = 2;
            GUIInventory inventory = Control<GUIInventory>(game);
            inventory.ShowBorder = false;
            inventory.BorderWidth = 2;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(2, label.BorderWidth);
            Assert.AreEqual(2, inventory.BorderWidth);
        }

        [Test]
        public void LanguageLabelsAndInventoryHotspotsAreKeptFrom4_0_0_29()
        {
            Game game = LoadSample(4000029);
            InventoryItem item = game.InventoryItems.Last();
            item.HotspotAlignment = FrameAlignment.BottomRight;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual("en_US", game.Settings.GameTextLanguage);
            Assert.IsTrue(Control<GUILabel>(game).Clickable);
            Assert.AreEqual(FrameAlignment.BottomRight, item.HotspotAlignment);
        }

        //-----------------------------------------------------------------
        // Colors
        //-----------------------------------------------------------------

        [TestCase(3999901)]
        [TestCase(4000008)]
        public void LegacyColorNumbersBecomeArgbBefore4_0_0_9(int versionIndex)
        {
            // A legacy number is a palette index from 1 to 31, R5G6B5 above; 0 is transparent for a
            // background and black for anything else
            Game game = LoadSample(versionIndex);
            game.Settings.InventoryHotspotMarkerCrosshairColor = 0;
            game.Settings.InventoryHotspotMarkerDotColor = 4;
            foreach (Character character in game.Characters)
                character.SpeechColor = 0xF800;
            NormalGUI gui = game.GUIs.OfType<NormalGUI>().First();
            gui.BackgroundColor = 0;
            gui.BorderColor = 0x07E0;
            TextWindowGUI textWindow = game.GUIs.OfType<TextWindowGUI>().First();
            textWindow.TextColor = 15;
            GUILabel label = Control<GUILabel>(game);
            label.TextColor = 0xF81F;
            label.BackgroundColor = 0;
            GUIListBox listBox = Control<GUIListBox>(game);
            listBox.SelectedBackgroundColor = 0;
            listBox.SelectedTextColor = 0;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(Argb(0xFF000000), game.Settings.InventoryHotspotMarkerCrosshairColor);
            Assert.AreEqual(Argb(0xFFA80000), game.Settings.InventoryHotspotMarkerDotColor); // palette entry 4
            Assert.IsTrue(game.Characters.All(c => c.SpeechColor == Argb(0xFFFF0000)));
            Assert.AreEqual(0, gui.BackgroundColor);
            Assert.AreEqual(Argb(0xFF00FF00), gui.BorderColor);
            Assert.AreEqual(Argb(0xFFFCFCFC), textWindow.TextColor); // palette entry 15
            Assert.AreEqual(Argb(0xFFFF00FF), label.TextColor);
            // a control's BackgroundColor is remapped as a foreground color (Tasks.RemapColorProperties)
            Assert.AreEqual(Argb(0xFF000000), label.BackgroundColor);
            Assert.AreEqual(0, listBox.SelectedBackgroundColor);
            Assert.AreEqual(Argb(0xFF000000), listBox.SelectedTextColor);
        }

        [Test]
        public void PaletteGamesKeepLegacyColorNumbersBefore4_0_0_9()
        {
            Game game = LoadSample(4000008);
            game.Settings.ColorDepth = GameColorDepth.Palette;
            foreach (Character character in game.Characters)
                character.SpeechColor = 12;
            GUILabel label = Control<GUILabel>(game);
            label.TextColor = 0;

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(game.Characters.All(c => c.SpeechColor == 12));
            Assert.AreEqual(0, label.TextColor);
        }

        [TestCase(4000009)]
        [TestCase(4000013)]
        public void ColorsBecomeOpaqueFrom4_0_0_9To4_0_0_13(int versionIndex)
        {
            // 0 stays transparent for a background, and becomes black for anything else
            Game game = LoadSample(versionIndex);
            game.Settings.InventoryHotspotMarkerCrosshairColor = 0;
            game.Settings.InventoryHotspotMarkerDotColor = 0x00A80000;
            foreach (Character character in game.Characters)
                character.SpeechColor = 0x00A80000;
            NormalGUI gui = game.GUIs.OfType<NormalGUI>().First();
            gui.BackgroundColor = 0;
            gui.BorderColor = 0x00102030;
            GUILabel label = Control<GUILabel>(game);
            label.TextColor = 0x00123456;
            label.BackgroundColor = 0;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(Argb(0xFF000000), game.Settings.InventoryHotspotMarkerCrosshairColor);
            Assert.AreEqual(Argb(0xFFA80000), game.Settings.InventoryHotspotMarkerDotColor);
            Assert.IsTrue(game.Characters.All(c => c.SpeechColor == Argb(0xFFA80000)));
            Assert.AreEqual(0, gui.BackgroundColor);
            Assert.AreEqual(Argb(0xFF102030), gui.BorderColor);
            Assert.AreEqual(Argb(0xFF123456), label.TextColor);
            Assert.AreEqual(Argb(0xFF000000), label.BackgroundColor);
        }

        [Test]
        public void PaletteGamesKeepTheirColorsFrom4_0_0_9To4_0_0_13()
        {
            Game game = LoadSample(4000009);
            game.Settings.ColorDepth = GameColorDepth.Palette;
            foreach (Character character in game.Characters)
                character.SpeechColor = 12;

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(game.Characters.All(c => c.SpeechColor == 12));
        }

        [Test]
        public void ColorsAreKeptFrom4_0_0_14()
        {
            Game game = LoadSample(4000014);
            game.Settings.InventoryHotspotMarkerCrosshairColor = 0;
            foreach (Character character in game.Characters)
                character.SpeechColor = 0x00A80000;
            GUILabel label = Control<GUILabel>(game);
            label.TextColor = 0x00123456;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(0, game.Settings.InventoryHotspotMarkerCrosshairColor);
            Assert.IsTrue(game.Characters.All(c => c.SpeechColor == 0x00A80000));
            Assert.AreEqual(0x00123456, label.TextColor);
        }

        //-----------------------------------------------------------------
        // Views, cursors, characters and inventory items
        //-----------------------------------------------------------------

        [TestCase(3999901)]
        [TestCase(4000011)]
        public void ViewFramesTakeTheirFlipFromTheOldFlippedBefore4_0_0_12(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            ViewFrame flipped = game.ViewFlatList[0].Loops[0].Frames[0];
            flipped.Flipped = true;
            ViewFrame notFlipped = game.ViewFlatList[1].Loops[0].Frames[1];
            notFlipped.Flipped = false;
            notFlipped.Flip = SpriteFlipStyle.Vertical;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(SpriteFlipStyle.Horizontal, flipped.Flip);
            Assert.AreEqual(SpriteFlipStyle.None, notFlipped.Flip);
        }

        [Test]
        public void ViewFramesKeepTheirFlipFrom4_0_0_12()
        {
            Game game = LoadSample(4000012);
            ViewFrame frame = game.ViewFlatList[0].Loops[0].Frames[0];
            frame.Flipped = true;
            frame.Flip = SpriteFlipStyle.Vertical;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(SpriteFlipStyle.Vertical, frame.Flip);
        }

        // Cursors 0 to 10 as a project before 4.0.0.24 loads them: no role and no event
        private static void SetOldCursors(Game game)
        {
            game.Cursors.Clear();
            for (int id = 0; id <= 10; ++id)
                game.Cursors.Add(new MouseCursor(id, "Mode" + id));
        }

        [Test]
        public void CursorsGetTheStandardRolesAndEventsOfTheirIdBefore4_0_0_24()
        {
            Game game = LoadSample(4000023);
            SetOldCursors(game);
            Assert.AreEqual(10, game.Settings.CursorEventIndexer);

            UpgradeWithoutWarnings(game);

            var expected = new[]
            {
                new { Role = CursorRole.Walk, CreateEvent = false, Label = "", Function = "" },
                new { Role = CursorRole.Look, CreateEvent = true, Label = "", Function = "Look" },
                new { Role = CursorRole.Interact, CreateEvent = true, Label = "", Function = "Interact" },
                new { Role = CursorRole.None, CreateEvent = true, Label = "", Function = "Talk" },
                new { Role = CursorRole.UseInv, CreateEvent = true, Label = "Use inventory on", Function = "UseInv" },
                new { Role = CursorRole.None, CreateEvent = true, Label = "", Function = "PickUp" },
                new { Role = CursorRole.Pointer, CreateEvent = false, Label = "", Function = "" },
                new { Role = CursorRole.Wait, CreateEvent = false, Label = "", Function = "" },
                new { Role = CursorRole.None, CreateEvent = true, Label = "", Function = "Mode8" },
                new { Role = CursorRole.None, CreateEvent = true, Label = "", Function = "Mode9" },
            };
            for (int id = 0; id < expected.Length; ++id)
            {
                MouseCursor cursor = game.Cursors[id];
                Assert.AreEqual(expected[id].Role, cursor.StandardRole, "cursor " + id);
                Assert.AreEqual(expected[id].CreateEvent, cursor.CreateEvent, "cursor " + id);
                Assert.AreEqual(expected[id].Label, cursor.EventLabel, "cursor " + id);
                Assert.AreEqual(expected[id].Function, cursor.EventFunctionName, "cursor " + id);
                // new UIDs from the game's counter, which was at 10
                Assert.AreEqual(string.Format("Curs{0:0000}", 11 + id), cursor.EventUID, "cursor " + id);
            }
            Assert.AreEqual(20, game.Settings.CursorEventIndexer);
            // the table has no entry for an ID from 10 on
            MouseCursor last = game.Cursors[10];
            Assert.AreEqual(CursorRole.None, last.StandardRole);
            Assert.IsFalse(last.CreateEvent);
            Assert.AreEqual(string.Empty, last.EventUID);
        }

        [Test]
        public void CursorsAreKeptFrom4_0_0_24()
        {
            Game game = LoadSample(4000024);
            SetOldCursors(game);

            UpgradeWithoutWarnings(game);

            Assert.IsTrue(game.Cursors.All(c => c.StandardRole == CursorRole.None && !c.CreateEvent && c.EventUID == string.Empty));
            Assert.AreEqual(10, game.Settings.CursorEventIndexer);
        }

        [Test]
        public void CharactersAndItemsTakeTheScriptModuleOfTheirInteractionsBefore4_0_0_24()
        {
            // Older projects kept the script module in the interactions
            Game game = LoadSample(4000023);
            Character character = game.Characters[0];
            character.Interactions.ScriptModule = "Old.asc";
            InventoryItem item = game.InventoryItems[1];
            item.Interactions.ScriptModule = "OldItems.asc";
            Assert.AreEqual("GlobalScript.asc", character.ScriptModule);

            UpgradeWithoutWarnings(game);

            Assert.AreEqual("Old.asc", character.ScriptModule);
            Assert.AreEqual("OldItems.asc", item.ScriptModule);
        }

        [Test]
        public void CharactersAndItemsKeepTheirScriptModuleFrom4_0_0_24()
        {
            Game game = LoadSample(4000024);
            Character character = game.Characters[0];
            character.Interactions.ScriptModule = "Old.asc";

            UpgradeWithoutWarnings(game);

            Assert.AreEqual("GlobalScript.asc", character.ScriptModule);
        }

        [TestCase(3999901)]
        [TestCase(4000028)]
        public void InventoryHotspotsAreAlignedByTheOldHotspotBefore4_0_0_29(int versionIndex)
        {
            // The old hotspot 0,0 meant "centered in the graphic"
            Game game = LoadSample(versionIndex);
            InventoryItem centered = game.InventoryItems[1];
            centered.HotspotX = 0;
            centered.HotspotY = 0;
            centered.HotspotAlignment = FrameAlignment.BottomRight;
            InventoryItem placed = game.InventoryItems[2];
            placed.HotspotX = 5;
            placed.HotspotY = 0;
            placed.HotspotAlignment = FrameAlignment.BottomRight;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(FrameAlignment.MiddleCenter, centered.HotspotAlignment);
            Assert.AreEqual(FrameAlignment.TopLeft, placed.HotspotAlignment);
        }

        // The sample as a project before 4.0.0.33, whose inventory items start at ID 1
        private static Game LoadSampleWithItemsFrom1(int versionIndex)
        {
            Game game = LoadSample(versionIndex);
            InventoryItem item0 = game.InventoryItems.Single(i => i.ID == 0);
            Assert.AreEqual("iDummy1", item0.ScriptName);
            game.InventoryItems.Remove(item0);
            return game;
        }

        [Test]
        public void AnInventoryItem0IsInsertedBefore4_0_0_33()
        {
            Game game = LoadSampleWithItemsFrom1(4000032);
            int count = game.InventoryItems.Count;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(count + 1, game.InventoryItems.Count);
            InventoryItem dummy = game.InventoryItems[0];
            Assert.AreEqual(0, dummy.ID);
            Assert.AreEqual("iDummy1", dummy.ScriptName);
            Assert.AreSame(dummy, game.RootInventoryItemFolder.Items[0]);
            Assert.AreEqual(new[] { 0, 1, 4 }, game.InventoryItems.Select(i => i.ID).ToArray());
        }

        [Test]
        public void TheInsertedInventoryItemTakesAFreeScriptName()
        {
            Game game = LoadSampleWithItemsFrom1(4000032);
            game.InventoryItems[0].ScriptName = "iDummy1";

            UpgradeWithoutWarnings(game);

            Assert.AreEqual("iDummy2", game.InventoryItems[0].ScriptName);
            Assert.AreEqual("iDummy1", game.InventoryItems[1].ScriptName);
        }

        [Test]
        public void NoInventoryItemIsInsertedFrom4_0_0_33()
        {
            Game game = LoadSampleWithItemsFrom1(4000033);
            int count = game.InventoryItems.Count;

            UpgradeWithoutWarnings(game);

            Assert.AreEqual(count, game.InventoryItems.Count);
            Assert.AreEqual(1, game.InventoryItems[0].ID);
        }

#pragma warning restore 0612, 0618
    }
}
