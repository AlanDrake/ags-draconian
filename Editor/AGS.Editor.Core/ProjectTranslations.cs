using AGS.Types;
using System.IO;
using TypeUtils = AGS.Types.Utilities;

namespace AGS.Editor
{
    /// <summary>
    /// The translations' source files: the conversion of the legacy TRS sources to PO, the file of a new translation.
    /// </summary>
    public static class ProjectTranslations
    {
        private const string TRANSLATION_SOURCE_FILE_LEGACY_EXTENSION = ".trs";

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
