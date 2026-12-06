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

        /// <summary>
        /// Whether the file changed since the editor read or wrote it, the recorded stamp: the stamp is
        /// recorded and the file's differs, and the file does not hold what isCurrent says the editor would
        /// write now (a file put back, or written with what memory holds, is not changed). isCurrent runs only
        /// when the stamp differs, so that the ordinary call reads no file; when it says yes, record is given
        /// the file's stamp, read before isCurrent reads the file (a change during the read is seen by the next
        /// comparison), and the next call compares the stamps alone. A file that isCurrent cannot read (an
        /// IOException, an UnauthorizedAccessException) has changed.
        /// </summary>
        public static bool ChangedSince(FileStamp recorded, string fileName, Func<bool> isCurrent, Action<FileStamp> record)
        {
            if (!recorded.IsRecorded)
            {
                return false;
            }
            FileStamp now = Read(fileName);
            if (now == recorded)
            {
                return false;
            }
            bool current;
            try
            {
                current = now.Exists && isCurrent();
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                current = false;
            }
            if (current)
            {
                record(now);
            }
            return !current;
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
