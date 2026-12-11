using AGS.Types;
using System;
using System.Collections.Generic;
using System.Text;

namespace AGS.Editor
{
    public class TextImporter
    {
        /// <summary>
        /// Replaces the game's texts with the translation's (processRooms: the rooms' pass, as
        /// TextProcessingHelper.ProcessAllGameText takes it).
        /// </summary>
        public static CompileMessages ReplaceAllGameText(Game game, Translation withTranslation,
            Action<IGameTextProcessor, CompileMessages> processRooms)
        {
            CompileMessages errors = new CompileMessages();

            TextImportProcessor processor = new TextImportProcessor(game, errors, withTranslation.TranslatedEntries);

            TextProcessingHelper.ProcessAllGameText(processor, game, errors, processRooms);

            return errors;
        }
    }
}
