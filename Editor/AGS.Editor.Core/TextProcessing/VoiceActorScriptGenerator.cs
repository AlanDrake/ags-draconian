using AGS.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace AGS.Editor
{
	public class VoiceActorScriptGenerator : BaseTextProcess
	{
		private Dictionary<int, Dictionary<string, string>> _linesByCharacter;
		private List<GameTextLine> _linesInOrder;

		public Dictionary<int, Dictionary<string, string>> LinesByCharacter
		{
			get { return _linesByCharacter; }
		}

		public List<GameTextLine> LinesInOrder
		{
			get { return _linesInOrder; }
		}

		/// <summary>
		/// Gathers the game's speech lines by character (processRooms: the rooms' pass, as
		/// TextProcessingHelper.ProcessAllGameText takes it).
		/// </summary>
		public CompileMessages CreateVoiceActingScript(Game game, Action<IGameTextProcessor, CompileMessages> processRooms)
		{
			CompileMessages errors = new CompileMessages();

			VoiceActorScriptProcessor processor = new VoiceActorScriptProcessor(game, errors, GetFunctionCallsToProcessForSpeech(true));

			TextProcessingHelper.ProcessAllGameText(processor, game, errors, processRooms);

			_linesByCharacter = processor.LinesByCharacter;
			_linesInOrder = processor.LinesInOrder;

			return errors;
		}
	}
}
