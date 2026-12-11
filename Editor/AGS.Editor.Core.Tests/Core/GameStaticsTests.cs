using AGS.Types;
using NUnit.Framework;
using System.Collections.Generic;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// GameStatics.Fill: the property grid's lists, color conversions and the cursors' interaction schema
    /// of a game, which a front end without the WinForms components has from it alone.
    /// </summary>
    [TestFixture]
    public class GameStaticsTests
    {
        private Game _game;

        [SetUp]
        public void SetUp()
        {
            // The statics of another game first, so that what the test reads is the sample's
            GameStatics.Fill(new Game());
            _game = ProjectSamples.LoadGame();
        }

        [TearDown]
        public void TearDown()
        {
            ProjectSamples.ResetSharedState();
        }

        private static IReadOnlyList<string> StandardValues(object target, string name)
        {
            return PropertyAccess.Describe(target).Single(d => d.Name == name).StandardValues;
        }

        private List<IReadOnlyList<string>> AllStandardValues()
        {
            return new List<IReadOnlyList<string>>
            {
                StandardValues(_game.Characters[0], nameof(Character.StartingRoom)),
                StandardValues(_game.Settings, nameof(Settings.TextWindowGUI)),
                StandardValues(_game.GUIs.SelectMany(g => g.Controls).OfType<GUILabel>().First(), nameof(GUILabel.Font)),
                StandardValues(_game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders()[0], nameof(AudioClip.Type)),
                StandardValues(_game.GlobalVariables.ToList()[0], nameof(GlobalVariable.Type)),
            };
        }

        [Test]
        public void TheListsAreTheGames()
        {
            GameStatics.Fill(_game);

            List<IReadOnlyList<string>> values = AllStandardValues();
            Assert.That(values[0], Is.EqualTo(new[] { "(None)" }.Concat(_game.Rooms.Select(r => r.Number + ": " + r.Description))));
            Assert.That(values[1], Is.EqualTo(new[] { "(None)" }.Concat(_game.GUIs.OfType<TextWindowGUI>().Where(g => g.ID != 0)
                .OrderBy(g => g.Name).Select(g => g.Name))));
            Assert.That(values[2], Is.EqualTo(new[] { "Null Font" }.Concat(_game.Fonts.Select(f => f.ScriptID))));
            Assert.That(values[3], Is.EqualTo(_game.AudioClipTypes.Select(t => t.Name)));
            Assert.That(values[4], Is.EqualTo(GlobalVariableTypes.Names));
            Assert.That(values[4].Take(4), Is.EqualTo(new[] { "int", "String", "float", "bool" }));
            Assert.That(values[4], Does.Contain("Character*").And.Contain("Overlay*").And.Not.Contain("String*"));
            Assert.That(PropertyAccess.Describe(_game.GlobalVariables.ToList()[0]).Single(d => d.Name == nameof(GlobalVariable.Type)).Kind,
                Is.EqualTo(PropertyAccess.KIND_LIST));
            Assert.That(values.Select(v => v.Count), Is.All.GreaterThan(1), "each list holds more than its empty entry");

            Assert.That(CustomColorConverter.ColorMode, Is.EqualTo(_game.Settings.ColorDepth));
            Assert.That(AGSColor.ColorMapper, Is.InstanceOf<GameColorMapper>());
            Assert.That(InteractionSchema.Instance.Events.Select(e => e.UID),
                Is.EqualTo(_game.Cursors.Where(c => c.CreateEvent).Select(c => c.EventUID)));
        }

        [Test]
        public void ASecondFillChangesNothing()
        {
            GameStatics.Fill(_game);
            List<IReadOnlyList<string>> first = AllStandardValues();
            List<string> firstEvents = InteractionSchema.Instance.Events.Select(e => e.UID + " " + e.EventName + " " + e.FunctionSuffix).ToList();

            GameStatics.Fill(_game);

            Assert.That(AllStandardValues(), Is.EqualTo(first));
            Assert.That(InteractionSchema.Instance.Events.Select(e => e.UID + " " + e.EventName + " " + e.FunctionSuffix), Is.EqualTo(firstEvents));
        }

        [Test]
        public void ARoomAddedToTheGameIsListedAfterAFill()
        {
            GameStatics.Fill(_game);
            _game.RootRoomFolder.Items.Add(new UnloadedRoom(99) { Description = "Added" });

            GameStatics.Fill(_game);

            Assert.That(StandardValues(_game.Characters[0], nameof(Character.StartingRoom)), Does.Contain("99: Added"));
        }
    }
}
