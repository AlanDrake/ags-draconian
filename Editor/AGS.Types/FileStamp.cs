using System;
using System.Globalization;
using System.IO;

namespace AGS.Types
{
    /// <summary>
    /// What tells a file's change apart without reading it: its length and last write time. A missing
    /// file has a stamp of its own; the default value is the stamp of nothing recorded, which equals
    /// no file's.
    /// </summary>
    [Serializable]
    public struct FileStamp : IEquatable<FileStamp>
    {
        private readonly bool _recorded;
        private readonly bool _exists;
        private readonly long _length;
        private readonly long _lastWriteTicksUtc;

        private FileStamp(bool exists, long length, long lastWriteTicksUtc)
        {
            _recorded = true;
            _exists = exists;
            _length = length;
            _lastWriteTicksUtc = lastWriteTicksUtc;
        }

        public static FileStamp Read(string fileName)
        {
            var file = new FileInfo(fileName);
            return file.Exists ?
                new FileStamp(true, file.Length, file.LastWriteTimeUtc.Ticks) :
                new FileStamp(false, 0, 0);
        }

        public bool IsRecorded
        {
            get { return _recorded; }
        }

        public bool Exists
        {
            get { return _exists; }
        }

        public long Length
        {
            get { return _length; }
        }

        public DateTime LastWriteTimeUtc
        {
            get { return new DateTime(_lastWriteTicksUtc, DateTimeKind.Utc); }
        }

        public bool Equals(FileStamp other)
        {
            return _recorded == other._recorded && _exists == other._exists && _length == other._length &&
                _lastWriteTicksUtc == other._lastWriteTicksUtc;
        }

        public override bool Equals(object obj)
        {
            return obj is FileStamp && Equals((FileStamp)obj);
        }

        public override int GetHashCode()
        {
            return (_length.GetHashCode() * 397) ^ _lastWriteTicksUtc.GetHashCode() ^ (_exists ? 1 : 0) ^ (_recorded ? 2 : 0);
        }

        public static bool operator ==(FileStamp left, FileStamp right)
        {
            return left.Equals(right);
        }

        public static bool operator !=(FileStamp left, FileStamp right)
        {
            return !left.Equals(right);
        }

        public override string ToString()
        {
            if (!_recorded)
            {
                return "(not recorded)";
            }
            return _exists ?
                _length.ToString(CultureInfo.InvariantCulture) + " bytes, " + LastWriteTimeUtc.ToString("o", CultureInfo.InvariantCulture) :
                "(missing)";
        }
    }
}
