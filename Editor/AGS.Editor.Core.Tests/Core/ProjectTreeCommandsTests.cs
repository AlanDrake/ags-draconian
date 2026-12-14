using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// What a node of the project tree can do (ProjectTreeCommands) on the sample project loaded and saved once: the
    /// nodes' paths, what New makes under a node, a new folder, a rename, a delete, a drop before, into and after, a
    /// folder's Move up and Move down, and what each refuses.
    /// </summary>
    [TestFixture]
    public class ProjectTreeCommandsTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;
        private CommandStack _stack;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-tree-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _stack = new CommandStack();
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static IEnumerable<ProjectTreeNode> All(IEnumerable<ProjectTreeNode> nodes)
        {
            return nodes.SelectMany(n => new[] { n }.Concat(All(n.Children)));
        }

        private ProjectTreeNode Node(string path)
        {
            return All(ProjectTreeNodes.Roots(_game, null)).First(n => n.Path == path);
        }

        private ProjectTreeNode NodeOf(string id)
        {
            return All(ProjectTreeNodes.Roots(_game, null)).Single(n => n.ID == id);
        }

        private IReadOnlyList<string> NewLabels(ProjectTreeNode node)
        {
            return ProjectTreeCommands.NewEntries(_game, node).Select(e => e.Label).ToList();
        }

        private IReadOnlyList<string> ActionLabels(ProjectTreeNode node)
        {
            return ProjectTreeCommands.Actions(_game, node).Select(e => e.Label).ToList();
        }

        // The translations' actions: none on the translations' node without a translation, Update all and Compile all
        // with one; a translation's Update, Compile and Make default language; none on another node
        [Test]
        public void TheTranslationsNodesHaveTheirActions()
        {
            Assert.That(ActionLabels(NodeOf("Translations")), Is.Empty);
            _stack.Execute(ProjectTreeCommands.NewEntries(_game, NodeOf("Translations")).Single().Command(_game));
            Assert.That(ActionLabels(NodeOf("Translations")), Is.EqualTo(new[] { "Update all", "Compile all" }));
            Assert.That(ProjectTreeCommands.Actions(_game, NodeOf("Trl0")).Select(e => e.Action),
                Is.EqualTo(new[] { TreeAction.UpdateTranslation, TreeAction.CompileTranslation, TreeAction.MakeDefaultLanguage }));
            Assert.That(ActionLabels(NodeOf("Trl0")), Is.EqualTo(new[] { "Update", "Compile", "Make default language" }));
            Assert.That(ActionLabels(NodeOf("Characters")), Is.Empty);
            Assert.That(ActionLabels(NodeOf("GeneralSettings")), Is.Empty);
        }

        // The audio's actions: its node's and a folder's, a clip's, the Speech node's; none on the types
        [Test]
        public void TheAudiosNodesHaveTheirActions()
        {
            string[] folder = { "Add audio file(s)...", "Replace source paths for audio clips...", "Force reimport all file(s)" };
            Assert.That(ActionLabels(NodeOf("AGSAudioClips")), Is.EqualTo(folder));
            Assert.That(ActionLabels(Node("Folders/AudioClips/SoundsTypeFree")), Is.EqualTo(folder));
            Assert.That(ActionLabels(Node("AudioClips/aSilence_1sec_01")), Is.EqualTo(new[] { "Force Reimport" }));
            Assert.That(ActionLabels(NodeOf(ProjectTreeCommands.SPEECH_NODE_ID)), Is.EqualTo(new[] { "How do I import speech?" }));
            Assert.That(ActionLabels(NodeOf("AudioTypesFolderNode")), Is.Empty);
        }

        // Add audio file(s): the sources made clips of the folder by one insert, which undo takes out; the refused files
        // left out with their reasons
        [Test]
        public void AudioFilesAreAddedToTheFolder()
        {
            _project.Enter();
            Directory.CreateDirectory("Sounds");
            File.WriteAllBytes(Path.Combine("Sounds", "door.ogg"), new byte[] { 0x4F, 0x67, 0x67, 0x53 });
            File.WriteAllBytes(Path.Combine("Sounds", "bell.wav"), new byte[] { 1, 2, 3 });
            File.WriteAllBytes(Path.Combine("Sounds", "empty.ogg"), new byte[0]);
            AudioClipFolder folder = _game.RootAudioClipFolder.SubFolders[0];
            int inFolder = folder.Items.Count;
            IReadOnlyList<string> refused;
            ListChangeCommand add = ProjectTreeCommands.AddAudioFiles(_game, Node("Folders/AudioClips/SoundsTypeFree"),
                new[] { Path.Combine(_testDir, "Project", "Sounds", "door.ogg"), "Sounds/empty.ogg", "Sounds/bell.wav" }, out refused);
            Assert.That(refused.Single(), Does.Contain("empty.ogg").And.Contain("empty"));
            _stack.Execute(add);
            Assert.That(folder.Items.Skip(inFolder).Select(c => (c.ScriptName, c.SourceFileName)),
                Is.EqualTo(new[] { ("aDoor", "Sounds/door.ogg"), ("aBell", "Sounds/bell.wav") }), "a path in the project made relative");
            _stack.Undo();
            Assert.That(folder.Items.Count, Is.EqualTo(inFolder));
            Assert.That(ProjectTreeCommands.AddAudioFiles(_game, NodeOf("AGSAudioClips"), new[] { "Sounds/empty.ogg" }, out refused), Is.Null);
        }

        // Replace source paths: one command over the clips under the old base, which one undo takes back
        [Test]
        public void TheAudioSourcePathsAreReplacedInOneStep()
        {
            _project.Enter();
            Directory.CreateDirectory("Moved");
            File.WriteAllBytes(Path.Combine("Moved", "silence-1sec.ogg"), new byte[] { 0x4F, 0x67, 0x67, 0x53 });
            Assert.That(ProjectAudio.ReplaceSourcePaths(_game, "Elsewhere", "Moved"), Is.Null, "no source under the base");
            _stack.Execute(ProjectAudio.ReplaceSourcePaths(_game, "Sounds", "Moved"));
            Assert.That(_game.RootAudioClipFolder.AllItemsFlat.Select(c => c.SourceFileName), Is.All.EqualTo("Moved/silence-1sec.ogg"));
            _stack.Undo();
            Assert.That(_game.RootAudioClipFolder.AllItemsFlat.Select(c => c.SourceFileName), Is.All.EqualTo("Sounds/silence-1sec.ogg"));
        }

        [Test]
        public void TheNodesHaveThePathsOfWhatTheyStandFor()
        {
            Assert.That(NodeOf("Characters").Path, Is.EqualTo("Folders/Characters"));
            Assert.That(NodeOf(ProjectTreeNodes.ID(_game.Characters.Single(c => c.ScriptName == "cOne"))).Path, Is.EqualTo("Characters/cOne"));
            Assert.That(NodeOf("Cursors").Path, Is.EqualTo("Cursors"));
            Assert.That(NodeOf("Cur1").Path, Is.EqualTo("Cursors/1"));
            Assert.That(NodeOf("AudioTypesFolderNode").Path, Is.EqualTo("AudioClipTypes"));
            Assert.That(NodeOf("AGSAudioClips").Path, Is.EqualTo("Folders/AudioClips"));
            Assert.That(Node("Folders/AudioClips/SoundsTypeFree").Item, Is.SameAs(_game.RootAudioClipFolder.SubFolders[0]));
            Assert.That(NodeOf("Rom1").Path, Is.EqualTo("Rooms/1"));
            Assert.That(NodeOf("Roe1").Path, Is.Null, "a room's Edit room");
            Assert.That(NodeOf("ScriptsCmd").Path, Is.EqualTo("Folders/ScriptModules"));
            Assert.That(Node("ScriptModules/tap").Children.Select(c => c.Path), Is.All.Null);
            Assert.That(NodeOf("GeneralSettings").Path, Is.Null);
            Assert.That(NodeOf("Translations").Path, Is.EqualTo("Translations"));
            foreach (ProjectTreeNode node in All(ProjectTreeNodes.Roots(_game, null)).Where(n => n.Path != null && n.Path.Contains("/") && !n.Path.StartsWith("Rooms/")))
            {
                Assert.That(EntityPaths.Resolve(_game, node.Path), Is.SameAs(node.Item), node.Path);
            }

            // A folder that a sibling of its name before it hides has no path, nor have the folders below it
            AudioClipFolder twin = _game.RootAudioClipFolder.CreateChildFolder("SoundsTypeFree");
            twin.SubFolders.Add(twin.CreateChildFolder("Below"));
            _game.RootAudioClipFolder.SubFolders.Add(twin);
            List<ProjectTreeNode> twins = All(ProjectTreeNodes.Roots(_game, null)).Where(n => n.Label == "SoundsTypeFree").ToList();
            Assert.That(twins.Select(n => n.Path), Is.EqualTo(new[] { "Folders/AudioClips/SoundsTypeFree", null }));
            Assert.That(twins[1].Children.Single().Path, Is.Null);
        }

        // New under a list's node and a folder's node, each kind of the list in that folder; none on an element's node
        [Test]
        public void NewMakesTheListsElementsInTheNodesFolder()
        {
            Assert.That(NewLabels(NodeOf("Characters")), Is.EqualTo(new[] { "New character" }));
            Assert.That(NewLabels(NodeOf("Inventory")), Is.EqualTo(new[] { "New Inventory Item" }));
            Assert.That(NewLabels(NodeOf("GUI")), Is.EqualTo(new[] { "New GUI", "New Text Window GUI" }));
            Assert.That(NewLabels(NodeOf("ViewEditor")), Is.EqualTo(new[] { "New View" }));
            Assert.That(NewLabels(NodeOf("Dialogs")), Is.EqualTo(new[] { "New Dialog" }));
            Assert.That(NewLabels(NodeOf("ScriptsCmd")), Is.EqualTo(new[] { "New script" }));
            Assert.That(NewLabels(NodeOf("Cursors")), Is.EqualTo(new[] { "New Cursor" }));
            Assert.That(NewLabels(NodeOf("AudioTypesFolderNode")), Is.EqualTo(new[] { "New audio type" }));
            Assert.That(NewLabels(NodeOf("Translations")), Is.EqualTo(new[] { "New translation" }));
            Assert.That(NewLabels(NodeOf("Rooms")), Is.EqualTo(new[] { "New room" }));
            foreach (string id in new[] { "AGSAudioClips", "Fonts", "GeneralSettings", "TextParser", "Cur1", "Rom1", "Plugins" })
            {
                Assert.That(NewLabels(NodeOf(id)), Is.Empty, id);
            }
            Assert.That(NewLabels(Node("Characters/cOne")), Is.Empty);

            _stack.Execute(ProjectTreeCommands.NewFolder(_game, NodeOf("GUI")));
            TreeNewEntry textWindow = ProjectTreeCommands.NewEntries(_game, Node("Folders/GUIs/New folder"))[1];
            Assert.That(textWindow.Folder, Is.EqualTo("New folder"));
            ListChangeCommand create = textWindow.Command(_game);
            _stack.Execute(create);
            Assert.That(create.Items.Single(), Is.InstanceOf<TextWindowGUI>());
            Assert.That(_game.RootGUIFolder.SubFolders[0].Items.Single(), Is.SameAs(create.Items.Single()));
        }

        // A new folder on a list's node and a folder's node, of the first free name; none elsewhere
        [Test]
        public void ANewFolderTakesTheFirstFreeName()
        {
            _stack.Execute(ProjectTreeCommands.NewFolder(_game, NodeOf("Characters")));
            _stack.Execute(ProjectTreeCommands.NewFolder(_game, NodeOf("Characters")));
            Assert.That(_game.RootCharacterFolder.SubFolders.Select(f => f.Name), Is.EqualTo(new[] { "New folder", "New folder 2" }));
            _stack.Execute(ProjectTreeCommands.NewFolder(_game, Node("Folders/Characters/New folder")));
            Assert.That(_game.RootCharacterFolder.SubFolders[0].SubFolders.Single().Name, Is.EqualTo("New folder"));
            Assert.That(ProjectTreeCommands.NewFolder(_game, NodeOf("Cursors")), Is.Null);
            Assert.That(ProjectTreeCommands.NewFolder(_game, Node("Characters/cOne")), Is.Null);
            Assert.That(ProjectTreeCommands.NewFolder(_game, NodeOf("AGSAudioClips")), Is.Not.Null);
        }

        // The rename of a label that is one settable text: refused through EditRules; no rename of a root, a room, the
        // global script
        [Test]
        public void ARenameSetsThePropertyOfTheLabel()
        {
            TreeRename rename = ProjectTreeCommands.Rename(_game, Node("Characters/cOne"));
            Assert.That(new[] { rename.Property, rename.Text }, Is.EqualTo(new[] { "ScriptName", "cOne" }));
            Assert.That(rename.Command(_game, "cOne"), Is.Null, "the text it has");
            Assert.That(Assert.Throws<AGSEditorException>(() => rename.Command(_game, "cZero")).Message, Does.Contain(EditRules.SCRIPT_NAME_USED));
            _stack.Execute(rename.Command(_game, "cHero"));
            Assert.That(_game.Characters.Single(c => c.ID == 1).ScriptName, Is.EqualTo("cHero"));

            Assert.That(ProjectTreeCommands.Rename(_game, NodeOf("Cur1")).Property, Is.EqualTo("Name"));
            Assert.That(ProjectTreeCommands.Rename(_game, Node("Folders/AudioClips/SoundsTypeFree")).Text, Is.EqualTo("SoundsTypeFree"));
            Assert.That(ProjectTreeCommands.Rename(_game, Node("ScriptModules/tap")).Property, Is.EqualTo("Name"));
            foreach (string id in new[] { "Characters", "Rom1", "Roe1", "GeneralSettings", "Cursors", "AudioTypesFolderNode" })
            {
                Assert.That(ProjectTreeCommands.Rename(_game, NodeOf(id)), Is.Null, id);
            }
            Assert.That(ProjectTreeCommands.Rename(_game, Node("ScriptModules/GlobalScript")), Is.Null, "the global script");
        }

        // What can be deleted, and what is refused before anything runs; a folder deleted with a node in it is one command, the node left out
        [Test]
        public void ADeleteOfSeveralNodesLeavesOutWhatADeletedFolderHolds()
        {
            foreach (string id in new[] { "Characters", "GeneralSettings", "Roe1", "Cursors", "AudioTypesFolderNode", "Fonts", "ScriptsCmd" })
            {
                Assert.That(ProjectTreeCommands.CanDelete(_game, NodeOf(id)), Is.False, id);
            }
            Assert.That(ProjectTreeCommands.CanDelete(_game, NodeOf("Rom1")), Is.True, "a room");
            Assert.That(ProjectTreeCommands.CanDelete(_game, Node("Characters/cOne")), Is.True);
            Assert.That(ProjectTreeCommands.CanDelete(_game, NodeOf("Cur1")), Is.True, "refused by DeleteRefusal: a built-in cursor");
            Assert.That(ProjectTreeCommands.DeleteRefusal(_game, new[] { NodeOf("Cur1") }), Does.Contain("built-in"));
            Assert.That(ProjectTreeCommands.DeleteRefusal(_game, new[] { Node("ScriptModules/GlobalScript") }), Does.Contain("global script"));
            Assert.That(ProjectTreeCommands.DeleteRefusal(_game, new[] { Node("Characters/cOne"), Node("Characters/" + _game.PlayerCharacter.ScriptName) }),
                Does.Contain("player character"));
            Assert.That(ProjectTreeCommands.DeleteRefusal(_game, new[] { Node("Characters/cOne") }), Is.Null);

            _stack.Execute(ProjectTreeCommands.NewFolder(_game, NodeOf("Characters")));
            _stack.Execute(MoveCommand.Create(_game, "Characters/cOne", "Folders/Characters/New folder", 0));
            int count = _game.Characters.Count;
            IProjectCommand delete = ProjectTreeCommands.Delete(_game, new[] { Node("Characters/cOne"), Node("Folders/Characters/New folder"),
                Node("Characters/cInteractive") });
            Assert.That(((CommandGroup)delete).Commands.Count, Is.EqualTo(2));
            _stack.Execute(delete);
            Assert.That(_game.Characters.Count, Is.EqualTo(count - 2));
            Assert.That(_game.RootCharacterFolder.SubFolders, Is.Empty);
            _stack.Undo();
            Assert.That(_game.Characters.Count, Is.EqualTo(count));

            Assert.That(Assert.Throws<AGSEditorException>(() => ProjectTreeCommands.Delete(_game, new[] { NodeOf("Roe1") })).Message,
                Does.Contain("not deleted"));
        }

        // Drops before, into and after, across folders and inside one, several nodes in their order; the refusals
        [Test]
        public void ADropMovesTheNodesBeforeIntoOrAfterTheTarget()
        {
            _stack.Execute(ProjectTreeCommands.NewFolder(_game, NodeOf("Characters")));
            List<string> root = _game.RootCharacterFolder.Items.Select(c => c.ScriptName).ToList();
            ProjectTreeNode folder = Node("Folders/Characters/New folder");

            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { Node("Characters/cOne") }, folder, TreeDropSide.Into), Is.Null);
            _stack.Execute(ProjectTreeCommands.Drop(_game, new[] { Node("Characters/cOne"), Node("Characters/cZero") }, folder, TreeDropSide.Into));
            Assert.That(_game.RootCharacterFolder.SubFolders[0].Items.Select(c => c.ScriptName), Is.EqualTo(new[] { "cOne", "cZero" }));

            _stack.Execute(ProjectTreeCommands.Drop(_game, new[] { Node("Characters/cInteractive") }, Node("Characters/cZero"), TreeDropSide.Before));
            Assert.That(_game.RootCharacterFolder.SubFolders[0].Items.Select(c => c.ScriptName), Is.EqualTo(new[] { "cOne", "cInteractive", "cZero" }));
            _stack.Execute(ProjectTreeCommands.Drop(_game, new[] { Node("Characters/cOne") }, Node("Characters/cZero"), TreeDropSide.After));
            Assert.That(_game.RootCharacterFolder.SubFolders[0].Items.Select(c => c.ScriptName), Is.EqualTo(new[] { "cInteractive", "cZero", "cOne" }));
            _stack.Undo();
            _stack.Undo();
            _stack.Undo();
            Assert.That(_game.RootCharacterFolder.Items.Select(c => c.ScriptName), Is.EqualTo(root));

            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { Node("Characters/cOne") }, NodeOf("GUI"), TreeDropSide.Into),
                Does.Contain("among the folders of Characters only"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { Node("Characters/cOne") }, Node("Characters/cZero"), TreeDropSide.Into),
                Does.Contain("holds nothing"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { folder }, Node("Characters/cZero"), TreeDropSide.Before),
                Does.Contain("A folder goes beside a folder"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { Node("Characters/cOne") }, folder, TreeDropSide.After),
                Does.Contain("An element goes beside an element"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { NodeOf("Characters") }, folder, TreeDropSide.Into), Does.Contain("root"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { folder }, folder, TreeDropSide.Into), Does.Contain("into itself"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { NodeOf("Cur1") }, NodeOf("Cursors"), TreeDropSide.Into),
                Does.Contain("no list kept in folders"));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { folder }, NodeOf("Characters"), TreeDropSide.Before), Does.Contain("root folder"));
        }

        // A folder's Move up and Move down: a move to the index beside it; none for the first, the last, a root
        [Test]
        public void AFolderMovesUpAndDown()
        {
            List<AudioClipFolder> folders = _game.RootAudioClipFolder.SubFolders.ToList();
            Assert.That(ProjectTreeCommands.MoveUp(_game, Node("Folders/AudioClips/SoundsTypeFree")), Is.Null);
            Assert.That(ProjectTreeCommands.MoveDown(_game, Node("Folders/AudioClips/SoundsType3Chan")), Is.Null);
            Assert.That(ProjectTreeCommands.MoveUp(_game, NodeOf("AGSAudioClips")), Is.Null);
            _stack.Execute(ProjectTreeCommands.MoveDown(_game, Node("Folders/AudioClips/SoundsTypeFree")));
            Assert.That(_game.RootAudioClipFolder.SubFolders, Is.EqualTo(new[] { folders[1], folders[0], folders[2], folders[3] }));
            _stack.Execute(ProjectTreeCommands.MoveUp(_game, Node("Folders/AudioClips/SoundsType3Chan")));
            Assert.That(_game.RootAudioClipFolder.SubFolders, Is.EqualTo(new[] { folders[1], folders[0], folders[3], folders[2] }));
        }

        // A drop that runs adds no ID change; a drop of folders into a folder of a folder of their name is refused
        [Test]
        public void AFolderIsDroppedWhereNoFolderHasItsName()
        {
            _stack.Execute(ProjectTreeCommands.NewFolder(_game, Node("Folders/AudioClips/SoundsTypeFree")));
            _stack.Execute(ProjectTreeCommands.NewFolder(_game, NodeOf("AGSAudioClips")));
            Assert.That(ProjectTreeCommands.DropRefusal(_game, new[] { Node("Folders/AudioClips/New folder") },
                Node("Folders/AudioClips/SoundsTypeFree"), TreeDropSide.Into), Does.Contain("named New folder"));
            _stack.Execute(ProjectTreeCommands.Drop(_game, new[] { Node("Folders/AudioClips/New folder") },
                Node("Folders/AudioClips/SoundsType1Chan"), TreeDropSide.Before));
            Assert.That(_game.RootAudioClipFolder.SubFolders.Select(f => f.Name).Take(3), Is.EqualTo(new[] { "SoundsTypeFree", "New folder", "SoundsType1Chan" }));
        }
    }
}
