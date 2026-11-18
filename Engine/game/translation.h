//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
//
//
//
//=============================================================================
#pragma once

#include "util/string_types.h"

using AGS::Common::String;
using AGS::Common::StringMap;

class Game;

// Unloads the translation in use: the fonts it replaced are loaded again, the game's text language and parser are the
// game's own, and the current game's parser option (OPT_AUTOTRANSPARSERSAID) and error text are the untranslated ones.
// The other values that the translation gave the game (fonts, text direction, alignments) stay.
void close_translation();
// Loads the translation lang (lang.tra) for the current game, and gives the game its values (ApplyTranslation), its
// font overrides, its text language and parser. On a failure the translation in use is unloaded and fallback_lang, if
// given, loaded instead; returns false then.
bool init_translation(const String &lang, const String &fallback_lang);
// Gives a game the values that the translation in use sets in a game: the normal and speech fonts, the text direction
// and the text alignments that follow it, the parser's option of translating Said() (OPT_AUTOTRANSPARSERSAID), and the
// game's error text translated (TranslateGameErrorText) if the game is the running one. Writes the game alone. Does
// nothing when no translation is loaded.
void ApplyTranslation(Game &game);
// Gives the running game its error text (the game's "dev_error_text") translated as any text is (get_translation, which
// asks the plugins first: kPluginEvt_TranslateText, so not for a game aside). A game started aside for a restore or a
// restart has the text as the game gives it (StartGameValues) until it is entered, which calls this.
void TranslateGameErrorText(Game &game);
// Sets the game text language (EngineServices::TextLanguage), finds the matching UTF-8 locale for it
// (EngineServices::TextLocaleName) and gives that to the GUI context
void SetGameTextLanguage(const String &language);
// Returns current translation name, or empty string if default translation is used
String get_translation_name();
// Returns translation map for reading only
const StringMap &get_translation_tree();

// Use the provided text as a key and returns the mapped translation.
// Returns the original text back if no matching translation found.
// WARNING: get_translation returns original char* ptr if no translation is found;
// for that reason make sure that you don't pass temporary buffer there, unless
// you use returned value immediately or save it in another buffer.
const char *get_translation(const char *text);
int IsTranslationAvailable();
