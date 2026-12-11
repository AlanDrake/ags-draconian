using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AGS.Types;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// The translations' commands of the project tree (ProjectTranslations): Update and Make default language ask first,
    /// then run as a build does (the build commands and the save wait, the long part under the progress view), save
    /// through the program's save and forget the history (no command makes them, none can undo them); Compile runs the
    /// tools' po2tra. Each shows its messages in the output panel.
    /// </summary>
    public sealed partial class MainWindowViewModel
    {
        // The WinForms editor's questions and messages (TranslationsComponent)
        public const string UPDATE_TRANSLATION_QUESTION = "Updating the translation can take some time depending on the size of your game, and will save your game beforehand. Do you want to continue?";
        public const string MAKE_DEFAULT_QUESTION = "This command will replace all the text in your game with the translations in this file. This means that your current default language will be lost in the process.\n\nAdditionally, all your translations will be updated to contain this translation as the source text.\n\nAre you really sure you want to continue?";
        public const string TRANSLATIONS_UPDATED = "Translation(s) updated.";
        public const string TRANSLATIONS_NOT_UPDATED = "Translation(s) update failed. Check the output window for details.";
        public const string TRANSLATION_NOT_READ = "There were errors when loading the translation. Please consult the output window for details.";
        public const string GAME_TEXT_REPLACED = "Game text replaced with the translation text.";
        public const string GAME_TEXT_REPLACED_NOT_SAVED = "Game text replaced with the translation text, but the project could not be saved: save it again.";

        // The rooms' pass of the game texts: the core's, over the rooms held in memory and read for it
        private void ProcessAllRoomTexts(IGameTextProcessor processor, CompileMessages errors)
        {
            ProjectRooms.ProcessAllRoomTexts(Project.Game, processor, errors);
        }

        // The long part of a translation's command under the progress view
        private Func<Func<CompileMessages>, CompileMessages> RunLong(string title)
        {
            return work =>
            {
                CompileMessages result = null;
                RunWithProgress(title, (progress, token) => result = work());
                return result;
            };
        }

        private async Task<bool> Agreed(string question)
        {
            return Dialogs != null && await Dialogs.Ask(question, new[] { YES, NO }) == YES;
        }

        /// <summary>
        /// Update (Update all): asks, saves, merges the game's texts into the translations' sources and writes them,
        /// forgets the history. Returns the messages, or null when it did not run.
        /// </summary>
        public async Task<CompileMessages> UpdateTranslations(IList<Translation> translations)
        {
            if (!CanBuild || translations.Count == 0 || !await Agreed(UPDATE_TRANSLATION_QUESTION) || !CanBuild)
            {
                return null;
            }
            CompileMessages messages;
            bool saved;
            Output.Clear();
            IsBuilding = true;
            try
            {
                messages = ProjectTranslations.Update(Project.Game, translations, Save,
                    () => ScriptFormatFunctions.FromHeaders(_scriptHeaders.All(null)), ProcessAllRoomTexts, new DialogMessages(this),
                    out saved, RunLong("Updating the translation(s)"));
            }
            finally
            {
                IsBuilding = false;
            }
            if (saved)
            {
                Project.Changes.Clear();
            }
            AfterCommand();
            Output.Show(messages);
            Dialogs?.ShowMessage(messages.HasErrors ? TRANSLATIONS_NOT_UPDATED : TRANSLATIONS_UPDATED);
            return messages;
        }

        /// <summary>
        /// Compile (Compile all): the sources as they are on disk compiled with the tools' po2tra into Compiled/Data.
        /// Returns the messages, or null when it did not run.
        /// </summary>
        public CompileMessages CompileTranslations(IList<Translation> translations)
        {
            if (!CanBuild || translations.Count == 0)
            {
                return null;
            }
            CompileMessages messages;
            Output.Clear();
            IsBuilding = true;
            try
            {
                messages = RunLong("Compiling the translation(s)")(() => ProjectTranslations.Compile(Project.Game, translations, _toolsDirectory));
            }
            finally
            {
                IsBuilding = false;
            }
            Output.Show(messages);
            return messages;
        }

        /// <summary>
        /// Make default language: asks, saves, replaces the game's texts with the translation's and re-keys every
        /// translation, forgets the history, shows the game's new texts (a script document's too) and saves again. Returns
        /// the messages, or null when it did not run.
        /// </summary>
        public async Task<CompileMessages> MakeDefaultLanguage(Translation translation)
        {
            if (!CanBuild || !await Agreed(MAKE_DEFAULT_QUESTION) || !CanBuild)
            {
                return null;
            }
            CompileMessages messages;
            bool replaced;
            Output.Clear();
            IsBuilding = true;
            try
            {
                messages = ProjectTranslations.MakeDefault(Project.Game, translation, Save, ProcessAllRoomTexts,
                    new DialogMessages(this), out replaced, RunLong("Replacing the game's text"));
            }
            finally
            {
                IsBuilding = false;
            }
            if (!replaced)
            {
                if (messages.HasErrors)
                {
                    Output.Show(messages);
                    Dialogs?.ShowMessage(messages.Any(m => m.Message == ProjectTranslations.NOT_SAVED) ? ProjectTranslations.NOT_SAVED : TRANSLATION_NOT_READ);
                }
                return messages;
            }
            Project.Changes.Clear();
            // the scripts' texts were replaced: their documents (whose text the save put into them) show the new ones
            foreach (ScriptDocumentViewModel script in ScriptDocuments.ToList())
            {
                script.ScriptReadAgain();
            }
            AfterCommand();
            Output.Show(messages);
            Dialogs?.ShowMessage(Save() ? GAME_TEXT_REPLACED : GAME_TEXT_REPLACED_NOT_SAVED);
            return messages;
        }

        // A translation's action of the tree's menu
        private void RunTranslationAction(TreeAction action, ProjectTreeNode node)
        {
            Game game = Project.Game;
            switch (action)
            {
                case TreeAction.UpdateTranslation:
                    _ = UpdateTranslations(new[] { (Translation)node.Item });
                    break;
                case TreeAction.UpdateAllTranslations:
                    _ = UpdateTranslations(game.Translations.ToList());
                    break;
                case TreeAction.CompileTranslation:
                    CompileTranslations(new[] { (Translation)node.Item });
                    break;
                case TreeAction.CompileAllTranslations:
                    CompileTranslations(game.Translations.ToList());
                    break;
                case TreeAction.MakeDefaultLanguage:
                    _ = MakeDefaultLanguage((Translation)node.Item);
                    break;
            }
        }
    }
}
