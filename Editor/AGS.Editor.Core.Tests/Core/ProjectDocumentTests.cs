using NUnit.Framework;
using System.Collections.Generic;

namespace AGS.Editor
{
    /// <summary>
    /// The documents a command names (ProjectDocument): their keys, equality and hash, and their text
    /// in messages.
    /// </summary>
    [TestFixture]
    public class ProjectDocumentTests
    {
        [Test]
        public void TheMakersGiveTheKindAndTheKey()
        {
            Assert.That(ProjectDocument.Game.Kind, Is.EqualTo(DocumentKind.Game));
            Assert.That(ProjectDocument.Game.Key, Is.EqualTo(""));
            Assert.That(ProjectDocument.Dialog(3).Kind, Is.EqualTo(DocumentKind.Dialog));
            Assert.That(ProjectDocument.Dialog(3).Key, Is.EqualTo("3"));
            Assert.That(ProjectDocument.Room(5).Kind, Is.EqualTo(DocumentKind.Room));
            Assert.That(ProjectDocument.Room(5).Key, Is.EqualTo("5"));
            Assert.That(ProjectDocument.Script("GlobalScript.asc").Kind, Is.EqualTo(DocumentKind.Script));
            Assert.That(ProjectDocument.Script("GlobalScript.asc").Key, Is.EqualTo("GlobalScript.asc"));
        }

        [Test]
        public void DocumentsOfTheSameKindAndKeyAreEqual()
        {
            Assert.That(ProjectDocument.Dialog(3), Is.EqualTo(ProjectDocument.Dialog(3)));
            Assert.That(ProjectDocument.Dialog(3) == ProjectDocument.Dialog(3), Is.True);
            Assert.That(ProjectDocument.Dialog(3) != ProjectDocument.Dialog(3), Is.False);
            Assert.That(ProjectDocument.Dialog(3).Equals(ProjectDocument.Dialog(3)), Is.True);
            Assert.That(ProjectDocument.Dialog(3).Equals((object)ProjectDocument.Dialog(3)), Is.True);
            Assert.That(ProjectDocument.Game == ProjectDocument.Game, Is.True);
            Assert.That(ProjectDocument.Room(5) == ProjectDocument.Room(5), Is.True);
        }

        [Test]
        public void DocumentsThatDifferInKindOrKeyAreNotEqual()
        {
            Assert.That(ProjectDocument.Dialog(3) == ProjectDocument.Dialog(4), Is.False);
            Assert.That(ProjectDocument.Dialog(3) != ProjectDocument.Dialog(4), Is.True);
            Assert.That(ProjectDocument.Dialog(3) == ProjectDocument.Room(3), Is.False, "the same key, another kind");
            Assert.That(ProjectDocument.Script("3") == ProjectDocument.Dialog(3), Is.False);
            Assert.That(ProjectDocument.Game == ProjectDocument.Script(""), Is.False);
            Assert.That(ProjectDocument.Dialog(3).Equals((object)"3"), Is.False);
            Assert.That(ProjectDocument.Dialog(3).Equals(null), Is.False);
        }

        // Script file names compare as Windows compares them, without case
        [Test]
        public void AScriptsKeyComparesWithoutCase()
        {
            ProjectDocument script = ProjectDocument.Script("GlobalScript.asc");
            ProjectDocument other = ProjectDocument.Script("globalscript.ASC");

            Assert.That(script == other, Is.True);
            Assert.That(script.Equals(other), Is.True);
            Assert.That(script.GetHashCode(), Is.EqualTo(other.GetHashCode()));
            Assert.That(script == ProjectDocument.Script("GlobalScript.ash"), Is.False);
            Assert.That(new HashSet<ProjectDocument> { script, other }.Count, Is.EqualTo(1));
        }

        [Test]
        public void EqualDocumentsHaveTheSameHash()
        {
            Assert.That(ProjectDocument.Game.GetHashCode(), Is.EqualTo(ProjectDocument.Game.GetHashCode()));
            Assert.That(ProjectDocument.Dialog(3).GetHashCode(), Is.EqualTo(ProjectDocument.Dialog(3).GetHashCode()));
            Assert.That(ProjectDocument.Room(5).GetHashCode(), Is.EqualTo(ProjectDocument.Room(5).GetHashCode()));

            var set = new HashSet<ProjectDocument> { ProjectDocument.Game, ProjectDocument.Dialog(3), ProjectDocument.Room(3),
                ProjectDocument.Script("3"), ProjectDocument.Dialog(3), ProjectDocument.Game };
            Assert.That(set.Count, Is.EqualTo(4));
            Assert.That(set.Contains(ProjectDocument.Room(3)), Is.True);
            Assert.That(set.Contains(ProjectDocument.Room(4)), Is.False);
        }

        [Test]
        public void TheDefaultValueIsTheGame()
        {
            ProjectDocument none = default(ProjectDocument);

            Assert.That(none.Key, Is.EqualTo(""));
            Assert.That(none == ProjectDocument.Game, Is.True);
            Assert.That(none.GetHashCode(), Is.EqualTo(ProjectDocument.Game.GetHashCode()));
        }

        [Test]
        public void ADocumentReadsAsInAMessage()
        {
            Assert.That(ProjectDocument.Game.ToString(), Is.EqualTo("Game.agf"));
            Assert.That(ProjectDocument.Dialog(3).ToString(), Is.EqualTo("dialog 3"));
            Assert.That(ProjectDocument.Room(5).ToString(), Is.EqualTo("room 5"));
            Assert.That(ProjectDocument.Script("GlobalScript.asc").ToString(), Is.EqualTo("GlobalScript.asc"));
        }
    }
}
