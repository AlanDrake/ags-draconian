using AGS.Types;
using Newtonsoft.Json.Linq;
using NUnit.Framework;
using System;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The MCP server's tools that read or change the sprites' pixels (picture, import_sprites, replace_sprites)
    /// and the sprite file in unsaved: ProjectToolsTests' fixture with a sprite store of the tests' own
    /// (FakeSpriteStore), whose pictures SpriteSheetPicture draws.
    /// </summary>
    [TestFixture]
    public class ProjectToolsSpriteTests : ProjectToolsFixture
    {
        private FakeSpriteStore _store;

        // A save clears the store's Modified, as the editor's save of the sprite file
        private protected override TestFrontEnd MakeFrontEnd()
        {
            _store = new FakeSpriteStore(() => _project.Game);
            return new TestFrontEnd(_project, _store) { Saved = () => _store.Modified = false };
        }

        // --- picture ---

        // The content of a picture that succeeded: the label, the image, the legend, and no structured content (with
        // it a client drops the text); the image's data is a PNG
        private JArray Picture(string argumentsJson)
        {
            JObject result = Call("picture", argumentsJson);
            Assert.That(result["isError"], Is.Null, (string)result["content"][0]["text"]);
            Assert.That(result["structuredContent"], Is.Null);
            JArray content = (JArray)result["content"];
            Assert.That(content.Count, Is.EqualTo(3), content.ToString());
            Assert.That(((JObject)content[1]).Properties().Select(p => p.Name), Is.EquivalentTo(new[] { "type", "data", "mimeType" }));
            Assert.That((string)content[1]["type"], Is.EqualTo("image"));
            Assert.That((string)content[1]["mimeType"], Is.EqualTo("image/png"));
            byte[] png = Convert.FromBase64String((string)content[1]["data"]);
            Assert.That(png.Take(8), Is.EqualTo(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A }));
            Assert.That((string)content[2]["type"], Is.EqualTo("text"));
            return content;
        }

        private static string Label(JArray content)
        {
            return (string)content[0]["text"];
        }

        private static string Legend(JArray content)
        {
            return (string)content[2]["text"];
        }

        private void AddRootSprites(int first, int count, int size)
        {
            for (int n = first; n < first + count; ++n)
            {
                _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(n, size, size));
            }
        }

        [Test]
        public void PictureDrawsSpritesByNumberAndByScriptName()
        {
            JArray content = Picture("{\"sprites\":[3,\"SPR_CIRCLE\",\"3\"]}");

            Assert.That(_store.Calls, Is.EqualTo(new[] { "Picture 3,1 0 1" }), "in the order given, once each");
            Assert.That(Label(content), Does.StartWith("Sprites 3 and 1: page 1 of 1"));
            Assert.That(Label(content), Does.Contain("scale 4x").And.Contain("2 columns"));
            Assert.That(Legend(content), Does.Contain("3, 1 SPR_CIRCLE"));
            Assert.That(Legend(content), Does.Not.Contain("smaller"));

            JArray one = Picture("{\"sprites\":[\"SPR_CIRCLE\"],\"scale\":2}");
            Assert.That(_store.Calls.Last(), Is.EqualTo("Picture 1 2 1"));
            Assert.That(Label(one), Does.StartWith("Sprite 1: ").And.Contain("scale 2x").And.Contain("no number"));
        }

        // A folder as list Sprites names it: its own sprites in the order of their numbers, not its subfolders'; "" is
        // the root
        [Test]
        public void PictureDrawsTheSpritesOfAFolder()
        {
            JArray content = Picture("{\"folder\":\"DrawingSurfaceTests\"}");
            Assert.That(_store.Calls, Is.EqualTo(new[] { "Picture 1,2,3,4 0 1" }));
            Assert.That(Label(content), Does.StartWith("Folder DrawingSurfaceTests, 4 sprites: page 1 of 1"));

            _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(12, 8, 8));
            _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(10, 8, 8));
            Picture("{\"folder\":\"\"}");
            Assert.That(_store.Calls.Last(), Is.EqualTo("Picture 10,12 0 1"));
        }

        [Test]
        public void PictureRefusesWhatItCannotDraw()
        {
            Assert.That(Error("picture", "{\"sprites\":[1],\"folder\":\"\"}"), Does.Contain("sprites").And.Contain("folder"));
            Assert.That(Error("picture", "{}"), Does.Contain("sprites").And.Contain("folder"));
            Assert.That(Error("picture", "{\"sprites\":[]}"), Does.Contain("sprites"));
            Assert.That(Error("picture", "{\"sprites\":[1,999]}"), Does.Contain("999"));
            Assert.That(Error("picture", "{\"sprites\":[\"NO_SUCH\"]}"), Does.Contain("NO_SUCH"));
            string folder = Error("picture", "{\"folder\":\"Nope\"}");
            Assert.That(folder, Does.Contain("Nope").And.Contain("DrawingSurfaceTests"));
            Assert.That(Error("picture", "{\"folder\":\"\"}"), Does.Contain("DrawingSurfaceTests"), "the root has no sprites of its own");
            Assert.That(Error("picture", "{\"sprites\":[true]}"), Does.Contain("sprites"));
            Assert.That(Error("picture", "{\"sprites\":[1],\"scale\":9}"), Does.Contain("scale"));
            Assert.That(Error("picture", "{\"sprites\":[1],\"page\":0}"), Does.Contain("page"));
            Assert.That(_store.Calls, Is.Empty, "refused before the store draws");
            Assert.That(Error("picture", "{\"sprites\":[1],\"page\":2}"), Does.Contain("page 2"));
        }

        [Test]
        public void PictureGivesTheNextPageWhenAsked()
        {
            AddRootSprites(1000, 250, 8);

            JArray first = Picture("{\"folder\":\"\"}");
            JArray second = Picture("{\"folder\":\"\",\"page\":2}");

            Assert.That(Label(first), Does.StartWith("Folder \"\" (the root), 250 sprites: page 1 of 2, 200 of 250 on this page"));
            Assert.That(Label(first), Does.Contain("page 2 for the next"), "says how to ask for the next");
            Assert.That(Label(second), Does.StartWith("Folder \"\" (the root), 250 sprites: page 2 of 2, 50 of 250 on this page"));
            Assert.That(Label(second), Does.Not.Contain("for the next"));
            string[] rows = Legend(second).Split('\n').Where(line => line.Length > 0 && char.IsDigit(line[0])).ToArray();
            Assert.That(rows.Length, Is.EqualTo(3), "20 columns: 50 in three rows");
            Assert.That(rows[0], Does.StartWith("1200, 1201, "));
            Assert.That(rows[2], Does.EndWith("1249"));
        }

        [Test]
        public void PictureNamesTheSpritesDrawnSmaller()
        {
            _project.Game.RootSpriteFolder.Sprites.Add(new Sprite(20, 600, 30));

            JArray content = Picture("{\"sprites\":[20,1]}");

            Assert.That(Legend(content), Does.Contain("20 at 1/3"));
        }

        // A picture changes no file and no undo history: get_state reads as before it
        [Test]
        public void PictureChangesNothing()
        {
            string before = Ok("get_state").ToString();

            Picture("{\"folder\":\"DrawingSurfaceTests\"}");

            Assert.That(Ok("get_state").ToString(), Is.EqualTo(before));
            Assert.That(_frontEnd.Changes.CanUndo, Is.False);
            Assert.That(_store.Modified, Is.False);
        }

        // What the call's refresh read again, and what the editor showed during it, follow the legend: the image stays
        // the second item
        [Test]
        public void APictureKeepsTheRefreshAndTheMessagesAfterItsLegend()
        {
            _project.Enter();
            Script script = _project.Game.RootScriptFolder.AllScriptsFlat.First();
            EditOutside(script.FileName, "// edited outside, a longer text\n");
            _frontEnd.MessageAtRefresh = "A script could not be read.";

            JObject result = Call("picture", "{\"sprites\":[1]}");

            Assert.That(result["isError"], Is.Null);
            Assert.That(result["structuredContent"], Is.Null);
            Assert.That(result["content"].Select(c => (string)c["type"]), Is.EqualTo(new[] { "text", "image", "text", "text", "text" }));
            Assert.That((string)result["content"][3]["text"], Does.Contain(script.FileName));
            Assert.That((string)result["content"][4]["text"], Is.EqualTo("A script could not be read."));
        }

        // --- the sprite file in unsaved ---

        [Test]
        public void TheSpriteFileIsUnsavedWhileTheSpritesAreModified()
        {
            Assert.That(Ok("get_state")["unsaved"], Is.Empty);

            _store.Modified = true;
            Assert.That(Ok("get_state")["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That(Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":14}}")["unsaved"].Select(d => (string)d),
                Does.Contain(ProjectFormat.SPRITE_FILE_NAME).And.Contain("Game.agf"));

            Ok("save_all");
            Assert.That(Ok("get_state")["unsaved"], Is.Empty, "a save writes it");
        }

        // --- import_sprites ---

        // A picture file of the fake store, in the project's folder: its full path
        private string Sheet(string name, int width, int height)
        {
            string file = Path.Combine(_project.Directory, name);
            _store.Images[file] = new System.Drawing.Size(width, height);
            return file;
        }

        private SpriteFolder FolderAt(string path)
        {
            SpriteFolder folder = _project.Game.RootSpriteFolder;
            foreach (string name in path.Split(new[] { '/' }, StringSplitOptions.RemoveEmptyEntries))
            {
                folder = folder.SubFolders.Cast<SpriteFolder>().FirstOrDefault(f => f.Name == name);
                if (folder == null)
                {
                    return null;
                }
            }
            return folder;
        }

        private int[] SpriteNumbers()
        {
            return _project.Game.RootSpriteFolder.GetAllSpritesFromAllSubFolders().Select(s => s.Number).OrderBy(n => n).ToArray();
        }

        // The import dialog's sheet: four cells of a picture, a file relative to the project's folder, names in upper case
        [Test]
        public void ImportSpritesGivesTheSpritesItMade()
        {
            string sheet = Sheet("sheet.png", 40, 40);

            JObject result = Ok("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"DrawingSurfaceTests/Walk\",\"cells\":" +
                "{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":4,\"marginX\":2,\"marginY\":4},\"names\":[\"spr_walk1\",null,\"\",\"SPR_WALK4\"]," +
                "\"transparency\":\"TopLeft\"}");

            Assert.That(result["sprites"].ToString(Newtonsoft.Json.Formatting.None), Is.EqualTo(
                "[{\"number\":5,\"name\":\"SPR_WALK1\",\"width\":16,\"height\":16},{\"number\":6,\"name\":null,\"width\":16,\"height\":16}," +
                "{\"number\":7,\"name\":null,\"width\":16,\"height\":16},{\"number\":8,\"name\":\"SPR_WALK4\",\"width\":16,\"height\":16}]"));
            Assert.That((string)result["folder"], Is.EqualTo("DrawingSurfaceTests/Walk"));
            Assert.That((bool)result["folderCreated"], Is.True);
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That(_store.Calls, Is.EqualTo(new[] { "ImageSize " + sheet,
                "Import Walk " + sheet + " 0,0,16,16 18,0,16,16 0,20,16,16 18,20,16,16 TopLeft" }));
            Assert.That(FolderAt("DrawingSurfaceTests/Walk").Sprites.Select(s => s.Number), Is.EqualTo(new[] { 5, 6, 7, 8 }));

            JObject state = Ok("get_state");
            Assert.That(state["lastChanges"].Last().ToString(), Is.EqualTo("Import 4 sprites from sheet.png into sprite folder DrawingSurfaceTests/Walk"));
            Assert.That((bool)state["canUndo"], Is.True);
        }

        // Neither cells nor rects: the whole picture; rects: each as given; a folder that exists is not made
        [Test]
        public void ImportSpritesTakesTheWholePictureOrItsRectangles()
        {
            string hero = Sheet("hero.png", 20, 30);

            JObject whole = Ok("import_sprites", "{\"file\":\"" + hero.Replace("\\", "/") + "\",\"folder\":\"\"}");
            Assert.That(whole["sprites"][0]["width"].ToString() + "x" + whole["sprites"][0]["height"], Is.EqualTo("20x30"));
            Assert.That((bool)whole["folderCreated"], Is.False);
            Assert.That((string)whole["folder"], Is.EqualTo(""));
            Assert.That(_store.Calls.Last(), Is.EqualTo("Import Main " + hero + " 0,0,20,30 LeaveAsIs"), "a full path, the default");

            JObject parts = Ok("import_sprites", "{\"file\":\"hero.png\",\"folder\":\"DrawingSurfaceTests\",\"rects\":[{\"x\":1,\"y\":2,\"width\":3,\"height\":4},{\"x\":0,\"y\":0,\"width\":20,\"height\":30}]}");
            Assert.That(parts["sprites"].Select(s => (int)s["number"]), Is.EqualTo(new[] { 6, 7 }));
            Assert.That(_store.Calls.Last(), Is.EqualTo("Import DrawingSurfaceTests " + hero + " 1,2,3,4 0,0,20,30 LeaveAsIs"));
        }

        // One undo takes the whole call back, the folder made too; a redo makes the same sprites again
        [Test]
        public void AnImportIsOneStepOfUndoAndRedo()
        {
            Sheet("sheet.png", 32, 16);
            Ok("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"New/Deeper\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}}");
            Sprite[] made = FolderAt("New/Deeper").Sprites.ToArray();

            JObject undone = Ok("undo");
            Assert.That((string)undone["undone"], Is.EqualTo("Import 2 sprites from sheet.png into sprite folder New/Deeper"));
            Assert.That(FolderAt("New"), Is.Null);
            Assert.That(SpriteNumbers(), Is.EqualTo(new[] { 1, 2, 3, 4 }));
            Assert.That(undone["unsaved"].Select(d => (string)d), Does.Contain(ProjectFormat.SPRITE_FILE_NAME), "the sprite set changed");

            Ok("redo");
            Assert.That(FolderAt("New/Deeper").Sprites[0], Is.SameAs(made[0]));
            Assert.That(FolderAt("New/Deeper").Sprites[1], Is.SameAs(made[1]));
            Assert.That(_store.PixelsOf(6), Does.EndWith("16,0,16,16"));
            JObject state = Ok("get_state");
            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That((bool)state["canRedo"], Is.False);
        }

        // A set of a new sprite's script name, then undo twice and redo twice: the name is back on the same sprite
        [Test]
        public void ASetAfterAnImportIsUndoneAndRedoneWithIt()
        {
            Sheet("one.png", 8, 8);
            Ok("import_sprites", "{\"file\":\"one.png\",\"folder\":\"\"}");
            Ok("set", "{\"path\":\"Sprites/5\",\"values\":{\"ScriptName\":\"spr_one\"}}");
            Sprite sprite = _project.Game.RootSpriteFolder.FindSpriteByID(5, true);

            Ok("undo");
            Ok("undo");
            Assert.That(_project.Game.RootSpriteFolder.FindSpriteByID(5, true), Is.Null);
            Ok("redo");
            Ok("redo");

            Assert.That(_project.Game.RootSpriteFolder.FindSpriteByID(5, true), Is.SameAs(sprite));
            Assert.That(sprite.ScriptName, Is.EqualTo("SPR_ONE"));
            Assert.That((int)Ok("get", "{\"path\":\"Sprites/SPR_ONE\",\"properties\":[\"Number\"]}")["values"]["Number"], Is.EqualTo(5));
        }

        // The window deleted the character of a set in between: the undo is an error that names the path, writes
        // nothing and cuts the history, the earlier change too; what was changed stays unsaved
        [Test]
        public void AnUndoOfASetCutsTheHistoryAfterTheWindowDeletedItsObject()
        {
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"AnimationDelay\":21}}");
            Ok("set", "{\"path\":\"Characters/cOne\",\"values\":{\"Clickable\":false,\"Solid\":false}}");
            Character one = _project.Game.Characters.Single(c => c.ScriptName == "cOne");
            _project.Game.Characters.Remove(one);

            string error = Error("undo");

            Assert.That(error, Does.Contain("Characters/cOne is no longer in the game").And.EndWith(CommandStack.HISTORY_CUT));
            Assert.That(one.Clickable, Is.False, "nothing was written");
            JObject state = Ok("get_state");
            Assert.That((bool)state["canUndo"], Is.False);
            Assert.That(state["lastChanges"], Is.Empty);
            Assert.That(state["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf" }));
        }

        // The window deleted a sprite of the import in between: the undo changes nothing and cuts the history
        [Test]
        public void AnUndoOfAnImportCutsTheHistoryAfterTheWindowDeletedOneOfItsSprites()
        {
            Sheet("sheet.png", 32, 16);
            Ok("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"\",\"rects\":[{\"x\":0,\"y\":0,\"width\":16,\"height\":16},{\"x\":16,\"y\":0,\"width\":16,\"height\":16}]}");
            Sprite six = _project.Game.RootSpriteFolder.FindSpriteByID(6, false);
            _project.Game.RootSpriteFolder.Sprites.Remove(six);
            _store.Remove(six);
            _store.Calls.Clear();

            Assert.That(Error("undo"), Does.Contain("sprite 6").And.EndWith(CommandStack.HISTORY_CUT));

            Assert.That(_store.Calls, Is.Empty);
            Assert.That(_project.Game.RootSpriteFolder.FindSpriteByID(5, false), Is.Not.Null);
            Assert.That((bool)Ok("get_state")["canUndo"], Is.False);
        }

        // Every refusal comes before anything is made: the project, the store and the stack stay as they were
        [Test]
        public void ImportSpritesRefusesBeforeItMakesAnything()
        {
            Sheet("sheet.png", 32, 16);
            _store.Max = 7;
            string cells = "\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}";
            Func<string, string> refused = arguments =>
            {
                string message = Error("import_sprites", arguments);
                Assert.That(SpriteNumbers(), Is.EqualTo(new[] { 1, 2, 3, 4 }), arguments);
                Assert.That(FolderAt("New"), Is.Null, arguments);
                Assert.That(_frontEnd.Changes.CanUndo, Is.False, arguments);
                Assert.That(_store.Modified, Is.False, arguments);
                // Only the store's failed import may have been called (it takes back what it made)
                Assert.That(_store.Calls.Where(c => !c.StartsWith("ImageSize ") && !c.StartsWith("Import ")), Is.Empty, arguments);
                Assert.That(_store.Calls.Count(c => c.StartsWith("Import ")), Is.EqualTo(message.Contains("cannot be read") ? 1 : 0), arguments);
                return message;
            };

            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"rects\":[]}"), Does.Contain("cells").And.Contain("rects"));
            Assert.That(refused("{\"file\":\"none.png\",\"folder\":\"New\"}"), Does.Contain("none.png"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":3}}"),
                Does.Contain("2"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16}}"), Does.Contain("count"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":0,\"height\":16,\"count\":1}}"), Does.Contain("width"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":1,\"direction\":\"Up\"}}"),
                Does.Contain("direction"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[{\"x\":20,\"y\":0,\"width\":16,\"height\":16}]}"),
                Does.Contain("x 20, y 0, width 16, height 16").And.Contain("32 x 16"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[{\"x\":0,\"y\":0,\"width\":0,\"height\":16}]}"), Does.Contain("empty"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[{\"x\":0,\"y\":0,\"width\":4}]}"), Does.Contain("height"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[]}"), Does.Contain("rects"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"rects\":[3]}"), Does.Contain("rects"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"A\"]}"), Does.Contain("names").And.Contain("2"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"1A\",null]}"), Does.Contain("1A"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"spr_circle\",null]}"),
                Does.Contain("SPR_CIRCLE").And.Contain(EditRules.SCRIPT_NAME_USED));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + ",\"names\":[\"spr_x\",\"SPR_X\"]}"), Does.Contain("SPR_X").And.Contain("twice"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\",\"transparency\":\"Magenta\"}"), Does.Contain("Magenta").And.Contain("LeaveAsIs"));
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New//Deeper\"}"), Does.Contain("New//Deeper"));
            _store.Max = 6;
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"," + cells + "}"), Does.Contain("6"));
            _store.Max = 90000;
            _store.FailNext("Import", "The sprite file cannot be read.");
            Assert.That(refused("{\"file\":\"sheet.png\",\"folder\":\"New\"}"), Does.Contain("cannot be read"));
            Assert.That(Error("import_sprites", "{\"folder\":\"New\"}"), Does.Contain("file"));
            Assert.That(Error("import_sprites", "{\"file\":\"sheet.png\"}"), Does.Contain("folder"));
            Assert.That(Error("import_sprites", "{\"file\":\"sheet.png\",\"folder\":\"New\",\"names\":[3]}"), Does.Contain("names"));
        }

        // --- replace_sprites ---

        private Sprite SpriteNumbered(int number)
        {
            return _project.Game.RootSpriteFolder.FindSpriteByID(number, true);
        }

        // Each sprite, by number or script name, takes a cell in order; the result gives the new and the old sizes
        [Test]
        public void ReplaceSpritesGivesTheNewAndTheOldSizes()
        {
            string hero = Sheet("hero.png", 40, 16);

            JObject result = Ok("replace_sprites", "{\"sprites\":[3,\"SPR_CIRCLE\"],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}," +
                "\"transparency\":\"NoTransparency\"}");

            Assert.That(result["sprites"].ToString(Newtonsoft.Json.Formatting.None), Is.EqualTo(
                "[{\"number\":3,\"width\":16,\"height\":16,\"oldWidth\":32,\"oldHeight\":16,\"transparency\":\"NoTransparency\"}," +
                "{\"number\":1,\"width\":16,\"height\":16,\"oldWidth\":32,\"oldHeight\":16,\"transparency\":\"NoTransparency\"}]"));
            Assert.That(result["unsaved"].Select(d => (string)d), Is.EqualTo(new[] { "Game.agf", ProjectFormat.SPRITE_FILE_NAME }));
            Assert.That(_store.Calls, Is.EqualTo(new[] { "ImageSize " + hero, "Keep 3", "Keep 1",
                "Replace 3 " + hero + " 0,0,16,16 NoTransparency", "Replace 1 " + hero + " 16,0,16,16 NoTransparency" }));
            Assert.That(Ok("get_state")["lastChanges"].Last().ToString(), Is.EqualTo("Replace sprites 3 and 1 from hero.png"));
            Assert.That(SpriteNumbered(1).ScriptName, Is.EqualTo("SPR_CIRCLE"), "the number, name and folder stay");
            Assert.That(FolderAt("DrawingSurfaceTests").Sprites.Select(s => s.Number), Is.EqualTo(new[] { 1, 2, 3, 4 }));
        }

        // Without transparency each sprite keeps the choice it was imported with, as the editor's replace proposes it
        [Test]
        public void AReplaceWithoutTransparencyTakesEachSpritesOwn()
        {
            string hero = Sheet("hero.png", 40, 16);
            SpriteNumbered(3).TransparentColor = SpriteImportTransparency.TopLeft;
            SpriteNumbered(1).TransparentColor = SpriteImportTransparency.NoTransparency;

            JObject result = Ok("replace_sprites", "{\"sprites\":[3,1],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}}");

            Assert.That(result["sprites"].Select(s => (string)s["transparency"]), Is.EqualTo(new[] { "TopLeft", "NoTransparency" }));
            Assert.That(_store.Calls.Skip(_store.Calls.Count - 2), Is.EqualTo(new[] {
                "Replace 3 " + hero + " 0,0,16,16 TopLeft", "Replace 1 " + hero + " 16,0,16,16 NoTransparency" }));
        }

        // One sprite and neither cells nor rects: the whole picture; one undo takes the call back, redo makes it again
        [Test]
        public void AReplaceIsOneStepOfUndoAndRedo()
        {
            string hero = Sheet("hero.png", 20, 30);
            SpriteImportTransparency own = SpriteNumbered(2).TransparentColor;
            Ok("replace_sprites", "{\"sprites\":[2],\"file\":\"hero.png\"}");
            Assert.That(_store.Calls.Last(), Is.EqualTo("Replace 2 " + hero + " 0,0,20,30 " + own));

            Assert.That((string)Ok("undo")["undone"], Is.EqualTo("Replace sprite 2 from hero.png"));
            Assert.That(new[] { SpriteNumbered(2).Width, SpriteNumbered(2).Height }, Is.EqualTo(new[] { 32, 16 }));
            Assert.That(_store.PixelsOf(2), Is.EqualTo("sprite 2"));

            Ok("redo");
            Assert.That(new[] { SpriteNumbered(2).Width, SpriteNumbered(2).Height }, Is.EqualTo(new[] { 20, 30 }));
            Assert.That(_store.PixelsOf(2), Is.EqualTo(hero + " 0,0,20,30"));
            Assert.That((bool)Ok("get_state")["canRedo"], Is.False);
        }

        // Every refusal comes before anything changes; a replace that fails in the store puts back what it replaced
        [Test]
        public void ReplaceSpritesRefusesBeforeItChangesAnything()
        {
            string hero = Sheet("hero.png", 32, 16);
            Func<string, string> refused = arguments =>
            {
                string message = Error("replace_sprites", arguments);
                Assert.That(_frontEnd.Changes.CanUndo, Is.False, arguments);
                Assert.That(new[] { 1, 2, 3, 4 }.Select(n => _store.PixelsOf(n)), Is.EqualTo(new[] { "sprite 1", "sprite 2", "sprite 3", "sprite 4" }), arguments);
                Assert.That(new[] { 1, 2, 3, 4 }.Select(n => SpriteNumbered(n).Width), Is.All.EqualTo(32), arguments);
                return message;
            };
            string two = "\"rects\":[{\"x\":0,\"y\":0,\"width\":16,\"height\":16},{\"x\":16,\"y\":0,\"width\":16,\"height\":16}]";

            Assert.That(refused("{\"sprites\":[99],\"file\":\"hero.png\"}"), Does.Contain("99"));
            Assert.That(refused("{\"sprites\":[\"NO_SUCH\"],\"file\":\"hero.png\"}"), Does.Contain("NO_SUCH"));
            Assert.That(refused("{\"sprites\":[],\"file\":\"hero.png\"}"), Does.Contain("sprites"));
            Assert.That(refused("{\"sprites\":[1,\"SPR_CIRCLE\"],\"file\":\"hero.png\"," + two + "}"), Does.Contain("1").And.Contain("twice"));
            Assert.That(refused("{\"sprites\":[1,2],\"file\":\"hero.png\"}"), Does.Contain("2 sprites").And.Contain("1 rectangle"));
            Assert.That(refused("{\"sprites\":[1,2,3],\"file\":\"hero.png\"," + two + "}"), Does.Contain("3 sprites").And.Contain("2 rectangles"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":2}}"),
                Does.Contain("1 sprite").And.Contain("2 rectangles"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"none.png\"}"), Does.Contain("none.png"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"rects\":[{\"x\":30,\"y\":0,\"width\":16,\"height\":16}]}"), Does.Contain("not inside"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"transparency\":\"Pink\"}"), Does.Contain("Pink"));
            Assert.That(refused("{\"sprites\":[1],\"file\":\"hero.png\",\"cells\":{\"x\":0,\"y\":0,\"width\":16,\"height\":16,\"count\":1},\"rects\":[]}"),
                Does.Contain("not both"));
            Assert.That(_store.Calls.Where(c => !c.StartsWith("ImageSize ")), Is.Empty, "refused before the store changes a sprite");

            _store.FailNext("Replace", "The sprite file cannot be read.", 1);
            Assert.That(refused("{\"sprites\":[1,2],\"file\":\"hero.png\"," + two + "}"), Does.Contain("cannot be read"));
            Assert.That(_store.Calls.Last(), Is.EqualTo("Put 1 sprite 1"), "the first sprite put back");
            Assert.That(Error("replace_sprites", "{\"file\":\"hero.png\"}"), Does.Contain("sprites"));
            Assert.That(Error("replace_sprites", "{\"sprites\":[1]}"), Does.Contain("file"));
        }
    }
}
