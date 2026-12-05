using AGS.Types;
using System;
using System.IO;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The game's fonts and font files: the fonts' binding to their files after a load, the default font,
    /// and the conversion of older projects to font files in the Fonts folder.
    /// </summary>
    public static class ProjectFonts
    {
        public const int DEFAULT_IMPORTED_FONT_SIZE = 10;

        /// <summary>
        /// The fonts' work after a load: the default font for a game without fonts, then the font files'
        /// formats and the fonts' binding to their files.
        /// </summary>
        public static void PostGameLoadInit(Game game)
        {
            AddDefaultFontsIfMissing(game);

            // Update deserialized FontFiles, setup non-serialized properties, sync with assets on disk etc
            foreach (FontFile ff in game.FontFiles)
            {
                UpdateFontFile(ff);
            }

            // Bind all deserialized Fonts to their FontFiles
            foreach (AGS.Types.Font font in game.Fonts)
            {
                UpdateFont(game, font);
            }
        }

        public static FontFile FindFontFileByName(Game game, string fontFileName)
        {
            return game.FontFiles.Where(ff => ff.FileName == fontFileName).FirstOrDefault();
        }

        public static FontFile NewFontFile(string filename, string sourceFilename = null)
        {
            if (sourceFilename == null)
                sourceFilename = filename;
            FontFile newItem = new FontFile();
            newItem.FileName = Path.GetFileName(filename);
            newItem.SourceFilename = sourceFilename;
            UpdateFontFile(newItem);
            return newItem;
        }

        public static void UpdateFontFile(FontFile fontFile)
        {
            // NOTE: if we decide to get format by loading and testing actual file contents,
            // then this may be a good place to do that.
            if (fontFile.FileName.EndsWith(".wfn", StringComparison.OrdinalIgnoreCase))
                fontFile.FileFormat = FontFileFormat.WFN;
            else if (fontFile.FileName.EndsWith(".ttf", StringComparison.OrdinalIgnoreCase))
                fontFile.FileFormat = FontFileFormat.TTF;
        }

        public static AGS.Types.Font NewFont(Game game, int id, string fontName, FontFile sourceFontFile)
        {
            AGS.Types.Font newItem = new AGS.Types.Font();
            newItem.ID = id;
            newItem.Name = fontName;
            newItem.OutlineStyle = FontOutlineStyle.None;
            newItem.PointSize = 0;
            if (sourceFontFile != null)
            {
                AssignFontFileToFont(newItem, sourceFontFile);
            }
            return newItem;
        }

        public static void AssignFontFileToFont(AGS.Types.Font font, FontFile fontFile)
        {
            font.FontFile = fontFile;
            if (fontFile != null)
            {
                font.FontFileName = fontFile.FileName;
                font.SourceFilename = fontFile.SourceFilename;
                font.FamilyName = fontFile.FamilyName;
                if (fontFile.FileFormat == FontFileFormat.TTF && font.PointSize == 0)
                    font.PointSize = DEFAULT_IMPORTED_FONT_SIZE;
                else if (fontFile.FileFormat == FontFileFormat.WFN)
                    font.PointSize = 0; // CHECKME: should keep PointSize instead, just in case they switch back to TTF?
            }
            else
            {
                font.FontFileName = string.Empty;
                font.SourceFilename = string.Empty;
                font.FamilyName = string.Empty;
                font.PointSize = 0;
            }
        }

        public static void UpdateFont(Game game, AGS.Types.Font font)
        {
            AssignFontFileToFont(font, FindFontFileByName(game, font.FontFileName));
        }

        /// <summary>
        /// Ensures that the game has at least a single fontfile and font,
        /// so that it could display text.
        /// </summary>
        private static void AddDefaultFontsIfMissing(Game game)
        {
            if (!Directory.Exists(ProjectFormat.FONT_FILES_DIRECTORY))
            {
                Directory.CreateDirectory(ProjectFormat.FONT_FILES_DIRECTORY);
            }

            if (game.FontFiles.Count == 0)
            {
                string destFilepath = Path.Combine(ProjectFormat.FONT_FILES_DIRECTORY, "AGSFNT0.WFN");
                if (!File.Exists(destFilepath))
                    WriteDefaultFontFile(destFilepath);
                FontFile fontfile = NewFontFile("AGSFNT0.WFN");
                game.FontFiles.Add(fontfile);
            }
            if (game.Fonts.Count == 0)
            {
                AGS.Types.Font font = NewFont(game, 0, "Default", game.FontFiles[0]);
                game.Fonts.Add(font);
            }
        }

        /// <summary>
        /// The default font file, an embedded resource of this assembly.
        /// </summary>
        private const string DEFAULT_FONT_RESOURCE_NAME = "AGS.Editor.Resources.AGSFNT0.WFN";

        // Writes the default font file, replacing a file of that name
        private static void WriteDefaultFontFile(string destFilepath)
        {
            using (Stream input = typeof(ProjectFonts).Assembly.GetManifestResourceStream(DEFAULT_FONT_RESOURCE_NAME))
            using (FileStream output = new FileStream(destFilepath, FileMode.Create))
            {
                input.CopyTo(output);
            }
        }

        public static void ConvertAllFontsToFontAndFilePairs(Game game, IWorkProgress progress, CompileMessages errors)
        {
            if (game.SavedXmlVersionIndex >= ProjectFormat.AGS_4_0_0_XML_VERSION_INDEX_FONT_SOURCES)
                return; // already converted

            // If the fonts directory we want to write to already exists then backup
            if (Directory.Exists(ProjectFormat.FONT_FILES_DIRECTORY))
            {
                string backupRootDir = FileOperations.MakeUniqueDirectory(game.DirectoryPath, ProjectFormat.FONT_FILES_DIRECTORY, "Backup-");
                FileOperations.SafeMoveDirectoryFiles(ProjectFormat.FONT_FILES_DIRECTORY, backupRootDir);
            }

            Directory.CreateDirectory(ProjectFormat.FONT_FILES_DIRECTORY);

#pragma warning disable 0612, 0618
            int fontCount = game.Fonts.Count;
            foreach (AGS.Types.Font font in game.Fonts)
            {
                FontFile ff;
                if (File.Exists(font.TTFFileName))
                {
                    File.Move(font.TTFFileName, Path.Combine(ProjectFormat.FONT_FILES_DIRECTORY, font.TTFFileName));
                    ff = NewFontFile(font.TTFFileName);
                }
                else if (File.Exists(font.WFNFileName))
                {
                    File.Move(font.WFNFileName, Path.Combine(ProjectFormat.FONT_FILES_DIRECTORY, font.WFNFileName));
                    ff = NewFontFile(font.WFNFileName);
                }
                else
                {
                    // TODO: add a warning? perhaps will have to pass a list of warnings/errors to this method, or invent another way
                    continue;
                }

                // Copy SourceFilename over to FontFile, this may be still used as a reference to original asset
                // when upgrading an older project, where font files are renamed to agsfntN.ext.
                ff.SourceFilename = font.SourceFilename;

                game.FontFiles.Add(ff);
                AssignFontFileToFont(font, ff);
            }
#pragma warning restore 0612, 0618

            errors.Add(new CompileInformation($"Converted {fontCount} fonts into font file / font pairs"));
        }
    }
}
