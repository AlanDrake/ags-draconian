using System;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// One Component section of a project file (Game.agf or Game.agf.user): the name of the component
    /// it belongs to and what writes its contents.
    /// </summary>
    public sealed class ProjectFileSection
    {
        public ProjectFileSection(string name, Action<XmlTextWriter> write)
        {
            Name = name;
            Write = write;
        }

        public string Name { get; }

        public Action<XmlTextWriter> Write { get; }
    }
}
