using System;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A slot of a sprite file: whether it holds a sprite, its size and its bytes per pixel (1, an index of the game's
    /// palette; 2, R5G6B5; 4, A8R8G8B8).
    /// </summary>
    public struct NativeSpriteInfo
    {
        public bool Exists;
        public int Width;
        public int Height;
        public int BytesPerPixel;
    }

    /// <summary>
    /// A sprite file (acsprset.spr, with its sprindex.dat or without) that ags_editor_native holds open. On Windows no
    /// other program can write into the file until it is disposed; one that another program has open for writing is
    /// opened without that hold. A failed call throws an AGSEditorException with the library's text.
    /// </summary>
    public sealed class NativeSpriteFile : IDisposable
    {
        private readonly NativeSpriteFileHandle _handle;

        private NativeSpriteFile(NativeSpriteFileHandle handle)
        {
            _handle = handle;
        }

        internal NativeSpriteFileHandle Handle
        {
            get { return _handle; }
        }

        /// <summary>
        /// Opens the sprite file; the index file, which may be null, saves reading every slot's header.
        /// </summary>
        public static NativeSpriteFile Open(string spritePath, string indexPath = null)
        {
            return new NativeSpriteFile(NativeApi.Check(NativeApi.agsn_spritefile_open(spritePath, indexPath)));
        }

        /// <summary>
        /// The highest slot number, -1 when the file has no slot.
        /// </summary>
        public int Topmost
        {
            get
            {
                int topmost = NativeApi.agsn_spritefile_get_topmost(_handle);
                if (topmost < 0 && NativeApi.FromUtf8(NativeApi.agsn_last_error()).Length > 0)
                {
                    throw NativeApi.Error();
                }
                return topmost;
            }
        }

        /// <summary>
        /// The number of slots that hold a sprite.
        /// </summary>
        public int Count
        {
            get { return Checked(NativeApi.agsn_spritefile_get_count(_handle)); }
        }

        /// <summary>
        /// The file's storage flags (SpriteStorage of Common/gfx/sprite_file.h).
        /// </summary>
        public int StoreFlags
        {
            get { return Checked(NativeApi.agsn_spritefile_get_store_flags(_handle)); }
        }

        public SpriteCompression Compression
        {
            get { return (SpriteCompression)Checked(NativeApi.agsn_spritefile_get_compression(_handle)); }
        }

        /// <summary>
        /// A slot's size, from the index or the slot's header, without decoding the sprite; a slot past the topmost is
        /// empty.
        /// </summary>
        public NativeSpriteInfo GetInfo(int index)
        {
            AgsnSpriteInfo info;
            NativeApi.Check(NativeApi.agsn_spritefile_get_info(_handle, index, out info));
            return new NativeSpriteInfo
            {
                Exists = info.Exists != 0, Width = info.Width, Height = info.Height, BytesPerPixel = info.BytesPerPixel,
            };
        }

        /// <summary>
        /// Loads a slot as an image of its own format (an 8-bit sprite has no palette of its own: it indexes the
        /// game's); null for an empty slot or one past the topmost.
        /// </summary>
        public NativeImage Load(int index)
        {
            NativeImageHandle image = NativeApi.agsn_spritefile_load(_handle, index);
            if (image.IsInvalid)
            {
                AGSEditorException error = NativeApi.FromUtf8(NativeApi.agsn_last_error()).Length > 0
                    ? NativeApi.Error() : null;
                image.Dispose();
                if (error != null)
                {
                    throw error;
                }
                return null;
            }
            return new NativeImage(image);
        }

        public void Dispose()
        {
            _handle.Dispose();
        }

        private static int Checked(int result)
        {
            if (result < 0)
            {
                throw NativeApi.Error();
            }
            return result;
        }
    }

    /// <summary>
    /// A sprite file that ags_editor_native writes, slot after slot from 0, and ends with Finish. A writer disposed
    /// before Finish leaves its file incomplete. A failed call throws an AGSEditorException with the library's text.
    /// </summary>
    public sealed class NativeSpriteWriter : IDisposable
    {
        private readonly NativeSpriteWriterHandle _handle;

        private NativeSpriteWriter(NativeSpriteWriterHandle handle)
        {
            _handle = handle;
        }

        /// <summary>
        /// Creates (or replaces) the sprite file. storeFlags: SpriteStorage of Common/gfx/sprite_file.h (0 or 1).
        /// </summary>
        public static NativeSpriteWriter Create(string path, int storeFlags, SpriteCompression compression)
        {
            return new NativeSpriteWriter(NativeApi.Check(
                NativeApi.agsn_spritewriter_create(path, storeFlags, (int)compression)));
        }

        /// <summary>
        /// Writes the next slot from an image of the library: Indexed8, R5G6B5 or A8R8G8B8.
        /// </summary>
        public void WriteImage(NativeImage image)
        {
            WriteImage(image.Width, image.Height, image.Format, image.CopyPixels(), image.RowBytes);
        }

        /// <summary>
        /// Writes the next slot from pixel rows stride bytes apart: Indexed8, R5G6B5 or A8R8G8B8.
        /// </summary>
        public void WriteImage(int width, int height, NativePixelFormat format, byte[] pixels, int stride)
        {
            NativeImage.CheckRows(width, height, format, pixels, stride);
            NativeApi.Check(NativeApi.agsn_spritewriter_write_image(_handle, width, height, (int)format, pixels,
                NativeApi.Size(stride)));
        }

        public void WriteEmpty()
        {
            NativeApi.Check(NativeApi.agsn_spritewriter_write_empty(_handle));
        }

        /// <summary>
        /// Writes the next slot as a copy of a slot of an open file, without decoding it; an empty slot, or one past
        /// the source's topmost, is written empty.
        /// </summary>
        public void CopyFrom(NativeSpriteFile source, int index)
        {
            NativeApi.Check(NativeApi.agsn_spritewriter_copy_from(_handle, source.Handle, index));
        }

        /// <summary>
        /// Ends the file and closes it, and writes the index file too when its path is not null.
        /// </summary>
        public void Finish(string indexPath = null)
        {
            NativeApi.Check(NativeApi.agsn_spritewriter_finish(_handle, indexPath));
        }

        public void Dispose()
        {
            _handle.Dispose();
        }
    }
}
