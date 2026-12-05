using System;
using System.Globalization;

namespace AGS.Editor
{
    /// <summary>
    /// A file of the project that a command changes and a save writes: the game file, a dialog's files,
    /// a room's files or a script. A value: two documents of the same kind and key are equal; a
    /// script's key, its file name, compares without case, as file names do on Windows.
    /// </summary>
    public struct ProjectDocument : IEquatable<ProjectDocument>
    {
        private readonly DocumentKind _kind;
        private readonly string _key;

        private ProjectDocument(DocumentKind kind, string key)
        {
            _kind = kind;
            _key = key;
        }

        public static ProjectDocument Game
        {
            get { return new ProjectDocument(DocumentKind.Game, string.Empty); }
        }

        public static ProjectDocument Dialog(int id)
        {
            return new ProjectDocument(DocumentKind.Dialog, id.ToString(CultureInfo.InvariantCulture));
        }

        public static ProjectDocument Room(int number)
        {
            return new ProjectDocument(DocumentKind.Room, number.ToString(CultureInfo.InvariantCulture));
        }

        public static ProjectDocument Script(string fileName)
        {
            if (fileName == null)
            {
                throw new ArgumentNullException("fileName");
            }
            return new ProjectDocument(DocumentKind.Script, fileName);
        }

        public DocumentKind Kind
        {
            get { return _kind; }
        }

        /// <summary>
        /// Game: empty; Dialog: its ID; Room: its number; Script: its file name. The default value is
        /// the game's.
        /// </summary>
        public string Key
        {
            get { return _key ?? string.Empty; }
        }

        private StringComparer KeyComparer
        {
            get { return _kind == DocumentKind.Script ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal; }
        }

        public bool Equals(ProjectDocument other)
        {
            return _kind == other._kind && KeyComparer.Equals(Key, other.Key);
        }

        public override bool Equals(object obj)
        {
            return obj is ProjectDocument && Equals((ProjectDocument)obj);
        }

        public override int GetHashCode()
        {
            return ((int)_kind * 397) ^ KeyComparer.GetHashCode(Key);
        }

        public static bool operator ==(ProjectDocument left, ProjectDocument right)
        {
            return left.Equals(right);
        }

        public static bool operator !=(ProjectDocument left, ProjectDocument right)
        {
            return !left.Equals(right);
        }

        /// <summary>
        /// The document as a message names it: "Game.agf", "dialog 3", "room 5", "GlobalScript.asc".
        /// </summary>
        public override string ToString()
        {
            switch (_kind)
            {
                case DocumentKind.Dialog:
                    return "dialog " + Key;
                case DocumentKind.Room:
                    return "room " + Key;
                case DocumentKind.Script:
                    return Key;
                default:
                    return ProjectFormat.GAME_FILE_NAME;
            }
        }
    }
}
