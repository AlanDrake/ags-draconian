using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// A copy of the sample project (Game.agf and the data.xml of room 1) in a folder of a test's own,
    /// loaded with ProjectFile.Load and saved once, as the editor would have it after its first save, with
    /// the static state that the editor's components fill when a game is loaded: the converters' lists and
    /// the cursors' interaction schema.
    /// The project's folder is the current directory of a load, a save and the tests of the files
    /// (Enter), as in the editor; two projects of one test take turns.
    /// </summary>
    internal sealed class TestProject
    {
        public readonly string Directory;
        public readonly Game Game;

        private TestProject(string directory, Game game)
        {
            Directory = directory;
            Game = game;
        }

        // The sample has gaps in its lists, which the load fills and reports (ObjectIDRepair)
        private class LoadHost : IProjectLoadHost
        {
            public void ShowMessage(string message, MessageBoxIconType icon)
            {
            }

            public bool Confirm(string message, MessageBoxIconType icon)
            {
                Assert.Fail("A question at the load: " + message);
                return false;
            }

            public void UserDataLoaded(XmlNode rootNode)
            {
            }

            public void GameFileLoaded(XmlNode rootNode)
            {
            }

            public bool UpgradeGame(Game game, CompileMessages errors, out bool forceSave)
            {
                forceSave = false;
                return true;
            }

            public void LoadSpriteFile(Game game, CompileMessages errors)
            {
            }

            public void GameLoaded(Game game)
            {
            }
        }

        // The save's host without sections of components; the messages go into Messages
        public class SaveHost : IProjectSaveHost
        {
            public readonly List<string> Messages = new List<string>();

            public virtual void ShowMessage(string message, MessageBoxIconType icon)
            {
                Messages.Add(message);
            }

            public virtual bool Confirm(string message, MessageBoxIconType icon)
            {
                Messages.Add(message);
                return true;
            }

            public bool BeforeSave(Game game)
            {
                return true;
            }

            public IEnumerable<ProjectFileSection> UserDataSections
            {
                get { return new ProjectFileSection[0]; }
            }

            public IEnumerable<ProjectFileSection> GameFileSections
            {
                get { return new ProjectFileSection[0]; }
            }

            public bool SpriteFileModified
            {
                get { return false; }
            }

            public void SaveSpriteFile(Game game)
            {
            }

            public bool WriteFiles(Func<bool> write)
            {
                return write();
            }
        }

        // The sample's room files: the data.xml of room 1 (Game.agf lists rooms 1 and 2; the repository has
        // no file of room 2, nor a room's script or images)
        private const string SampleRoomFile = @"Rooms\1\data.xml";

        // Copies the sample into the folder, loads it, fills the static state and saves it once
        public static TestProject Load(string directory)
        {
            System.IO.Directory.CreateDirectory(directory);
            string gameFile = Path.Combine(directory, ProjectFormat.GAME_FILE_NAME);
            File.Copy(ProjectSamples.FindFile(ProjectSamples.GameFile), gameFile);
            string roomFile = Path.Combine(directory, SampleRoomFile);
            System.IO.Directory.CreateDirectory(Path.GetDirectoryName(roomFile));
            File.Copy(ProjectSamples.FindFile(Path.Combine(Path.GetDirectoryName(ProjectSamples.GameFile), SampleRoomFile)), roomFile);
            var game = new Game();
            bool needToSave;
            Assert.That(ProjectFile.Load(gameFile, game, new LoadHost(), new CompileMessages(), out needToSave), Is.True);
            var project = new TestProject(directory, game);
            project.FillStaticState();
            Assert.That(project.Save(null), Is.True, "the first save");
            return project;
        }

        // What the editor's components set when a game is loaded (AudioComponent, FontsComponent,
        // GuiComponent, RoomsComponent, ScriptsComponent, TranslationsComponent, SettingsComponent,
        // CursorsComponent); the statics hold one game's lists for the whole process
        public void FillStaticState()
        {
            AudioClipTypeConverter.SetAudioClipList(Game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders());
            AudioClipTypeTypeConverter.SetAudioClipTypeList(Game.AudioClipTypes);
            FontFileTypeConverter.SetFontFileList(Game.FontFiles);
            FontTypeConverter.SetFontList(Game.Fonts);
            GUIIndexTypeConverter.SetGUIList(Game.GUIs);
            RoomListTypeConverter.SetRoomList(Game.Rooms);
            RoomMaskResolutionTypeConverter.SetResolutionRange(1, 4);
            ScriptListTypeConverter.SetScriptList(Game.ScriptsAndHeaders);
            TranslationListTypeConverter.SetTranslationsList(Game.Translations);
            CustomColorConverter.ColorMode = Game.Settings.ColorDepth;
            AGSColor.ColorMapper = new GameColorMapper(Game);
            EditRules.SyncCursorsWithInteractionSchema(Game.Cursors, InteractionSchema.Instance);
        }

        public void Enter()
        {
            System.IO.Directory.SetCurrentDirectory(Directory);
        }

        public bool Save(CommandStack changes)
        {
            Enter();
            var host = new SaveHost();
            bool saved = ProjectFile.Save(Game, host, changes);
            Assert.That(host.Messages, Is.Empty, "messages of the save");
            return saved;
        }

        public bool GameFileIsCurrent()
        {
            Enter();
            return ProjectFile.GameFileIsCurrent(Game, new ProjectFileSection[0]);
        }

        public bool DialogIsCurrent(Dialog dialog)
        {
            Enter();
            return ProjectDialogs.DialogFileIsCurrent(dialog) && !dialog.Script.Modified;
        }

        public bool AllFilesCurrent()
        {
            return GameFileIsCurrent() && Game.Dialogs.All(DialogIsCurrent);
        }

        // The documents whose files differ from what a save would write, as ProjectDocument names them
        public List<string> ChangedDocuments()
        {
            var changed = new List<string>();
            if (!GameFileIsCurrent())
            {
                changed.Add(ProjectDocument.Game.ToString());
            }
            changed.AddRange(Game.Dialogs.Where(d => !DialogIsCurrent(d)).Select(d => ProjectDocument.Dialog(d.ID).ToString()));
            return changed;
        }

        // The documents that differ from their files although the stack does not call them unsaved
        public List<string> UnsavedButNotSaid(CommandStack changes)
        {
            var found = new List<string>();
            if (!changes.IsUnsaved(ProjectDocument.Game) && !GameFileIsCurrent())
            {
                found.Add(ProjectDocument.Game.ToString());
            }
            foreach (Dialog dialog in Game.Dialogs)
            {
                if (!changes.IsUnsaved(ProjectDocument.Dialog(dialog.ID)) && !DialogIsCurrent(dialog))
                {
                    found.Add(ProjectDocument.Dialog(dialog.ID).ToString());
                }
            }
            return found;
        }

        // Every file of the project's folder by its relative path, with its bytes
        public SortedDictionary<string, byte[]> Files()
        {
            var files = new SortedDictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            foreach (string file in System.IO.Directory.GetFiles(Directory, "*", SearchOption.AllDirectories))
            {
                files[file.Substring(Directory.Length + 1)] = File.ReadAllBytes(file);
            }
            return files;
        }

        // The files of two projects that differ, or that only one has
        public static List<string> DifferentFiles(SortedDictionary<string, byte[]> a, SortedDictionary<string, byte[]> b)
        {
            return a.Keys.Union(b.Keys, StringComparer.OrdinalIgnoreCase)
                .Where(name => !a.ContainsKey(name) || !b.ContainsKey(name) || !a[name].SequenceEqual(b[name]))
                .OrderBy(name => name, StringComparer.OrdinalIgnoreCase)
                .ToList();
        }

        // Every object that the paths reach from the roots, with its path, the roots first; byID: the
        // path names each element by its ID where it has one, so that it stays when a script name changes
        public List<KeyValuePair<string, object>> AllObjects(bool byID = false)
        {
            var objects = new List<KeyValuePair<string, object>>();
            var pending = new Queue<string>();
            pending.Enqueue("");
            while (pending.Count > 0)
            {
                string parent = pending.Dequeue();
                foreach (EntityEntry entry in EntityPaths.Children(Game, parent, 0, int.MaxValue).Entries)
                {
                    string path = entry.Path;
                    if (byID)
                    {
                        string last = entry.ID.HasValue ? entry.ID.ToString() : path.Substring(path.LastIndexOf('/') + 1);
                        path = parent.Length == 0 ? last : parent + "/" + last;
                    }
                    if (entry.TypeName != EntityPaths.COLLECTION_TYPE_NAME)
                    {
                        objects.Add(new KeyValuePair<string, object>(path, EntityPaths.Resolve(Game, path)));
                    }
                    pending.Enqueue(path);
                }
            }
            return objects;
        }
    }

    /// <summary>
    /// The editor's ColorMapper on a game of the test's own (the editor's reads AGSEditor.CurrentGame).
    /// </summary>
    internal sealed class GameColorMapper : IColorMapper
    {
        private readonly Game _game;

        public GameColorMapper(Game game)
        {
            _game = game;
        }

        public int MapRgbColorToAgsColorNumber(System.Drawing.Color rgbColor)
        {
            if (_game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return ColorMapper.FindNearestColorInGamePalette(rgbColor, _game.Palette);
            }
            return GameColors.ColorToAgsColorNumberDirect(rgbColor);
        }

        public System.Drawing.Color MapAgsColorNumberToRgbColor(int agsColorNumber)
        {
            if (_game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return agsColorNumber < 0 || agsColorNumber >= _game.Palette.Length ?
                    System.Drawing.Color.FromArgb(0) : _game.Palette[agsColorNumber].Color;
            }
            return ColorMapper.AgsColorNumberToColorDirect(agsColorNumber);
        }
    }
}
