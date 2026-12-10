using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml;

namespace AGS.Editor
{
    /// <summary>
    /// File and folder operations of the editor that do not depend on its user interface.
    /// </summary>
    public static class FileOperations
    {
        /// <summary>
        /// Finds a subdirectory variant that is not already present in the given base directory.
        /// Variants are formed by adding an optional string postfix and a number, i.e. "[name][postfix]X".
        /// </summary>
        public static string MakeUniqueDirectory(string baseDirectory, string subDirectory, string postfix = null, int minNumber = 0)
        {
            if (postfix == null)
                postfix = string.Empty;
            if (minNumber < 0)
                minNumber = 0;

            return Enumerable
                    .Range(minNumber, int.MaxValue - minNumber)
                    .Select(i => $"{subDirectory}{postfix}{i}")
                    .First(dir => !Directory.Exists(Path.Combine(baseDirectory, dir)));
        }

        /// <summary>
        /// Attempts to delete file, handling few common exception cases.
        /// 
        /// Exceptions:
        ///  - CannotDeleteFileException
        ///
        /// FIXME: consider renaming this method, as in .NET Framework
        /// "Try*" methods usually mean no exceptions are thrown.
        /// Add another method called "Try*" which simply returns bool.
        /// </summary>
        public static void TryDeleteFile(string fileName)
        {
            if (!File.Exists(fileName))
                return;

            try
            {
                try
                {
                    File.Delete(fileName);
                }
                catch (UnauthorizedAccessException)
                {
                    File.SetAttributes(fileName, FileAttributes.Normal);
                    File.Delete(fileName);
                }
            }
            catch (Exception ex)
            {
                throw new CannotDeleteFileException("Unable to delete the file '" + fileName + "'." + Environment.NewLine + ex.Message, ex);
            }
        }

        /// <summary>
        /// Copies the file to its name with ".bkp" added, which must not exist (an IOException when it does);
        /// returns the copy's name, or the empty text when the file does not exist.
        /// </summary>
        /// <summary>
        /// Copies the source to destination, and makes sure that the newly
        /// created destination file is not read-only.
        /// </summary>
        public static void CopyFileAndSetDestinationWritable(string sourceFileName, string destFileName)
        {
            File.Copy(sourceFileName, destFileName, true);
            File.SetAttributes(destFileName, FileAttributes.Archive);
        }

        public static string BackupFile(string fileName)
        {
            if (!File.Exists(fileName))
                return string.Empty;
            string bkpFileName = fileName + ".bkp";
            File.Copy(fileName, bkpFileName);
            return bkpFileName;
        }

        /// <summary>
        /// Tells whether the files that exist among the given ones can be written; a file that cannot
        /// (a read-only one) is reported to the user as a warning, each of them. A file that does not
        /// exist is not checked.
        /// </summary>
        public static bool CanWriteFiles(IList<string> fileNames, IUserMessages messages)
        {
            List<string> fileNamesWithFullPaths = new List<string>();
            foreach (string fileName in fileNames)
            {
				if (File.Exists(fileName))
				{
					fileNamesWithFullPaths.Add(Path.GetFullPath(fileName));
				}
            }

            bool success = true;
            foreach (string fileName in fileNamesWithFullPaths)
            {
                success = success & CheckFileSystemWriteAccess(fileName, messages);
            }
            return success;
        }

        private static bool CheckFileSystemWriteAccess(string fileName, IUserMessages messages)
        {
            if (!File.Exists(fileName))
            {
                try
                {
                    StreamWriter sw = new StreamWriter(fileName);
                    sw.Close();
					TryDeleteFile(fileName);
                }
                catch (Exception ex)
                {
                    messages.ShowMessage(UserMessageText.WithException("Unable to create the file '" + fileName + "' due to an error.", ex), MessageBoxIconType.Warning);
                    return false;
                }
                // File does not exist, but we do have permission to create it
                return true;
            }

            if ((File.GetAttributes(fileName) & FileAttributes.ReadOnly) != 0)
            {
                messages.ShowMessage("Unable to edit file '" + fileName + "' because it is read-only.", MessageBoxIconType.Warning);
                return false;
            }

            return true;
        }

        /// <summary>
        /// Safely copies all files from srcDirectory to dstDirectory and deletes them
        /// in the srcDirectory, ensuring that i/o exceptions are handled in the process.
        /// If any file in srcDir cannot be deleted, such file will be left in place.
        /// </summary>
        public static void SafeMoveDirectoryFiles(string srcDirectory, string dstDirectory)
        {
            DirectoryInfo srcInfo = new DirectoryInfo(srcDirectory);
            DirectoryInfo dstInfo = new DirectoryInfo(dstDirectory);
            srcInfo.CopyAll(dstInfo);
            srcInfo.DeleteWithoutException(recursive: true);
        }

        /// <summary>
        /// Loads XML document from file.
        /// </summary>
        public static XmlDocument LoadXml(string filepath)
        {
            if (!File.Exists(filepath))
                return null;
            // TODO: I think that the following procedure was introduced in order
            // to avoid exceptions in case of a simultaneous file access from both
            // Editor and a user (or another program).
            // See commit: f5cee96dd576949e173663b43c2d8d88fb84b56b
            XmlDocument xml = new XmlDocument();
            using (FileStream filestream = File.Open(filepath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            using (BinaryReader reader = new BinaryReader(filestream))
            {
                byte[] bytes = reader.ReadBytes((int)reader.BaseStream.Length);
                using (MemoryStream ms = new MemoryStream(bytes))
                {
                    xml.Load(ms);
                    return xml;
                }
            }
        }
    }
}
