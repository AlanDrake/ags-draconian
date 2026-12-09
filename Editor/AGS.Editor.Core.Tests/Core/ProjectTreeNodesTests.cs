using System.Collections.Generic;
using System.Linq;
using System.Text;
using AGS.Types;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The project tree as data (ProjectTreeNodes): the sample's roots in the WinForms editor's order and every
    /// node of it, the IDs unique in it, the icon keys listed; on games made in the test, the folders' order and
    /// IDs, a room's two leaves, an open room's icons, the debug-only icons and the fonts under their files.
    /// </summary>
    [TestFixture]
    public class ProjectTreeNodesTests
    {
        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        private static readonly string[] RootLabels =
        {
            "General Settings", "Default Setup", "Colors", "Sprites", "Text Parser", "Lip sync", "Custom Properties", "GUIs",
            "Inventory items", "Dialogs", "Views", "Characters", "Mouse cursors", "Fonts", "Audio", "Global variables",
            "Scripts", "Plugins", "Rooms", "Translations",
        };

        // Every node of the sample: its depth by two spaces, ID, label and icon key
        private static readonly string[] SampleListing =
        {
            "GeneralSettings | General Settings | SettingsIcon",
            "DefaultSetup | Default Setup | SettingsIcon",
            "Palette | Colors | PaletteIcon",
            "SpriteManager | Sprites | SpriteManagerIcon",
            "TextParser | Text Parser | TextParserIcon",
            "LipSync | Lip sync | LipSyncIcon",
            "CustomProperties | Custom Properties | CustomPropertiesIcon",
            "GUI | GUIs | GUIsIcon",
            "  GUI1 | 1: gGui2 | GUIIcon",
            "  GUI2 | 2: gTextWindow1 | GUIIcon",
            "Inventory | Inventory items | InventorysIcon",
            "  InventoryItem0 | 0: iDummy1 | InventoryIcon",
            "  InventoryItem1 | 1: iInvItemOne | InventoryIcon",
            "  InventoryItem4 | 4: iInteractive | InventoryIcon",
            "Dialogs | Dialogs | DialogsIcon",
            "  DialogRef0 | 0: dDialog1 | DialogIcon",
            "  DialogRef1 | 1: dDialogWithParser | DialogIcon",
            "ViewEditor | Views | ViewsIcon",
            "  View1 | 1: VIEW1 | ViewIcon",
            "  View2 | 2: VDYNAMIC | ViewIcon",
            "Characters | Characters | CharactersIcon",
            "  Character0 | 0: cZero | CharacterIcon",
            "  Character1 | 1: cOne | CharacterIcon",
            "  Character7 | 7: cInteractive | CharacterIcon",
            "Cursors | Mouse cursors | CursorsIcon",
            "  Cur0 | 0: Walk to | CursorIcon",
            "  Cur1 | 1: Look at | CursorIcon",
            "  Cur2 | 2: Interact | CursorIcon",
            "Fonts | Fonts | FontsIcon",
            "  FontFilesFolderNode | Font Files | FixedFolderIcon",
            "    FntFile:agsfnt0.wfn | agsfnt0.wfn | FontFileIcon",
            "      Fntref:0 | 0: Font 0 | FontIcon",
            "    FntFile:agsfnt1.wfn | agsfnt1.wfn | FontFileIcon",
            "      Fntref:1 | 1: Font 1 | FontIcon",
            "  FontsFolderNode | Fonts | FixedFolderIcon",
            "    Fnt:0 | 0: Font 0 | FontIcon",
            "    Fnt:1 | 1: Font 1 | FontIcon",
            "AGSAudioClips | Audio | AGSAudioClipsIcon",
            "  DummySpeechNode | Speech | AGSAudioSpeechIcon",
            "  AudioTypesFolderNode | Types | FixedFolderIcon",
            "    AudioClipType1 | TypeFree | AGSAudioClipTypeIcon",
            "    AudioClipType2 | Type1Chan | AGSAudioClipTypeIcon",
            "  AudioClipFldrSoundsTypeFree | SoundsTypeFree | GenericFolderIcon",
            "    AudioClipaSilence_1sec_01 | 0: aSilence_1sec_01 | AGSAudioClipIconOgg",
            "  AudioClipFldrSoundsType1Chan | SoundsType1Chan | GenericFolderIcon",
            "    AudioClipaSilence_1sec_02 | 1: aSilence_1sec_02 | AGSAudioClipIconOgg",
            "  AudioClipFldrSoundsType2Chan | SoundsType2Chan | GenericFolderIcon",
            "  AudioClipFldrSoundsType3Chan | SoundsType3Chan | GenericFolderIcon",
            "GlobalVariables | Global variables | GlobalVarsIcon",
            "ScriptsCmd | Scripts | ScriptsIcon",
            "  ScriptAndHeaderFldrmodules | modules | GenericFolderIcon",
            "    ScriptAndHeadertap | tap | ScriptIcon",
            "      ScriptAndHeadertap.ash | Edit Header | ScriptIcon",
            "      ScriptAndHeadertap.asc | Edit Script | ScriptIcon",
            "  ScriptAndHeaderFldrtests-stage1 | tests-stage1 | GenericFolderIcon",
            "  ScriptAndHeaderFldrtests-stage1-delayed | tests-stage1-delayed | GenericFolderIcon",
            "  ScriptAndHeaderFldrtests-stage2 | tests-stage2 | GenericFolderIcon",
            "  ScriptAndHeaderFldrtests-stage3 | tests-stage3 | GenericFolderIcon",
            "  ScriptAndHeaderGlobalScript | GlobalScript | ScriptIcon",
            "    ScriptAndHeaderGlobalScript.ash | Edit Header | MenuIconGlobalHeader",
            "    ScriptAndHeaderGlobalScript.asc | Edit Script | MenuIconGlobalScript",
            "Plugins | Plugins | PluginIcon",
            "  Plgagsplugin.dll | agsplugin.dll | PluginIcon",
            "Rooms | Rooms | RoomsIcon",
            "  Rom1 | 1: run test stage 1 | RoomIconSaving",
            "    Roe1 | Edit room | RoomIcon",
            "    Ros1 | Room script | ScriptIcon",
            "  Rom2 | 2: run test stage 2 | RoomIconSaving",
            "    Roe2 | Edit room | RoomIcon",
            "    Ros2 | Room script | ScriptIcon",
            "Translations | Translations | TranslationsIcon",
        };

        private static IEnumerable<ProjectTreeNode> AllNodes(IEnumerable<ProjectTreeNode> nodes)
        {
            return nodes.SelectMany(node => new[] { node }.Concat(AllNodes(node.Children)));
        }

        private static string[] Listing(IEnumerable<ProjectTreeNode> nodes)
        {
            var lines = new List<string>();
            AddListing(lines, nodes, 0);
            return lines.ToArray();
        }

        private static void AddListing(List<string> lines, IEnumerable<ProjectTreeNode> nodes, int depth)
        {
            foreach (ProjectTreeNode node in nodes)
            {
                lines.Add(new string(' ', depth * 2) + node.ID + " | " + node.Label + " | " + node.IconKey +
                    (node.GreyedOut ? " | grey" : ""));
                AddListing(lines, node.Children, depth + 1);
            }
        }

        private static ProjectTreeNode Root(IReadOnlyList<ProjectTreeNode> roots, string label)
        {
            return roots.Single(root => root.Label == label);
        }

        [Test]
        public void TheSampleHasTheTwentyRootsInTheWinFormsOrder()
        {
            IReadOnlyList<ProjectTreeNode> roots = ProjectTreeNodes.Roots(ProjectSamples.LoadGame(), new int[0]);
            Assert.That(roots.Select(root => root.Label), Is.EqualTo(RootLabels));
        }

        [Test]
        public void TheSampleListsEveryNode()
        {
            IReadOnlyList<ProjectTreeNode> roots = ProjectTreeNodes.Roots(ProjectSamples.LoadGame(), new int[0]);
            Assert.That(Listing(roots), Is.EqualTo(SampleListing));
        }

        [Test]
        public void TheSampleNodesHoldTheirModelObjects()
        {
            Game game = ProjectSamples.LoadGame();
            IReadOnlyList<ProjectTreeNode> roots = ProjectTreeNodes.Roots(game, null);

            Assert.That(Root(roots, "General Settings").Item, Is.SameAs(game.Settings));
            Assert.That(Root(roots, "Characters").Item, Is.SameAs(game.RootCharacterFolder));
            Assert.That(Root(roots, "Characters").Children[0].Item, Is.SameAs(game.RootCharacterFolder.Items[0]));
            Assert.That(Root(roots, "Dialogs").Children[0].Item, Is.SameAs(game.RootDialogFolder.Items[0].Dialog));
            Assert.That(Root(roots, "Fonts").Children[1].Item, Is.SameAs(game.Fonts));
            ScriptAndHeader global = game.RootScriptFolder.Items.Single(s => s.Name == "GlobalScript");
            ProjectTreeNode globalNode = AllNodes(roots).Single(node => node.Item == global);
            Assert.That(globalNode.Children.Select(node => node.Item), Is.EqualTo(new object[] { global.Header, global.Script }));
            Assert.That(AllNodes(roots).Where(node => node.Item == null).Select(node => node.Label),
                Is.EqualTo(new[] { "Fonts", "Speech", "Room script", "Room script" }),
                "a room's script is not loaded with the project: its node holds the room's Script, null until it is");
        }

        [Test]
        public void TheSampleNodeIDsAreUnique()
        {
            List<string> ids = AllNodes(ProjectTreeNodes.Roots(ProjectSamples.LoadGame(), null)).Select(n => n.ID).ToList();
            Assert.That(ids, Is.Unique);
            Assert.That(ids.Count, Is.EqualTo(SampleListing.Length));
        }

        [Test]
        public void EveryIconKeyOfTheSampleIsListed()
        {
            IReadOnlyList<string> keys = ProjectTreeNodes.IconKeys;
            Assert.That(keys, Is.Unique);
            Assert.That(AllNodes(ProjectTreeNodes.Roots(ProjectSamples.LoadGame(), null)).Select(n => n.IconKey).Distinct(),
                Is.SubsetOf(keys));
        }

        [Test]
        public void FoldersComeBeforeItemsAndASecondFolderOfANameGetsAnA()
        {
            var game = new Game();
            CharacterFolder outer = game.RootCharacterFolder.CreateChildFolder("Town");
            CharacterFolder inner = outer.CreateChildFolder("Town");
            game.RootCharacterFolder.SubFolders.Add(outer);
            outer.SubFolders.Add(inner);
            game.RootCharacterFolder.SubFolders.Add(game.RootCharacterFolder.CreateChildFolder("Town"));
            game.RootCharacterFolder.Items.Add(new Character { ID = 0, ScriptName = "cEgo" });
            outer.Items.Add(new Character { ID = 1, ScriptName = "cBaker" });
            inner.Items.Add(new Character { ID = 2, ScriptName = "cSmith" });

            ProjectTreeNode characters = Root(ProjectTreeNodes.Roots(game, null), "Characters");

            Assert.That(Listing(characters.Children), Is.EqualTo(new[]
            {
                "CharacterFldrTown | Town | GenericFolderIcon",
                "  CharacterFldrTownA | Town | GenericFolderIcon",
                "    Character2 | 2: cSmith | CharacterIcon",
                "  Character1 | 1: cBaker | CharacterIcon",
                "CharacterFldrTownAA | Town | GenericFolderIcon",
                "Character0 | 0: cEgo | CharacterIcon",
            }));
            Assert.That(characters.Children[0].Item, Is.SameAs(outer));
        }

        [Test]
        public void ARoomHasItsTwoLeavesAndAnOpenRoomItsIcons()
        {
            var game = new Game();
            var saving = new UnloadedRoom(2) { Description = "Street" };
            var notSaving = new UnloadedRoom(UnloadedRoom.NON_STATE_SAVING_INDEX) { Description = "Intro" };
            game.RootRoomFolder.Items.Add(saving);
            game.RootRoomFolder.Items.Add(notSaving);

            Assert.That(Listing(Root(ProjectTreeNodes.Roots(game, null), "Rooms").Children), Is.EqualTo(new[]
            {
                "Rom2 | 2: Street | RoomIconSaving",
                "  Roe2 | Edit room | RoomIcon",
                "  Ros2 | Room script | ScriptIcon",
                "Rom300 | 300: Intro | RoomIcon",
                "  Roe300 | Edit room | RoomIcon",
                "  Ros300 | Room script | ScriptIcon",
            }));

            ProjectTreeNode rooms = Root(ProjectTreeNodes.Roots(game, new[] { 2, 300 }), "Rooms");
            Assert.That(Listing(rooms.Children), Is.EqualTo(new[]
            {
                "Rom2 | 2: Street | RoomColorIconSaving",
                "  Roe2 | Edit room | RoomColorIcon",
                "  Ros2 | Room script | ScriptIcon",
                "Rom300 | 300: Intro | RoomColorIcon",
                "  Roe300 | Edit room | RoomColorIcon",
                "  Ros300 | Room script | ScriptIcon",
            }));
            Assert.That(rooms.Children[0].Item, Is.SameAs(saving));
            Assert.That(rooms.Children[0].Children[0].Item, Is.SameAs(saving));
            saving.Script = new Script("room2.asc", "", false);
            Assert.That(Root(ProjectTreeNodes.Roots(game, null), "Rooms").Children[0].Children[1].Item,
                Is.SameAs(saving.Script));
        }

        [Test]
        public void ADebugOnlyRoomFolderGoesBelowTheFoldersAfterIt()
        {
            // ProjectTree.AddTreeBranch puts a folder of the generic icon above any node of another icon
            var game = new Game();
            UnloadedRoomFolder debug = game.RootRoomFolder.CreateChildFolder("Tests");
            debug.DebugOnly = true;
            debug.Items.Add(new UnloadedRoom(5) { Description = "Test" });
            game.RootRoomFolder.SubFolders.Add(debug);
            game.RootRoomFolder.SubFolders.Add(game.RootRoomFolder.CreateChildFolder("Town"));
            var marked = new UnloadedRoom(1) { Description = "Debug", DebugOnly = true };
            game.RootRoomFolder.Items.Add(marked);

            Assert.That(Listing(Root(ProjectTreeNodes.Roots(game, new[] { 1 }), "Rooms").Children), Is.EqualTo(new[]
            {
                "IRoomFldrTown | Town | GenericFolderIcon",
                "IRoomFldrTests | Tests | RoomFolderIconDebug",
                "  Rom5 | 5: Test | RoomIconSavingDebug",
                "    Roe5 | Edit room | RoomIcon",
                "    Ros5 | Room script | ScriptIcon",
                "Rom1 | 1: Debug | RoomColorIconSavingDebug",
                "  Roe1 | Edit room | RoomColorIcon",
                "  Ros1 | Room script | ScriptIcon",
            }));
        }

        [Test]
        public void TheAudioRootKeepsItsFoldersBelowSpeechAndTypes()
        {
            var game = new Game();
            game.AudioClipTypes.Add(new AudioClipType(1, "Music", 1, 0, false, CrossfadeSpeed.No));
            game.RootAudioClipFolder.SubFolders.Add(game.RootAudioClipFolder.CreateChildFolder("Music"));
            game.RootAudioClipFolder.Items.Add(new AudioClip(0, "aTheme", 0) { FileType = AudioClipFileType.Unknown });

            Assert.That(Listing(Root(ProjectTreeNodes.Roots(game, null), "Audio").Children), Is.EqualTo(new[]
            {
                "DummySpeechNode | Speech | AGSAudioSpeechIcon",
                "AudioTypesFolderNode | Types | FixedFolderIcon",
                "  AudioClipType1 | Music | AGSAudioClipTypeIcon",
                "AudioClipFldrMusic | Music | GenericFolderIcon",
                "AudioClipaTheme | 0: aTheme | DefaultTreeIcon",
            }));
        }
    }
}
