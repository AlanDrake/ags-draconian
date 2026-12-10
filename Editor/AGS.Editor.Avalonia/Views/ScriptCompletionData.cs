using System;
using AvaloniaEdit.CodeCompletion;
using AvaloniaEdit.Document;
using AvaloniaEdit.Editing;
using Avalonia.Media;

namespace AGS.Editor.Views
{
    /// <summary>
    /// An entry of the script pane's completion list: a name of ScriptCompletion's list with its kind's icon
    /// (Icons/ScriptIcons.axaml, ScriptKind&lt;kind&gt;); choosing it puts the name in place of what was typed of it.
    /// </summary>
    public sealed class ScriptCompletionData : ICompletionData
    {
        public const string ICON_PREFIX = "ScriptKind";

        public ScriptCompletionData(CompletionEntry entry)
        {
            Entry = entry;
        }

        public CompletionEntry Entry { get; }

        public IImage Image
        {
            get { return IconImages.Find(ICON_PREFIX + Entry.Kind); }
        }

        public string Text
        {
            get { return Entry.Name; }
        }

        public object Content
        {
            get { return Entry.Name; }
        }

        public object Description
        {
            get { return null; }
        }

        public double Priority
        {
            get { return 0; }
        }

        public void Complete(TextArea textArea, ISegment completionSegment, EventArgs insertionRequestEventArgs)
        {
            textArea.Document.Replace(completionSegment, Entry.Name);
        }
    }
}
