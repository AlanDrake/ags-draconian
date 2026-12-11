using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The audio clips' source files and their copies in the audio cache: the file types the editor takes, the checks
    /// of a source, a clip made for a file (an import), a clip's source set in the model, a folder's defaults, and the
    /// copy of a source over its cache file at once (Force reimport). The copy that a source set or an import owes is
    /// the next save's (ProjectFileChanges).
    /// </summary>
    public static class ProjectAudio
    {
        // The source's extension and the type of the clip
        private static readonly Dictionary<string, AudioClipFileType> FileTypes = new Dictionary<string, AudioClipFileType>(StringComparer.OrdinalIgnoreCase)
        {
            { ".mp3", AudioClipFileType.MP3 },
            { ".ogg", AudioClipFileType.OGG },
            { ".voc", AudioClipFileType.VOC },
            { ".flac", AudioClipFileType.FLAC },
            { ".wav", AudioClipFileType.WAV },
            { ".mid", AudioClipFileType.MIDI },
            { ".mod", AudioClipFileType.MOD },
            { ".xm", AudioClipFileType.MOD },
            { ".s3m", AudioClipFileType.MOD },
            { ".it", AudioClipFileType.MOD },
        };

        /// <summary>
        /// The extensions of the files a clip takes as its source, as the editor's file dialog lists them (*.mp3).
        /// </summary>
        public static IEnumerable<string> Extensions
        {
            get { return FileTypes.Keys; }
        }

        /// <summary>
        /// The clip's type of a source file by its extension, or Unknown.
        /// </summary>
        public static AudioClipFileType FileTypeOf(string file)
        {
            AudioClipFileType type;
            return FileTypes.TryGetValue(Path.GetExtension(file ?? string.Empty), out type) ? type : AudioClipFileType.Unknown;
        }

        /// <summary>
        /// Why the file is no source of a clip, or null: it is not on disk, it is empty, its type is none the editor takes.
        /// </summary>
        public static string SourceRefusal(string file)
        {
            if (string.IsNullOrEmpty(file) || !File.Exists(file))
            {
                return "The source file " + file + " is not on disk.";
            }
            if (new FileInfo(file).Length == 0)
            {
                return "The source file " + file + " is empty.";
            }
            return FileTypeOf(file) == AudioClipFileType.Unknown ? "The source file " + file + " is of a type that audio clips do not take: " +
                string.Join(", ", FileTypes.Keys) + "." : null;
        }

        /// <summary>
        /// The script name of a clip of the file, as the editor's import gives it: "a" and the file's name without its
        /// extension, without the characters a script name has not, its first letter in upper case, a number after it
        /// while the game (or taken) has the name.
        /// </summary>
        public static string ScriptNameForFile(Game game, string file, ICollection<string> taken = null)
        {
            string name = Types.Utilities.RemoveInvalidCharactersFromScriptName(Path.GetFileNameWithoutExtension(file));
            name = "a" + (name.Length > 0 ? char.ToUpperInvariant(name[0]) + name.Substring(1) : string.Empty);
            string tryName = name;
            for (int suffix = 1; game.IsScriptNameAlreadyUsed(tryName, null) || (taken != null && taken.Contains(tryName)); ++suffix)
            {
                tryName = name + suffix;
            }
            return tryName;
        }

        /// <summary>
        /// Gives the clip the folder's defaults for a new clip: its type and its bundling.
        /// </summary>
        public static void TakeFolderDefaults(AudioClip clip, AudioClipFolder folder)
        {
            clip.Type = folder.DefaultType;
            clip.BundlingType = folder.DefaultBundlingType;
        }

        /// <summary>
        /// Gives the clip the source file in the model (a path relative to the project's folder), as the editor's import
        /// does: its file type, the file's date, its cache file's name (of its index and the source's extension), its
        /// length unknown. The copy into the cache is the next save's.
        /// </summary>
        public static void SetSource(AudioClip clip, string file)
        {
            clip.FileType = FileTypeOf(file);
            clip.FileLastModifiedDate = File.GetLastWriteTimeUtc(file);
            clip.SourceFileName = file;
            clip.CacheFileName = ProjectPaths.GetCacheFileName(clip.Index, file);
            clip.Length = TimeSpan.MinValue;
        }

        /// <summary>
        /// A clip for each file, ready for ListChangeCommand.Insert into the folder (the import of audio files): the next
        /// IDs and audio indexes (Settings.AudioIndexer, which the insert moves on to them), the script name of its file,
        /// the folder's defaults, the source in the model (SetSource). Throws an AGSEditorException, before any clip is
        /// made, for a file that is no source (SourceRefusal).
        /// </summary>
        public static IList<AudioClip> NewClipsForFiles(Game game, IEnumerable<string> files, AudioClipFolder folder)
        {
            List<string> sources = files.ToList();
            string refusal = sources.Select(SourceRefusal).FirstOrDefault(r => r != null);
            if (refusal != null)
            {
                throw new AGSEditorException(refusal);
            }
            var names = new HashSet<string>();
            var clips = new List<AudioClip>();
            foreach (string file in sources)
            {
                string name = ScriptNameForFile(game, file, names);
                names.Add(name);
                var clip = new AudioClip(game.RootAudioClipFolder.GetAllItemsCount() + clips.Count, name,
                    game.Settings.AudioIndexer + 1 + clips.Count);
                TakeFolderDefaults(clip, folder);
                SetSource(clip, file);
                clips.Add(clip);
            }
            return clips;
        }

        /// <summary>
        /// Force reimport all file(s): every clip's source copied over its cache file at once (Reimport). Returns the clips
        /// whose copy failed.
        /// </summary>
        public static IReadOnlyList<AudioClip> ReimportAll(Game game)
        {
            return game.RootAudioClipFolder.AllItemsFlat.Where(clip => !Reimport(clip)).ToList();
        }

        /// <summary>
        /// Replace source paths for audio clips: one command (a CommandGroup of SetPropertiesCommand, one a clip) that
        /// gives each clip whose source is under oldBase the same path under newBase (ProjectPaths.ReplacePathBaseProjectRelative:
        /// relative paths are the project's), as the editor's own; null when no clip's source is under oldBase. The set
        /// of a source checks it (EditRules: it must be on disk) and owes its copy into the cache to the next save.
        /// </summary>
        public static IProjectCommand ReplaceSourcePaths(Game game, string oldBase, string newBase)
        {
            var sets = new List<IProjectCommand>();
            foreach (AudioClip clip in game.RootAudioClipFolder.AllItemsFlat)
            {
                string newPath;
                if (!string.IsNullOrEmpty(clip.SourceFileName) &&
                    ProjectPaths.ReplacePathBaseProjectRelative(clip.SourceFileName, oldBase, newBase, game.DirectoryPath, out newPath) &&
                    newPath != clip.SourceFileName)
                {
                    sets.Add(SetPropertiesCommand.Create(game, EntityPaths.PathOf(game, clip),
                        new[] { new KeyValuePair<string, object>(nameof(AudioClip.SourceFileName), newPath) }));
                }
            }
            if (sets.Count == 0)
            {
                return null;
            }
            return sets.Count == 1 ? sets[0] : new CommandGroup("Replace the source paths of " + sets.Count + " audio clips", sets);
        }

        /// <summary>
        /// Copies the clip's source over its cache file at once (Force reimport): false when the source is not on disk, the
        /// clip has no cache file's name, or the copy fails.
        /// </summary>
        public static bool Reimport(AudioClip clip)
        {
            if (!File.Exists(clip.SourceFileName) || string.IsNullOrEmpty(clip.CacheFileName))
            {
                return false;
            }
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(clip.CacheFileName));
                FileOperations.CopyFileAndSetDestinationWritable(clip.SourceFileName, clip.CacheFileName);
                return true;
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                return false;
            }
        }
    }
}
