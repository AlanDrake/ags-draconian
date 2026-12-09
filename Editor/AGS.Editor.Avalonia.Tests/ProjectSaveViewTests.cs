using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;
using AGS.Editor.ViewModels;
using AGS.Types;
using Avalonia.Headless.NUnit;
using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// The save of the program, on the same copy of the sample as the views' other tests: File > Save writes what was
    /// changed and a fresh load reads it; a second save changes no byte; the game file has the WinForms editor's
    /// sections in their order; the question at close and its three answers; AGSEditor --resave without a window.
    /// </summary>
    public partial class ProjectViewsTests
    {
        private static string[] ComponentNames(string gameFile)
        {
            return ProjectSamples.LoadDocument(gameFile).DocumentElement.SelectNodes("Component").Cast<XmlElement>()
                .Select(e => e.GetAttribute("Name")).ToArray();
        }

        // cOne's AnimationDelay set to 17 through the grid
        private Character ChangeADelay()
        {
            ClickNode(CharacterNode("cOne"));
            TypeInto(Grid.FindRow("AnimationDelay"), "17");
            Assert.That(Model.Project.Changes.UnsavedDocuments, Is.Not.Empty);
            return Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne");
        }

        private int DelayInTheFiles()
        {
            using (OpenProject project = OpenProject.Load(_gameFile))
            {
                return project.Game.Characters.Single(c => c.ScriptName == "cOne").AnimationDelay;
            }
        }

        private void CloseTheWindow()
        {
            _window.Close();
            Settle();
        }

        [AvaloniaTest]
        public void ASavedEditIsInTheFilesAndNothingIsUnsaved()
        {
            Show();
            ChangeADelay();

            ClickMenu(_window.SaveItem);

            Assert.That(Model.Project.Changes.UnsavedDocuments, Is.Empty);
            Assert.That(_dialogs.Shown, Is.Empty, "a save without a message");
            CloseTheWindow();
            Assert.That(_dialogs.Shown, Is.Empty, "no question at close");
            Assert.That(_window.IsVisible, Is.False);
            _window = null;
            Assert.That(DelayInTheFiles(), Is.EqualTo(17));
        }

        // The save after the load writes the project in the current form; another save changes no file. Game.agf.bak is
        // the game file before a save, which is that of the first save from the second on: three saves are compared
        [AvaloniaTest]
        public void ASecondSaveChangesNoFileAndTheGameFileHasTheSectionsInOrder()
        {
            Show();
            Assert.That(Model.Save(), Is.True);
            Assert.That(Model.Save(), Is.True);
            Dictionary<string, string> first = FilesWithHashes(_projectDir);

            Assert.That(Model.Save(), Is.True);

            Dictionary<string, string> second = FilesWithHashes(_projectDir);
            Assert.That(second.Keys.Where(file => !first.ContainsKey(file) || first[file] != second[file]), Is.Empty);
            Assert.That(ComponentNames(_gameFile), Is.EqualTo(ProjectSections.GameFileNames));
        }

        [AvaloniaTest]
        public void CancelAtCloseKeepsTheWindowOpen()
        {
            Show();
            ChangeADelay();
            _dialogs.Answer = MainWindowViewModel.CANCEL;

            CloseTheWindow();

            Assert.That(_dialogs.Shown, Is.EqualTo(new[] { MainWindowViewModel.UNSAVED_QUESTION }));
            Assert.That(_window.IsVisible, Is.True);
            Assert.That(Model.Project.Changes.UnsavedDocuments, Is.Not.Empty);
            _dialogs.Answer = MainWindowViewModel.DONT_SAVE;
        }

        [AvaloniaTest]
        public void DontSaveAtCloseClosesWithTheFilesAsTheyWere()
        {
            Show();
            int saved = Model.Project.Game.Characters.Single(c => c.ScriptName == "cOne").AnimationDelay;
            ChangeADelay();
            _dialogs.Answer = MainWindowViewModel.DONT_SAVE;

            CloseTheWindow();

            Assert.That(_window.IsVisible, Is.False);
            _window = null;
            Assert.That(DelayInTheFiles(), Is.EqualTo(saved));
        }

        [AvaloniaTest]
        public void SaveAtCloseSavesAndCloses()
        {
            Show();
            ChangeADelay();
            _dialogs.Answer = MainWindowViewModel.SAVE;

            CloseTheWindow();

            Assert.That(_dialogs.Shown, Is.EqualTo(new[] { MainWindowViewModel.UNSAVED_QUESTION }));
            Assert.That(_window.IsVisible, Is.False);
            _window = null;
            Assert.That(DelayInTheFiles(), Is.EqualTo(17));
        }

        // A save that fails keeps the window open, the changes unsaved, the reason told
        [AvaloniaTest]
        public void ASaveThatFailsAtCloseKeepsTheWindowOpen()
        {
            Show();
            ChangeADelay();
            _dialogs.Answer = MainWindowViewModel.SAVE;
            File.SetAttributes(_gameFile, FileAttributes.ReadOnly);
            try
            {
                CloseTheWindow();

                Assert.That(_window.IsVisible, Is.True);
                Assert.That(_dialogs.Shown.Last(), Does.Contain("read-only"));
                Assert.That(Model.Project.Changes.UnsavedDocuments, Is.Not.Empty);
            }
            finally
            {
                File.SetAttributes(_gameFile, FileAttributes.Normal);
            }
            _dialogs.Answer = MainWindowViewModel.DONT_SAVE;
        }

        // The program's entry with --resave, as Script/compare_projects.py runs it with /resave: no window, the project
        // saved, the lock given back
        [Test]
        public void ResaveSavesTheProjectWithoutAWindow()
        {
            File.WriteAllText(Path.Combine(_projectDir, ProjectFormat.USER_DATA_FILE_NAME), "not xml");
            var errors = new StringWriter();

            int code = Program.Resave(_gameFile, errors);

            Assert.That(code, Is.EqualTo(0), errors.ToString());
            Assert.That(ComponentNames(_gameFile), Is.EqualTo(ProjectSections.GameFileNames));
            Assert.That(errors.ToString(), Does.Contain("user preferences file"), "the load's messages");
            Assert.That(File.Exists(Path.Combine(_projectDir, ProjectFormat.LOCK_FILE_NAME)), Is.False);
            Assert.That(Program.Main(new[] { "/resave", _gameFile }), Is.EqualTo(0), "as compare_projects.py passes it");
        }

        [Test]
        public void ResaveRefusesAProjectOfAnOlderFormat()
        {
            XmlDocument doc = ProjectSamples.LoadDocument(_gameFile);
            doc.DocumentElement.SetAttribute(ProjectFormat.XML_ATTRIBUTE_VERSION, "4.0.0.33");
            doc.Save(_gameFile);
            byte[] written = File.ReadAllBytes(_gameFile);
            var errors = new StringWriter();

            Assert.That(Program.Resave(_gameFile, errors), Is.EqualTo(1));

            Assert.That(errors.ToString(), Does.Contain("has to be upgraded"));
            Assert.That(File.ReadAllBytes(_gameFile), Is.EqualTo(written));
            Assert.That(Program.Resave(null, new StringWriter()), Is.EqualTo(1));
        }
    }
}
