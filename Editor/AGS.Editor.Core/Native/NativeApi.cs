using System;
using System.Runtime.InteropServices;
using System.Text;
using AGS.Types;

namespace AGS.Editor
{
    // The structs of Editor/Native/ags_editor_native.h, field by field in its order and types: the C name in
    // PascalCase (agsn_image_info is AgsnImageInfo, bbox_width BboxWidth), int32_t an int, uint8_t a byte, a pointer
    // an IntPtr. NativeApiTests reads the header and compares them.

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnRgba
    {
        public byte R, G, B, A;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnImageInfo
    {
        public int Width;
        public int Height;
        public int Format;
        public int SourceFormat;
        public int SourceBits;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnSpriteInfo
    {
        public int Exists;
        public int Width;
        public int Height;
        public int BytesPerPixel;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnSpriteImport
    {
        public int GameColorDepth;
        public int TargetColorDepth;
        public int Transparency;
        public int TransparentIndex;
        public int RemapToGamePalette;
        public int RemapToRoomPalette;
        public int ImportAlpha;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnFontInfo
    {
        public int PointSize;
        public int SizeMultiplier;
        public int VerticalOffset;
        public int LineSpacing;
        public int CharacterSpacing;
        public int HeightDefinedBy;
        public int OutlineStyle;
        public int OutlineFont;
        public int AutoOutlineStyle;
        public int AutoOutlineThickness;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal unsafe struct AgsnFontMetrics
    {
        public int RealHeight;
        public int LineSpacing;
        public int TopmostChar;
        public int BboxX, BboxY, BboxWidth, BboxHeight;
        public int IsBitmapFont;
        public fixed byte Name[128];
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnFontTable
    {
        public int DrawX, DrawY;
        public int CellWidth, CellHeight;
        public int CellSpaceX, CellSpaceY;
        public int Columns, Rows;
        public int FirstCell;
        public int OnlyValidChars;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnFontText
    {
        public int Width, Height;
        public int TextX, TextY;
        public int MaxWidth;
        public int RightToLeft;
        public int Outline;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnGui
    {
        public int IsTextWindow;
        public int X, Y, Width, Height;
        public int Clickable, Visible, PopupY, PopupStyle, ZOrder;
        public int Opacity;
        public int FgColor;
        public int Padding;
        public int BgColor, BgImage;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnGuiControl
    {
        public int Type;
        public int Id, ZOrder, X, Y, Width, Height;
        public int SolidBackground, ShowBorder, BackColor, BorderColor, BorderWidth, PaddingX, PaddingY;
        public int Font, TextColor, TextOutlineColor, TextAlignment;
        public int WrapText, ClipImage;
        public int Image, MouseoverImage, PushedImage, BorderShadeColor;
        public int MouseoverBackColor, PushedBackColor, MouseoverBorderColor, PushedBorderColor;
        public int MouseoverTextColor, PushedTextColor, ColorStyle;
        public int SelectedTextColor, SelectedBgColor, ShowArrows, Translated;
        public int MinValue, MaxValue, Value, HandleImage, HandleOffset, HandleColor, BgImage;
        public int ItemWidth, ItemHeight, CharacterId;
        public IntPtr Text;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct AgsnGuiSprite
    {
        public int Number;
        public IntPtr Image;
    }

    /// <summary>
    /// The functions of ags_editor_native (Editor/Native/ags_editor_native.h), the C library over the engine's
    /// Common code that the editors call: images, sprite files, the import's conversion, fonts and the GUI preview.
    /// Strings go both ways as UTF-8. A failed call leaves its reason in agsn_last_error, which belongs to the calling
    /// thread until its next call: Error reads it at once, in the same wrapper call. The library is found by its name
    /// beside the program (ags_editor_native.dll, libags_editor_native.so or .dylib).
    /// </summary>
    internal static class NativeApi
    {
        public const string Library = "ags_editor_native";
        // AGSN_API_VERSION of the header that these declarations follow
        public const int ApiVersion = 1;

        public const int AGSN_OK = 0;
        public const int AGSN_E_INVALID_ARG = -1;
        public const int AGSN_E_IO = -2;
        public const int AGSN_E_FORMAT = -3;
        public const int AGSN_E_BUFFER_TOO_SMALL = -4;
        public const int AGSN_E_UNSUPPORTED = -5;
        public const int AGSN_E_INTERNAL = -6;

        public const int AGSN_GUI_BUTTON = 0;
        public const int AGSN_GUI_LABEL = 1;
        public const int AGSN_GUI_TEXTBOX = 2;
        public const int AGSN_GUI_LISTBOX = 3;
        public const int AGSN_GUI_SLIDER = 4;
        public const int AGSN_GUI_INVWINDOW = 5;
        public const int AGSN_GUI_TEXTWINDOWEDGE = 6;

        private const CallingConvention Cdecl = CallingConvention.Cdecl;
        private const UnmanagedType Utf8 = UnmanagedType.LPUTF8Str;

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_api_version();
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern IntPtr agsn_ags_version();
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern IntPtr agsn_last_error();
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_test_throw(int kind);

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_image_load([MarshalAs(Utf8)] string path);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_image_create(int width, int height, int format, byte[] pixels,
            UIntPtr stride, AgsnRgba[] palette, int paletteCount);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern void agsn_image_free(IntPtr image);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_image_get_info(NativeImageHandle image, out AgsnImageInfo info);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_image_copy_pixels(NativeImageHandle image, byte[] dst, UIntPtr dstSize,
            UIntPtr dstStride);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_image_copy_palette(NativeImageHandle image, [Out] AgsnRgba[] palette256);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_image_copy_argb(NativeImageHandle image, AgsnRgba[] palette256, byte[] dst,
            UIntPtr dstSize, UIntPtr dstStride);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_image_save([MarshalAs(Utf8)] string path, int width, int height, int format,
            byte[] pixels, UIntPtr srcStride, AgsnRgba[] palette256, int skipAlpha);

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeSpriteFileHandle agsn_spritefile_open([MarshalAs(Utf8)] string spritePath,
            [MarshalAs(Utf8)] string indexPath);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern void agsn_spritefile_close(IntPtr file);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritefile_get_topmost(NativeSpriteFileHandle file);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritefile_get_count(NativeSpriteFileHandle file);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritefile_get_store_flags(NativeSpriteFileHandle file);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritefile_get_compression(NativeSpriteFileHandle file);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritefile_get_info(NativeSpriteFileHandle file, int index, out AgsnSpriteInfo info);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_spritefile_load(NativeSpriteFileHandle file, int index);

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeSpriteWriterHandle agsn_spritewriter_create([MarshalAs(Utf8)] string path,
            int storeFlags, int compression);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritewriter_write_image(NativeSpriteWriterHandle writer, int width, int height,
            int format, byte[] pixels, UIntPtr stride);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritewriter_write_empty(NativeSpriteWriterHandle writer);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritewriter_copy_from(NativeSpriteWriterHandle writer,
            NativeSpriteFileHandle source, int index);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_spritewriter_finish(NativeSpriteWriterHandle writer,
            [MarshalAs(Utf8)] string indexPath);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern void agsn_spritewriter_free(IntPtr writer);

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_sprite_convert(NativeImageHandle source, ref AgsnSpriteImport options,
            AgsnRgba[] gamePalette, byte[] paletteUses, AgsnRgba[] roomPalette);

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_game_setup([MarshalAs(Utf8)] string projectDir, int colorDepth,
            int antialiasFonts, int clipGuiControls, AgsnRgba[] palette256);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_font_set(int number, [MarshalAs(Utf8)] string fileName, ref AgsnFontInfo info,
            int forceReload);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_font_unload(int number);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_font_get_metrics(int number, out AgsnFontMetrics metrics);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_font_get_char_codes(int number, [Out] int[] codes, int capacity, out int count);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern int agsn_font_find_ttf_size([MarshalAs(Utf8)] string fileName, int pixelHeight,
            out int pointSize);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_font_draw_table(int number, ref AgsnFontTable table);
        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_font_draw_text(int number, [MarshalAs(Utf8)] string text,
            ref AgsnFontText layout);

        [DllImport(Library, CallingConvention = Cdecl)]
        public static extern NativeImageHandle agsn_gui_draw(ref AgsnGui gui, AgsnGuiControl[] controls,
            int controlCount, AgsnGuiSprite[] sprites, int spriteCount, int highlightControl, int controlOpacity);

        /// <summary>
        /// The text of a zero-ended UTF-8 string that the library owns; "" for NULL.
        /// </summary>
        public static string FromUtf8(IntPtr text)
        {
            if (text == IntPtr.Zero)
            {
                return string.Empty;
            }
            int length = 0;
            while (Marshal.ReadByte(text, length) != 0)
            {
                ++length;
            }
            var bytes = new byte[length];
            Marshal.Copy(text, bytes, 0, length);
            return Encoding.UTF8.GetString(bytes);
        }

        /// <summary>
        /// A copy of the text as a zero-ended UTF-8 string in unmanaged memory, for a struct's field; the caller frees
        /// it with Marshal.FreeHGlobal. IntPtr.Zero for null.
        /// </summary>
        public static IntPtr ToUtf8(string text)
        {
            if (text == null)
            {
                return IntPtr.Zero;
            }
            byte[] bytes = Encoding.UTF8.GetBytes(text);
            IntPtr memory = Marshal.AllocHGlobal(bytes.Length + 1);
            Marshal.Copy(bytes, 0, memory, bytes.Length);
            Marshal.WriteByte(memory, bytes.Length, 0);
            return memory;
        }

        /// <summary>
        /// The exception of a failed call, with the library's text: called at once after the call, on its thread.
        /// </summary>
        public static AGSEditorException Error()
        {
            string text = FromUtf8(agsn_last_error());
            return new AGSEditorException(text.Length > 0 ? text : "ags_editor_native failed without a reason.");
        }

        /// <summary>
        /// Throws the library's error unless the result is AGSN_OK.
        /// </summary>
        public static void Check(int result)
        {
            if (result != AGSN_OK)
            {
                throw Error();
            }
        }

        /// <summary>
        /// The handle a call gave; throws the library's error for a handle that is NULL.
        /// </summary>
        public static T Check<T>(T handle) where T : SafeHandle
        {
            if (handle.IsInvalid)
            {
                AGSEditorException error = Error();
                handle.Dispose();
                throw error;
            }
            return handle;
        }

        public static UIntPtr Size(long size)
        {
            return new UIntPtr((ulong)size);
        }
    }

    /// <summary>
    /// An image of the library (agsn_image), freed by agsn_image_free.
    /// </summary>
    internal sealed class NativeImageHandle : SafeHandle
    {
        public NativeImageHandle() : base(IntPtr.Zero, true)
        {
        }

        public override bool IsInvalid
        {
            get { return handle == IntPtr.Zero; }
        }

        protected override bool ReleaseHandle()
        {
            NativeApi.agsn_image_free(handle);
            return true;
        }
    }

    /// <summary>
    /// An open sprite file of the library (agsn_sprite_file), closed by agsn_spritefile_close.
    /// </summary>
    internal sealed class NativeSpriteFileHandle : SafeHandle
    {
        public NativeSpriteFileHandle() : base(IntPtr.Zero, true)
        {
        }

        public override bool IsInvalid
        {
            get { return handle == IntPtr.Zero; }
        }

        protected override bool ReleaseHandle()
        {
            NativeApi.agsn_spritefile_close(handle);
            return true;
        }
    }

    /// <summary>
    /// A sprite file writer of the library (agsn_sprite_writer), freed by agsn_spritewriter_free.
    /// </summary>
    internal sealed class NativeSpriteWriterHandle : SafeHandle
    {
        public NativeSpriteWriterHandle() : base(IntPtr.Zero, true)
        {
        }

        public override bool IsInvalid
        {
            get { return handle == IntPtr.Zero; }
        }

        protected override bool ReleaseHandle()
        {
            NativeApi.agsn_spritewriter_free(handle);
            return true;
        }
    }
}
