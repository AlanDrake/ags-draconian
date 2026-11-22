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
#include "util/field_record.h"

#include <cstring>
#include <utility>

#include "util/bbop.h"
#include "util/memory.h"

namespace AGS
{
namespace Common
{

namespace
{

// How deep shapes and records may nest in a save: deeper is taken for a damaged stream (a record type that holds
// itself), not followed until the stack runs out
constexpr int kMaxDepth = 64;
// The longest LEB128 encoding of a 64-bit number
constexpr size_t kMaxNumberBytes = 10;

const char *KindName(FieldKind kind)
{
    switch (kind)
    {
    case FieldKind::None: return "None";
    case FieldKind::Int: return "Int";
    case FieldKind::Float: return "Float";
    case FieldKind::Double: return "Double";
    case FieldKind::String: return "String";
    case FieldKind::Bytes: return "Bytes";
    case FieldKind::List: return "List";
    case FieldKind::Map: return "Map";
    case FieldKind::Record: return "Record";
    }
    return "?";
}

String PrintShape(const ValueShape &shape)
{
    switch (shape.Kind)
    {
    case FieldKind::Record: return shape.Type;
    case FieldKind::List: return String::FromFormat("List<%s>", PrintShape(shape.Parts[0]).GetCStr());
    case FieldKind::Map:
        return String::FromFormat("Map<%s, %s>", PrintShape(shape.Parts[0]).GetCStr(),
                                  PrintShape(shape.Parts[1]).GetCStr());
    default: return KindName(shape.Kind);
    }
}

// The count of parts a shape of the kind has
size_t PartCount(FieldKind kind)
{
    return (kind == FieldKind::List) ? 1 : (kind == FieldKind::Map) ? 2 : 0;
}

bool HasNoStoredForm(const ValueShape &shape)
{
    if (shape.Kind == FieldKind::None)
        return true;
    for (const ValueShape &part : shape.Parts)
    {
        if (HasNoStoredForm(part))
            return true;
    }
    return false;
}

// Tells whether every Record in the shape names a type of the schema
bool RecordsAreDescribed(const ValueShape &shape, const RecordSchema &schema)
{
    if (shape.Kind == FieldKind::Record && !schema.Find(shape.Type))
        return false;
    for (const ValueShape &part : shape.Parts)
    {
        if (!RecordsAreDescribed(part, schema))
            return false;
    }
    return true;
}

void WriteShape(const ValueShape &shape, RecordOutput &out)
{
    const uint8_t kind = static_cast<uint8_t>(shape.Kind);
    out.WriteRaw(&kind, sizeof(kind));
    if (shape.Kind == FieldKind::Record)
        out.WriteString(shape.Type);
    for (const ValueShape &part : shape.Parts)
        WriteShape(part, out);
}

} // namespace

ValueShape ValueShape::Of(FieldKind kind)
{
    ValueShape shape;
    shape.Kind = kind;
    return shape;
}

ValueShape ValueShape::RecordOf(const String &type)
{
    ValueShape shape;
    shape.Kind = FieldKind::Record;
    shape.Type = type;
    return shape;
}

ValueShape ValueShape::ListOf(ValueShape item)
{
    ValueShape shape;
    shape.Kind = FieldKind::List;
    shape.Parts.push_back(std::move(item));
    return shape;
}

ValueShape ValueShape::MapOf(ValueShape key, ValueShape value)
{
    ValueShape shape;
    shape.Kind = FieldKind::Map;
    shape.Parts.reserve(2);
    shape.Parts.push_back(std::move(key));
    shape.Parts.push_back(std::move(value));
    return shape;
}

bool ShapesFit(const ValueShape &saved, const ValueShape &current)
{
    const bool floating_saved = saved.Kind == FieldKind::Float || saved.Kind == FieldKind::Double;
    const bool floating_current = current.Kind == FieldKind::Float || current.Kind == FieldKind::Double;
    if (floating_saved || floating_current)
        return floating_saved && floating_current;
    if (saved.Kind != current.Kind || saved.Kind == FieldKind::None)
        return false;
    if (saved.Kind == FieldKind::Record)
        return saved.Type == current.Type;
    if (saved.Parts.size() != PartCount(saved.Kind) || current.Parts.size() != saved.Parts.size())
        return false;
    for (size_t i = 0; i < saved.Parts.size(); ++i)
    {
        if (!ShapesFit(saved.Parts[i], current.Parts[i]))
            return false;
    }
    return true;
}

//-----------------------------------------------------------------------------
// RecordSchema
//-----------------------------------------------------------------------------

const RecordType *RecordSchema::Find(const String &name) const
{
    for (const auto &type : _types)
    {
        if (type->Name == name)
            return type.get();
    }
    return nullptr;
}

RecordType &RecordSchema::Add(const String &name)
{
    _types.push_back(std::make_unique<RecordType>());
    _types.back()->Name = name;
    return *_types.back();
}

String RecordSchema::Print() const
{
    String text;
    for (const auto &type : _types)
    {
        text.AppendFmt("%s\n", type->Name.GetCStr());
        for (const RecordType::Field &field : type->Fields)
            text.AppendFmt("    %s: %s\n", field.Name.GetCStr(), PrintShape(field.Shape).GetCStr());
    }
    return text;
}

String FirstUnstorableField(const RecordSchema &schema)
{
    for (size_t i = 0; i < schema.GetCount(); ++i)
    {
        const RecordType &type = schema.GetType(i);
        for (const RecordType::Field &field : type.Fields)
        {
            if (HasNoStoredForm(field.Shape))
                return String::FromFormat("%s.%s", type.Name.GetCStr(), field.Name.GetCStr());
        }
    }
    return {};
}

std::vector<int> MatchRecordFields(const RecordType &saved, const RecordType &current)
{
    std::vector<int> match(saved.Fields.size(), -1);
    for (size_t i = 0; i < saved.Fields.size(); ++i)
    {
        for (size_t c = 0; c < current.Fields.size(); ++c)
        {
            if (saved.Fields[i].Name == current.Fields[c].Name)
            {
                if (ShapesFit(saved.Fields[i].Shape, current.Fields[c].Shape))
                    match[i] = static_cast<int>(c);
                break;
            }
        }
    }
    return match;
}

//-----------------------------------------------------------------------------
// RecordOutput
//-----------------------------------------------------------------------------

void RecordOutput::WriteSchema(const RecordSchema &schema)
{
    WriteCount(schema.GetCount());
    for (size_t i = 0; i < schema.GetCount(); ++i)
    {
        const RecordType &type = schema.GetType(i);
        WriteString(type.Name);
        WriteCount(type.Fields.size());
        for (const RecordType::Field &field : type.Fields)
        {
            WriteString(field.Name);
            WriteShape(field.Shape, *this);
        }
    }
}

void RecordOutput::WriteInt(int64_t value)
{
    const uint64_t bits = static_cast<uint64_t>(value);
    WriteCount((value < 0) ? ~(bits << 1) : (bits << 1));
}

void RecordOutput::WriteCount(uint64_t count)
{
    for (; count >= 0x80; count >>= 7)
        _out->push_back(static_cast<uint8_t>(count | 0x80));
    _out->push_back(static_cast<uint8_t>(count));
}

void RecordOutput::WriteFloat(float value)
{
    const float stored = BBOp::Float32FromLE(value);
    WriteRaw(&stored, sizeof(stored));
}

void RecordOutput::WriteDouble(double value)
{
    int64_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value), "a double is stored as 64 bits");
    std::memcpy(&bits, &value, sizeof(bits));
    bits = BBOp::Int64FromLE(bits);
    WriteRaw(&bits, sizeof(bits));
}

void RecordOutput::WriteString(const String &value)
{
    WriteBytes(value.GetCStr(), value.GetLength());
}

void RecordOutput::WriteBytes(const void *data, size_t size)
{
    WriteCount(size);
    WriteRaw(data, size);
}

void RecordOutput::WriteRaw(const void *data, size_t size)
{
    // an empty value may have a null pointer, which insert does not take
    if (size == 0)
        return;
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    _out->insert(_out->end(), bytes, bytes + size);
}

//-----------------------------------------------------------------------------
// RecordInput
//-----------------------------------------------------------------------------

RecordInput::RecordInput(const uint8_t *data, size_t size) : _begin(data), _pos(data), _end(data + size) {}

RecordInput::~RecordInput() = default;

bool RecordInput::ReadShape(ValueShape &shape, int depth)
{
    if (depth > kMaxDepth)
        return false;
    const uint8_t *kind = ReadRaw(1);
    if (!kind || *kind > static_cast<uint8_t>(FieldKind::Record))
        return false;
    shape.Kind = static_cast<FieldKind>(*kind);
    if (shape.Kind == FieldKind::Record)
        shape.Type = ReadString();
    shape.Parts.resize(PartCount(shape.Kind));
    for (ValueShape &part : shape.Parts)
    {
        if (!ReadShape(part, depth + 1))
            return false;
    }
    return Ok();
}

bool RecordInput::ReadSchema()
{
    // what was kept of the schema before names its types
    _rowMatches.clear();
    _lastRowMatch = 0;
    _recordSizes.clear();
    _schema.Clear();
    const uint64_t type_count = ReadCount();
    bool valid = Ok();
    for (uint64_t i = 0; valid && i < type_count; ++i)
    {
        const String name = ReadString();
        if (!Ok() || _schema.Find(name))
        {
            valid = false;
            break;
        }
        RecordType &type = _schema.Add(name);
        const uint64_t field_count = ReadCount();
        for (uint64_t f = 0; valid && f < field_count; ++f)
        {
            RecordType::Field field;
            field.Name = ReadString();
            valid = Ok() && ReadShape(field.Shape, 0);
            type.Fields.push_back(std::move(field));
        }
        valid = valid && Ok();
    }
    for (size_t i = 0; valid && i < _schema.GetCount(); ++i)
    {
        for (const RecordType::Field &field : _schema.GetType(i).Fields)
            valid = valid && RecordsAreDescribed(field.Shape, _schema);
    }
    if (!valid)
    {
        _schema.Clear();
        Fail("the record types cannot be read");
    }
    return valid;
}

const RecordType *RecordInput::FindType(const String &name)
{
    if (_failed)
        return nullptr;
    const RecordType *type = _schema.Find(name);
    if (!type)
        Fail(String::FromFormat("the save describes no record type %s", name.GetCStr()));
    return type;
}

const uint8_t *RecordInput::ReadRaw(size_t size)
{
    if (_failed)
        return nullptr;
    if (size > Remaining())
    {
        Fail("the data end early");
        return nullptr;
    }
    const uint8_t *bytes = _pos;
    _pos += size;
    return bytes;
}

uint64_t RecordInput::ReadNumber()
{
    if (_failed)
        return 0;
    uint64_t number = 0;
    const uint8_t *at = _pos;
    for (size_t i = 0; i < kMaxNumberBytes; ++i)
    {
        if (at == _end)
        {
            Fail("the data end early");
            return 0;
        }
        const uint8_t byte = *at++;
        // the tenth byte holds the 64th bit alone
        if (i == kMaxNumberBytes - 1 && byte > 1)
            break;
        number |= static_cast<uint64_t>(byte & 0x7F) << (7 * i);
        if ((byte & 0x80) == 0)
        {
            _pos = at;
            return number;
        }
    }
    Fail("a number longer than 64 bits");
    return 0;
}

int64_t RecordInput::ReadInt()
{
    const uint64_t bits = ReadNumber();
    return static_cast<int64_t>((bits >> 1) ^ (0 - (bits & 1)));
}

uint64_t RecordInput::ReadCountOf(size_t min_item_size)
{
    const uint64_t count = ReadNumber();
    if (_failed)
        return 0;
    // items that take no bytes (records without fields) can be any number; their readers do not loop over the count
    if (min_item_size > 0 && count > Remaining() / min_item_size)
    {
        Fail(String::FromFormat("a count of %llu, more than the data hold", static_cast<unsigned long long>(count)));
        return 0;
    }
    return count;
}

uint64_t RecordInput::ReadCount()
{
    return ReadCountOf(1);
}

uint64_t RecordInput::ReadItemCount(const ValueShape &saved)
{
    size_t min_item_size = 0;
    for (const ValueShape &part : saved.Parts)
    {
        const size_t part_size = MinSize(part);
        min_item_size = (part_size > SIZE_MAX - min_item_size) ? SIZE_MAX : min_item_size + part_size;
    }
    return ReadCountOf(min_item_size);
}

bool RecordInput::ReadItemCount(const ValueShape &saved, uint64_t expected)
{
    const uint64_t count = ReadItemCount(saved);
    if (_failed)
        return false;
    if (count != expected)
    {
        Fail(String::FromFormat("%llu items saved, %llu expected", static_cast<unsigned long long>(count),
                                static_cast<unsigned long long>(expected)));
        return false;
    }
    return true;
}

float RecordInput::ReadFloat()
{
    const uint8_t *bytes = ReadRaw(sizeof(float));
    if (!bytes)
        return 0.f;
    float value = 0.f;
    std::memcpy(&value, bytes, sizeof(value));
    return BBOp::Float32FromLE(value);
}

double RecordInput::ReadDouble()
{
    const uint8_t *bytes = ReadRaw(sizeof(int64_t));
    if (!bytes)
        return 0.0;
    const int64_t bits = Memory::ReadInt64LE(bytes);
    double value = 0.0;
    static_assert(sizeof(bits) == sizeof(value), "a double is stored as 64 bits");
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

String RecordInput::ReadString()
{
    // the length is within what the data have left (ReadCount)
    const uint64_t length = ReadCount();
    if (_failed || length == 0)
        return {};
    const uint8_t *text = ReadRaw(static_cast<size_t>(length));
    return text ? String(reinterpret_cast<const char *>(text), static_cast<size_t>(length)) : String();
}

void RecordInput::ReadBytes(std::vector<uint8_t> &bytes)
{
    const uint64_t length = ReadCount();
    const uint8_t *data = (_failed || length == 0) ? nullptr : ReadRaw(static_cast<size_t>(length));
    if (data)
        bytes.assign(data, data + length);
    else
        bytes.clear();
}

// The fewest bytes a value of the shape takes: 0 for a record whose fields take none (records without fields, at any
// depth) and for a record of a type that the schema lacks
size_t RecordInput::MinSize(const ValueShape &shape)
{
    switch (shape.Kind)
    {
    case FieldKind::Float: return 4;
    case FieldKind::Double: return 8;
    case FieldKind::Record:
    {
        const RecordType *type = _schema.Find(shape.Type);
        return type ? RecordMinSize(*type) : 0;
    }
    default: return 1;
    }
}

// Kept per type, so that a schema whose types hold each other many times over (a damaged one) costs a pass per type; a
// type that holds itself counts as 0 inside itself
size_t RecordInput::RecordMinSize(const RecordType &type)
{
    for (const auto &known : _recordSizes)
    {
        if (known.first == &type)
            return known.second;
    }
    const size_t index = _recordSizes.size();
    _recordSizes.emplace_back(&type, 0);
    size_t size = 0;
    for (const RecordType::Field &field : type.Fields)
    {
        // a sum that no stream could hold is as good as any larger one
        const size_t field_size = MinSize(field.Shape);
        size = (field_size > SIZE_MAX - size) ? SIZE_MAX : size + field_size;
    }
    _recordSizes[index].second = size;
    return size;
}

void RecordInput::Skip(const ValueShape &saved)
{
    SkipValue(saved, 0);
}

void RecordInput::SkipItems(uint64_t count, const ValueShape &saved)
{
    if (!saved.Parts.empty())
        SkipCount(count, saved.Parts[0], 0);
}

void RecordInput::SkipCount(uint64_t count, const ValueShape &item, int depth)
{
    // items that take no bytes are records whose fields are records without fields: one is read past to find a
    // damaged schema, the others are the same
    if (MinSize(item) == 0)
        count = (count > 0) ? 1 : 0;
    for (uint64_t i = 0; i < count && !_failed; ++i)
        SkipValue(item, depth + 1);
}

void RecordInput::SkipValue(const ValueShape &shape, int depth)
{
    if (_failed)
        return;
    if (depth > kMaxDepth)
    {
        Fail("values nested too deep");
        return;
    }
    switch (shape.Kind)
    {
    case FieldKind::Int: ReadNumber(); break;
    case FieldKind::Float: ReadFloat(); break;
    case FieldKind::Double: ReadDouble(); break;
    case FieldKind::String:
    case FieldKind::Bytes:
    {
        // the length is within what the data have left (ReadCount)
        const uint64_t length = ReadCount();
        if (!_failed)
            _pos += length;
        break;
    }
    case FieldKind::List: SkipCount(ReadItemCount(shape), shape.Parts[0], depth); break;
    case FieldKind::Map:
    {
        const uint64_t count = ReadItemCount(shape);
        for (uint64_t i = 0; i < count && !_failed; ++i)
        {
            SkipValue(shape.Parts[0], depth + 1);
            SkipValue(shape.Parts[1], depth + 1);
        }
        break;
    }
    case FieldKind::Record:
    {
        // a record that takes no bytes holds nothing to read past: a schema whose types hold each other many times
        // over is not walked through
        const RecordType *type = FindType(shape.Type);
        if (!type || RecordMinSize(*type) == 0)
            break;
        for (const RecordType::Field &field : type->Fields)
            SkipValue(field.Shape, depth + 1);
        break;
    }
    case FieldKind::None: Fail("a value without a stored form"); break;
    }
}

void RecordInput::Fail(const String &text)
{
    if (_failed)
        return;
    _failed = true;
    const String path = Path();
    _error = path.IsEmpty() ? text : String::FromFormat("%s: %s", path.GetCStr(), text.GetCStr());
}

String RecordInput::Path() const
{
    String path;
    for (const PathStep &step : _path)
    {
        if (!step.Name)
            path.AppendFmt("[%zu]", step.Index);
        else if (path.IsEmpty())
            path.Append(step.Name);
        else
            path.AppendFmt(".%s", step.Name);
    }
    return path;
}

void RecordInput::NoteLength(uint64_t saved_count, size_t object_count)
{
    _lengthNotes.push_back({Path(), saved_count, object_count});
}

const std::vector<int> *RecordInput::FindRowMatch(const RecordType &saved, const void *rows)
{
    // a list of records asks for the same match element after element
    if (_lastRowMatch < _rowMatches.size())
    {
        const RowMatch &last = *_rowMatches[_lastRowMatch];
        if (last.Saved == &saved && last.Rows == rows)
            return &last.Match;
    }
    for (size_t i = 0; i < _rowMatches.size(); ++i)
    {
        if (_rowMatches[i]->Saved == &saved && _rowMatches[i]->Rows == rows)
        {
            _lastRowMatch = i;
            return &_rowMatches[i]->Match;
        }
    }
    return nullptr;
}

const std::vector<int> &RecordInput::KeepRowMatch(const RecordType &saved, const void *rows, std::vector<int> &&match)
{
    _rowMatches.push_back(std::make_unique<RowMatch>(RowMatch{&saved, rows, std::move(match)}));
    _lastRowMatch = _rowMatches.size() - 1;
    return _rowMatches.back()->Match;
}

} // namespace Common
} // namespace AGS
