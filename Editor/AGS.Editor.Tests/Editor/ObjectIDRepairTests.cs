using AGS.Types;
using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// ObjectIDRepair.FillGapsAndRenumberDuplicates, which the editor runs on every project it opens
    /// and before every build (Tasks.HandleObjectIDErrors shows its report): for each of the nine
    /// kinds of object it repairs, a gap in the IDs gets a filler object and a duplicate ID the next
    /// free one.
    ///
    /// The sample game (Tools/test/data/Game.agf) has gaps of its own, which the editor fills when it
    /// opens the sample (TheSampleHasGapsThatTheEditorFills); the other tests start from the sample
    /// with its IDs made sequential.
    /// </summary>
    [TestFixture]
    public class ObjectIDRepairTests
    {
        public class Kind
        {
            // the name in the report
            public string Name;
            public int FirstID;
            // the objects in the order of their list
            public Func<Game, List<IHasID>> Items;
            public Func<IHasID, string> NameOf;

            public override string ToString()
            {
                return Name;
            }
        }

        private static List<IHasID> Flat<T>(IEnumerable<T> items) where T : IHasID
        {
            return items.Cast<IHasID>().ToList();
        }

        private static readonly Kind AudioClipTypeKind = new Kind
        {
            Name = "Audio Clip Type", FirstID = AudioClipType.FIRST_VALID_ID,
            Items = g => Flat(g.AudioClipTypes), NameOf = o => ((AudioClipType)o).Name
        };

        public static readonly Kind[] Kinds =
        {
            new Kind { Name = "Audio Clip", Items = g => Flat(g.RootAudioClipFolder.AllItemsFlat), NameOf = o => ((AudioClip)o).ScriptName },
            AudioClipTypeKind,
            new Kind { Name = "Character", Items = g => Flat(g.RootCharacterFolder.AllItemsFlat), NameOf = o => ((Character)o).ScriptName },
            new Kind { Name = "Cursor", Items = g => Flat(g.Cursors), NameOf = o => ((MouseCursor)o).Name },
            new Kind { Name = "Dialog", Items = g => Flat(g.Dialogs), NameOf = o => ((Dialog)o).Name },
            new Kind { Name = "Font", Items = g => Flat(g.Fonts), NameOf = o => ((Font)o).Name },
            new Kind { Name = "GUI", Items = g => Flat(g.RootGUIFolder.AllItemsFlat), NameOf = o => ((GUI)o).Name },
            new Kind { Name = "GUI Controls", Items = g => Flat(g.GUIs.Single(gui => gui.Name == "gGui2").Controls), NameOf = o => ((GUIControl)o).Name },
            new Kind { Name = "Inventory Item", Items = g => Flat(g.RootInventoryItemFolder.AllItemsFlat), NameOf = o => ((InventoryItem)o).Name },
        };

        // A duplicate audio clip type is not renumbered (DuplicateAudioClipTypeKeepsItsID)
        public static readonly Kind[] KindsRenumberingDuplicates = Kinds.Where(k => k != AudioClipTypeKind).ToArray();

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        // The sample game with the IDs of every kind made sequential, in their order
        private static Game LoadSequential()
        {
            Game game = ProjectSamples.LoadGame();
            foreach (Kind kind in Kinds)
            {
                List<IHasID> items = kind.Items(game).OrderBy(o => o.ID).ToList();
                for (int i = 0; i < items.Count; ++i)
                {
                    items[i].ID = kind.FirstID + i;
                }
            }
            return game;
        }

        private static IEnumerable<int> SortedIDs(Kind kind, Game game)
        {
            return kind.Items(game).Select(o => o.ID).OrderBy(id => id);
        }

        private static string[] ReportLines(string report)
        {
            return report.Split(new[] { "\r\n", "\n" }, StringSplitOptions.RemoveEmptyEntries)
                .Where(line => line.StartsWith("- ")).ToArray();
        }

        [Test]
        public void TheSampleHasGapsThatTheEditorFills()
        {
            // Characters 0, 1 and 7, GUIs 1 and 2, inventory items 0, 1 and 4
            Game game = ProjectSamples.LoadGame();
            string report = ObjectIDRepair.FillGapsAndRenumberDuplicates(game);

            Assert.That(report, Is.Not.Null);
            Assert.That(ReportLines(report), Is.EqualTo(new[] { "- Character(s): 5", "- GUI(s): 1", "- Inventory Item(s): 2" }));
            foreach (Kind kind in Kinds)
            {
                List<IHasID> items = kind.Items(game);
                Assert.That(SortedIDs(kind, game), Is.EqualTo(Enumerable.Range(kind.FirstID, items.Count)), kind.Name);
            }
            // the fillers of all kinds share one sequence of names
            string[] fillerNames = Kinds.SelectMany(k => k.Items(game).Select(o => k.NameOf(o)))
                .Where(name => name.StartsWith("filler")).OrderBy(name => name).ToArray();
            Assert.That(fillerNames, Is.EquivalentTo(Enumerable.Range(1, 8).Select(i => "filler" + i)));
        }

        [Test]
        public void SequentialIDsAreLeftAlone()
        {
            Game game = LoadSequential();
            Dictionary<Kind, List<IHasID>> before = Kinds.ToDictionary(k => k, k => k.Items(game));

            Assert.That(ObjectIDRepair.FillGapsAndRenumberDuplicates(game), Is.Null);
            foreach (Kind kind in Kinds)
            {
                Assert.That(kind.Items(game), Is.EqualTo(before[kind]), kind.Name);
                Assert.That(SortedIDs(kind, game), Is.EqualTo(Enumerable.Range(kind.FirstID, before[kind].Count)), kind.Name);
            }
        }

        [TestCaseSource(nameof(Kinds))]
        public void AGapGetsAFiller(Kind kind)
        {
            Game game = LoadSequential();
            List<IHasID> before = kind.Items(game);
            IHasID last = before.Last();
            int gapID = last.ID;
            last.ID = gapID + 1;

            string report = ObjectIDRepair.FillGapsAndRenumberDuplicates(game);

            Assert.That(report, Is.Not.Null);
            Assert.That(ReportLines(report), Is.EqualTo(new[] { "- " + kind.Name + "(s): 1" }));
            List<IHasID> after = kind.Items(game);
            Assert.That(SortedIDs(kind, game), Is.EqualTo(Enumerable.Range(kind.FirstID, before.Count + 1)));
            Assert.That(last.ID, Is.EqualTo(gapID + 1), "the object after the gap keeps its ID");
            IHasID filler = after.Single(o => o.ID == gapID);
            Assert.That(before, Does.Not.Contain(filler));
            Assert.That(kind.NameOf(filler), Is.EqualTo("filler1"));
        }

        [Test]
        public void FillerGUIsAndControlsAreHidden()
        {
            Game game = LoadSequential();
            GUI gui = game.GUIs.Single(g => g.Name == "gGui2");
            gui.Controls.Last().ID += 1;
            game.RootGUIFolder.AllItemsFlat.Last().ID += 1;

            ObjectIDRepair.FillGapsAndRenumberDuplicates(game);

            NormalGUI fillerGUI = game.RootGUIFolder.AllItemsFlat.OfType<NormalGUI>().Single(g => g.Name.StartsWith("filler"));
            Assert.That(fillerGUI.Visible, Is.False);
            GUILabel fillerLabel = gui.Controls.OfType<GUILabel>().Single(c => c.Name.StartsWith("filler"));
            Assert.That(fillerLabel.Visible, Is.False);
        }

        [TestCaseSource(nameof(KindsRenumberingDuplicates))]
        public void ADuplicateGetsTheNextFreeID(Kind kind)
        {
            Game game = LoadSequential();
            List<IHasID> before = kind.Items(game);
            IHasID last = before.Last();
            last.ID = before[before.Count - 2].ID;

            string report = ObjectIDRepair.FillGapsAndRenumberDuplicates(game);

            // duplicates are repaired without a report
            Assert.That(report, Is.Null);
            Assert.That(kind.Items(game), Is.EquivalentTo(before), "no filler");
            Assert.That(SortedIDs(kind, game), Is.EqualTo(Enumerable.Range(kind.FirstID, before.Count)));
            Assert.That(last.ID, Is.EqualTo(kind.FirstID + before.Count - 1));
        }

        [Test]
        public void DuplicateAudioClipTypeKeepsItsID()
        {
            // A defect: the new ID of a duplicate is counted from 0, and audio clip types start at 1,
            // so the duplicate gets the ID it had. The test fails when that is fixed.
            Game game = LoadSequential();
            Assert.That(game.AudioClipTypes.Select(t => t.ID), Is.EqualTo(new[] { 1, 2 }));
            game.AudioClipTypes[1].ID = 1;

            Assert.That(ObjectIDRepair.FillGapsAndRenumberDuplicates(game), Is.Null);
            Assert.That(game.AudioClipTypes.Select(t => t.ID), Is.EqualTo(new[] { 1, 1 }));
        }
    }
}
