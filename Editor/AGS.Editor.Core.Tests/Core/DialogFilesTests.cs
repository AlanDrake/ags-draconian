using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// A dialog's files follow its names (ProjectDialogs.MoveFilesToCurrentNames: the editor's move, with the
    /// record of the files on disk, Dialog.FilesOnDisk), and the check that refuses a name whose place on disk
    /// is taken (ProjectDialogs.RenameRefusal, through EditRules.CheckName): on the sample project loaded and
    /// saved once, whose two dialogs (dDialog1, dDialogWithParser) get their scripts' files here. A move that
    /// fails part-way puts every file back.
    /// </summary>
    [TestFixture]
    public class DialogFilesTests
    {
        private string _oldDirectory;
        private string _testDir;
        private TestProject _project;
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            _oldDirectory = Directory.GetCurrentDirectory();
            _testDir = Path.Combine(Path.GetTempPath(), "ags-dialogfiles-test-" + Path.GetRandomFileName());
            _project = TestProject.Load(Path.Combine(_testDir, "Project"));
            _game = _project.Game;
            _project.Enter();
            foreach (Dialog dialog in _game.Dialogs)
            {
                File.WriteAllText(dialog.ScriptFileName, ScriptOf(dialog.ScriptName));
            }
        }

        [TearDown]
        public void TearDown()
        {
            Directory.SetCurrentDirectory(_oldDirectory);
            foreach (string file in Directory.GetFiles(_testDir, "*", SearchOption.AllDirectories))
            {
                File.SetAttributes(file, FileAttributes.Normal);
            }
            Directory.Delete(_testDir, true);
            ProjectSamples.ResetSharedState();
        }

        private static string ScriptOf(string dialogName)
        {
            return "// " + dialogName + "\r\n@S\r\nreturn\r\n";
        }

        // The files of the Dialogs folder by name, with their bytes
        private static SortedDictionary<string, byte[]> DialogFolder()
        {
            var files = new SortedDictionary<string, byte[]>(StringComparer.Ordinal);
            foreach (string file in Directory.GetFiles(Dialog.DIALOG_FILES_DIRECTORY))
            {
                files[Path.GetFileName(file)] = File.ReadAllBytes(file);
            }
            return files;
        }

        private static string Text(SortedDictionary<string, byte[]> files, string name)
        {
            return System.Text.Encoding.UTF8.GetString(files[name]);
        }

        // A file of the dialogs' folder, as the product names it
        private static string InDialogs(string file)
        {
            return Path.Combine("Dialogs", file);
        }

        private Dialog First
        {
            get { return _game.Dialogs[0]; }
        }

        // --- the move ---

        [Test]
        public void TheRecordIsTheFilesAsReadOrWritten()
        {
            Assert.That(First.FilesOnDisk.DataFile, Is.EqualTo(InDialogs("dDialog1.xml")));
            Assert.That(First.FilesOnDisk.ScriptFile, Is.EqualTo(InDialogs("dDialog1.dasc")));
            Assert.That(First.FilesOnDisk.ID, Is.EqualTo(0));
            Assert.That(((Dialog)First.Clone()).FilesOnDisk, Is.Null, "a copy has no files yet");
            Assert.That(TestProject.LoadFolder(_project.Directory).Game.Dialogs[1].FilesOnDisk.DataFile, Is.EqualTo(InDialogs("dDialogWithParser.xml")),
                "recorded by the load");
            _project.Enter();
        }

        // A rename moves both files: the script's bytes as they were, the xml document written with the new name,
        // its stamp recorded; no .bkp is left
        [Test]
        public void ARenameMovesBothFilesAndWritesTheNewName()
        {
            byte[] script = File.ReadAllBytes(First.ScriptFileName);
            First.ScriptName = "dRenamed";

            ProjectDialogs.MoveFilesToCurrentNames(_game);

            SortedDictionary<string, byte[]> files = DialogFolder();
            Assert.That(files.Keys, Is.EqualTo(new[] { "dDialogWithParser.dasc", "dDialogWithParser.xml", "dRenamed.dasc", "dRenamed.xml" }));
            Assert.That(files["dRenamed.dasc"], Is.EqualTo(script));
            Assert.That(Text(files, "dRenamed.xml"), Does.Contain("<ScriptName>dRenamed</ScriptName>"));
            Assert.That(ProjectDialogs.DialogFileIsCurrent(First), Is.True);
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty);
            Assert.That(First.FilesOnDisk.DataFile, Is.EqualTo(First.DataFileName));
            Assert.That(First.Script.FileName, Is.EqualTo(First.ScriptFileName));

            ProjectDialogs.MoveFilesToCurrentNames(_game);
            Assert.That(DialogFolder().Keys, Is.EqualTo(files.Keys), "a second run moves nothing");
        }

        // A dialog without a script name has the files @dialog<ID>, both ways
        [Test]
        public void AnUnnamedDialogsFilesAreNamedByItsID()
        {
            byte[] script = File.ReadAllBytes(First.ScriptFileName);
            First.ScriptName = string.Empty;
            ProjectDialogs.MoveFilesToCurrentNames(_game);
            Assert.That(DialogFolder().Keys, Is.EqualTo(new[] { "@dialog0.dasc", "@dialog0.xml", "dDialogWithParser.dasc", "dDialogWithParser.xml" }));

            First.ScriptName = "dNamedAgain";
            ProjectDialogs.MoveFilesToCurrentNames(_game);
            SortedDictionary<string, byte[]> files = DialogFolder();
            Assert.That(files.Keys, Is.EqualTo(new[] { "dDialogWithParser.dasc", "dDialogWithParser.xml", "dNamedAgain.dasc", "dNamedAgain.xml" }));
            Assert.That(files["dNamedAgain.dasc"], Is.EqualTo(script));
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty);
        }

        // A script modified in memory stays modified: the file moved is the disk's, the save writes the memory's
        // under the new name
        [Test]
        public void AModifiedScriptStaysModifiedAndIsSavedUnderTheNewName()
        {
            First.Script.Text = "// changed in memory\r\n@S\r\nreturn\r\n";
            Assert.That(First.Script.Modified, Is.True);
            First.ScriptName = "dRenamed";

            ProjectDialogs.MoveFilesToCurrentNames(_game);

            Assert.That(File.ReadAllText(First.ScriptFileName), Is.EqualTo(ScriptOf("dDialog1")));
            Assert.That(First.Script.Modified, Is.True);
            Assert.That(_project.Save(null), Is.True);
            Assert.That(File.ReadAllText(InDialogs("dRenamed.dasc")), Is.EqualTo(First.Script.Text));
            Assert.That(File.Exists(InDialogs("dDialog1.dasc")), Is.False);
        }

        // An ID changed alone (swapped, as the editor's Change ID does): the files keep their names, the xml
        // documents are written with the new IDs
        [Test]
        public void AnIDChangedAloneRewritesTheXmlDocuments()
        {
            Dialog second = _game.Dialogs[1];
            First.ID = 1;
            second.ID = 0;

            ProjectDialogs.MoveFilesToCurrentNames(_game);

            SortedDictionary<string, byte[]> files = DialogFolder();
            Assert.That(files.Keys, Is.EqualTo(new[] { "dDialog1.dasc", "dDialog1.xml", "dDialogWithParser.dasc", "dDialogWithParser.xml" }));
            Assert.That(Text(files, "dDialog1.xml"), Does.Contain("<ID>1</ID>"));
            Assert.That(Text(files, "dDialogWithParser.xml"), Does.Contain("<ID>0</ID>"));
            Assert.That(First.FilesOnDisk.ID, Is.EqualTo(1));
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty);
        }

        // Two dialogs without names whose IDs were swapped: the first moves onto the other's file, which is still
        // there (the editor's way moves dialog by dialog): refused, and everything is put back
        [Test]
        public void TheSwapOfTwoUnnamedDialogsIsPutBack()
        {
            Dialog second = _game.Dialogs[1];
            First.ScriptName = string.Empty;
            second.ScriptName = string.Empty;
            ProjectDialogs.MoveFilesToCurrentNames(_game);
            SortedDictionary<string, byte[]> before = DialogFolder();
            Assert.That(before.Keys, Is.EqualTo(new[] { "@dialog0.dasc", "@dialog0.xml", "@dialog1.dasc", "@dialog1.xml" }));
            First.ID = 1;
            second.ID = 0;

            Assert.Throws<AGSEditorException>(() => ProjectDialogs.MoveFilesToCurrentNames(_game));

            Assert.That(TestProject.DifferentFiles(DialogFolder(), before), Is.Empty);
            Assert.That(First.FilesOnDisk.ID, Is.EqualTo(0));
        }

        // A move that fails part-way puts back what it did: a file in the place of the new script that is held open
        // (the data file was moved already), and an old script held open for reading (it is copied, not deleted)
        [TestCase(true)]
        [TestCase(false)]
        public void AMoveThatFailsPartWayPutsEverythingBack(bool targetInTheWay)
        {
            if (!targetInTheWay)
            {
                ProjectSamples.NeedsAnOpenFileToBeHeld();
            }
            string target = InDialogs("dLocked.dasc");
            if (targetInTheWay)
            {
                File.WriteAllText(target, "another program's");
            }
            SortedDictionary<string, byte[]> before = DialogFolder();
            FileStamp stamp = First.DataFileStamp;
            DialogFiles record = First.FilesOnDisk;
            First.ScriptName = "dLocked";

            AGSEditorException error;
            using (new FileStream(targetInTheWay ? target : InDialogs("dDialog1.dasc"), FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                error = Assert.Throws<AGSEditorException>(() => ProjectDialogs.MoveFilesToCurrentNames(_game));
            }

            Assert.That(error.Message, Does.Contain(targetInTheWay ? target : InDialogs("dDialog1.dasc")));
            Assert.That(TestProject.DifferentFiles(DialogFolder(), before), Is.Empty, "the files and their bytes, no .bkp");
            Assert.That(First.FilesOnDisk, Is.SameAs(record));
            Assert.That(First.DataFileStamp, Is.EqualTo(stamp));
            First.ScriptName = "dDialog1";
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty, "the times too");
        }

        // A write of the xml document that fails (the moved document is read-only) puts back the moves made before
        [Test]
        public void AFailedWriteOfTheXmlDocumentPutsTheMovesBack()
        {
            File.SetAttributes(First.DataFileName, FileAttributes.ReadOnly);
            SortedDictionary<string, byte[]> before = DialogFolder();
            First.ScriptName = "dRenamed";

            Assert.Throws<AGSEditorException>(() => ProjectDialogs.MoveFilesToCurrentNames(_game));

            Assert.That(TestProject.DifferentFiles(DialogFolder(), before), Is.Empty);
            First.ScriptName = "dDialog1";
            Assert.That(ProjectFile.ChangedOnDisk(_game, new ProjectFileSection[0]), Is.Empty);
        }

        // --- the check of a name ---

        // A name whose files are on disk and are not the dialog's own: refused with the file's name; the dialog's own
        // files in another case are no obstacle
        [Test]
        public void ANameWhoseFileIsOnDiskIsRefused()
        {
            File.WriteAllText(InDialogs("dLeftOver.xml"), "<Dialog />");

            Assert.That(EditRules.CheckName(_game, First, "ScriptName", "dLeftOver"), Does.Contain(InDialogs("dLeftOver.xml")));
            Assert.That(ProjectDialogs.RenameRefusal(First, "dLeftOver"), Does.Contain(InDialogs("dLeftOver.xml")));
            Assert.That(ProjectDialogs.RenameRefusal(First, "DDIALOG1"), Is.Null, "its own files");
            Assert.That(ProjectDialogs.RenameRefusal(First, "dFree"), Is.Null);
            Assert.That(EditRules.CheckName(_game, First, "ScriptName", "dDialogWithParser"), Is.EqualTo(EditRules.SCRIPT_NAME_USED));
        }

        // The grid's side checks after the write: the dialog has the new name, its files are still the old ones
        [Test]
        public void TheCheckAfterTheWriteJudgesByTheFilesOnDisk()
        {
            File.WriteAllText(InDialogs("dLeftOver.dasc"), "// left");
            First.ScriptName = "dLeftOver";

            Assert.That(EditRules.Check(_game, First, "ScriptName", First.ScriptName), Does.Contain(InDialogs("dLeftOver.dasc")));
            First.ScriptName = "dFree";
            Assert.That(EditRules.Check(_game, First, "ScriptName", First.ScriptName), Is.Null);
        }

        // A .bkp beside one of the dialog's files, which the move's copy would not replace: refused with its name
        [Test]
        public void ALeftoverBackupIsRefused()
        {
            File.WriteAllText(InDialogs("dDialog1.dasc.bkp"), "left over");

            Assert.That(ProjectDialogs.RenameRefusal(First, "dFree"), Does.Contain(InDialogs("dDialog1.dasc.bkp")));
            Assert.That(ProjectDialogs.RenameRefusal(First, "dDialog1"), Is.Null, "no move, no copy");
        }
    }
}
