using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using AGS.Types;
using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Point = System.Drawing.Point;

namespace AGS.Editor.ViewModels
{
    /// <summary>
    /// A room document's backgrounds: the chooser of the one shown ("Main background", "Background 1"...), and Import,
    /// which replaces the shown one, Add (below Room.MAX_BACKGROUNDS), Delete (above 0) and Export, each a command of the
    /// core (BackgroundCommand) but Export. A picture is read by Avalonia for a true color game (any format it decodes),
    /// by the core as a palette PNG for an 8-bit game, remapped to the background slots (the pane's default). A main
    /// background of another size asks first what to do with the masks, and says that the other backgrounds go.
    /// </summary>
    public sealed partial class RoomDocumentViewModel
    {
        public const string MAIN_BACKGROUND = "Main background";
        public const string RESET_MASKS = "Reset the masks";
        public const string KEEP_MASKS = "Keep the masks";
        public const string SCALE_MASKS = "Scale the masks";
        public const string CANCEL = "Cancel";

        private static readonly string[] PictureFiles = { "*.png", "*.bmp", "*.jpg", "*.jpeg", "*.gif" };

        /// <summary>
        /// The chooser's entries, one a background: "Main background", then "Background 1"...
        /// </summary>
        public IReadOnlyList<string> BackgroundNames
        {
            get
            {
                return Enumerable.Range(0, Math.Max(1, Room.BackgroundCount))
                    .Select(i => i == 0 ? MAIN_BACKGROUND : "Background " + i).ToList();
            }
        }

        public bool CanAddBackground
        {
            get { return Room.BackgroundCount < Room.MAX_BACKGROUNDS; }
        }

        public bool CanDeleteBackground
        {
            get { return _backgroundNumber > 0; }
        }

        // After a command: the chooser, the shown number within the count, the images missing
        private void BackgroundsChanged()
        {
            if (_backgroundNumber >= Math.Max(1, Room.BackgroundCount))
            {
                _backgroundNumber = Math.Max(0, Room.BackgroundCount - 1);
            }
            OnPropertyChanged(nameof(BackgroundNames));
            OnPropertyChanged(nameof(BackgroundNumber));
            OnPropertyChanged(nameof(CanAddBackground));
            OnPropertyChanged(nameof(CanDeleteBackground));
            OnPropertyChanged(nameof(MissingText));
            OnPropertyChanged(nameof(HasMissingFiles));
        }

        /// <summary>
        /// Import...: a picture file in place of the shown background.
        /// </summary>
        public Task<bool> ImportBackground()
        {
            return SetBackgroundFromFile(_backgroundNumber);
        }

        /// <summary>
        /// Add...: a picture file as the next background, shown once added.
        /// </summary>
        public async Task AddBackground()
        {
            int number = Room.BackgroundCount;
            if (CanAddBackground && await SetBackgroundFromFile(number))
            {
                BackgroundNumber = number;
            }
        }

        /// <summary>
        /// Delete: the shown background, above 0; the later ones move down.
        /// </summary>
        public void DeleteBackground()
        {
            int number = _backgroundNumber;
            if (number > 0)
            {
                Run(() => BackgroundCommand.Delete(Game, Room, number));
            }
        }

        /// <summary>
        /// Export...: the shown background's picture written to a file (RoomImages.ExportBackground: the bytes a command
        /// gave it, else its file's).
        /// </summary>
        public async Task ExportBackground()
        {
            IUserDialogs dialogs = DialogsOf?.Invoke();
            if (dialogs == null)
            {
                return;
            }
            string file = await dialogs.SaveFile("Save background as...", "PNG images", new[] { "*.png" }, "background" + _backgroundNumber + ".png");
            if (file == null)
            {
                return;
            }
            try
            {
                Images.ExportBackground(_backgroundNumber, file);
                StatusText = "Exported to " + file + ".";
            }
            catch (Exception ex) when (ex is AGSEditorException || ex is IOException || ex is UnauthorizedAccessException)
            {
                StatusText = ex.Message;
            }
        }

        // A picture file chosen by the user as the background of the number; returns whether it was set
        private async Task<bool> SetBackgroundFromFile(int number)
        {
            IUserDialogs dialogs = DialogsOf?.Invoke();
            if (dialogs == null)
            {
                return false;
            }
            IReadOnlyList<string> files = await dialogs.OpenFiles("Select background to import...", "Pictures", PictureFiles);
            return files.Count > 0 && await SetBackgroundFromFile(number, files[0]);
        }

        /// <summary>
        /// The picture of the file as the background of the number (an add when it is the count): decoded, the masks'
        /// question asked for a main background of another size, then one command. A refusal is the status line.
        /// Returns whether it was set.
        /// </summary>
        public async Task<bool> SetBackgroundFromFile(int number, string file)
        {
            bool eightBit = Game.Settings.ColorDepth == GameColorDepth.Palette;
            PaletteImage palette = null;
            byte[] rgba = null;
            int width, height;
            try
            {
                byte[] bytes = File.ReadAllBytes(file);
                if (PaletteImage.IsPaletteImage(bytes))
                {
                    palette = PaletteImage.Read(new MemoryStream(bytes));
                    width = palette.Width;
                    height = palette.Height;
                }
                else if (eightBit)
                {
                    StatusText = file + " is no 8-bit picture: an 8-bit game's background is a palette PNG; save the picture as an 8-bit PNG.";
                    return false;
                }
                else
                {
                    rgba = DecodeRgba(bytes, out width, out height);
                }
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is System.IO.InvalidDataException ||
                ex is ArgumentException || ex is NotSupportedException || ex is InvalidOperationException)
            {
                StatusText = "The picture " + file + " cannot be read: " + ex.Message;
                return false;
            }

            MaskAdjustment masks = MaskAdjustment.Reset;
            if (number == 0 && (width != Room.Width || height != Room.Height))
            {
                IUserDialogs dialogs = DialogsOf?.Invoke();
                string answer = dialogs == null ? null : await dialogs.Ask(OtherSizeQuestion(width, height),
                    new[] { RESET_MASKS, KEEP_MASKS, SCALE_MASKS, CANCEL });
                switch (answer)
                {
                    case RESET_MASKS:
                        masks = MaskAdjustment.Reset;
                        break;
                    case KEEP_MASKS:
                        masks = MaskAdjustment.KeepWithOffset;
                        break;
                    case SCALE_MASKS:
                        masks = MaskAdjustment.Scale;
                        break;
                    default:
                        return false;
                }
            }
            string message = null;
            bool set = Run(() => palette != null
                ? BackgroundCommand.SetPalette(Game, Room, number, palette, false, masks, Point.Empty, out message)
                : BackgroundCommand.SetTrueColor(Game, Room, number, width, height, rgba, masks, Point.Empty));
            if (set && message != null)
            {
                StatusText = message;
            }
            return set;
        }

        // The question about a main background of another size
        private string OtherSizeQuestion(int width, int height)
        {
            return "This picture is " + width + " x " + height + ", and the room is " + Room.Width + " x " + Room.Height +
                ": the room takes the picture's size" + (Room.BackgroundCount > 1 ? ", and its other backgrounds are deleted" : "") +
                ". What becomes of the room's masks: reset them (empty), keep them as they are from the top left, or scale them?";
        }

        // A picture file decoded by Avalonia as red, green, blue and alpha, four bytes a pixel, not premultiplied
        private static byte[] DecodeRgba(byte[] file, out int width, out int height)
        {
            using (var bitmap = new Bitmap(new MemoryStream(file)))
            {
                width = bitmap.PixelSize.Width;
                height = bitmap.PixelSize.Height;
                byte[] pixels = new byte[width * height * 4];
                GCHandle pinned = GCHandle.Alloc(pixels, GCHandleType.Pinned);
                try
                {
                    bitmap.CopyPixels(new PixelRect(0, 0, width, height), pinned.AddrOfPinnedObject(), pixels.Length, width * 4);
                }
                finally
                {
                    pinned.Free();
                }
                bool rgbaOrder = bitmap.Format == PixelFormat.Rgba8888;
                bool premultiplied = bitmap.AlphaFormat != AlphaFormat.Unpremul;
                for (int i = 0; i < pixels.Length; i += 4)
                {
                    if (!rgbaOrder)
                    {
                        byte blue = pixels[i];
                        pixels[i] = pixels[i + 2];
                        pixels[i + 2] = blue;
                    }
                    int alpha = pixels[i + 3];
                    if (premultiplied && alpha > 0 && alpha < 255)
                    {
                        for (int c = 0; c < 3; ++c)
                        {
                            pixels[i + c] = (byte)Math.Min(255, pixels[i + c] * 255 / alpha);
                        }
                    }
                }
                return pixels;
            }
        }
    }
}
