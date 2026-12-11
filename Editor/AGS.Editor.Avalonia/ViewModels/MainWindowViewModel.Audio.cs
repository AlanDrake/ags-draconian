using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The audio's commands of the project tree: Add audio file(s)... (a file dialog of several files, the clips put into
    /// the folder by one command, the refused files named in one message), Force reimport all file(s) and a clip's Force
    /// Reimport (the failures in the output panel), Replace source paths for audio clips... (two prompts, one command), and
    /// the Speech node's message. A clip's Replace Source File is the grid's file cell of SourceFileName.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        // The WinForms editor's texts (AudioComponent)
        public const string SELECT_AUDIO = "Select audio to add";
        public const string ALL_SUPPORTED_AUDIO = "All supported audio";
        public const string FILES_NOT_ADDED = "These files were not added:";
        public const string NO_AUDIO_SOURCE = "None of the audio clips has a source filename.";
        public const string REPLACE_PATH_OLD = "Replace audio clip(s) source path: the part of the parent path to replace (relative paths are your game's project folder's)";
        public const string REPLACE_PATH_NEW = "Replace audio clip(s) source path: its replacement (relative paths are your game's project folder's)";
        public const string NO_MATCHING_PATHS = "No audio clips with the matching old paths found, no changes were made.";

        /// <summary>
        /// Add audio file(s)... of an audio folder's node: the files the user chooses made clips of the folder (one
        /// command, which one Undo takes back; the next save copies them into the cache); the files refused are named in
        /// one message after the others went in. Returns the clips made.
        /// </summary>
        public async Task<IReadOnlyList<AudioClip>> AddAudioFiles(ProjectTreeNode node)
        {
            if (Project == null || Dialogs == null)
            {
                return Array.Empty<AudioClip>();
            }
            IReadOnlyList<string> files = await Dialogs.OpenFiles(SELECT_AUDIO, ALL_SUPPORTED_AUDIO,
                ProjectAudio.Extensions.Select(extension => "*" + extension).ToList());
            if (files.Count == 0)
            {
                return Array.Empty<AudioClip>();
            }
            IReadOnlyList<string> refused = Array.Empty<string>();
            var command = RunTreeCommand(() => ProjectTreeCommands.AddAudioFiles(Project.Game, node, files, out refused)) as ListChangeCommand;
            if (refused.Count > 0)
            {
                await Dialogs.ShowMessage(FILES_NOT_ADDED + Environment.NewLine + string.Join(Environment.NewLine, refused));
            }
            return command != null ? command.Items.Cast<AudioClip>().ToList() : (IReadOnlyList<AudioClip>)Array.Empty<AudioClip>();
        }

        /// <summary>
        /// Force reimport all file(s): every clip's source copied over its cache file; the failures are warnings in the
        /// output panel. Returns the clips that failed.
        /// </summary>
        public IReadOnlyList<AudioClip> ReimportAllAudio()
        {
            return ShowReimportFailures(ProjectAudio.ReimportAll(Project.Game));
        }

        /// <summary>
        /// A clip's Force Reimport: its source copied over its cache file; a failure is a warning in the output panel.
        /// </summary>
        public bool ReimportAudioClip(AudioClip clip)
        {
            return ShowReimportFailures(ProjectAudio.Reimport(clip) ? Array.Empty<AudioClip>() : new[] { clip }).Count == 0;
        }

        private IReadOnlyList<AudioClip> ShowReimportFailures(IReadOnlyList<AudioClip> failed)
        {
            Output.Clear();
            if (failed.Count > 0)
            {
                var messages = new CompileMessages();
                messages.AddRange(failed.Select(clip => new CompileWarning("Failed audio clip reimport of " + clip.ScriptName, clip.SourceFileName, 0)));
                Output.Show(messages);
            }
            return failed;
        }

        /// <summary>
        /// Replace source paths for audio clips...: asks for the part of the clips' sources' path to replace (the folder of
        /// the first clip's source at first) and its replacement, then gives each clip under the old base the path under
        /// the new one, one command (ProjectAudio.ReplaceSourcePaths); tells how many changed, or that none matched.
        /// Returns whether a command ran.
        /// </summary>
        public async Task<bool> ReplaceAudioSourcePaths()
        {
            if (Project == null || Dialogs == null)
            {
                return false;
            }
            AudioClip withSource = Project.Game.RootAudioClipFolder.AllItemsFlat.FirstOrDefault(clip => !string.IsNullOrEmpty(clip.SourceFileName));
            if (withSource == null)
            {
                await Dialogs.ShowMessage(NO_AUDIO_SOURCE);
                return false;
            }
            string parent = System.IO.Path.GetDirectoryName(withSource.SourceFileName);
            string oldBase = await Dialogs.Prompt(REPLACE_PATH_OLD, parent);
            if (string.IsNullOrEmpty(oldBase))
            {
                return false;
            }
            string newBase = await Dialogs.Prompt(REPLACE_PATH_NEW, oldBase);
            if (string.IsNullOrEmpty(newBase) || newBase == oldBase)
            {
                return false;
            }
            bool none = false;
            IProjectCommand command = RunTreeCommand(() =>
            {
                IProjectCommand replace = ProjectAudio.ReplaceSourcePaths(Project.Game, oldBase, newBase);
                none = replace == null;
                return replace;
            });
            if (none)
            {
                await Dialogs.ShowMessage(NO_MATCHING_PATHS);
            }
            else if (command != null)
            {
                int count = command is CommandGroup group ? group.Commands.Count : 1;
                await Dialogs.ShowMessage($"{count} audio clip(s) had their source paths updated.");
            }
            return command != null;
        }

        // An audio action of the tree's menu
        private void RunAudioAction(TreeAction action, ProjectTreeNode node)
        {
            switch (action)
            {
                case TreeAction.AddAudioFiles:
                    _ = AddAudioFiles(node);
                    break;
                case TreeAction.ReplaceAudioSourcePaths:
                    _ = ReplaceAudioSourcePaths();
                    break;
                case TreeAction.ReimportAllAudio:
                    ReimportAllAudio();
                    break;
                case TreeAction.ReimportAudioClip:
                    ReimportAudioClip((AudioClip)node.Item);
                    break;
                case TreeAction.SpeechHelp:
                    Dialogs?.ShowMessage(ProjectTreeCommands.SPEECH_HELP);
                    break;
            }
        }
    }
}
