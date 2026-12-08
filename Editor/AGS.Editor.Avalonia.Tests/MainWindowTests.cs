using AGS.Editor.ViewModels;
using AGS.Editor.Views;
using AGS.Types;
using Avalonia.Controls;
using Avalonia.Headless.NUnit;
using NUnit.Framework;
using System.IO;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// The main window on a project, read without a display. Each test works on a copy of the sample
    /// project (Tools/test/data) in a folder of its own in the temporary directory: a load makes the
    /// project's folder the current directory and creates the standard folders in it. The TearDown
    /// closes the window, which gives the project's lock back, restores the current directory and
    /// deletes the folder.
    /// </summary>
    [TestFixture]
    public class MainWindowTests
    {
        private string _oldDirectory;
        private string _projectDir;
        private string _gameFile;
        private MainWindow _window;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _projectDir = Path.Combine(Path.GetTempPath(), "ags-avalonia-test-" + Path.GetRandomFileName());
            string source = Path.GetDirectoryName(ProjectSamples.FindFile(ProjectSamples.GameFile));
            foreach (string file in Directory.GetFiles(source, "*", SearchOption.AllDirectories))
            {
                string copy = Path.Combine(_projectDir, file.Substring(source.Length + 1));
                Directory.CreateDirectory(Path.GetDirectoryName(copy));
                File.Copy(file, copy);
            }
            _gameFile = Path.Combine(_projectDir, ProjectFormat.GAME_FILE_NAME);
        }

        [TearDown]
        public void TearDown()
        {
            if (_window != null)
            {
                _window.Close();
                _window = null;
            }
            Directory.SetCurrentDirectory(_oldDirectory);
            Directory.Delete(_projectDir, true);
            ProjectSamples.ResetSharedState();
        }

        // The window as the program shows it for its arguments
        private MainWindow Show(params string[] args)
        {
            _window = new MainWindow { DataContext = MainWindowViewModel.ForCommandLine(args) };
            _window.Show();
            return _window;
        }

        private static string MessageShown(MainWindow window)
        {
            TextBlock text = window.FindControl<TextBlock>("MessageText");
            return text.IsVisible ? text.Text : null;
        }

        [AvaloniaTest]
        public void AProjectOpensInAWindowWithTheGamesName()
        {
            MainWindow window = Show(_gameFile);

            Assert.That(window.Title, Is.EqualTo("ags4-auto-test - AGS Editor (Draconian Edition)"));
            Assert.That(MessageShown(window), Is.Null);
            var project = ((MainWindowViewModel)window.DataContext).Project;
            Assert.That(project.Game.Settings.GameName, Is.EqualTo("ags4-auto-test"));
            Assert.That(project.Game.Rooms.Count, Is.EqualTo(2));
            Assert.That(project.LoadMessages, Has.Count.EqualTo(1), "the sample's gaps in its IDs are reported");
        }

        // The lock that the WinForms editor holds too: one editor per project
        [AvaloniaTest]
        public void AnOpenProjectIsLockedUntilItsWindowCloses()
        {
            MainWindow window = Show(_gameFile);

            Assert.That(() => ProjectFile.CheckNotOpenInAnotherEditor(),
                Throws.TypeOf<AGSEditorException>().With.Message.Contains("already open"));
            Assert.That(MessageShown(Show(_gameFile)), Does.Contain("already open"), "a second window of the program");
            _window.Close();

            window.Close();

            Assert.That(() => ProjectFile.CheckNotOpenInAnotherEditor(), Throws.Nothing);
            Assert.That(File.Exists(Path.Combine(_projectDir, ProjectFormat.LOCK_FILE_NAME)), Is.False);
        }

        // The upgrade's wizard and six of its tasks are in the WinForms editor (docs/refactor/AVALONIA.md 3.0):
        // the project is refused before anything of it is changed
        [AvaloniaTest]
        public void AProjectOfAnOlderFormatIsRefusedWithAMessage()
        {
            XmlDocument doc = ProjectSamples.LoadDocument(_gameFile);
            doc.DocumentElement.SetAttribute(ProjectFormat.XML_ATTRIBUTE_VERSION, "4.0.0.33");
            doc.DocumentElement.SetAttribute(ProjectFormat.XML_ATTRIBUTE_EDITOR_VERSION, "4.00.00.33");
            doc.Save(_gameFile);
            byte[] written = File.ReadAllBytes(_gameFile);
            string[] files = Directory.GetFileSystemEntries(_projectDir, "*", SearchOption.AllDirectories);

            MainWindow window = Show(_gameFile);

            Assert.That(window.Title, Is.EqualTo("AGS Editor (Draconian Edition)"));
            Assert.That(MessageShown(window), Does.Contain("saved by AGS 4.0.0.33").And.Contain("has to be upgraded"));
            Assert.That(((MainWindowViewModel)window.DataContext).Project, Is.Null);
            Assert.That(File.ReadAllBytes(_gameFile), Is.EqualTo(written));
            Assert.That(Directory.GetFileSystemEntries(_projectDir, "*", SearchOption.AllDirectories), Is.EqualTo(files));
        }

        [AvaloniaTest]
        public void AProjectNewerThanTheEditorIsRefusedWithTheCoresMessage()
        {
            XmlDocument doc = ProjectSamples.LoadDocument(_gameFile);
            doc.DocumentElement.SetAttribute(ProjectFormat.XML_ATTRIBUTE_VERSION, "4.0.0.99");
            doc.Save(_gameFile);

            MainWindow window = Show(_gameFile);

            Assert.That(window.Title, Is.EqualTo("AGS Editor (Draconian Edition)"));
            Assert.That(MessageShown(window), Does.Contain("was not opened").And.Contain("newer version of the editor"));
        }

        [AvaloniaTest]
        public void AFileThatIsNotThereIsReported()
        {
            string missing = Path.Combine(_projectDir, "Elsewhere", ProjectFormat.GAME_FILE_NAME);

            MainWindow window = Show(missing);

            Assert.That(window.Title, Is.EqualTo("AGS Editor (Draconian Edition)"));
            Assert.That(MessageShown(window), Does.Contain(missing).And.Contain("was not opened"));
        }

        [AvaloniaTest]
        public void WithoutAnArgumentTheWindowSaysHowToOpenAProject()
        {
            MainWindow window = Show();

            Assert.That(window.Title, Is.EqualTo("AGS Editor (Draconian Edition)"));
            Assert.That(MessageShown(window), Is.EqualTo(MainWindowViewModel.NoProjectMessage));
        }
    }
}
