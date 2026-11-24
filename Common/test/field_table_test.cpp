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
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "game/audio_clip_def.h"
#include "game/audio_clip_type_def.h"
#include "game/character_def.h"
#include "game/dialog_def.h"
#include "game/game_struct_defines.h"
#include "game/inventory_item_def.h"
#include "game/mouse_cursor_def.h"
#include "game/room_def.h"
#include "game/script_event_fields.h"
#include "game/scripteventtable.h"
#include "game/view_def.h"
#include "gtest/gtest.h"
#include "util/field_record.h"
#include "util/field_table.h"
#include "util/geometry.h"
#include "util/string.h"
#include "util/string_types.h"

using namespace AGS::Common;

namespace
{

enum Paint : int
{
    kPaint_Red,
    kPaint_Green
};

struct Part
{
    int Count = 1;
    float Ratio = 2.f;

    static FieldTable<Part> Fields();
};

struct Kind
{
    int16_t Flow = 0;

    static FieldTable<Kind> Fields();
};

// A struct with a member of every sort the tables know
struct Sample : Kind
{
    int Number = 0;
    int16_t Small = -1;
    char Letter = 0;
    bool Flag = false;
    Paint Colour = kPaint_Red;
    String Name = {};
    Pointf Anchor = Pointf(0.5f, 1.f);
    Point Offset;
    std::vector<int> List;
    std::unordered_map<int, int> Map;
    int Fixed[3] = {};
    Point Corners[2];
    Part Nested;
    const char *Cache = nullptr;

    static FieldTable<Sample> Fields();
};

// A part with a derived field, as the size of the sprite in the graphic part of an entity's state, and a field that the
// definition gives again at every load, as a room entity's script name
struct Look
{
    int Tint = 0;
    int Width = 0;
    int Room = 0;

    static FieldTable<Look> Fields();
};

// A struct with the part as a base and as a member
struct Entity : Look
{
    int Number = 0;
    Look Shadow;

    static FieldTable<Entity> Fields();
};

// A struct with the members of the game's state that the other samples do not have: a std::array, a set, a point in
// time, a number at the largest value of its type, and a transient field (a blocking wait's result)
struct Session
{
    std::array<bool, 2> Switches = {{false, true}};
    std::unordered_set<String> Tokens;
    std::chrono::steady_clock::time_point Until{};
    int ZOrder = INT32_MAX;
    int SkippedBy = 0;

    static FieldTable<Session> Fields();
};

// Lists of structs with tables, as a view's loops and their frames: a frame with a saved field and one from the
// definition, a strip whose count is the definition's and whose frames are a list
struct Cel
{
    int Delay = 0;
    int Reserved = 0;

    static FieldTable<Cel> Fields();
};

struct Strip
{
    int CelCount = 0;
    std::vector<Cel> Cels;

    static FieldTable<Strip> Fields();
};

// The lists of every kind, a list of plain values, and a member and a list whose rows say FromDefinition, which covers
// the whole of each: every field in it, whatever its own row says
struct Reel
{
    std::vector<Strip> Strips;
    Cel Pair[2];
    std::array<Cel, 2> Ends;
    std::vector<int> Numbers;
    Part Template;
    std::vector<Look> Skies;

    static FieldTable<Reel> Fields();
};

constexpr FieldRow<Part> kPartFields[] = {
    Field<&Part::Count>("Count"),
    Field<&Part::Ratio>("Ratio"),
};
static_assert(FieldsCoverStruct(kPartFields), "Part: a field has no row");

constexpr FieldRow<Kind> kKindFields[] = {
    Field<&Kind::Flow>("Flow"),
};
static_assert(FieldsCoverStruct(kKindFields), "Kind: a field has no row");

constexpr FieldRow<Sample> kSampleFields[] = {
    BaseFields<Sample, Kind>("Kind"),
    Field<&Sample::Number>("Number"),
    Field<&Sample::Small>("Small"),
    Field<&Sample::Letter>("Letter"),
    Field<&Sample::Flag>("Flag"),
    Field<&Sample::Colour>("Colour"),
    Field<&Sample::Name>("Name"),
    Field<&Sample::Anchor>("Anchor"),
    Field<&Sample::Offset>("Offset", FieldRole::Derived),
    Field<&Sample::List>("List"),
    Field<&Sample::Map>("Map"),
    Field<&Sample::Fixed>("Fixed"),
    Field<&Sample::Corners>("Corners"),
    Field<&Sample::Nested>("Nested"),
    OpaqueField<&Sample::Cache>("Cache"),
};
// The base is one initializer, the arrays three and two: a table without one of the rows does not build
static_assert(FieldsCoverStruct(kSampleFields), "Sample: a field has no row");

constexpr FieldRow<Look> kLookFields[] = {
    Field<&Look::Tint>("Tint"),
    Field<&Look::Width>("Width", FieldRole::Derived),
    Field<&Look::Room>("Room", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kLookFields), "Look: a field has no row");

constexpr FieldRow<Entity> kEntityFields[] = {
    BaseFields<Entity, Look>("Look"),
    Field<&Entity::Number>("Number"),
    Field<&Entity::Shadow>("Shadow"),
};
static_assert(FieldsCoverStruct(kEntityFields), "Entity: a field has no row");

constexpr FieldRow<Session> kSessionFields[] = {
    Field<&Session::Switches>("Switches"),
    Field<&Session::Tokens>("Tokens"),
    Field<&Session::Until>("Until"),
    Field<&Session::ZOrder>("ZOrder"),
    Field<&Session::SkippedBy>("SkippedBy", FieldRole::Transient),
};
// A std::array is one initializer, as a struct
static_assert(FieldsCoverStruct(kSessionFields), "Session: a field has no row");

constexpr FieldRow<Cel> kCelFields[] = {
    Field<&Cel::Delay>("Delay"),
    Field<&Cel::Reserved>("Reserved", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kCelFields), "Cel: a field has no row");

constexpr FieldRow<Strip> kStripFields[] = {
    Field<&Strip::CelCount>("CelCount", FieldRole::FromDefinition),
    Field<&Strip::Cels>("Cels"),
};
static_assert(FieldsCoverStruct(kStripFields), "Strip: a field has no row");

constexpr FieldRow<Reel> kReelFields[] = {
    Field<&Reel::Strips>("Strips"),
    Field<&Reel::Pair>("Pair"),
    Field<&Reel::Ends>("Ends"),
    Field<&Reel::Numbers>("Numbers"),
    Field<&Reel::Template>("Template", FieldRole::FromDefinition),
    Field<&Reel::Skies>("Skies", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kReelFields), "Reel: a field has no row");

// The same rows without the last one leave a member out
constexpr FieldRow<Part> kPartFieldsShort[] = {
    Field<&Part::Count>("Count"),
};
static_assert(!FieldsCoverStruct(kPartFieldsShort), "a missing row must be found");

FieldTable<Part> Part::Fields()
{
    return {"Part", kPartFields};
}

FieldTable<Kind> Kind::Fields()
{
    return {"Kind", kKindFields};
}

FieldTable<Sample> Sample::Fields()
{
    return {"Sample", kSampleFields};
}

FieldTable<Look> Look::Fields()
{
    return {"Look", kLookFields};
}

FieldTable<Entity> Entity::Fields()
{
    return {"Entity", kEntityFields};
}

FieldTable<Session> Session::Fields()
{
    return {"Session", kSessionFields};
}

FieldTable<Cel> Cel::Fields()
{
    return {"Cel", kCelFields};
}

FieldTable<Strip> Strip::Fields()
{
    return {"Strip", kStripFields};
}

FieldTable<Reel> Reel::Fields()
{
    return {"Reel", kReelFields};
}

enum class Mode : uint8_t
{
    Off,
    On
};

// A struct with a saved member of every type that has a stored form, and a member of each other role. Its implicit
// move may allocate (the maps), as any aggregate's that holds one.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct Stored : Kind
{
    int Number = 0;
    int16_t Small = -1;
    uint32_t Unsigned = 0;
    uint64_t Large = UINT64_MAX - 1;
    bool Flag = false;
    Paint Colour = kPaint_Red;
    Mode Switch = Mode::Off;
    float Ratio = 0.5f;
    double Precise = 0.25;
    String Name;
    Pointf Anchor;
    Point Offset;
    Rect Area;
    Size Extent;
    std::vector<int> List;
    std::vector<uint8_t> Bytes;
    std::vector<String> Words;
    int Fixed[3] = {};
    std::array<int16_t, 2> Pair = {{0, 0}};
    std::unordered_map<int, String> Map;
    StringIMap Tags;
    std::unordered_set<String> Tokens;
    Part Nested;
    std::vector<Cel> Cels;
    Cel CelPair[2];
    std::array<Cel, 2> CelEnds;
    std::unordered_map<int, Cel> CelMap;
    int Width = 0;
    int Room = 0;
    int SkippedBy = 0;
    Part Template;
    const char *Cache = nullptr;

    static FieldTable<Stored> Fields();
};

constexpr FieldRow<Stored> kStoredFields[] = {
    BaseFields<Stored, Kind>("Kind"),
    Field<&Stored::Number>("Number"),
    Field<&Stored::Small>("Small"),
    Field<&Stored::Unsigned>("Unsigned"),
    Field<&Stored::Large>("Large"),
    Field<&Stored::Flag>("Flag"),
    Field<&Stored::Colour>("Colour"),
    Field<&Stored::Switch>("Switch"),
    Field<&Stored::Ratio>("Ratio"),
    Field<&Stored::Precise>("Precise"),
    Field<&Stored::Name>("Name"),
    Field<&Stored::Anchor>("Anchor"),
    Field<&Stored::Offset>("Offset"),
    Field<&Stored::Area>("Area"),
    Field<&Stored::Extent>("Extent"),
    Field<&Stored::List>("List"),
    Field<&Stored::Bytes>("Bytes"),
    Field<&Stored::Words>("Words"),
    Field<&Stored::Fixed>("Fixed"),
    Field<&Stored::Pair>("Pair"),
    Field<&Stored::Map>("Map"),
    Field<&Stored::Tags>("Tags"),
    Field<&Stored::Tokens>("Tokens"),
    Field<&Stored::Nested>("Nested"),
    Field<&Stored::Cels>("Cels"),
    Field<&Stored::CelPair>("CelPair"),
    Field<&Stored::CelEnds>("CelEnds"),
    Field<&Stored::CelMap>("CelMap"),
    Field<&Stored::Width>("Width", FieldRole::Derived),
    Field<&Stored::Room>("Room", FieldRole::FromDefinition),
    Field<&Stored::SkippedBy>("SkippedBy", FieldRole::Transient),
    Field<&Stored::Template>("Template", FieldRole::FromDefinition),
    OpaqueField<&Stored::Cache>("Cache"),
};
static_assert(FieldsCoverStruct(kStoredFields), "Stored: a field has no row");

FieldTable<Stored> Stored::Fields()
{
    return {"Stored", kStoredFields};
}

// A stored sample with two elements in its list of records
Stored MakeStored()
{
    Stored stored;
    stored.Cels.resize(2);
    return stored;
}

// Two versions of one record type, "Item", as a struct of the engine before and after a change: the second lacks
// Gone, has Added, has the other fields in another order and wider numbers
struct ItemV1
{
    int16_t Count = 0;
    int Gone = 0;
    String Label;
    float Weight = 0.f;
    int Kept = 0;

    static FieldTable<ItemV1> Fields();
};

struct ItemV2
{
    String Label;
    int32_t Count = 0;
    int Added = 0;
    double Weight = 0.0;
    int Kept = 0;

    static FieldTable<ItemV2> Fields();
};

// A list of items in each version, "Shelf", for the path of a field in an error
struct ShelfV1
{
    std::vector<ItemV1> Items;

    static FieldTable<ShelfV1> Fields();
};

struct ShelfV2
{
    std::vector<ItemV2> Items;

    static FieldTable<ShelfV2> Fields();
};

// A field saved as a number and read as a text, "Note"
struct NoteV1
{
    int Text = 0;
    int After = 0;

    static FieldTable<NoteV1> Fields();
};

struct NoteV2
{
    String Text = "mine";
    int After = 0;

    static FieldTable<NoteV2> Fields();
};

// A fixed array of records of two lengths, "Pairs"
struct PairsV1
{
    Cel Items[2];
    int After = 0;

    static FieldTable<PairsV1> Fields();
};

struct PairsV2
{
    Cel Items[3];
    int After = 0;

    static FieldTable<PairsV2> Fields();
};

// A list of numbers, for a count that the data cannot hold
struct Tally
{
    std::vector<int> Counts;

    static FieldTable<Tally> Fields();
};

constexpr FieldRow<ItemV1> kItemV1Fields[] = {
    Field<&ItemV1::Count>("Count"),   Field<&ItemV1::Gone>("Gone"), Field<&ItemV1::Label>("Label"),
    Field<&ItemV1::Weight>("Weight"), Field<&ItemV1::Kept>("Kept"),
};
static_assert(FieldsCoverStruct(kItemV1Fields), "ItemV1: a field has no row");

constexpr FieldRow<ItemV2> kItemV2Fields[] = {
    Field<&ItemV2::Label>("Label"),   Field<&ItemV2::Count>("Count"), Field<&ItemV2::Added>("Added"),
    Field<&ItemV2::Weight>("Weight"), Field<&ItemV2::Kept>("Kept"),
};
static_assert(FieldsCoverStruct(kItemV2Fields), "ItemV2: a field has no row");

constexpr FieldRow<ShelfV1> kShelfV1Fields[] = {Field<&ShelfV1::Items>("Items")};
static_assert(FieldsCoverStruct(kShelfV1Fields), "ShelfV1: a field has no row");
constexpr FieldRow<ShelfV2> kShelfV2Fields[] = {Field<&ShelfV2::Items>("Items")};
static_assert(FieldsCoverStruct(kShelfV2Fields), "ShelfV2: a field has no row");

constexpr FieldRow<NoteV1> kNoteV1Fields[] = {Field<&NoteV1::Text>("Text"), Field<&NoteV1::After>("After")};
static_assert(FieldsCoverStruct(kNoteV1Fields), "NoteV1: a field has no row");
constexpr FieldRow<NoteV2> kNoteV2Fields[] = {Field<&NoteV2::Text>("Text"), Field<&NoteV2::After>("After")};
static_assert(FieldsCoverStruct(kNoteV2Fields), "NoteV2: a field has no row");

constexpr FieldRow<PairsV1> kPairsV1Fields[] = {Field<&PairsV1::Items>("Items"), Field<&PairsV1::After>("After")};
static_assert(FieldsCoverStruct(kPairsV1Fields), "PairsV1: a field has no row");
constexpr FieldRow<PairsV2> kPairsV2Fields[] = {Field<&PairsV2::Items>("Items"), Field<&PairsV2::After>("After")};
static_assert(FieldsCoverStruct(kPairsV2Fields), "PairsV2: a field has no row");

constexpr FieldRow<Tally> kTallyFields[] = {Field<&Tally::Counts>("Counts")};
static_assert(FieldsCoverStruct(kTallyFields), "Tally: a field has no row");

FieldTable<ItemV1> ItemV1::Fields()
{
    return {"Item", kItemV1Fields};
}

FieldTable<ItemV2> ItemV2::Fields()
{
    return {"Item", kItemV2Fields};
}

FieldTable<ShelfV1> ShelfV1::Fields()
{
    return {"Shelf", kShelfV1Fields};
}

FieldTable<ShelfV2> ShelfV2::Fields()
{
    return {"Shelf", kShelfV2Fields};
}

FieldTable<NoteV1> NoteV1::Fields()
{
    return {"Note", kNoteV1Fields};
}

FieldTable<NoteV2> NoteV2::Fields()
{
    return {"Note", kNoteV2Fields};
}

FieldTable<PairsV1> PairsV1::Fields()
{
    return {"Pairs", kPairsV1Fields};
}

FieldTable<PairsV2> PairsV2::Fields()
{
    return {"Pairs", kPairsV2Fields};
}

FieldTable<Tally> Tally::Fields()
{
    return {"Tally", kTallyFields};
}

// A block of a save: the schema of T, then one record of it
template <typename T>
std::vector<uint8_t> WriteBlock(const T &object)
{
    std::vector<uint8_t> bytes;
    RecordOutput record(bytes);
    RecordSchema schema;
    AddRecordType<T>(schema);
    record.WriteSchema(schema);
    WriteRecord(object, record);
    return bytes;
}

// Reads a block of a save into an object, by the saved type of the name of T's table. Returns the reader's error, empty
// if there is none, and adds a line per length note to notes ("Strips: 3 saved, 2 here").
template <typename T>
std::string ReadFromInput(RecordInput &record, T &object, std::string *notes = nullptr)
{
    if (!record.ReadSchema())
        return "the schema does not read";
    if (const RecordType *type = record.FindType(T::Fields().Name))
        ReadRecord(object, record, *type);
    for (const RecordInput::LengthNote &note : record.LengthNotes())
    {
        if (notes)
            *notes += String::FromFormat("%s: %llu saved, %zu here\n", note.Path.GetCStr(),
                                         static_cast<unsigned long long>(note.SavedCount), note.ObjectCount)
                          .GetCStr();
    }
    return record.Error().GetCStr();
}

template <typename T>
std::string ReadBlock(const std::vector<uint8_t> &bytes, T &object, std::string *notes = nullptr)
{
    RecordInput record(bytes);
    return ReadFromInput(record, object, notes);
}

// The bytes of a value alone, written by its operations
template <typename V>
std::vector<uint8_t> ValueBytes(const V &value)
{
    std::vector<uint8_t> bytes;
    RecordOutput record(bytes);
    FieldValue<V>::Write(value, record);
    return bytes;
}

// A reel with two strips of two frames each, and two skies
Reel MakeReel()
{
    Reel reel;
    reel.Strips.resize(2);
    for (Strip &strip : reel.Strips)
    {
        strip.CelCount = 2;
        strip.Cels.resize(2);
    }
    reel.Skies.resize(2);
    return reel;
}

std::string Lines(const std::vector<String> &lines)
{
    std::string text;
    for (const String &line : lines)
        text += std::string(line.GetCStr()) + "\n";
    return text;
}

// The rows of a table that have a role
template <typename T>
size_t RowsOfRole(FieldRole role)
{
    size_t count = 0;
    for (const FieldRow<T> &row : T::Fields())
        count += (row.Role == role) ? 1 : 0;
    return count;
}

// The rows of a table that have a role and whose member is one value: not a struct with a table nor a list of such
template <typename T>
size_t ValueRowsOfRole(FieldRole role)
{
    size_t count = 0;
    for (const FieldRow<T> &row : T::Fields())
        count += (row.Role == role && row.Ops && !row.Ops->Diff) ? 1 : 0;
    return count;
}

// A definition's table is whole: it has the rows of each role that the test expects, its rows are distinct, two new
// objects do not differ, and AlterFields with a role changes a field per value row of that role and no other (a list's
// row of plain values gets an element more; a list of structs with tables is empty in a new object, so its row gives
// no line, and no row of these tables is a struct with a table of its own)
template <typename T>
void ExpectWholeTable(size_t saved, size_t from_definition, size_t opaque)
{
    EXPECT_EQ(saved, RowsOfRole<T>(FieldRole::Saved));
    EXPECT_EQ(from_definition, RowsOfRole<T>(FieldRole::FromDefinition));
    EXPECT_EQ(0u, RowsOfRole<T>(FieldRole::Derived));
    EXPECT_EQ(opaque, RowsOfRole<T>(FieldRole::Opaque));
    const T a{};
    const T b{};
    EXPECT_TRUE(FieldsAreDistinct(a));
    EXPECT_EQ("", Lines(DiffFields(a, b)));
    for (const FieldRole role : {FieldRole::Saved, FieldRole::FromDefinition})
    {
        SCOPED_TRACE(testing::Message() << "role " << static_cast<int>(role));
        T altered{};
        AlterFields(altered, role);
        EXPECT_EQ(ValueRowsOfRole<T>(role), DiffFields(a, altered).size()) << Lines(DiffFields(a, altered));
    }
}

} // namespace

TEST(FieldTable, EqualObjectsHaveNoDifference)
{
    Sample a;
    Sample b;
    EXPECT_EQ("", Lines(DiffFields(a, b)));
    EXPECT_TRUE(FieldsAreDistinct(a));
}

TEST(FieldTable, DiffNamesTheFieldAndBothValues)
{
    Sample a;
    Sample b;
    b.Small = 7;
    b.Name = "Roger";
    b.Nested.Ratio = 0.5f;
    b.Flow = 3;
    EXPECT_EQ("Flow: 0 != 3\n"
              "Small: -1 != 7\n"
              "Name: \"\" != \"Roger\"\n"
              "Nested.Ratio: 2 != 0.5\n",
              Lines(DiffFields(a, b)));
}

// A base or a member whose type has a table is compared field by field: a line names the field, with the member's
// name before it (a base's fields are named as the struct's own), and a derived field of the part is left out
// with the struct's own
TEST(FieldTable, DiffDescendsIntoAStructWithATable)
{
    Entity a;
    Entity b;
    b.Tint = 1;
    b.Shadow.Tint = 2;
    EXPECT_EQ("Tint: 0 != 1\n"
              "Shadow.Tint: 0 != 2\n",
              Lines(DiffFields(a, b, false)));

    Entity c;
    c.Width = 4;
    c.Shadow.Width = 5;
    EXPECT_EQ("", Lines(DiffFields(a, c, false)));
    EXPECT_EQ("Width: 0 != 4\n"
              "Shadow.Width: 0 != 5\n",
              Lines(DiffFields(a, c)));
}

// A field that the definition gives again is compared as a saved one, also without the derived fields, and in a base
// and in a member with a table
TEST(FieldTable, FieldsFromTheDefinitionAreCompared)
{
    Entity a;
    Entity b;
    b.Room = 1;
    b.Shadow.Room = 2;
    const std::string lines = "Room: 0 != 1\n"
                              "Shadow.Room: 0 != 2\n";
    EXPECT_EQ(lines, Lines(DiffFields(a, b)));
    EXPECT_EQ(lines, Lines(DiffFields(a, b, false)));
}

// AlterFields changes the saved fields unless it is given another role: then the fields of that role, and no other; the
// role passes down into a base and a member with a table
TEST(FieldTable, AlterChangesTheFieldsOfOneRole)
{
    Entity a;
    Entity saved;
    AlterFields(saved);
    EXPECT_EQ("Tint: 0 != 1\n"
              "Number: 0 != 1\n"
              "Shadow.Tint: 0 != 1\n",
              Lines(DiffFields(a, saved)));

    Entity from_definition;
    AlterFields(from_definition, FieldRole::FromDefinition);
    EXPECT_EQ("Room: 0 != 1\n"
              "Shadow.Room: 0 != 1\n",
              Lines(DiffFields(a, from_definition)));
}

// AlterField changes the field of one row and no other: a value row gives one line, a nested struct a line per field of
// the role in it, a row of another role nothing; the rows changed one at a time give what AlterFields gives
TEST(FieldTable, AlterFieldChangesOneRowAlone)
{
    const Sample a;
    Sample by_rows;
    for (const FieldRow<Sample> &row : Sample::Fields())
    {
        SCOPED_TRACE(row.Name);
        Sample one;
        AlterField(one, row);
        const std::vector<String> lines = DiffFields(a, one);
        const std::string name = row.Name;
        if (row.Role != FieldRole::Saved || !row.Ops)
        {
            EXPECT_EQ("", Lines(lines));
        }
        else if (name == "Nested")
        {
            EXPECT_EQ("Nested.Count: 1 != 2\nNested.Ratio: 2 != 3\n", Lines(lines));
        }
        else
        {
            // a base's fields are named as the struct's own
            ASSERT_EQ(1u, lines.size()) << Lines(lines);
            EXPECT_EQ(0u, std::string(lines[0].GetCStr()).find(name == "Kind" ? std::string("Flow") : name));
        }
        AlterField(by_rows, row);
    }
    Sample whole;
    AlterFields(whole);
    EXPECT_EQ("", Lines(DiffFields(whole, by_rows)));

    // with a role, the rows of that role, in a base and a member with a table too
    const Entity e;
    Entity room;
    for (const FieldRow<Entity> &row : Entity::Fields())
        AlterField(room, row, FieldRole::FromDefinition);
    EXPECT_EQ("Room: 0 != 1\n"
              "Shadow.Room: 0 != 1\n",
              Lines(DiffFields(e, room)));
}

TEST(FieldTable, PrintsTheFieldsOfEveryRoleButOpaque)
{
    Look look;
    look.Room = 3;
    EXPECT_STREQ("{Tint: 0, Width: 0, Room: 3}", PrintFields(look).GetCStr());
}

TEST(FieldTable, AlterChangesEverySavedFieldAndNoOther)
{
    Sample a;
    Sample b;
    AlterFields(b);
    // 15 rows, less the derived one and the opaque one; the nested struct gives a line per field (two)
    EXPECT_EQ(14u, DiffFields(a, b).size()) << Lines(DiffFields(a, b));
    EXPECT_EQ(a.Offset, b.Offset);
    EXPECT_EQ(a.Cache, b.Cache);
    EXPECT_EQ((std::vector<int>{1}), b.List);
    EXPECT_EQ(1, b.Map[1]);
    EXPECT_EQ(kPaint_Green, b.Colour);
}

TEST(FieldTable, DerivedFieldsAreComparedOnRequest)
{
    Sample a;
    Sample b;
    b.Offset = Point(4, 5);
    EXPECT_EQ("Offset: (0, 0) != (4, 5)\n", Lines(DiffFields(a, b)));
    EXPECT_EQ("", Lines(DiffFields(a, b, false)));
}

TEST(FieldTable, OpaqueFieldsAreNotCompared)
{
    Sample a;
    Sample b;
    b.Cache = "elsewhere";
    EXPECT_EQ("", Lines(DiffFields(a, b)));
}

TEST(FieldTable, PrintsContainersInOneOrder)
{
    Sample a;
    a.Map = {{9, 1}, {2, 5}, {4, 7}};
    a.List = {3, 1};
    EXPECT_STREQ("{Kind: {Flow: 0}, Number: 0, Small: -1, Letter: 0, Flag: 0, Colour: 0, Name: \"\", "
                 "Anchor: (0.5, 1), Offset: (0, 0), List: [3, 1], Map: {2: 5, 4: 7, 9: 1}, Fixed: [0, 0, 0], "
                 "Corners: [(0, 0), (0, 0)], Nested: {Count: 1, Ratio: 2}}",
                 PrintFields(a).GetCStr());
}

// A rectangle and a size are one value each; a map with a hash and a comparison of its own compares its keys with them
TEST(FieldTable, RectanglesAndMapsWithoutCase)
{
    Rect a = RectWH(10, 20, 30, 40);
    Rect b = a;
    FieldValue<Rect>::Alter(b);
    EXPECT_FALSE(FieldValue<Rect>::Equal(a, b));
    EXPECT_EQ(RectWH(11, 21, 31, 41), b);
    EXPECT_STREQ("(11, 21)-(41, 61)", FieldValue<Rect>::Print(b).GetCStr());

    Size size(30, 40);
    Size other_size = size;
    FieldValue<Size>::Alter(other_size);
    EXPECT_FALSE(FieldValue<Size>::Equal(size, other_size));
    EXPECT_TRUE(Size(31, 41) == other_size);
    EXPECT_STREQ("(31, 41)", FieldValue<Size>::Print(other_size).GetCStr());

    StringIMap tags = {{"Weight", "1"}, {"Colour", "red"}};
    StringIMap same_tags = {{"WEIGHT", "1"}, {"colour", "red"}};
    EXPECT_TRUE(FieldValue<StringIMap>::Equal(tags, same_tags));
    same_tags["colour"] = "Red";
    EXPECT_FALSE(FieldValue<StringIMap>::Equal(tags, same_tags));
    EXPECT_STREQ("{\"Colour\": \"red\", \"Weight\": \"1\"}", FieldValue<StringIMap>::Print(tags).GetCStr());
    FieldValue<StringIMap>::Alter(tags);
    EXPECT_EQ(3u, tags.size());
}

// A std::array, a set and a point in time are values: compared, printed (a set in the order of its keys) and altered;
// a number at the largest value of its type is altered without an overflow
TEST(FieldTable, ArraysSetsTimePointsAndLargestNumbers)
{
    Session a;
    a.Tokens = {"b", "a"};
    a.Until += std::chrono::steady_clock::duration(5);
    EXPECT_STREQ("{Switches: [0, 1], Tokens: [\"a\", \"b\"], Until: 5, ZOrder: 2147483647, SkippedBy: 0}",
                 PrintFields(a).GetCStr());

    Session b = a;
    EXPECT_EQ("", Lines(DiffFields(a, b)));
    AlterFields(b);
    EXPECT_EQ("Switches: [0, 1] != [1, 0]\n"
              "Tokens: [\"a\", \"b\"] != [\"a\", \"b\", \"~\"]\n"
              "Until: 5 != 6\n"
              "ZOrder: 2147483647 != 2147483646\n",
              Lines(DiffFields(a, b)));

    // the key a set gets is one it does not have yet
    std::unordered_set<String> tokens = {"~"};
    FieldValue<std::unordered_set<String>>::Alter(tokens);
    EXPECT_EQ((std::unordered_set<String>{"~", "~~"}), tokens);
}

// A transient field is compared and printed as a saved one, also without the derived fields; AlterFields changes it only
// when asked for that role
TEST(FieldTable, TransientFieldsAreComparedAndAlteredOnRequest)
{
    Session a;
    Session b;
    b.SkippedBy = 2;
    EXPECT_EQ("SkippedBy: 0 != 2\n", Lines(DiffFields(a, b, false)));

    Session saved;
    AlterFields(saved);
    EXPECT_EQ(a.SkippedBy, saved.SkippedBy);

    Session transient;
    AlterFields(transient, FieldRole::Transient);
    EXPECT_EQ("SkippedBy: 0 != 1\n", Lines(DiffFields(a, transient)));
}

// A list of structs with a table (a vector, a plain array, a std::array, a list in an element of a list) is compared
// element by element: a line per field, named with the element's index
TEST(FieldTable, DiffNamesTheElementsOfAListOfStructs)
{
    const Reel a = MakeReel();
    Reel b = a;
    EXPECT_EQ("", Lines(DiffFields(a, b)));
    b.Strips[1].Cels[0].Delay = 4;
    b.Strips[0].CelCount = 3;
    b.Pair[1].Delay = 5;
    b.Ends[0].Reserved = 6;
    b.Template.Ratio = 0.5f;
    b.Skies[1].Width = 7;
    EXPECT_EQ("Strips[0].CelCount: 2 != 3\n"
              "Strips[1].Cels[0].Delay: 0 != 4\n"
              "Pair[1].Delay: 0 != 5\n"
              "Ends[0].Reserved: 0 != 6\n"
              "Template.Ratio: 2 != 0.5\n"
              "Skies[1].Width: 0 != 7\n",
              Lines(DiffFields(a, b)));
    // a derived field of an element is left out with the struct's own
    EXPECT_EQ(5u, DiffFields(a, b, false).size()) << Lines(DiffFields(a, b, false));
}

// Two lists of different lengths differ in one line, without their elements' lines; a list of plain values is one value
TEST(FieldTable, DiffOfListsOfDifferentLengthsIsOneLine)
{
    const Reel a = MakeReel();
    Reel b = a;
    b.Strips[0].Cels.resize(3);
    b.Strips[0].Cels[0].Delay = 1;
    b.Strips[1].Cels[1].Delay = 2;
    b.Numbers = {4, 5};
    EXPECT_EQ("Strips[0].Cels: 2 items != 3 items\n"
              "Strips[1].Cels[1].Delay: 0 != 2\n"
              "Numbers: [] != [4, 5]\n",
              Lines(DiffFields(a, b)));

    Reel c = a;
    c.Strips.resize(3);
    c.Strips[0].CelCount = 4;
    EXPECT_EQ("Strips: 2 items != 3 items\n", Lines(DiffFields(a, c)));
}

// AlterFields descends into every element of a list of structs with the same role and never resizes the list; a list
// of plain values gets an element more as before. A member and a list whose rows say FromDefinition are untouched with
// Saved, though their own rows are Saved.
TEST(FieldTable, AlterReachesEveryElementAndKeepsTheLength)
{
    const Reel a = MakeReel();
    Reel saved = a;
    AlterFields(saved);
    EXPECT_EQ("Strips[0].Cels[0].Delay: 0 != 1\n"
              "Strips[0].Cels[1].Delay: 0 != 1\n"
              "Strips[1].Cels[0].Delay: 0 != 1\n"
              "Strips[1].Cels[1].Delay: 0 != 1\n"
              "Pair[0].Delay: 0 != 1\n"
              "Pair[1].Delay: 0 != 1\n"
              "Ends[0].Delay: 0 != 1\n"
              "Ends[1].Delay: 0 != 1\n"
              "Numbers: [] != [1]\n",
              Lines(DiffFields(a, saved)));
    EXPECT_EQ(2u, saved.Strips.size());
    EXPECT_EQ(2u, saved.Strips[1].Cels.size());
    EXPECT_EQ(2u, saved.Skies.size());

    Reel from_definition = a;
    AlterFields(from_definition, FieldRole::FromDefinition);
    EXPECT_EQ(2u, from_definition.Strips.size());
    EXPECT_EQ(2u, from_definition.Strips[0].Cels.size());
    EXPECT_EQ(2u, from_definition.Skies.size());
}

// A role other than Saved on a member with rows of its own covers the whole member: with FromDefinition every field of
// Template and of each element of Skies is altered, the saved, the derived and the ones from the definition alike
TEST(FieldTable, ARoleCoversTheWholeMember)
{
    const Reel a = MakeReel();
    Reel from_definition = a;
    AlterFields(from_definition, FieldRole::FromDefinition);
    EXPECT_EQ("Strips[0].CelCount: 2 != 3\n"
              "Strips[0].Cels[0].Reserved: 0 != 1\n"
              "Strips[0].Cels[1].Reserved: 0 != 1\n"
              "Strips[1].CelCount: 2 != 3\n"
              "Strips[1].Cels[0].Reserved: 0 != 1\n"
              "Strips[1].Cels[1].Reserved: 0 != 1\n"
              "Pair[0].Reserved: 0 != 1\n"
              "Pair[1].Reserved: 0 != 1\n"
              "Ends[0].Reserved: 0 != 1\n"
              "Ends[1].Reserved: 0 != 1\n"
              "Template.Count: 1 != 2\n"
              "Template.Ratio: 2 != 3\n"
              "Skies[0].Tint: 0 != 1\n"
              "Skies[0].Width: 0 != 1\n"
              "Skies[0].Room: 0 != 1\n"
              "Skies[1].Tint: 0 != 1\n"
              "Skies[1].Width: 0 != 1\n"
              "Skies[1].Room: 0 != 1\n",
              Lines(DiffFields(a, from_definition)));

    // Saved leaves them as they are (AlterReachesEveryElementAndKeepsTheLength); Transient, no row's, alters nothing
    Reel transient = a;
    AlterFields(transient, FieldRole::Transient);
    EXPECT_EQ("", Lines(DiffFields(a, transient)));
}

// A struct with a table that is a map's value has no role but the map's row's: its saved fields are altered
TEST(FieldTable, AMapsValueWithATableAltersItsSavedFields)
{
    std::unordered_map<int, Cel> cels;
    FieldValue<std::unordered_map<int, Cel>>::Alter(cels);
    ASSERT_EQ(1u, cels.size());
    EXPECT_EQ(1, cels.begin()->second.Delay);
    EXPECT_EQ(0, cels.begin()->second.Reserved);
}

// The character's definition: each row names its own member, and the operations reach every one (the saved rows, and
// those the definition gives: the script name, the properties and the event tables)
TEST(FieldTable, CharacterDefHasARowPerField)
{
    CharacterDef a;
    CharacterDef b;
    EXPECT_TRUE(FieldsAreDistinct(a));
    EXPECT_EQ("", Lines(DiffFields(a, b)));
    AlterFields(b);
    AlterFields(b, FieldRole::FromDefinition);
    EXPECT_EQ(CharacterDef::Fields().Count, DiffFields(a, b).size()) << Lines(DiffFields(a, b));
    EXPECT_EQ(1, b.Baseline - a.Baseline);
    EXPECT_EQ(1, b.get_item_quantity(1));
}

// The plain entities' definitions (PLAN.md 5.1a step 3): the rows by role are those of the save code of each entity's
// live copy (Engine/game/save/savegame_blocks.cpp); the engine's tests GameEntities.Every...FieldIsRestored check
// them against it
TEST(FieldTable, InventoryItemDefHasARowPerField)
{
    ExpectWholeTable<InventoryItemDef>(6, 4, 0);
}

TEST(FieldTable, MouseCursorDefHasARowPerField)
{
    ExpectWholeTable<MouseCursorDef>(6, 2, 0);
}

TEST(FieldTable, ViewDefsHaveARowPerField)
{
    ExpectWholeTable<ViewFrameDef>(7, 1, 0);
    ExpectWholeTable<ViewLoopDef>(1, 2, 0);
    ExpectWholeTable<ViewDef>(1, 1, 0);
}

// A view's loops and their frames are compared and altered frame by frame: the saved fields are the frames', the
// counts and the loops' flags are the definition's, and the lists keep their lengths
TEST(FieldTable, ViewLoopsCompareTheirFrames)
{
    ViewDef a;
    a.Initialize(2);
    a.Loops[1].Initialize(2);
    ViewDef b = a;
    EXPECT_EQ("", Lines(DiffFields(a, b)));
    b.Loops[1].Frames[1].ReservedForFuture[1] = 3;
    EXPECT_EQ("Loops[1].Frames[1].ReservedForFuture: [0, 0] != [0, 3]\n", Lines(DiffFields(a, b)));

    ViewDef saved = a;
    AlterFields(saved);
    // 7 saved fields in each of the two frames
    EXPECT_EQ(14u, DiffFields(a, saved).size()) << Lines(DiffFields(a, saved));
    EXPECT_EQ(0u, Lines(DiffFields(a, saved)).find("Loops[1].Frames[0].Sprite: 0 != 1\n"));

    ViewDef from_definition = a;
    AlterFields(from_definition, FieldRole::FromDefinition);
    EXPECT_EQ("LoopCount: 2 != 3\n"
              "Loops[0].FrameCount: 0 != 1\n"
              "Loops[0].Flags: 0 != 1\n"
              "Loops[1].FrameCount: 2 != 3\n"
              "Loops[1].Flags: 0 != 1\n"
              "Loops[1].Frames[0].ReservedForFuture: [0, 0] != [1, 1]\n"
              "Loops[1].Frames[1].ReservedForFuture: [0, 0] != [1, 1]\n",
              Lines(DiffFields(a, from_definition)));
    EXPECT_EQ(2u, from_definition.Loops.size());
    EXPECT_EQ(2u, from_definition.Loops[1].Frames.size());
}

TEST(FieldTable, AudioDefsHaveARowPerField)
{
    ExpectWholeTable<AudioClipDef>(0, 10, 0);
    ExpectWholeTable<AudioClipTypeDef>(2, 2, 0);
}

TEST(FieldTable, DialogDefsHaveARowPerField)
{
    ExpectWholeTable<DialogOptionDef>(2, 1, 0);
    ExpectWholeTable<DialogDef>(1, 5, 0);
}

// A dialog's options are altered option by option, and the list keeps its length
TEST(FieldTable, DialogsAlterTheirOptions)
{
    DialogDef a;
    a.Options.resize(2);
    DialogDef saved = a;
    AlterFields(saved);
    EXPECT_EQ("Options[0].Text: \"\" != \"~\"\n"
              "Options[0].Flags: 0 != 1\n"
              "Options[1].Text: \"\" != \"~\"\n"
              "Options[1].Flags: 0 != 1\n",
              Lines(DiffFields(a, saved)));
    DialogDef from_definition = a;
    AlterFields(from_definition, FieldRole::FromDefinition);
    EXPECT_EQ(2u, from_definition.Options.size());
    EXPECT_EQ(5u + 2u * 1u, DiffFields(a, from_definition).size()) << Lines(DiffFields(a, from_definition));
}

TEST(FieldTable, FontDefHasARowPerField)
{
    ExpectWholeTable<FontDef>(0, 13, 0);
}

namespace
{

const ScriptEventSchema kTwoEvents = {{
    {"OnClick", 0},
    {"OnFrameEvent", 1},
}};

// A table with a schema of two events: the module "room.asc", a function for the first event and none for the second
ScriptEventTable MakeEventTable()
{
    ScriptEventTable events(&kTwoEvents);
    events.SetScriptModule("room.asc");
    events.SetHandler(0, "oKey_Click");
    return events;
}

// A list of handlers without a schema: the module "room.asc" and two functions
ScriptEventHandlers MakeEventHandlers()
{
    std::vector<ScriptEventHandler> handlers;
    handlers.emplace_back(String("hDoor_Look"));
    handlers.emplace_back(String("hDoor_Use"));
    ScriptEventHandlers events;
    events.SetScriptModule("room.asc");
    events.SetHandlers(handlers);
    return events;
}

// An event table equals a copy, also one in which the engine has looked up a handler, and differs from one with another
// module, another function name or altered; the altered table comes back from its stored form
template <typename Events>
void ExpectEventTableValue(const Events &a)
{
    using Value = FieldValue<Events>;
    Events checked = a;
    EXPECT_TRUE(Value::Equal(a, checked));
    checked.GetHandler(0).SetChecked(false);
    EXPECT_TRUE(Value::Equal(a, checked));

    Events other_module = a;
    other_module.SetScriptModule("other.asc");
    EXPECT_FALSE(Value::Equal(a, other_module));
    Events other_function = a;
    other_function.SetHandler(1, "other_function");
    EXPECT_FALSE(Value::Equal(a, other_function));

    Events altered = a;
    Value::Alter(altered);
    EXPECT_FALSE(Value::Equal(a, altered));
    EXPECT_EQ(a.GetHandlers().size(), altered.GetHandlers().size());

    RecordSchema schema;
    const ValueShape shape = Value::Shape(schema);
    const std::vector<uint8_t> bytes = ValueBytes(altered);
    RecordInput record(bytes);
    Events read = a;
    Value::Read(read, record, shape);
    EXPECT_TRUE(record.Ok()) << record.Error().GetCStr();
    EXPECT_TRUE(Value::Equal(altered, read)) << Value::Print(read).GetCStr();
}

} // namespace

// An event table's value is its script module and its function names, in order: not whether the engine found the
// functions in the script (game/script_event_fields.h)
TEST(FieldTable, AnEventTableIsItsModuleAndFunctionNames)
{
    ExpectEventTableValue(MakeEventTable());
    ExpectEventTableValue(MakeEventHandlers());
    EXPECT_STREQ("[\"room.asc\", \"oKey_Click\", \"\"]",
                 FieldValue<ScriptEventTable>::Print(MakeEventTable()).GetCStr());

    ScriptEventHandlers altered = MakeEventHandlers();
    FieldValue<ScriptEventHandlers>::Alter(altered);
    EXPECT_STREQ("[\"room.asc~\", \"hDoor_Look~\", \"hDoor_Use~\"]",
                 FieldValue<ScriptEventHandlers>::Print(altered).GetCStr());
}

// A table without handlers is altered in its module alone
TEST(FieldTable, AnEventTableWithoutHandlersAltersItsModule)
{
    const ScriptEventTable table{};
    ScriptEventTable altered_table = table;
    FieldValue<ScriptEventTable>::Alter(altered_table);
    EXPECT_FALSE(FieldValue<ScriptEventTable>::Equal(table, altered_table));
    EXPECT_STREQ("[\"~\"]", FieldValue<ScriptEventTable>::Print(altered_table).GetCStr());

    const ScriptEventHandlers handlers{};
    ScriptEventHandlers altered_handlers = handlers;
    FieldValue<ScriptEventHandlers>::Alter(altered_handlers);
    EXPECT_FALSE(FieldValue<ScriptEventHandlers>::Equal(handlers, altered_handlers));
    EXPECT_STREQ("[\"~\"]", FieldValue<ScriptEventHandlers>::Print(altered_handlers).GetCStr());
}

// Every value type with a stored form comes back from a record: a base, numbers of every width and sign, enums, floating
// point, texts, points, a rectangle, a size, vectors (of bytes, of numbers, of texts, of records), arrays, maps, a set,
// a nested record. The fields of the other roles are not in the record: the object read keeps its own.
TEST(FieldRecord, EveryValueTypeMakesARoundTrip)
{
    Stored saved = MakeStored();
    AlterFields(saved);
    saved.Fixed[2] = -70000;
    saved.Name = "Roger";
    saved.Bytes = {0, 255, 7};
    saved.Map[-3] = "minus three";
    saved.Tokens.insert("two");
    saved.CelMap[5].Delay = 9;
    Stored read = MakeStored();
    EXPECT_EQ("", ReadBlock(WriteBlock(saved), read));
    EXPECT_EQ("", Lines(DiffFields(saved, read)));
    EXPECT_EQ(UINT64_MAX, read.Large);
    EXPECT_EQ(2u, read.Cels.size());

    Stored other_roles = saved;
    AlterFields(other_roles, FieldRole::FromDefinition);
    AlterFields(other_roles, FieldRole::Derived);
    AlterFields(other_roles, FieldRole::Transient);
    Stored read_again = MakeStored();
    EXPECT_EQ("", ReadBlock(WriteBlock(other_roles), read_again));
    EXPECT_EQ("", Lines(DiffFields(saved, read_again)));
    EXPECT_EQ("Cels[0].Reserved: 1 != 0\n"
              "Cels[1].Reserved: 1 != 0\n"
              "CelPair[0].Reserved: 1 != 0\n"
              "CelPair[1].Reserved: 1 != 0\n"
              "CelEnds[0].Reserved: 1 != 0\n"
              "CelEnds[1].Reserved: 1 != 0\n"
              "Width: 1 != 0\n"
              "Room: 1 != 0\n"
              "SkippedBy: 1 != 0\n"
              "Template.Count: 2 != 1\n"
              "Template.Ratio: 3 != 2\n",
              Lines(DiffFields(other_roles, read_again)));
}

// A field that the save lacks keeps the reader's value; a saved field that the reader lacks is skipped and the fields
// after it are read right; fields in another order are matched by name
TEST(FieldRecord, FieldsAreMatchedByName)
{
    ItemV1 saved;
    saved.Count = 3;
    saved.Gone = 9;
    saved.Label = "lamp";
    saved.Weight = 1.5f;
    saved.Kept = 7;
    ItemV2 read;
    read.Added = 42;
    EXPECT_EQ("", ReadBlock(WriteBlock(saved), read));
    EXPECT_EQ("lamp", std::string(read.Label.GetCStr()));
    EXPECT_EQ(3, read.Count);
    EXPECT_EQ(42, read.Added);
    EXPECT_EQ(1.5, read.Weight);
    EXPECT_EQ(7, read.Kept);
}

// An integer is read into a wider or narrower type if its value fits, and a value that does not fit is an error that
// names the field; a float is read as a double and the reverse
TEST(FieldRecord, NumbersAreReadIntoOtherWidths)
{
    ItemV1 narrow;
    narrow.Count = -300;
    narrow.Weight = 0.5f;
    ItemV2 wide;
    EXPECT_EQ("", ReadBlock(WriteBlock(narrow), wide));
    EXPECT_EQ(-300, wide.Count);
    EXPECT_EQ(0.5, wide.Weight);

    wide.Weight = 0.25;
    wide.Count = 1000;
    ItemV1 narrow_again;
    EXPECT_EQ("", ReadBlock(WriteBlock(wide), narrow_again));
    EXPECT_EQ(0.25f, narrow_again.Weight);
    EXPECT_EQ(1000, narrow_again.Count);

    ShelfV2 large;
    large.Items.resize(2);
    large.Items[1].Count = 70000;
    ShelfV1 small;
    small.Items.resize(2);
    EXPECT_EQ("Items[1].Count: 70000 does not fit", ReadBlock(WriteBlock(large), small));
}

// A field saved as a number where the reader has a text is skipped: the reader keeps its value and reads the next field
TEST(FieldRecord, AFieldOfAnotherShapeIsSkipped)
{
    NoteV1 saved;
    saved.Text = 5;
    saved.After = 6;
    NoteV2 read;
    EXPECT_EQ("", ReadBlock(WriteBlock(saved), read));
    EXPECT_EQ("mine", std::string(read.Text.GetCStr()));
    EXPECT_EQ(6, read.After);
}

// A row of another role over a member with rows of its own leaves the whole member out of the record, whatever its own
// rows say: altering it does not change the bytes
TEST(FieldRecord, ARowOfAnotherRoleWritesNothingOfItsMember)
{
    Reel reel = MakeReel();
    const std::vector<uint8_t> bytes = ValueBytes(reel);
    reel.Template.Count = 9;
    reel.Skies[0].Tint = 4;
    EXPECT_EQ(bytes, ValueBytes(reel));
    AlterFields(reel, FieldRole::FromDefinition);
    AlterFields(reel, FieldRole::Derived);
    EXPECT_EQ(bytes, ValueBytes(reel));
}

// A list of records keeps the object's length: the elements both have are read, more saved ones are skipped, more of
// the object's keep their values, and a note names the list and both counts; a fixed array the same without a note
TEST(FieldRecord, AListOfRecordsKeepsItsLength)
{
    Reel longer = MakeReel();
    longer.Strips.resize(3);
    longer.Strips[1].Cels.resize(3);
    AlterFields(longer);
    Reel read = MakeReel();
    std::string notes;
    EXPECT_EQ("", ReadBlock(WriteBlock(longer), read, &notes));
    EXPECT_EQ("Strips[1].Cels: 3 saved, 2 here\n"
              "Strips: 3 saved, 2 here\n",
              notes);
    EXPECT_EQ(2u, read.Strips.size());
    EXPECT_EQ(2u, read.Strips[1].Cels.size());
    EXPECT_EQ(1, read.Strips[1].Cels[1].Delay);
    EXPECT_EQ(1, read.Pair[1].Delay);
    EXPECT_EQ((std::vector<int>{1}), read.Numbers);

    Reel shorter = MakeReel();
    shorter.Strips.resize(1);
    AlterFields(shorter);
    Reel read_short = MakeReel();
    read_short.Strips[1].Cels[0].Delay = 8;
    notes.clear();
    EXPECT_EQ("", ReadBlock(WriteBlock(shorter), read_short, &notes));
    EXPECT_EQ("Strips: 1 saved, 2 here\n", notes);
    EXPECT_EQ(2u, read_short.Strips.size());
    EXPECT_EQ(1, read_short.Strips[0].Cels[1].Delay);
    EXPECT_EQ(8, read_short.Strips[1].Cels[0].Delay);

    PairsV2 three;
    three.Items[0].Delay = 1;
    three.Items[1].Delay = 2;
    three.Items[2].Delay = 3;
    three.After = 4;
    PairsV1 two;
    notes.clear();
    EXPECT_EQ("", ReadBlock(WriteBlock(three), two, &notes));
    EXPECT_EQ("", notes);
    EXPECT_EQ(2, two.Items[1].Delay);
    EXPECT_EQ(4, two.After);

    PairsV2 three_again;
    three_again.Items[2].Delay = 7;
    EXPECT_EQ("", ReadBlock(WriteBlock(two), three_again, &notes));
    EXPECT_EQ("", notes);
    EXPECT_EQ(1, three_again.Items[0].Delay);
    EXPECT_EQ(2, three_again.Items[1].Delay);
    EXPECT_EQ(7, three_again.Items[2].Delay);
    EXPECT_EQ(4, three_again.After);
}

// A map and a set are stored in the order of their keys, whatever the order of their buckets
TEST(FieldRecord, MapsAndSetsAreStoredInTheOrderOfTheirKeys)
{
    std::unordered_map<int, String> up;
    std::unordered_map<int, String> down;
    down.reserve(64);
    std::unordered_set<String> words_up;
    std::unordered_set<String> words_down;
    words_down.reserve(64);
    for (int i = 0; i < 20; ++i)
    {
        up[i] = String::FromFormat("%d", i);
        words_up.insert(String::FromFormat("w%d", i));
    }
    for (int i = 19; i >= 0; --i)
    {
        down[i] = String::FromFormat("%d", i);
        words_down.insert(String::FromFormat("w%d", i));
    }
    EXPECT_EQ(ValueBytes(up), ValueBytes(down));
    EXPECT_EQ(ValueBytes(words_up), ValueBytes(words_down));

    // the first item written is the smallest key
    const std::vector<uint8_t> bytes = ValueBytes(std::unordered_map<int, int>{{9, 1}, {-2, 5}, {4, 7}});
    ASSERT_LE(3u, bytes.size());
    EXPECT_EQ(3, bytes[0]);  // the count
    EXPECT_EQ(3, bytes[1]);  // -2, zigzag-encoded
    EXPECT_EQ(10, bytes[2]); // its value, 5
}

// A block cut anywhere, in the schema or in the record, is an error and never a crash; a count larger than what the
// data hold is an error before anything is allocated for it
TEST(FieldRecord, ATruncatedBlockIsAnError)
{
    Stored saved = MakeStored();
    AlterFields(saved);
    const std::vector<uint8_t> bytes = WriteBlock(saved);
    Stored whole = MakeStored();
    ASSERT_EQ("", ReadBlock(bytes, whole));
    for (size_t size = 0; size < bytes.size(); ++size)
    {
        const std::vector<uint8_t> prefix(bytes.begin(), bytes.begin() + size);
        Stored read = MakeStored();
        EXPECT_NE("", ReadBlock(prefix, read)) << "a prefix of " << size << " bytes of " << bytes.size();
    }

    std::vector<uint8_t> huge;
    {
        RecordOutput record(huge);
        RecordSchema schema;
        AddRecordType<Tally>(schema);
        record.WriteSchema(schema);
        record.WriteCount(uint64_t(1) << 40);
        record.WriteInt(1);
    }
    Tally tally;
    EXPECT_EQ("Counts: a count of 1099511627776, more than the data hold", ReadBlock(huge, tally));
    EXPECT_TRUE(tally.Counts.empty());
}

// A schema prints a line per type and per field, and prints the same after a write and a read
TEST(FieldRecord, SchemaPrintsItsTypes)
{
    RecordSchema schema;
    AddRecordType<Sample>(schema);
    const std::string expected = "Sample\n"
                                 "    Kind: Kind\n"
                                 "    Number: Int\n"
                                 "    Small: Int\n"
                                 "    Letter: Int\n"
                                 "    Flag: Int\n"
                                 "    Colour: Int\n"
                                 "    Name: String\n"
                                 "    Anchor: List<Float>\n"
                                 "    List: List<Int>\n"
                                 "    Map: Map<Int, Int>\n"
                                 "    Fixed: List<Int>\n"
                                 "    Corners: List<List<Int>>\n"
                                 "    Nested: Part\n"
                                 "Kind\n"
                                 "    Flow: Int\n"
                                 "Part\n"
                                 "    Count: Int\n"
                                 "    Ratio: Float\n";
    EXPECT_EQ(expected, schema.Print().GetCStr());

    std::vector<uint8_t> bytes;
    RecordOutput out(bytes);
    out.WriteSchema(schema);
    RecordInput in(bytes);
    ASSERT_TRUE(in.ReadSchema());
    EXPECT_EQ(expected, in.GetSchema().Print().GetCStr());
    EXPECT_EQ(0u, in.Remaining());
}

// Two objects have equal saved fields exactly when their records are the same bytes
TEST(FieldRecord, SavedFieldsAreEqualWhenTheBytesAre)
{
    const auto expect = [](const auto &a, const auto &b, bool equal)
    {
        EXPECT_EQ(equal, SavedFieldsEqual(a, b));
        EXPECT_EQ(equal, ValueBytes(a) == ValueBytes(b));
    };
    const Stored stored = MakeStored();
    expect(stored, MakeStored(), true);
    Stored saved = MakeStored();
    AlterFields(saved);
    expect(stored, saved, false);
    Stored other_roles = MakeStored();
    AlterFields(other_roles, FieldRole::FromDefinition);
    AlterFields(other_roles, FieldRole::Derived);
    AlterFields(other_roles, FieldRole::Transient);
    expect(stored, other_roles, true);
    Stored map_saved = MakeStored();
    map_saved.CelMap[1].Delay = 1;
    Stored map_reserved = MakeStored();
    map_reserved.CelMap[1].Reserved = 1;
    expect(map_saved, map_reserved, false);
    map_reserved.CelMap[1].Delay = 1;
    expect(map_saved, map_reserved, true);

    const Reel reel = MakeReel();
    Reel delay = MakeReel();
    delay.Strips[1].Cels[0].Delay = 2;
    expect(reel, delay, false);
    Reel longer = MakeReel();
    longer.Strips[0].Cels.resize(3);
    expect(reel, longer, false);
    Reel sky = MakeReel();
    sky.Skies[0].Tint = 3;
    expect(reel, sky, true);
}

// A saved point in time has no stored form: the schema names the field
TEST(FieldRecord, ASavedFieldWithoutAStoredFormIsFound)
{
    RecordSchema session;
    AddRecordType<Session>(session);
    EXPECT_STREQ("Session.Until", FirstUnstorableField(session).GetCStr());
    RecordSchema stored;
    AddRecordType<Stored>(stored);
    EXPECT_STREQ("", FirstUnstorableField(stored).GetCStr());
}

// A block can hold a part of a record: the fields it lists are read back and the reader keeps its values for the
// others. One struct can be whole in one block and a part in another.
TEST(FieldRecord, APartOfARecordIsReadAsTheWhole)
{
    ItemV2 item;
    item.Label = "lamp";
    item.Count = 3;
    item.Added = 4;
    item.Weight = 5.5;
    item.Kept = 6;
    const auto count_and_kept = [](const char *name) { return String(name) == "Count" || String(name) == "Kept"; };

    std::vector<uint8_t> bytes;
    {
        RecordOutput record(bytes);
        RecordSchema whole;
        AddRecordType<ItemV2>(whole);
        record.WriteSchema(whole);
        WriteRecord(item, record);

        RecordSchema part;
        const RecordType &type = AddRecordTypePart<ItemV2>(part, count_and_kept);
        EXPECT_EQ(2u, type.Fields.size());
        record.WriteSchema(part);
        WriteRecord(item, record, type);
    }

    // one reader, which reads the second schema in place of the first
    RecordInput in(bytes);
    ItemV2 read_whole;
    EXPECT_EQ("", ReadFromInput(in, read_whole));
    EXPECT_EQ("", Lines(DiffFields(item, read_whole)));

    ItemV2 read_part;
    AlterFields(read_part);
    const ItemV2 altered = read_part;
    EXPECT_EQ("", ReadFromInput(in, read_part));
    EXPECT_EQ(0u, in.Remaining());
    EXPECT_EQ(3, read_part.Count);
    EXPECT_EQ(6, read_part.Kept);
    EXPECT_EQ(altered.Label, read_part.Label);
    EXPECT_EQ(altered.Added, read_part.Added);
    EXPECT_EQ(altered.Weight, read_part.Weight);
}

// No two tables of this file and of the game's definitions have the same name, but the versions of one record type
TEST(FieldRecord, EveryTableHasANameOfItsOwn)
{
    std::vector<std::string> names = {
        Part::Fields().Name,
        Kind::Fields().Name,
        Sample::Fields().Name,
        Look::Fields().Name,
        Entity::Fields().Name,
        Session::Fields().Name,
        Cel::Fields().Name,
        Strip::Fields().Name,
        Reel::Fields().Name,
        Stored::Fields().Name,
        ItemV1::Fields().Name,
        ShelfV1::Fields().Name,
        NoteV1::Fields().Name,
        PairsV1::Fields().Name,
        Tally::Fields().Name,
        AudioClipDef::Fields().Name,
        AudioClipTypeDef::Fields().Name,
        CharacterDef::Fields().Name,
        DialogOptionDef::Fields().Name,
        DialogDef::Fields().Name,
        FontDef::Fields().Name,
        InventoryItemDef::Fields().Name,
        MouseCursorDef::Fields().Name,
        RoomOptions::Fields().Name,
        RoomEdges::Fields().Name,
        RoomObjectBase::Fields().Name,
        RoomHotspotDef::Fields().Name,
        RoomObjectDef::Fields().Name,
        RoomRegionDef::Fields().Name,
        RoomWalkableAreaDef::Fields().Name,
        RoomWalkBehindDef::Fields().Name,
        ViewFrameDef::Fields().Name,
        ViewLoopDef::Fields().Name,
        ViewDef::Fields().Name,
    };
    std::sort(names.begin(), names.end());
    const auto same = std::adjacent_find(names.begin(), names.end());
    EXPECT_EQ(names.end(), same) << *same;

    EXPECT_STREQ(ItemV1::Fields().Name, ItemV2::Fields().Name);
    EXPECT_STREQ(ShelfV1::Fields().Name, ShelfV2::Fields().Name);
    EXPECT_STREQ(NoteV1::Fields().Name, NoteV2::Fields().Name);
    EXPECT_STREQ(PairsV1::Fields().Name, PairsV2::Fields().Name);
}
