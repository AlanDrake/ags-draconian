using AGS.Editor.Build;
using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using TypeUtils = AGS.Types.Utilities;

namespace AGS.Editor
{
    /// <summary>
    /// The translations' source files: the conversion of the legacy TRS sources to PO, the file of a new translation;
    /// a translation's Update, Compile and Make default language (the editor's TranslationsComponent's), which no
    /// command makes: Update saves the project and writes the sources, Make default replaces the game's texts and
    /// re-keys every translation; neither can be undone, so their caller forgets the history (CommandStack.Clear) and
    /// asks before. A long part runs through runLong when it is given (the caller's busy dialog or progress view). Both
    /// save the project first (saveProject, which says whether it saved): a save that fails stops them before anything
    /// is read, replaced or written, and their caller keeps the history.
    /// </summary>
    public static class ProjectTranslations
    {
        private const string TRANSLATION_SOURCE_FILE_LEGACY_EXTENSION = ".trs";

        /// <summary>
        /// The error of Update and Make default when the project's save before them failed.
        /// </summary>
        public const string NOT_SAVED = "The project could not be saved: nothing was done to the translations or the game's texts.";

        /// <summary>
        /// Writes the empty source file (<name>.po) of each new translation (made by a command: modified, without a
        /// file), as the editor's New translation writes it; a file of the name that is there already is kept. A step of
        /// ProjectFile.Save.
        /// </summary>
        public static void WriteNewFiles(Game game)
        {
            foreach (Translation translation in game.Translations)
            {
                if (translation.Modified && !File.Exists(translation.FileName))
                {
                    File.WriteAllBytes(translation.FileName, new byte[0]);
                    translation.Modified = false;
                }
            }
        }

        /// <summary>
        /// Update (Update all): saves the project first (saveProject; saved: whether it did, and when not, the messages
        /// hold NOT_SAVED and nothing more is done); reads each translation's source again (one that
        /// cannot be read is left out, its errors in the messages); gathers the game's texts (TranslationGenerator: the
        /// format functions of the scripts' headers, made after the save, the rooms' pass processRooms), and when that has
        /// no error merges
        /// them into each translation (UpdateTranslation) and writes each changed source that can be written (host asks
        /// for write access). Returns the messages.
        /// </summary>
        public static CompileMessages Update(Game game, IList<Translation> translations, Func<bool> saveProject,
            Func<ScriptFormatFunctions> formatFunctions, Action<IGameTextProcessor, CompileMessages> processRooms, IUserMessages host,
            out bool saved, Func<Func<CompileMessages>, CompileMessages> runLong = null)
        {
            saved = saveProject();
            if (!saved)
            {
                return new CompileMessages(new CompileError(NOT_SAVED));
            }

            List<Translation> translationsToUpdate = new List<Translation>();
            // reload current translations, in case the trs files were modified externally
            CompileMessages messages = new CompileMessages();
            foreach (var translation in translations)
            {
                CompileMessages errors = null;
                if (File.Exists(translation.FileName))
                {
                    errors = translation.TryLoadData();
                    messages.AddRange(errors);
                }
                if (errors == null || !errors.HasErrors)
                    translationsToUpdate.Add(translation);
            }

            if (translationsToUpdate.Count > 0)
            {
                Func<CompileMessages> update = () => UpdateFromGame(game, translationsToUpdate, formatFunctions, processRooms, host);
                messages.AddRange(runLong != null ? runLong(update) : update());
            }
            return messages;
        }

        private static CompileMessages UpdateFromGame(Game game, List<Translation> translations, Func<ScriptFormatFunctions> formatFunctions,
            Action<IGameTextProcessor, CompileMessages> processRooms, IUserMessages host)
        {
            TranslationGenerator generator = new TranslationGenerator();
            CompileMessages messages = generator.CreateTranslationList(game, formatFunctions(), processRooms);
            if (messages.HasErrors)
                return messages; // abort for avoiding corrupting translations

            // Merge game texts in
            var gameTexts = generator.LinesForTranslation;
            HashSet<string> keyedTexts = new HashSet<string>(gameTexts.Select((l) => { return l.Text; }));
            foreach (Translation translation in translations)
            {
                UpdateSingleTranslationProcess(translation, gameTexts, keyedTexts, messages);
            }

            foreach (Translation translation in translations)
            {
                if (translation.Modified)
                {
                    if (FileOperations.CanWriteFiles(new[] { translation.FileName }, host))
                    {
                        translation.SaveData();
                    }
                }
            }
            return messages;
        }

        private static void UpdateSingleTranslationProcess(Translation translation,
            ICollection<GameTextLine> gameTexts, HashSet<string> keyedTexts,
            CompileMessages messages)
        {
            // Remove or mark as obsolete those texts that are not found in game
            List<string> removeLines = new List<string>();
            foreach (var entry in translation.TranslatedEntries.Values)
            {
                if (!keyedTexts.Contains(entry.Key))
                {
                    if (string.IsNullOrEmpty(entry.Value))
                    {
                        removeLines.Add(entry.Key);
                        translation.Modified = true;
                    }
                    else
                    {
                        if (!entry.IsObsolete)
                        {
                            entry.IsObsolete = true;
                            translation.Modified = true;
                        }
                    }
                }
            }

            // Remove obsolete translation lines
            foreach (var remKey in removeLines)
            {
                translation.TranslatedEntries.Remove(remKey);
            }

            // Add current game texts
            foreach (var line in gameTexts)
            {
                TranslationEntry existingEntry;
                if (translation.TranslatedEntries.TryGetValue(line.Text, out existingEntry))
                {
                    // Entry already existed, but we may have to update meta data;
                    // this also revives the entry if it was marked obsolete earlier
                    existingEntry.SourceReference = line.SourceRef;
                    existingEntry.ExtractedComments = SplitComment(line.Comment);
                    existingEntry.IsCFormat = line.IsFormat && !existingEntry.Flags.Contains(TranslationEntry.FLAG_NO_C_FORMAT);
                    existingEntry.IsObsolete = false;
                    if (line.ParserWordID >= 0)
                        existingEntry.ParserWordID = line.ParserWordID;
                    else if (existingEntry.IsParserDictionary)
                        existingEntry.ParserWordID = -1;
                    translation.Modified = true;
                }
                else
                {
                    // Add new entry
                    var entry = new TranslationEntry(line.Text);
                    entry.SourceReference = line.SourceRef;
                    entry.ExtractedComments = SplitComment(line.Comment);
                    entry.IsCFormat = line.IsFormat;
                    // For parser words, set respective context
                    // FIXME: this is not good, the PO format allows to have a combined key made of
                    // a msgid + msgctxt pair. Context could serve to distinguish parser words here.
                    // but we'd need to change how translated entries are stored (the keys type?).
                    if (line.ParserWordID >= 0)
                        entry.ParserWordID = line.ParserWordID;
                    translation.TranslatedEntries.Add(line.Text, entry);
                    translation.Modified = true;
                }
            }
        }

        private static List<string> SplitComment(string comment)
        {
            if (string.IsNullOrEmpty(comment))
                return new List<string>();
            return comment.Split('\n').Select(c => c.Trim()).Where(c => c.Length > 0).ToList();
        }

        /// <summary>
        /// Merges the game's texts into the translation, as Update does: an entry whose text the game no longer has is
        /// removed when it has no translation, else marked obsolete; an entry of a text the game has gets its source
        /// reference, comments, C format and parser word again (and is no longer obsolete); a new text gets an entry. The
        /// source is not written.
        /// </summary>
        public static CompileMessages UpdateTranslation(Translation translation, ICollection<GameTextLine> gameTexts)
        {
            CompileMessages messages = new CompileMessages();
            HashSet<string> keyedTexts = new HashSet<string>(gameTexts.Select((l) => { return l.Text; }));
            UpdateSingleTranslationProcess(translation, gameTexts, keyedTexts, messages);
            return messages;
        }

        /// <summary>
        /// Compile (Compile all): each translation's source as it is on disk compiled by the tools' po2tra
        /// (TranslationCompiler) into Compiled/Data of the project; a missing source is an error. Changes no model.
        /// Returns the messages, with a note of the success when there is no error.
        /// </summary>
        public static CompileMessages Compile(Game game, IList<Translation> translations, string toolsDirectory)
        {
            var errors = new CompileMessages();
            string projectDirectory = game.DirectoryPath;
            string dataDirectory = Path.Combine(projectDirectory, ProjectFormat.OUTPUT_DIRECTORY, ProjectFormat.DATA_OUTPUT_DIRECTORY);
            foreach (var translation in translations)
            {
                string poFile = Path.Combine(projectDirectory, translation.FileName);
                if (!File.Exists(poFile))
                {
                    errors.Add(new CompileError("Translation source " + translation.FileName + " not found"));
                    continue;
                }
                errors.AddRange(TranslationCompiler.Compile(toolsDirectory, poFile,
                    Path.Combine(dataDirectory, translation.CompiledFileName),
                    game.Settings.GameName, game.Settings.UniqueID));
            }

            if (!errors.HasErrors)
                errors.Add(new CompileInformation("Translation(s) compiled successfully", new CompileMessageIcon("BuildIcon")));
            return errors;
        }

        /// <summary>
        /// Make default language: saves the project first (saveProject; a save that fails is NOT_SAVED in the messages and
        /// nothing more is done); with every translation's source writable (host
        /// asks) and this one read without an error, replaces the game's texts with its translations (TextImporter, the
        /// rooms' pass processRooms) and re-keys every translation to the new texts and writes it
        /// (UpdateAllTranslationsWithNewDefaultText). replaced: whether the texts were replaced; false when a source is
        /// not writable or this one has errors (in the messages), and nothing was changed. The caller refreshes what it
        /// shows of the game and saves the project again.
        /// </summary>
        public static CompileMessages MakeDefault(Game game, Translation translation, Func<bool> saveProject,
            Action<IGameTextProcessor, CompileMessages> processRooms, IUserMessages host, out bool replaced,
            Func<Func<CompileMessages>, CompileMessages> runLong = null)
        {
            replaced = false;
            if (!saveProject())
            {
                return new CompileMessages(new CompileError(NOT_SAVED));
            }

            if (!FileOperations.CanWriteFiles(game.Translations.Select(t => t.FileName).ToList(), host))
            {
                return new CompileMessages();
            }

            CompileMessages errors = translation.TryLoadData();
            if (errors.HasErrors)
            {
                return errors;
            }

            Func<CompileMessages> replace = () => ReplaceGameTextWithTranslation(game, translation, processRooms);
            errors.AddRange(runLong != null ? runLong(replace) : replace());
            replaced = true;
            return errors;
        }

        private static CompileMessages ReplaceGameTextWithTranslation(Game game, Translation translation,
            Action<IGameTextProcessor, CompileMessages> processRooms)
        {
            CompileMessages errors = TextImporter.ReplaceAllGameText(game, translation, processRooms);
            // Make a copy of the dictionary, otherwise it can get overwritten
            // while updating its translation
            Dictionary<string, TranslationEntry> textChanges = new Dictionary<string, TranslationEntry>();
            foreach (string key in translation.TranslatedEntries.Keys)
            {
                textChanges.Add(key, translation.TranslatedEntries[key]);
            }

            UpdateAllTranslationsWithNewDefaultText(game, textChanges, errors);
            return errors;
        }

        private static void UpdateAllTranslationsWithNewDefaultText(Game game, Dictionary<string, TranslationEntry> textChanges, CompileMessages errors)
        {
            foreach (Translation otherTranslation in game.Translations)
            {
                var load_errors = otherTranslation.TryLoadData();
                errors.AddRange(load_errors);
                if (load_errors.HasErrors)
                    continue; // failure

                Dictionary<string, TranslationEntry> newTranslation = new Dictionary<string, TranslationEntry>();

                foreach (string sourceLine in otherTranslation.TranslatedEntries.Keys)
                {
                    TranslationEntry otherTranslationOfThisLine = otherTranslation.TranslatedEntries[sourceLine];
                    string newKeyName = null;
                    if ((textChanges.ContainsKey(sourceLine)) && (textChanges[sourceLine].Value.Length > 0))
                    {
                        newKeyName = textChanges[sourceLine].Value;

                        if (newTranslation.ContainsKey(newKeyName))
                        {
                            if (!string.IsNullOrEmpty(otherTranslationOfThisLine.Value))
                            {
                                errors.Add(new CompileWarning("Text '" + newKeyName + "' already has a translation; '" + sourceLine + "' translation will be lost"));
                            }
                            newKeyName = null;
                        }
                    }
                    else if (!newTranslation.ContainsKey(sourceLine))
                    {
                        newKeyName = sourceLine;
                    }

                    if (newKeyName != null)
                    {
                        if (newKeyName == otherTranslationOfThisLine.Value)
                        {
                            TranslationEntry entry = new TranslationEntry();
                            entry.Key = newKeyName;
                            entry.Value = string.Empty;
                            newTranslation.Add(newKeyName, entry);
                        }
                        else
                        {
                            otherTranslationOfThisLine.Key = newKeyName;
                            newTranslation.Add(newKeyName, otherTranslationOfThisLine);
                        }
                    }
                }

                otherTranslation.TranslatedEntries = newTranslation;
                otherTranslation.Modified = true;
                otherTranslation.SaveData();
            }
        }

        /// <summary>
        /// Finishes migration from old translation sources to the new PO format.
        /// CHECKME: the format conversion itself is currently done within the Translation
        /// class itself. I'm not entirely convinced this is the optimal way, as AGS.Types
        /// may be linked by plugins and third-party tools, so maybe think that over later.
        /// </summary>
        public static void ConvertTranslationsToPOFormat(Game game)
        {
            if (game.SavedXmlVersionIndex >= ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_PO_TRANSLATIONS)
                return; // Should be using PO source files at this point

            foreach (var translation in game.Translations)
            {
                string legacyFileName = translation.Name + TRANSLATION_SOURCE_FILE_LEGACY_EXTENSION;
                if (File.Exists(legacyFileName))
                {
                    LoadTranslationFromLegacySource(translation, legacyFileName);
                    translation.SaveData();
                    FileOperations.TryDeleteFile(legacyFileName);
                }
            }
        }

        private static bool LoadTranslationFromLegacySource(Translation translation, string fileName)
        {
            string fileEncodingHint;
            if (LoadTranslationFromLegacySource(translation, fileName, out fileEncodingHint))
                return true;
            if (string.Compare(fileEncodingHint, translation.EncodingHint) != 0)
            {
                // Try again with a proper encoding
                translation.EncodingHint = fileEncodingHint;
                return LoadTranslationFromLegacySource(translation, fileName, out fileEncodingHint);
            }
            return false;
        }

        private static bool LoadTranslationFromLegacySource(Translation translation, string fileName, out string fileEncodingHint)
        {
            fileEncodingHint = translation.EncodingHint;
            using (StreamReader sr = new StreamReader(fileName, translation.Encoding))
            {
                string line;
                while ((line = sr.ReadLine()) != null)
                {
                    if (line.StartsWith("//"))
                    {
                        LegacyReadSpecialTags(translation, line, ref fileEncodingHint);
                        if (string.Compare(translation.EncodingHint, fileEncodingHint) != 0)
                        {
                            // Source file requires different encoding
                            return false;
                        }
                        continue;
                    }
                    // TRS lines are expected to be in the script-escaped form, but texts
                    // that did not come from scripts could contain unescaped quotes
                    string originalText = Translation.EscapeUnescapedQuotes(line);
                    string translatedText = sr.ReadLine();
                    if (translatedText == null)
                    {
                        break;
                    }
                    translatedText = Translation.EscapeUnescapedQuotes(translatedText);
                    // Silently ignore any duplicates, as we can't report warnings here
                    if (!translation.TranslatedEntries.ContainsKey(originalText))
                    {
                        TranslationEntry entry = new TranslationEntry();
                        entry.Key = originalText;
                        entry.Value = translatedText;
                        translation.TranslatedEntries.Add(originalText, entry);
                    }
                }
            }
            return true;
        }

        private static void LegacyReadSpecialTags(Translation translation, string line, ref string encodingHint)
        {
            // FIXME: sync with 3.6.3 translation options (and use proper parsing methods)

            const string NORMAL_FONT_TAG = "//#NormalFont=";
            const string SPEECH_FONT_TAG = "//#SpeechFont=";
            const string TEXT_DIRECTION_TAG = "//#TextDirection=";
            const string ENCODING_TAG = "//#Encoding=";
            const string TAG_DEFAULT = "DEFAULT";
            const string TAG_DIRECTION_LEFT = "LEFT";
            const string TAG_DIRECTION_RIGHT = "RIGHT";

            if (line.StartsWith(NORMAL_FONT_TAG))
            {
                translation.NormalFont = TypeUtils.ParseNullableInt(line.Substring(NORMAL_FONT_TAG.Length), TAG_DEFAULT);
            }
            else if (line.StartsWith(SPEECH_FONT_TAG))
            {
                translation.SpeechFont = TypeUtils.ParseNullableInt(line.Substring(SPEECH_FONT_TAG.Length), TAG_DEFAULT);
            }
            else if (line.StartsWith(TEXT_DIRECTION_TAG))
            {
                string directionText = line.Substring(TEXT_DIRECTION_TAG.Length);
                if (directionText == TAG_DIRECTION_LEFT)
                {
                    translation.RightToLeftText = false;
                }
                else if (directionText == TAG_DIRECTION_RIGHT)
                {
                    translation.RightToLeftText = true;
                }
                else
                {
                    translation.RightToLeftText = null;
                }
            }
            else if (line.StartsWith(ENCODING_TAG))
            {
                encodingHint = line.Substring(ENCODING_TAG.Length);
            }
        }
    }
}
