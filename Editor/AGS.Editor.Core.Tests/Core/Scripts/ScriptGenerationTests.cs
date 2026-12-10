using NUnit.Framework;

namespace AGS.Editor
{
    /// <summary>
    /// An event's function in a script's text (ScriptGeneration): made at the end when the text has none, found after its
    /// opening brace; and the "Room script" node's room (ProjectTreeNodes.RoomOfScriptNode).
    /// </summary>
    [TestFixture]
    public class ScriptGenerationTests
    {
        [Test]
        public void AFunctionMadeIsFoundAfterItsOpeningBrace()
        {
            string text = "// script\r\n";
            Assert.That(ScriptGeneration.FindFunctionBody(text, "cOne_Look"), Is.EqualTo(-1));

            string made = ScriptGeneration.InsertFunction(text, "cOne_Look", "Character *theCharacter, CursorMode mode");

            int body = ScriptGeneration.FindFunctionBody(made, "cOne_Look");
            // the function's lines end as the system's (Environment.NewLine), as the WinForms editor wrote them
            Assert.That(made.Substring(0, body), Does.EndWith("function cOne_Look(Character *theCharacter, CursorMode mode)" +
                System.Environment.NewLine + "{"));
            Assert.That(ScriptGeneration.InsertFunction(made, "cOne_Look", "Character *theCharacter, CursorMode mode"), Is.EqualTo(made),
                "made once");
            Assert.That(ScriptGeneration.FindFunctionBody(made, "cOne_Lo"), Is.EqualTo(-1), "a whole name only");
        }

        [Test]
        public void TheRoomScriptsNodeNamesItsRoom()
        {
            Assert.That(ProjectTreeNodes.RoomOfScriptNode("Ros12"), Is.EqualTo(12));
            Assert.That(ProjectTreeNodes.RoomOfScriptNode("Roe12"), Is.Null);
            Assert.That(ProjectTreeNodes.RoomOfScriptNode("Ros"), Is.Null);
            Assert.That(ProjectTreeNodes.RoomOfScriptNode(null), Is.Null);
        }
    }
}
