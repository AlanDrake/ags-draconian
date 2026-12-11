using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The project tree of a game as data: the 20 roots in the order the WinForms editor adds them
    /// (ApplicationController.CreateComponents), each with the folders, fixed branches and leaves its component
    /// adds, with the IDs, labels and icon keys that editor gives them. The functions of one node kind (ID,
    /// Label, the icon functions) are the one definition of that kind, which the WinForms components call.
    /// </summary>
    public static class ProjectTreeNodes
    {
        // The icons of the tree's nodes, keyed as the WinForms editor registers them (GUIController.RegisterIcon)
        public const string FOLDER_ICON = "GenericFolderIcon";
        public const string FIXED_FOLDER_ICON = "FixedFolderIcon";
        public const string DEFAULT_ICON = "DefaultTreeIcon";
        private const string ROOM_FOLDER_DEBUG_ICON = "RoomFolderIconDebug";
        private const string ROOM_ICON = "RoomIcon";
        private const string ROOM_OPEN_ICON = "RoomColorIcon";
        private const string ROOM_SAVING_ICON = "RoomIconSaving";
        private const string ROOM_OPEN_SAVING_ICON = "RoomColorIconSaving";
        private const string DEBUG_ONLY_ICON_SUFFIX = "Debug";
        private const string SCRIPT_ICON = "ScriptIcon";
        private const string FONT_ICON = "FontIcon";

        // The prefixes of the IDs: those of a kind kept in folders are its folder item type's name, as the
        // WinForms editor makes them (BaseComponentWithFolders: typeof(ItemType).Name)
        private const string FOLDER_ID_SUFFIX = "Fldr";
        private const string ROOM_ID_PREFIX = "Rom";
        private const string ROOM_EDIT_ID_PREFIX = "Roe";
        private const string ROOM_SCRIPT_ID_PREFIX = "Ros";

        private static readonly Dictionary<AudioClipFileType, string> AudioClipIcons = new Dictionary<AudioClipFileType, string>
        {
            { AudioClipFileType.Unknown, DEFAULT_ICON },
            { AudioClipFileType.MP3, "AGSAudioClipIconMp3" },
            { AudioClipFileType.OGG, "AGSAudioClipIconOgg" },
            { AudioClipFileType.VOC, "AGSAudioClipIconVoc" },
            { AudioClipFileType.FLAC, "AGSAudioClipIconFlac" },
            { AudioClipFileType.WAV, "AGSAudioClipIconWav" },
            { AudioClipFileType.MIDI, "AGSAudioClipIconMidi" },
            { AudioClipFileType.MOD, "AGSAudioClipIconMod" },
        };

        private static readonly string[] RoomIcons = { ROOM_ICON, ROOM_OPEN_ICON, ROOM_SAVING_ICON, ROOM_OPEN_SAVING_ICON };

        private static readonly string[] OtherIcons =
        {
            "SettingsIcon", "PaletteIcon", "SpriteManagerIcon", "TextParserIcon", "LipSyncIcon", "CustomPropertiesIcon",
            "GUIsIcon", "GUIIcon", "InventorysIcon", "InventoryIcon", "DialogsIcon", "DialogIcon", "ViewsIcon", "ViewIcon",
            "CharactersIcon", "CharacterIcon", "CursorsIcon", "CursorIcon", "FontsIcon", FONT_ICON, "FontFileIcon",
            "AGSAudioClipsIcon", "AGSAudioSpeechIcon", "AGSAudioClipTypeIcon", "GlobalVarsIcon", "ScriptsIcon", SCRIPT_ICON,
            "MenuIconGlobalHeader", "MenuIconGlobalScript", "PluginIcon", "RoomsIcon", ROOM_FOLDER_DEBUG_ICON,
            "TranslationsIcon", "TranslationIcon", FOLDER_ICON, FIXED_FOLDER_ICON,
        };

        /// <summary>
        /// Every icon key a node of Roots can have.
        /// </summary>
        public static IReadOnlyList<string> IconKeys
        {
            get
            {
                var keys = new List<string>(OtherIcons);
                foreach (string icon in AudioClipIcons.Values)
                {
                    if (!keys.Contains(icon))
                    {
                        keys.Add(icon);
                    }
                }
                foreach (string icon in RoomIcons)
                {
                    keys.Add(icon);
                    keys.Add(icon + DEBUG_ONLY_ICON_SUFFIX);
                }
                return keys;
            }
        }

        /// <summary>
        /// The game's tree: the 20 roots in the WinForms editor's order, each with its nodes below.
        /// openRooms: the numbers of the rooms a pane shows, whose nodes have the open room's icons (null for
        /// none).
        /// </summary>
        public static IReadOnlyList<ProjectTreeNode> Roots(Game game, ICollection<int> openRooms)
        {
            return new[]
            {
                Leaf("GeneralSettings", "General Settings", "SettingsIcon", game.Settings),
                Leaf("DefaultSetup", "Default Setup", "SettingsIcon", game.DefaultSetup),
                Leaf("Palette", "Colors", "PaletteIcon", game.Palette),
                Leaf("SpriteManager", "Sprites", "SpriteManagerIcon", game.RootSpriteFolder),
                Leaf("TextParser", "Text Parser", "TextParserIcon", game.TextParser),
                Leaf("LipSync", "Lip sync", "LipSyncIcon", game.LipSync),
                Leaf("CustomProperties", "Custom Properties", "CustomPropertiesIcon", game.PropertySchema),
                FolderRoot<GUI, GUIFolder>("GUI", "GUIs", "GUIsIcon", game.RootGUIFolder, "GUIs", f => FOLDER_ICON,
                    gui => Leaf(ID(gui), Label(gui), "GUIIcon", gui, EntityPaths.ElementPath(game, "GUIs", gui))),
                FolderRoot<InventoryItem, InventoryItemFolder>("Inventory", "Inventory items", "InventorysIcon",
                    game.RootInventoryItemFolder, "InventoryItems", f => FOLDER_ICON,
                    item => Leaf(ID(item), Label(item), "InventoryIcon", item, EntityPaths.ElementPath(game, "InventoryItems", item))),
                FolderRoot<DialogRef, DialogFolder>("Dialogs", "Dialogs", "DialogsIcon", game.RootDialogFolder, "Dialogs",
                    f => FOLDER_ICON, dialog => Leaf(ID(dialog.Dialog), Label(dialog.Dialog), "DialogIcon", dialog.Dialog,
                    EntityPaths.ElementPath(game, "Dialogs", dialog.Dialog))),
                FolderRoot<View, ViewFolder>("ViewEditor", "Views", "ViewsIcon", game.RootViewFolder, "Views", f => FOLDER_ICON,
                    view => Leaf(ID(view), Label(view), "ViewIcon", view, EntityPaths.ElementPath(game, "Views", view))),
                FolderRoot<Character, CharacterFolder>("Characters", "Characters", "CharactersIcon",
                    game.RootCharacterFolder, "Characters", f => FOLDER_ICON,
                    character => Leaf(ID(character), Label(character), "CharacterIcon", character,
                        EntityPaths.ElementPath(game, "Characters", character))),
                CursorsRoot(game),
                FontsRoot(game),
                AudioRoot(game),
                Leaf("GlobalVariables", "Global variables", "GlobalVarsIcon", game.GlobalVariables),
                FolderRoot<ScriptAndHeader, ScriptFolder>("ScriptsCmd", "Scripts", "ScriptsIcon", game.RootScriptFolder, "ScriptModules",
                    f => FOLDER_ICON, module => ScriptNode(game, module)),
                PluginsRoot(game),
                FolderRoot<IRoom, UnloadedRoomFolder>("Rooms", "Rooms", "RoomsIcon", game.RootRoomFolder, "Rooms",
                    folder => RoomFolderIcon(game, folder), room => RoomNode(game, room, openRooms != null && openRooms.Contains(room.Number))),
                TranslationsRoot(game),
            };
        }

        public static string ID(Character item)
        {
            return nameof(Character) + item.ID;
        }

        public static string Label(Character item)
        {
            return item.ID + ": " + item.ScriptName;
        }

        // A dialog's ID has the name of the type its folders hold, DialogRef
        public static string ID(Dialog item)
        {
            return nameof(DialogRef) + item.ID;
        }

        public static string Label(Dialog item)
        {
            return item.ID + ": " + item.ScriptName;
        }

        public static string ID(GUI item)
        {
            return nameof(GUI) + item.ID;
        }

        public static string Label(GUI item)
        {
            return item.ID + ": " + item.Name;
        }

        public static string ID(InventoryItem item)
        {
            return nameof(InventoryItem) + item.ID;
        }

        public static string Label(InventoryItem item)
        {
            return item.ID + ": " + item.ScriptName;
        }

        public static string ID(View item)
        {
            return nameof(View) + item.ID;
        }

        public static string Label(View item)
        {
            return item.ID + ": " + item.ScriptName;
        }

        public static string ID(MouseCursor item)
        {
            return "Cur" + item.ID;
        }

        public static string Label(MouseCursor item)
        {
            return item.ID + ": " + item.Name;
        }

        public static string ID(FontFile item)
        {
            return "FntFile:" + item.FileName;
        }

        public static string Label(FontFile item)
        {
            return item.FileName;
        }

        // A font is listed twice: under "Fonts", and under its font file (underFontFile)
        public static string ID(Font item, bool underFontFile = false)
        {
            return (underFontFile ? "Fntref:" : "Fnt:") + item.ID;
        }

        public static string Label(Font item)
        {
            return item.ID + ": " + item.Name;
        }

        public static string ID(AudioClip item)
        {
            return nameof(AudioClip) + item.ScriptName;
        }

        public static string Label(AudioClip item)
        {
            return item.ID + ": " + item.ScriptName;
        }

        public static string AudioClipIcon(AudioClip item)
        {
            return AudioClipIcons[item.FileType];
        }

        public static string ID(AudioClipType item)
        {
            return nameof(AudioClipType) + item.TypeID;
        }

        public static string ID(ScriptAndHeader item)
        {
            return nameof(ScriptAndHeader) + item.Name;
        }

        public static string ID(Script item)
        {
            return nameof(ScriptAndHeader) + item.FileName;
        }

        /// <summary>
        /// The number of the room whose "Room script" node has this ID; null for another node. The node holds the room's
        /// script, which is null until the script is loaded.
        /// </summary>
        public static int? RoomOfScriptNode(string id)
        {
            int number;
            if (id != null && id.StartsWith(ROOM_SCRIPT_ID_PREFIX, StringComparison.Ordinal) &&
                int.TryParse(id.Substring(ROOM_SCRIPT_ID_PREFIX.Length), System.Globalization.NumberStyles.None,
                    System.Globalization.CultureInfo.InvariantCulture, out number))
            {
                return number;
            }
            return null;
        }

        public static string ID(IRoom item)
        {
            return ROOM_ID_PREFIX + item.Number;
        }

        public static string Label(IRoom item)
        {
            return item.Number + ": " + item.Description;
        }

        /// <summary>
        /// The icon of a room's node: of an open room (a pane shows it) or not, of a room that saves its state
        /// or not, and its debug-only variant when a release build leaves the room out (it is marked, or a
        /// folder that holds it is).
        /// </summary>
        public static string RoomIcon(Game game, IRoom room, bool open)
        {
            string icon = open ? (room.StateSaving ? ROOM_OPEN_SAVING_ICON : ROOM_OPEN_ICON)
                : (room.StateSaving ? ROOM_SAVING_ICON : ROOM_ICON);
            bool debugOnly = room.DebugOnly || game.RootRoomFolder.FindDebugOnlyFolderOf(room) != null;
            return debugOnly ? icon + DEBUG_ONLY_ICON_SUFFIX : icon;
        }

        /// <summary>
        /// The icon of a room's "Edit room" node.
        /// </summary>
        public static string RoomEditIcon(bool open)
        {
            return open ? ROOM_OPEN_ICON : ROOM_ICON;
        }

        /// <summary>
        /// The icon of a room folder: the debug-only folder's when a release build leaves it out.
        /// </summary>
        public static string RoomFolderIcon(Game game, UnloadedRoomFolder folder)
        {
            return game.RootRoomFolder.FindDebugOnlyFolderOf(folder) != null ? ROOM_FOLDER_DEBUG_ICON : FOLDER_ICON;
        }

        private static ProjectTreeNode Leaf(string id, string label, string iconKey, object item, string path = null)
        {
            return new ProjectTreeNode(id, label, iconKey, item, false, null, path);
        }

        // A list kept in folders: its root folder's node (Folders/<list>), with its folders and elements
        private static ProjectTreeNode FolderRoot<TItem, TFolder>(string id, string label, string iconKey, TFolder root, string list,
            Func<TFolder, string> folderIcon, Func<TItem, ProjectTreeNode> itemNode)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            var children = new List<ProjectTreeNode>();
            string path = EntityPaths.FOLDERS + "/" + list;
            AddFolderContents(children, root, path, new HashSet<string>(), folderIcon, itemNode, true);
            return new ProjectTreeNode(id, label, iconKey, root, false, children, path);
        }

        // The subfolders, then the items of a folder, as BaseComponentWithFolders.PopulateTreeForFolder adds them;
        // a folder's ID is the item type's name, "Fldr" and the folder's name, with an "A" added while another
        // folder of the walk has it; its path the folder's path and its name, none (null) for a folder that a sibling of its
        // name before it hides, and for those below it
        private static void AddFolderContents<TItem, TFolder>(List<ProjectTreeNode> nodes, TFolder folder, string path,
            HashSet<string> folderIDs, Func<TFolder, string> folderIcon, Func<TItem, ProjectTreeNode> itemNode,
            bool foldersOnTop)
            where TItem : IToXml
            where TFolder : BaseFolderCollection<TItem, TFolder>
        {
            foreach (TFolder subFolder in folder.SubFolders)
            {
                string id = typeof(TItem).Name + FOLDER_ID_SUFFIX + subFolder.Name;
                while (!folderIDs.Add(id))
                {
                    id += "A";
                }
                var children = new List<ProjectTreeNode>();
                bool hidden = folder.SubFolders.TakeWhile(f => f != subFolder).Any(f => f.Name == subFolder.Name);
                string subPath = path == null || hidden ? null : path + "/" + subFolder.Name;
                AddFolderContents(children, subFolder, subPath, folderIDs, folderIcon, itemNode, true);
                AddBranch(nodes, new ProjectTreeNode(id, subFolder.Name, folderIcon(subFolder), subFolder, false, children, subPath),
                    foldersOnTop);
            }
            foreach (TItem item in folder.Items)
            {
                nodes.Add(itemNode(item));
            }
        }

        // Where ProjectTree.AddTreeBranch puts a branch: a folder of the generic icon goes after the nodes of that
        // icon at the start of its parent's, so above a folder of another icon (a debug-only room folder) that
        // came before it; but for the audio's root (foldersOnTop false), and any other branch at the end
        private static void AddBranch(List<ProjectTreeNode> nodes, ProjectTreeNode branch, bool foldersOnTop)
        {
            int index = nodes.Count;
            if (foldersOnTop && branch.IconKey == FOLDER_ICON)
            {
                index = 0;
                while (index < nodes.Count && nodes[index].IconKey == FOLDER_ICON)
                {
                    ++index;
                }
            }
            nodes.Insert(index, branch);
        }

        private static ProjectTreeNode CursorsRoot(Game game)
        {
            var children = new List<ProjectTreeNode>();
            foreach (MouseCursor cursor in game.Cursors)
            {
                children.Add(Leaf(ID(cursor), Label(cursor), "CursorIcon", cursor, EntityPaths.ElementPath(game, "Cursors", cursor)));
            }
            return new ProjectTreeNode("Cursors", "Mouse cursors", "CursorsIcon", game.Cursors, false, children, "Cursors");
        }

        // FontsComponent.RePopulateTreeView: the font files, each with the fonts made from it, then the fonts
        private static ProjectTreeNode FontsRoot(Game game)
        {
            var files = new List<ProjectTreeNode>();
            foreach (FontFile file in game.FontFiles)
            {
                var fonts = new List<ProjectTreeNode>();
                foreach (Font font in game.Fonts)
                {
                    if (font.FontFileName != null && ProjectFonts.FindFontFileByName(game, font.FontFileName) == file)
                    {
                        fonts.Add(Leaf(ID(font, true), Label(font), FONT_ICON, font));
                    }
                }
                files.Add(new ProjectTreeNode(ID(file), Label(file), "FontFileIcon", file, false, fonts));
            }
            var allFonts = new List<ProjectTreeNode>();
            foreach (Font font in game.Fonts)
            {
                allFonts.Add(Leaf(ID(font), Label(font), FONT_ICON, font));
            }
            return new ProjectTreeNode("Fonts", "Fonts", "FontsIcon", null, false, new[]
            {
                new ProjectTreeNode("FontFilesFolderNode", "Font Files", FIXED_FOLDER_ICON, game.FontFiles, false, files),
                new ProjectTreeNode("FontsFolderNode", "Fonts", FIXED_FOLDER_ICON, game.Fonts, false, allFonts),
            });
        }

        // AudioComponent: "Speech" and the clip types first (AddExtraManualNodesToTree), then the folders, which
        // stay in their order at the root, then the clips
        private static ProjectTreeNode AudioRoot(Game game)
        {
            var types = new List<ProjectTreeNode>();
            foreach (AudioClipType type in game.AudioClipTypes)
            {
                types.Add(Leaf(ID(type), type.Name, "AGSAudioClipTypeIcon", type, EntityPaths.ElementPath(game, "AudioClipTypes", type)));
            }
            var children = new List<ProjectTreeNode>
            {
                Leaf(ProjectTreeCommands.SPEECH_NODE_ID, "Speech", "AGSAudioSpeechIcon", null),
                new ProjectTreeNode("AudioTypesFolderNode", "Types", FIXED_FOLDER_ICON, game.AudioClipTypes, false, types, "AudioClipTypes"),
            };
            string path = EntityPaths.FOLDERS + "/AudioClips";
            AddFolderContents<AudioClip, AudioClipFolder>(children, game.RootAudioClipFolder, path, new HashSet<string>(),
                f => FOLDER_ICON, clip => Leaf(ID(clip), Label(clip), AudioClipIcon(clip), clip, EntityPaths.ElementPath(game, "AudioClips", clip)),
                false);
            return new ProjectTreeNode("AGSAudioClips", "Audio", "AGSAudioClipsIcon", game.RootAudioClipFolder, false,
                children, path);
        }

        // ScriptsComponent.CreateTreeItemForItem: a module with its header and its script; the global script's
        // two have icons of their own
        private static ProjectTreeNode ScriptNode(Game game, ScriptAndHeader item)
        {
            bool global = item.Name == Path.GetFileNameWithoutExtension(Script.GLOBAL_HEADER_FILE_NAME);
            return new ProjectTreeNode(ID(item), item.Name, SCRIPT_ICON, item, false, new[]
            {
                Leaf(ID(item.Header), "Edit Header", global ? "MenuIconGlobalHeader" : SCRIPT_ICON, item.Header),
                Leaf(ID(item.Script), "Edit Script", global ? "MenuIconGlobalScript" : SCRIPT_ICON, item.Script),
            }, EntityPaths.ElementPath(game, "ScriptModules", item));
        }

        // RoomsComponent.CreateTreeItemForItem. The room script's node holds room.Script, which is null until the
        // room's script is loaded
        private static ProjectTreeNode RoomNode(Game game, IRoom room, bool open)
        {
            return new ProjectTreeNode(ID(room), Label(room), RoomIcon(game, room, open), room, false, new[]
            {
                Leaf(ROOM_EDIT_ID_PREFIX + room.Number, "Edit room", RoomEditIcon(open), room),
                Leaf(ROOM_SCRIPT_ID_PREFIX + room.Number, "Room script", SCRIPT_ICON, room.Script),
            }, EntityPaths.ElementPath(game, "Rooms", room));
        }

        // The WinForms editor lists the plugins it finds beside its program, by the name each gives and its file,
        // greyed out where the game does not use one. The core has what the game holds: the plugins the game
        // uses, named by their files (a plugin's own name is in its library, which the core does not load); the
        // IDs are the WinForms ones, of the file name in lower case
        private static ProjectTreeNode PluginsRoot(Game game)
        {
            var children = new List<ProjectTreeNode>();
            foreach (Plugin plugin in game.Plugins)
            {
                children.Add(Leaf("Plg" + plugin.FileName.ToLowerInvariant(), plugin.FileName, "PluginIcon", plugin));
            }
            return new ProjectTreeNode("Plugins", "Plugins", "PluginIcon", game.Plugins, false, children);
        }

        private static ProjectTreeNode TranslationsRoot(Game game)
        {
            var children = new List<ProjectTreeNode>();
            for (int index = 0; index < game.Translations.Count; ++index)
            {
                children.Add(Leaf("Trl" + index, game.Translations[index].Name, "TranslationIcon",
                    game.Translations[index], EntityPaths.ElementPath(game, "Translations", game.Translations[index])));
            }
            return new ProjectTreeNode("Translations", "Translations", "TranslationsIcon", game.Translations, false,
                children, "Translations");
        }
    }
}
