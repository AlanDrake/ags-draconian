using System;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using AGS.Editor.Build;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia.Headless.NUnit;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The translations' commands of the tree, without a display: their menu entries; Update asks, runs, writes the
    /// source and leaves no undo; Compile with the stand-in po2tra; Make default language replaces a room's text, which
    /// the program's save writes.
    /// </summary>
    public partial class ProjectViewsTests
    {
        // A translation made by the tree's New translation and saved (its empty source written)
        private Translation NewSavedTranslation()
        {
            Run(Node("Translations"), "New translation");
            Model.CancelRename();
            Assert.That(Model.Save(), Is.True);
            return Model.Project.Game.Translations.Single();
        }

        private static CompileMessages Done(Task<CompileMessages> task)
        {
            Assert.That(task.IsCompleted, Is.True, "the command ran to its end");
            return task.Result;
        }

        [AvaloniaTest]
        public void TheTranslationsNodesHaveTheirMenuEntries()
        {
            Show();
            Assert.That(MenuHeaders(Node("Translations")), Is.EqualTo(new[] { "New translation" }), "no translation: no Update all");
            NewSavedTranslation();
            Assert.That(MenuHeaders(Node("Translations")), Is.EqualTo(new[] { "New translation", "-", "Update all", "Compile all" }));
            Assert.That(MenuHeaders(Node("Translations").Children.Single()), Is.EqualTo(new[]
            {
                MainWindowViewModel.RENAME, MainWindowViewModel.DELETE, "-", "Update", "Compile", "Make default language",
            }));
        }

        // Update asks first (No: nothing), saves, writes the game's texts into the source, and forgets the history
        [AvaloniaTest]
        public void UpdateAsksRunsAndLeavesNoUndo()
        {
            Show();
            Translation translation = NewSavedTranslation();
            Assert.That(Model.CanUndo, Is.True, "the New translation");

            _dialogs.Answer = MainWindowViewModel.NO;
            Assert.That(Done(Model.UpdateTranslations(new[] { translation })), Is.Null);
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.UPDATE_TRANSLATION_QUESTION));
            Assert.That(Model.CanUndo, Is.True);

            _dialogs.Answer = null;
            MenuEntry(Node("Translations").Children.Single(), "Update").Run();
            Settle();
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.TRANSLATIONS_UPDATED));
            string source = File.ReadAllText(Path.Combine(_projectDir, translation.FileName));
            Assert.That(source, Does.Contain("msgid \"A door\"").And.Contain("#: Room:1/"), "a room's text");
            Assert.That(Model.CanUndo, Is.False, "no undo after Update");
            Assert.That(Model.IsBuilding, Is.False);
            Assert.That(Model.Project.Game.HeldRooms, Is.Empty, "the rooms read for the pass let go");
        }

        // A save that fails stops Update and Make default: the messages say so, the history stays
        [AvaloniaTest]
        public void AFailedSaveStopsUpdateAndMakeDefault()
        {
            Show();
            Translation translation = NewSavedTranslation();
            Run(Node("Characters"), MainWindowViewModel.NEW_FOLDER);
            Model.CancelRename();
            string gameFile = Path.Combine(_projectDir, ProjectFormat.GAME_FILE_NAME);
            File.SetAttributes(gameFile, FileAttributes.ReadOnly);
            try
            {
                CompileMessages messages = Done(Model.UpdateTranslations(new[] { translation }));
                Assert.That(messages.Select(m => m.Message), Is.EqualTo(new[] { ProjectTranslations.NOT_SAVED }));
                Assert.That(Model.Output.Lines.Select(l => l.Text), Has.Member(ProjectTranslations.NOT_SAVED));
                Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.TRANSLATIONS_NOT_UPDATED));
                Assert.That(Model.CanUndo, Is.True, "the history kept");

                messages = Done(Model.MakeDefaultLanguage(translation));
                Assert.That(messages.Select(m => m.Message), Is.EqualTo(new[] { ProjectTranslations.NOT_SAVED }));
                Assert.That(_dialogs.Shown.Last(), Is.EqualTo(ProjectTranslations.NOT_SAVED));
                Assert.That(Model.CanUndo, Is.True);
            }
            finally
            {
                File.SetAttributes(gameFile, FileAttributes.Normal);
            }
        }

        // Compile runs the tools' po2tra on the source into Compiled/Data
        [AvaloniaTest]
        public void CompileRunsTheToolsPo2tra()
        {
            string tools = ToolsFolder(SuccessWithWarning);
            string host = Path.Combine(AppContext.BaseDirectory, "FakeTool", OperatingSystem.IsWindows() ? "faketool.exe" : "faketool");
            CopyTool(host, tools, ToolFiles.FileName("po2tra"), new[] { "args po2tra.args" });
            ShowWithTools(tools);
            Translation translation = NewSavedTranslation();

            CompileMessages messages = Model.CompileTranslations(new[] { translation });
            Settle();
            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.Message)));
            Assert.That(Model.Output.Lines.Select(l => l.Text), Has.Member("Translation(s) compiled successfully"));
            string[] args = File.ReadAllLines(Path.Combine(tools, "po2tra.args"));
            Assert.That(args[0], Is.EqualTo(Path.GetFullPath(Path.Combine(_projectDir, translation.FileName))));
            Assert.That(args[1], Is.EqualTo(Path.GetFullPath(Path.Combine(_projectDir, "Compiled", "Data", translation.CompiledFileName))));
        }

        // Make default language replaces a room object's name with its translation; the program's save writes the room
        [AvaloniaTest]
        public void MakeDefaultReplacesTheGamesTextAndSaves()
        {
            Show();
            Translation translation = NewSavedTranslation();
            Done(Model.UpdateTranslations(new[] { translation }));
            translation.TryLoadData();
            translation.TranslatedEntries["A door"].Value = "Une porte";
            translation.SaveData();
            Run(Node("Characters"), MainWindowViewModel.NEW_FOLDER);
            Model.CancelRename();
            Assert.That(Model.CanUndo, Is.True);

            CompileMessages messages = Done(Model.MakeDefaultLanguage(translation));
            Settle();
            Assert.That(messages.HasErrors, Is.False, string.Join(Environment.NewLine, messages.Select(m => m.Message)));
            Assert.That(_dialogs.Shown, Has.Member(MainWindowViewModel.MAKE_DEFAULT_QUESTION));
            Assert.That(_dialogs.Shown.Last(), Is.EqualTo(MainWindowViewModel.GAME_TEXT_REPLACED));
            Assert.That(File.ReadAllText(Path.Combine(_projectDir, "Rooms", "1", "data.xml")), Does.Contain("Une porte"));
            Assert.That(Model.CanUndo, Is.False);
            Assert.That(Model.ScriptsUnsaved || Model.Project.Changes.UnsavedDocuments.Any(), Is.False, "saved");
        }
    }
}
