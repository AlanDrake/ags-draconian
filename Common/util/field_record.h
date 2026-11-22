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
// Field records: the stored form of a struct that has a field table (util/field_table.h), the part that knows no
// struct. A block of a save describes its record types once (RecordSchema: each type's name and the names and shapes of
// its saved fields), then holds the values. A reader matches the saved names against its own rows (ReadRecord in
// field_table.h), so a field that the save lacks keeps the object's value and a saved field that the reader lacks is
// read past by its saved shape.
//
// The encoding:
// - a count or a length: an unsigned LEB128 number (seven bits a byte, the lowest first, the top bit set on every byte
//   but the last);
// - Int: the value as int64_t, zigzag-encoded (0, -1, 1, -2... as 0, 1, 2, 3...), then as a count;
// - Float, Double: 4 and 8 bytes, IEEE 754, little-endian;
// - String, Bytes: the length, then the bytes;
// - List: the count, then the items; Map: the count, then each key and its value, in ascending order of the keys;
// - Record: its saved fields, in the order of its RecordType, without names or lengths;
// - a shape: its kind as one byte, then for a Record its type's name, for a List the items' shape, for a Map the keys'
//   and the values' shapes;
// - a schema: the count of types, then each type's name, the count of its fields, and each field's name and shape.
//
// The values go to and come from memory, not a stream: a block of a save is written into a buffer that goes to the file
// in one write, and read whole into a buffer that the reader parses (RecordOutput, RecordInput).
//
//=============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "util/string.h"

namespace AGS
{
namespace Common
{

// The stored forms of a value
enum class FieldKind : uint8_t
{
    None,   // not a value a save can hold (a point in time, a pointer)
    Int,    // any integer, bool or enum: a signed number of variable length
    Float,  // 32 bits
    Double, // 64 bits
    String,
    Bytes, // a length and raw bytes
    List,  // a count and the items, each of the shape Parts[0]
    Map,   // a count and the pairs in ascending order of their keys; keys of Parts[0], values of Parts[1]
    Record // a struct with a field table: its saved fields, in the order of its RecordType
};

// What a save says of one stored value
struct ValueShape
{
    FieldKind Kind = FieldKind::None;
    String Type;                   // Record: the name of its type
    std::vector<ValueShape> Parts; // List: the items' shape; Map: the keys' and the values'

    // A value without parts: None, Int, Float, Double, String, Bytes
    static ValueShape Of(FieldKind kind);
    static ValueShape RecordOf(const String &type);
    static ValueShape ListOf(ValueShape item);
    static ValueShape MapOf(ValueShape key, ValueShape value);
};

// Tells whether a value saved in one shape can be read into a value of another: Int fits Int, Float and Double fit each
// other, String fits String, Bytes fits Bytes, a List or a Map fits one whose parts fit, a Record fits a Record of the
// same type name. Nothing else fits.
bool ShapesFit(const ValueShape &saved, const ValueShape &current);

// A record type as a save describes it: the names and shapes of its saved fields, in the stored order
struct RecordType
{
    struct Field
    {
        String Name;
        ValueShape Shape;
    };
    String Name;
    std::vector<Field> Fields;
};

// The record types of one block of a save, described once before the values (RecordOutput::WriteSchema,
// RecordInput::ReadSchema)
class RecordSchema
{
public:
    // The type of that name, null if the schema has none
    const RecordType *Find(const String &name) const;
    // Adds an empty type of that name, which the caller fills (AddRecordType). A type keeps its address as more are
    // added.
    RecordType &Add(const String &name);
    // The types in the order they were added
    size_t GetCount() const { return _types.size(); }
    const RecordType &GetType(size_t index) const { return *_types[index]; }
    // Removes every type
    void Clear() { _types.clear(); }

    // A line per type and an indented line per field ("    Loops: List<ViewLoopDef>"), for a snapshot file and for
    // messages
    String Print() const;

private:
    std::vector<std::unique_ptr<RecordType>> _types;
};

// The first saved field whose shape has no stored form (FieldKind::None) anywhere in it, as "Type.Field"; empty if every
// field has one. A saved row of such a type (a point in time) is a programming error: WriteRecord cannot write it.
String FirstUnstorableField(const RecordSchema &schema);

// Writes a schema and the values of records at the end of a buffer
class RecordOutput
{
public:
    // Appends to bytes, which must outlive it
    explicit RecordOutput(std::vector<uint8_t> &bytes) : _out(&bytes) {}

    void WriteSchema(const RecordSchema &schema);
    void WriteInt(int64_t value);
    void WriteCount(uint64_t count);
    void WriteFloat(float value);
    void WriteDouble(double value);
    void WriteString(const String &value);
    void WriteBytes(const void *data, size_t size);
    // Bytes as they are, without a length: what a layout holds outside records (a bitmap as WriteBitmap writes it)
    void WriteRaw(const void *data, size_t size);

private:
    std::vector<uint8_t> *_out;
};

// Reads a schema and the values of records from a buffer, by the schema read from it before them (ReadSchema). Data that
// end early or hold something else are an error, never a crash: Fail keeps the first one with the path of the value
// being read, and after it every read returns zero or empty and reads nothing more. Every count is checked against what
// the buffer has left before anything is allocated for it.
class RecordInput
{
public:
    // A list of records whose saved length differs from the object's: the elements both have were read, the object
    // kept its length
    struct LengthNote
    {
        String Path; // "Loops[1].Frames"
        uint64_t SavedCount = 0;
        size_t ObjectCount = 0;
    };

    // Reads the size bytes at data, which must stay as they are while it reads; its schema is empty until ReadSchema
    RecordInput(const uint8_t *data, size_t size);
    explicit RecordInput(const std::vector<uint8_t> &data) : RecordInput(data.data(), data.size()) {}
    // a temporary vector would be gone before the reads
    explicit RecordInput(std::vector<uint8_t> &&) = delete;
    ~RecordInput();
    RecordInput(const RecordInput &) = delete;
    RecordInput &operator=(const RecordInput &) = delete;

    // Reads a schema that RecordOutput::WriteSchema wrote, in place of the one read before (whose types are gone then).
    // False, and an error, if the data end or hold something else (two types of one name, a Record of a type it does not
    // describe, an unknown kind): the schema is then empty.
    bool ReadSchema();
    const RecordSchema &GetSchema() const { return _schema; }
    // The type of that name in the schema; an error, and null, if the schema has none
    const RecordType *FindType(const String &name);

    // The count of bytes read, and of those left
    size_t GetPosition() const { return static_cast<size_t>(_pos - _begin); }
    size_t Remaining() const { return static_cast<size_t>(_end - _pos); }

    int64_t ReadInt();
    // A length of bytes, or a count of items that take a byte each at least: an error if it is more than the data have
    // left
    uint64_t ReadCount();
    // The count of the items of a List or of the pairs of a Map saved in that shape: an error if that many cannot be in
    // what the data have left
    uint64_t ReadItemCount(const ValueShape &saved);
    // The same, for a list of a fixed length (a point, a rectangle): an error if the saved count is another
    bool ReadItemCount(const ValueShape &saved, uint64_t expected);
    float ReadFloat();
    double ReadDouble();
    String ReadString();
    void ReadBytes(std::vector<uint8_t> &bytes);
    // The next size bytes as they are (what RecordOutput::WriteRaw wrote), read past; null, and an error, if fewer are
    // left. The pointer is into the reader's data.
    const uint8_t *ReadRaw(size_t size);
    // Reads past a value of the saved shape, whatever the reader knows of it (a record by its type in the schema)
    void Skip(const ValueShape &saved);
    // Reads past count items of a List saved in that shape
    void SkipItems(uint64_t count, const ValueShape &saved);

    // Keeps the first error, with the path of the value being read before it ("Loops[2].Frames[0].Delay: ...")
    void Fail(const String &text);
    bool Ok() const { return !_failed; }
    const String &Error() const { return _error; }

    // The path of the value being read, for messages: the record and list readers enter a field or an item before
    // reading it and leave it after. A field's name is kept by its address: it is the schema's.
    void EnterField(const char *name) { _path.push_back({name, 0}); }
    void EnterItem(size_t index) { _path.push_back({nullptr, index}); }
    void Leave() { _path.pop_back(); }
    String Path() const;

    // Notes that the list being read was saved with another length than the object's
    void NoteLength(uint64_t saved_count, size_t object_count);
    const std::vector<LengthNote> &LengthNotes() const { return _lengthNotes; }

    // The rows of a table that read the fields of a saved type (ReadRecord): for each saved field, the index of its row,
    // or -1 for a field that is skipped. Kept per saved type and table, so that it is matched once per reader, not per
    // object; rows is the table's address.
    const std::vector<int> *FindRowMatch(const RecordType &saved, const void *rows);
    const std::vector<int> &KeepRowMatch(const RecordType &saved, const void *rows, std::vector<int> &&match);

private:
    struct PathStep
    {
        const char *Name; // null for an item of a list
        size_t Index;
    };
    struct RowMatch
    {
        const RecordType *Saved;
        const void *Rows;
        std::vector<int> Match;
    };

    bool ReadShape(ValueShape &shape, int depth);
    uint64_t ReadNumber();
    uint64_t ReadCountOf(size_t min_item_size);
    size_t MinSize(const ValueShape &shape);
    size_t RecordMinSize(const RecordType &type);
    void SkipValue(const ValueShape &shape, int depth);
    void SkipCount(uint64_t count, const ValueShape &item, int depth);

    const uint8_t *_begin;
    const uint8_t *_pos;
    const uint8_t *_end;
    RecordSchema _schema;
    bool _failed = false;
    String _error;
    std::vector<PathStep> _path;
    std::vector<LengthNote> _lengthNotes;
    std::vector<std::unique_ptr<RowMatch>> _rowMatches;
    size_t _lastRowMatch = 0;
    std::vector<std::pair<const RecordType *, size_t>> _recordSizes; // RecordMinSize, per type
};

// For each field of a saved type, the index of the field of the reader's own type (AddRecordType) that has its name and
// a shape that fits (ShapesFit), or -1
std::vector<int> MatchRecordFields(const RecordType &saved, const RecordType &current);

} // namespace Common
} // namespace AGS
