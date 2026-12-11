using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;

namespace AGS.Editor
{
    /// <summary>
    /// The project's standard folders and the paths of its files: relative to the project folder, and
    /// those of the audio clips' cache.
    /// </summary>
    public static class ProjectPaths
    {
        public static void EnsureStandardSubFoldersExist()
        {
            // TODO: This list partially contradicts the Output Target concepts,
            // because it explicitly mentions Data target's directories
            List<string> foldersToCreate = new List<string> {
                ProjectFormat.SPEECH_DIRECTORY,
                ProjectFormat.AUDIO_CACHE_DIRECTORY,
                ProjectFormat.OUTPUT_DIRECTORY, Path.Combine(ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY) };
            foreach (string folderName in foldersToCreate)
            {
                if (!Directory.Exists(folderName))
                {
                    Directory.CreateDirectory(folderName);
                }
            }
        }

        /// <summary>
        /// Makes a path relative to the project directory absolute; an absolute path is returned as it is.
        /// </summary>
        public static string ResolveSourcePath(string sourcePath, string projectDirectory)
        {
            Uri baseUri = new Uri(projectDirectory + Path.DirectorySeparatorChar);
            Uri absoluteUri;

            if (Uri.TryCreate(baseUri, sourcePath, out absoluteUri))
            {
                sourcePath = absoluteUri.LocalPath;
            }

            return sourcePath;
        }

        public static string GetRelativeToBasePath(string absolutePath, string basePath)
        {
            if (String.IsNullOrEmpty(absolutePath) ||
                !absolutePath.Contains(basePath))
            {
                return absolutePath;
            }

            Uri basePathUri = new Uri(basePath + Path.DirectorySeparatorChar);
            Uri currentPathUri = new Uri(absolutePath);

            return Uri.UnescapeDataString(basePathUri.MakeRelativeUri(currentPathUri).OriginalString);
        }

        /// <summary>
        /// The form in which the project stores a path: a relative path with '/' for each '\', on every
        /// system, so that a project written on Windows names the same file elsewhere. A path that is
        /// absolute on some system is returned as it is: one that starts with '/' or '\' (a UNC path
        /// too), or with a letter and ':'. The tools read a stored path the same way
        /// (Path::MakeStoredPath, Common/util/path.h).
        /// </summary>
        public static string MakeStoredPath(string path)
        {
            if (string.IsNullOrEmpty(path) || path[0] == '/' || path[0] == '\\')
            {
                return path;
            }
            bool hasDrive = path.Length > 1 && path[1] == ':' &&
                ((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z'));
            return hasDrive ? path : path.Replace('\\', '/');
        }

        /// <summary>
        /// Makes the source paths of the sprites, font files and audio clips relative to the project's
        /// folder and gives them their stored form (MakeStoredPath), and sets the audio clips' cache
        /// file names (after a load).
        /// </summary>
        public static void MakeSourcePathsRelative(Game game)
        {
            // TODO: this may be noticably slow especially for sprites. Display some kind of
            // progress window to notify user.
            // Convert absolute paths to relative paths. This is an automatic fixup from when the
            // editor stored absolute paths only. A relative path that an older editor never rewrote
            // may have '\', which names no file off Windows
            foreach (Sprite sprite in game.RootSpriteFolder.GetAllSpritesFromAllSubFolders())
            {
                sprite.SourceFile = MakeStoredPath(GetRelativeToBasePath(sprite.SourceFile, game.DirectoryPath));
            }
            foreach (Types.FontFile ff in game.FontFiles)
            {
                ff.SourceFilename = MakeStoredPath(GetRelativeToBasePath(ff.SourceFilename, game.DirectoryPath));
            }
            foreach (AudioClip audio in game.RootAudioClipFolder.GetAllAudioClipsFromAllSubFolders())
            {
                audio.SourceFileName = MakeStoredPath(GetRelativeToBasePath(audio.SourceFileName, game.DirectoryPath));
                audio.CacheFileName = GetCacheFileName(audio);
            }
        }

        private const string COMPILED_AUDIO_FILENAME_PREFIX = "au";

        private static string GetCacheFileNameWithoutPath(int index, string sourceFileName)
        {
            return string.Format("{0}{1:X6}{2}", COMPILED_AUDIO_FILENAME_PREFIX, index, Path.GetExtension(sourceFileName));
        }

        /// <summary>
        /// Replaces the folder oldBase that the path is under with newBase, the path below it kept (Sounds/a/b.ogg, Sounds
        /// replaced by Other: Other/a/b.ogg): newPath, and true. False, and the path as it is, when the path is not under
        /// oldBase. The paths are compared whole (made full, ".." resolved), without case on Windows.
        /// </summary>
        public static bool ReplacePathBase(string path, string oldBase, string newBase, out string newPath)
        {
            string fullPath = Path.GetFullPath(path);
            string fullBase = Path.GetFullPath(oldBase).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar) +
                Path.DirectorySeparatorChar;
            StringComparison comparison = Path.DirectorySeparatorChar == '\\' ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
            if (!fullPath.StartsWith(fullBase, comparison))
            {
                newPath = path;
                return false;
            }
            string below = fullPath.Substring(fullBase.Length);
            newPath = Path.IsPathRooted(newBase) ? Path.GetFullPath(Path.Combine(newBase, below)) : Path.Combine(newBase, below);
            return true;
        }

        /// <summary>
        /// ReplacePathBase of paths that may be relative to the project's folder (projectDirectory): the result relative
        /// to it where it is inside it. False, and the path as it was, when the path is not under oldBase.
        /// </summary>
        public static bool ReplacePathBaseProjectRelative(string path, string oldBase, string newBase, string projectDirectory,
            out string newPath)
        {
            string originalPath = path;
            if (!Path.IsPathRooted(oldBase))
                oldBase = Path.Combine(projectDirectory, oldBase);
            if (!Path.IsPathRooted(newBase))
                newBase = Path.Combine(projectDirectory, newBase);
            if (!Path.IsPathRooted(path))
                path = Path.Combine(projectDirectory, path);

            if (!ReplacePathBase(path, oldBase, newBase, out newPath))
            {
                newPath = originalPath;
                return false;
            }

            newPath = GetRelativeToBasePath(newPath, projectDirectory);
            return true;
        }

        public static string GetCacheFileName(int index, string sourceFileName)
        {
            return Path.Combine(ProjectFormat.AUDIO_CACHE_DIRECTORY, GetCacheFileNameWithoutPath(index, sourceFileName));
        }

        public static string GetCacheFileName(AudioClip clip)
        {
            return Path.Combine(ProjectFormat.AUDIO_CACHE_DIRECTORY, GetCacheFileNameWithoutPath(clip.Index, clip.SourceFileName));
        }
    }
}
