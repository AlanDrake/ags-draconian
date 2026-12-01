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
// Contract C3 (docs/refactor/PLAN.md): a script links against the engine by name. Two files say which
// names exist, and this test compares them:
//   - Editor/AGS.Editor/Resources/agsdefns.sh, the script API header: the compiler turns each `import`
//     declaration into an import name ("Character::Say^101", "Character::get_Baseline^0", "mouse");
//   - Engine/test/data/script_exports.txt, the names the engine registers (kept current by
//     ScriptExports.MatchSnapshot in engine_full_test).
// The header is compiled in every configuration a game project can choose (script API level with its
// compatibility level, the strictness switches, the compiler's extensions) and the import names of all of
// them are taken together. Three checks follow, each a function over plain data:
//   - every import name resolves against the registered names;
//   - an attribute that is `readonly` in every configuration that declares it has no registered setter;
//   - every registered name is the target of an import.
// The names that fail a check today are in Engine/test/data/script_api_drift.txt, each under a reason. The
// list is exact: a name that no longer fails its check must be taken out of it.
//
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "data/data_helpers.h"
#include "gtest/gtest.h"
#include "preproc/preprocessor.h"
#include "script/cc_common.h"
#include "script/cc_compiledscript.h"
#include "script/cc_internallist.h"
#include "script/cc_symboltable.h"
#include "script/cs_compiler.h"
#include "script/cs_message_handler.h"
#include "script/cs_parser.h"

using namespace AGS;
using namespace AGS::Common;

namespace
{

using NameSet = std::set<std::string>;

// ---------------------------------------------------------------------------------------------------------
// The checks: names in, findings out
// ---------------------------------------------------------------------------------------------------------

// The name of a function without its argument count ("Foo^2" is "Foo")
std::string NameWithoutArgs(const std::string &name)
{
    return name.substr(0, name.find('^'));
}

// The registered name that an import links to, or an empty string. The engine's rule is
// ScriptSymbolsMap::GetIndexOfAny (Engine/script/systemimports.cpp), for an import name made by the
// compiler: the exact name, else the name without its "^N".
std::string LinkTarget(const NameSet &registered, const std::string &import_name)
{
    if (registered.count(import_name) > 0)
        return import_name;
    const std::string without_args = NameWithoutArgs(import_name);
    if (registered.count(without_args) > 0)
        return without_args;
    return std::string();
}

// The imports that link to nothing
NameSet DeclaredNotRegistered(const NameSet &imports, const NameSet &registered)
{
    NameSet found;
    for (const std::string &name : imports)
    {
        if (LinkTarget(registered, name).empty())
            found.insert(name);
    }
    return found;
}

// The registered names that no import links to
NameSet RegisteredNotDeclared(const NameSet &registered, const NameSet &imports)
{
    NameSet targets;
    for (const std::string &name : imports)
    {
        const std::string target = LinkTarget(registered, name);
        if (!target.empty())
            targets.insert(target);
    }
    NameSet found;
    std::set_difference(registered.begin(), registered.end(), targets.begin(), targets.end(),
                        std::inserter(found, found.end()));
    return found;
}

// An attribute and the name of its setter ("Character::set_Baseline", "Character::seti_Parameter"), without
// the argument count
struct AttributeSetter
{
    std::string Attribute;
    std::string Setter;
};

// The registered names that are the setter of a readonly attribute
NameSet ReadonlyWithSetter(const std::vector<AttributeSetter> &readonly_attributes, const NameSet &registered)
{
    NameSet found;
    for (const AttributeSetter &attribute : readonly_attributes)
    {
        for (const std::string &name : registered)
        {
            if (NameWithoutArgs(name) == attribute.Setter)
                found.insert(name);
        }
    }
    return found;
}

// ---------------------------------------------------------------------------------------------------------
// The list of exceptions
// ---------------------------------------------------------------------------------------------------------

const char *const kSectionNoCompile = "header does not compile";
const char *const kSectionDeclared = "declared, not registered";
const char *const kSectionReadonly = "readonly with a setter";
const char *const kSectionRegistered = "registered, not declared";

// Section -> name -> reason
using DriftList = std::map<std::string, std::map<std::string, std::string>>;

std::string Trim(const std::string &text)
{
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return std::string();
    return text.substr(first, text.find_last_not_of(" \t\r\n") + 1 - first);
}

// "## section" starts a section, "# text" lines are the reason of the names that follow them, a name is a
// line. The comment lines directly before a name are its reason; blank lines end nothing.
DriftList ParseDriftList(const std::string &text)
{
    DriftList list;
    std::string section;
    std::string reason;
    bool last_was_comment = false;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);)
    {
        line = Trim(line);
        if (line.empty())
            continue;
        if (line.compare(0, 3, "## ") == 0)
        {
            section = Trim(line.substr(3));
            reason.clear();
            last_was_comment = false;
        }
        else if (line[0] == '#')
        {
            reason = last_was_comment ? reason + " " + Trim(line.substr(1)) : Trim(line.substr(1));
            last_was_comment = true;
        }
        else
        {
            list[section][line] = reason;
            last_was_comment = false;
        }
    }
    return list;
}

// What a check found against what the list holds for it. Its implicit move may allocate (the sets).
// NOLINTNEXTLINE(bugprone-exception-escape)
struct ListDifference
{
    NameSet NotListed; // fails the check and is not in the list
    NameSet Stale;     // is in the list and passes the check
};

ListDifference CompareWithList(const NameSet &found, const std::map<std::string, std::string> &listed)
{
    ListDifference diff;
    for (const std::string &name : found)
    {
        if (listed.count(name) == 0)
            diff.NotListed.insert(name);
    }
    for (const auto &entry : listed)
    {
        if (found.count(entry.first) == 0)
            diff.Stale.insert(entry.first);
    }
    return diff;
}

// ---------------------------------------------------------------------------------------------------------
// Compiling the header
// ---------------------------------------------------------------------------------------------------------

// One configuration, as far as the header can tell: the macros that agscc defines (Compiler/compiler.cpp,
// Compile()) from a project's script API level, compatibility level and options. A synthetic configuration is
// one that no project can have; it compiles a branch of the header that the real ones do not reach.
struct Configuration
{
    std::string Name;   // the same for the two settings of the switches
    size_t ApiLevel;    // index in kScriptAPISourceNames: the macros SCRIPT_API_ of this level and below
    size_t CompatLevel; // the macros SCRIPT_COMPAT_ of this level and above
    bool Switches;      // STRICT, STRICT_STRINGS, STRICT_AUDIO, NEW_DIALOGOPTS_API, NEW_KEYINPUT_API
    bool Extensions;    // the compiler's SCRIPT_EXT_ macros
    bool Synthetic;
    size_t ApiOff; // the level of which the macro SCRIPT_API_ stays undefined, or kLevelCount
    // Declarations put before the header: the header uses an enum below the level that declares it
    // (eKeyMod by Game::SimulateKeyPress at v350, declared from v360), which does not compile where the
    // macro of the declaring level is the one left undefined
    const char *Prelude = "";
};

const size_t kLevelCount = sizeof(kScriptAPISourceNames) / sizeof(kScriptAPISourceNames[0]);

size_t LevelIndex(const char *name)
{
    for (size_t level = 0; level < kLevelCount; ++level)
    {
        if (std::string(kScriptAPISourceNames[level].Name) == name)
            return level;
    }
    return kLevelCount;
}

// Real: each level with the compatibility level of the same name, and the highest level with the lowest
// compatibility level. Synthetic, which the header needs for the branches that it keeps for the levels under
// v400 (the old forms of functions after #else, the #ifndef blocks), where it does not compile as it is: the
// compiler's extensions undefined, which the compiler of this repository never does but which the header
// tests, and every level's macro but one defined. Each with the switches all defined and all undefined.
std::vector<Configuration> Configurations()
{
    const size_t last = kLevelCount - 1;
    std::vector<Configuration> configs;
    for (const bool switches : {true, false})
    {
        for (size_t level = 0; level < kLevelCount; ++level)
        {
            configs.push_back({kScriptAPISourceNames[level].Name, level, level, switches, true, false, kLevelCount});
        }
        configs.push_back({"highest level, lowest compatibility", last, 0, switches, true, false, kLevelCount});
        configs.push_back(
            {"highest level, lowest compatibility, no extensions", last, 0, switches, false, true, kLevelCount});
        configs.push_back({std::string(kScriptAPISourceNames[last].Name) + ", no extensions", last, last, switches,
                           false, true, kLevelCount});
        const std::pair<const char *, const char *> without[] = {
            {"v360", "enum eKeyMod { eKeyModNone = 0 };\n"},
            {"v36026", "enum InputType { eInputNone = 0 };\n"},
            {"v361", ""},
            {"v362", "enum SortDirection { eSortNoDirection = 0, eSortAscending = 1, eSortDescending = 2 };\n"},
            {"v363", "enum HitTestOptions { eHit_Any = 0, eHit_Interactable = 1 };\n"}};
        for (const auto &off : without)
        {
            configs.push_back({std::string("highest level but ") + off.first, last, 0, switches, true, true,
                               LevelIndex(off.first), off.second});
        }
    }
    return configs;
}

// Everything one compilation of the header tells. Its implicit move may allocate (the set and the map).
// NOLINTNEXTLINE(bugprone-exception-escape)
struct HeaderImports
{
    std::string Error; // set when the header does not compile; the rest is then empty
    NameSet Imports;
    // The attributes declared readonly in this configuration, by the name of the attribute
    std::map<std::string, std::string> ReadonlySetters;
    // The attributes declared with a setter in this configuration
    NameSet WritableAttributes;
};

// Compiles the header as agscc does, with an empty script after it, and keeps the names of the imports that
// no code uses
HeaderImports CompileHeader(const std::string &header, const Configuration &config)
{
    Preprocessor::Preprocessor pp;
    pp.DefineMacro("AGS_NEW_STRINGS", "1");
    pp.DefineMacro("AGS_SUPPORTS_IFVER", "1");
    if (config.Switches)
    {
        pp.DefineMacro("STRICT", "1");
        pp.DefineMacro("STRICT_STRINGS", "1");
        pp.DefineMacro("STRICT_AUDIO", "1");
        pp.DefineMacro("NEW_DIALOGOPTS_API", "1");
        pp.DefineMacro("NEW_KEYINPUT_API", "1");
    }
    pp.DefineMacro("UNICODE", "1");
    if (config.Extensions)
    {
        std::vector<std::string> extensions;
        ccGetExtensions(extensions);
        for (const std::string &extension : extensions)
            pp.DefineMacro(("SCRIPT_EXT_" + extension).c_str(), "1");
    }
    for (size_t level = 0; level < kLevelCount; ++level)
    {
        if (level <= config.ApiLevel && level != config.ApiOff)
            pp.DefineMacro((std::string("SCRIPT_API_") + kScriptAPISourceNames[level].Name).c_str(), "1");
        if (level >= config.CompatLevel)
            pp.DefineMacro((std::string("SCRIPT_COMPAT_") + kScriptAPISourceNames[level].Name).c_str(), "1");
    }

    const std::string text = std::string(pp.Preprocess(config.Prelude + header, "agsdefns.sh").GetCStr()) +
                             pp.Preprocess("", "Script.asc").GetCStr();
    const uint64_t options =
        (config.Switches ? 0 : SCOPT_OLDSTRINGS) | SCOPT_UTF8 | SCOPT_RTTI | SCOPT_RTTIOPS | SCOPT_KEEPUNUSEDIMPORTS;

    ccCompiledScript scrip(true);
    SymbolTable symt;
    SectionList sections;
    MessageHandler mh;
    cc_compile(text, options, scrip, symt, sections, mh);
    HeaderImports result;
    if (mh.HasError())
    {
        result.Error = "line " + std::to_string(mh.GetError().Lineno) + ": " + mh.GetError().Message;
        return result;
    }

    for (const std::string &name : scrip.imports)
    {
        if (!name.empty())
            result.Imports.insert(name);
    }
    for (const SymbolTableEntry &entry : symt.entries)
    {
        if (!entry.AttributeD)
            continue;
        if (entry.AttributeD->Setter != kKW_NoSymbol)
        {
            result.WritableAttributes.insert(entry.Name);
            continue;
        }
        // The compiler declares no setter for a readonly attribute: its name is the getter's with "set"
        // for "get" ("Struct::get_Name", "Struct::geti_Name")
        std::string setter = symt.entries.at(entry.AttributeD->Getter).Name;
        const size_t at = setter.find("::get");
        if (at != std::string::npos)
            setter.replace(at, 5, "::set");
        result.ReadonlySetters[entry.Name] = setter;
    }
    return result;
}

// What the header declares over all the configurations. Its implicit move may allocate (the set and the map).
// NOLINTNEXTLINE(bugprone-exception-escape)
struct HeaderData
{
    size_t ConfigCount = 0;
    // The real configurations in which the header does not compile, with the error. Their imports are not in
    // the union.
    std::map<std::string, std::string> Failed;
    NameSet Imports;
    // Readonly in every configuration that declares the attribute
    std::vector<AttributeSetter> ReadonlyAttributes;
    std::string Error;
};

std::string ReadFile(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
        text.erase(0, 3);
    return text;
}

HeaderData CompileHeaderInEveryConfiguration()
{
    HeaderData data;
    const std::string header = ReadFile(SCRIPT_API_HEADER);
    if (header.empty())
    {
        data.Error = std::string("missing header ") + SCRIPT_API_HEADER;
        return data;
    }
    std::map<std::string, std::string> readonly_setters;
    NameSet writable;
    for (const Configuration &config : Configurations())
    {
        const HeaderImports one = CompileHeader(header, config);
        ++data.ConfigCount;
        if (!one.Error.empty())
        {
            if (config.Synthetic)
            {
                data.Error = config.Name + ": " + one.Error;
                return data;
            }
            data.Failed[config.Name] = one.Error;
            continue;
        }
        data.Imports.insert(one.Imports.begin(), one.Imports.end());
        readonly_setters.insert(one.ReadonlySetters.begin(), one.ReadonlySetters.end());
        writable.insert(one.WritableAttributes.begin(), one.WritableAttributes.end());
    }
    for (const auto &attribute : readonly_setters)
    {
        // An attribute with a setter in any configuration is not readonly in every one that declares it
        if (writable.count(attribute.first) == 0)
            data.ReadonlyAttributes.push_back({attribute.first, attribute.second});
    }
    return data;
}

const HeaderData &Header()
{
    static const HeaderData data = CompileHeaderInEveryConfiguration();
    return data;
}

NameSet ReadRegisteredNames()
{
    NameSet names;
    std::istringstream in(ReadFile(SCRIPT_EXPORTS_SNAPSHOT));
    for (std::string line; std::getline(in, line);)
    {
        // "<name> <kind> <plugin>"
        const size_t end = line.find(' ');
        if (!line.empty() && line[0] != '#')
            names.insert(line.substr(0, end));
    }
    return names;
}

std::string Listing(const NameSet &names)
{
    std::string text;
    for (const std::string &name : names)
        text += "  " + name + "\n";
    return text;
}

// A check against the list: what fails and is not listed, and what is listed and passes
void ExpectMatchesList(const char *section, const NameSet &found)
{
    const DriftList list = ParseDriftList(ReadFile(SCRIPT_API_DRIFT_LIST));
    const auto it = list.find(section);
    const std::map<std::string, std::string> none;
    const ListDifference diff = CompareWithList(found, it == list.end() ? none : it->second);
    EXPECT_TRUE(diff.NotListed.empty())
        << "These names fail the check '" << section
        << "' and are not in Engine/test/data/script_api_drift.txt (declare or register them, or list them "
           "with a reason):\n"
        << Listing(diff.NotListed);
    EXPECT_TRUE(diff.Stale.empty()) << "These names are in Engine/test/data/script_api_drift.txt under '" << section
                                    << "' and no longer fail the check (remove them from the list):\n"
                                    << Listing(diff.Stale);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------
// The checks over made-up names
// ---------------------------------------------------------------------------------------------------------

TEST(ScriptApiHeader, ImportLinksByTheExactNameOrByTheNameWithoutArgs)
{
    const NameSet registered = {"Foo::Bar^2", "Foo::get_Size", "mouse"};
    EXPECT_EQ(LinkTarget(registered, "Foo::Bar^2"), "Foo::Bar^2");
    EXPECT_EQ(LinkTarget(registered, "Foo::Bar^3"), "");
    EXPECT_EQ(LinkTarget(registered, "Foo::Bar"), "");
    EXPECT_EQ(LinkTarget(registered, "Foo::get_Size^0"), "Foo::get_Size");
    EXPECT_EQ(LinkTarget(registered, "Foo::get_Size"), "Foo::get_Size");
    EXPECT_EQ(LinkTarget(registered, "mouse"), "mouse");
    EXPECT_EQ(LinkTarget(registered, "Foo::Baz^0"), "");
}

TEST(ScriptApiHeader, DeclaredNotRegisteredFindsTheImportsThatLinkToNothing)
{
    const NameSet registered = {"Foo::Bar^2", "Foo::get_Size"};
    const NameSet imports = {"Foo::Bar^2", "Foo::Bar^3", "Foo::get_Size^0", "Foo::set_Size^1", "Gone^0"};
    EXPECT_EQ(DeclaredNotRegistered(imports, registered), (NameSet{"Foo::Bar^3", "Foo::set_Size^1", "Gone^0"}));
    EXPECT_TRUE(DeclaredNotRegistered(NameSet{"Foo::Bar^2"}, registered).empty());
}

TEST(ScriptApiHeader, RegisteredNotDeclaredFindsTheNamesNoImportLinksTo)
{
    const NameSet registered = {"Foo::Bar^2", "Foo::Bar^3", "Foo::get_Size", "Foo::set_Size", "Dead"};
    // "Foo::Bar^3" is declared as "Foo::Bar^3", "Foo::get_Size" through "Foo::get_Size^0"
    const NameSet imports = {"Foo::Bar^3", "Foo::get_Size^0", "Foo::Bar^4"};
    EXPECT_EQ(RegisteredNotDeclared(registered, imports), (NameSet{"Dead", "Foo::Bar^2", "Foo::set_Size"}));
    EXPECT_TRUE(RegisteredNotDeclared(NameSet{"Foo::get_Size"}, imports).empty());
}

TEST(ScriptApiHeader, ReadonlyWithSetterFindsTheRegisteredSettersOfReadonlyAttributes)
{
    const NameSet registered = {"Foo::get_Size", "Foo::set_Size", "Foo::get_Name", "Foo::seti_Item^1",
                                "Foo::set_Other"};
    const std::vector<AttributeSetter> readonly = {
        {"Foo::Size", "Foo::set_Size"}, {"Foo::Name", "Foo::set_Name"}, {"Foo::Item", "Foo::seti_Item"}};
    EXPECT_EQ(ReadonlyWithSetter(readonly, registered), (NameSet{"Foo::set_Size", "Foo::seti_Item^1"}));
    EXPECT_TRUE(ReadonlyWithSetter({}, registered).empty());
}

TEST(ScriptApiHeader, ListIsReadBySectionsWithTheReasonOfEachName)
{
    const DriftList list = ParseDriftList("## registered, not declared\n"
                                          "# first reason\n"
                                          "# goes on\n"
                                          "A::one\n"
                                          "\n"
                                          "A::two\n"
                                          "# second reason\r\n"
                                          "B::three\r\n"
                                          "## readonly with a setter\n"
                                          "C::four\n");
    ASSERT_EQ(list.size(), 2u);
    const auto &registered = list.at("registered, not declared");
    ASSERT_EQ(registered.size(), 3u);
    EXPECT_EQ(registered.at("A::one"), "first reason goes on");
    EXPECT_EQ(registered.at("A::two"), "first reason goes on");
    EXPECT_EQ(registered.at("B::three"), "second reason");
    EXPECT_EQ(list.at("readonly with a setter").at("C::four"), "");
}

TEST(ScriptApiHeader, ListMustMatchWhatTheCheckFindsExactly)
{
    const std::map<std::string, std::string> listed = {{"A", "x"}, {"B", "x"}};
    ListDifference diff = CompareWithList(NameSet{"B", "C"}, listed);
    EXPECT_EQ(diff.NotListed, NameSet{"C"});
    EXPECT_EQ(diff.Stale, NameSet{"A"});
    diff = CompareWithList(NameSet{"A", "B"}, listed);
    EXPECT_TRUE(diff.NotListed.empty());
    EXPECT_TRUE(diff.Stale.empty());
}

// ---------------------------------------------------------------------------------------------------------
// The compiler's option that keeps the names
// ---------------------------------------------------------------------------------------------------------

TEST(ScriptApiHeader, UnusedImportsAreBlankedUnlessKept)
{
    const std::string script = "import int Used(int a);\n"
                               "import void Unused(int a, int b);\n"
                               "int Call() { return Used(1); }\n";
    NameSet kept[2];
    for (int keep = 0; keep < 2; ++keep)
    {
        ccCompiledScript scrip(true);
        MessageHandler mh;
        cc_compile(script, keep ? SCOPT_KEEPUNUSEDIMPORTS : 0u, scrip, mh);
        ASSERT_FALSE(mh.HasError()) << mh.GetError().Message;
        for (const std::string &name : scrip.imports)
        {
            if (!name.empty())
                kept[keep].insert(name);
        }
    }
    EXPECT_EQ(kept[0], (NameSet{"Used^1"}));
    EXPECT_EQ(kept[1], (NameSet{"Used^1", "Unused^2"}));
}

// ---------------------------------------------------------------------------------------------------------
// The header against the registered names
// ---------------------------------------------------------------------------------------------------------

// Every conditional of the header tests a macro that a configuration sets. A macro of another kind would
// decide a branch that no configuration compiles in one of its two states.
TEST(ScriptApiHeader, TestedMacrosAreTheOnesTheConfigurationsSet)
{
    const std::string header = ReadFile(SCRIPT_API_HEADER);
    ASSERT_FALSE(header.empty()) << "missing header " << SCRIPT_API_HEADER;

    NameSet configured = {"STRICT", "STRICT_STRINGS", "STRICT_AUDIO", "NEW_DIALOGOPTS_API", "NEW_KEYINPUT_API"};
    std::vector<std::string> extensions;
    ccGetExtensions(extensions);
    for (const std::string &extension : extensions)
        configured.insert("SCRIPT_EXT_" + extension);
    for (const ScriptAPISourceName &level : kScriptAPISourceNames)
    {
        configured.insert(std::string("SCRIPT_API_") + level.Name);
        configured.insert(std::string("SCRIPT_COMPAT_") + level.Name);
    }

    NameSet unknown;
    std::istringstream in(header);
    for (std::string line; std::getline(in, line);)
    {
        const std::string text = Trim(line);
        for (const char *directive : {"#ifdef ", "#ifndef ", "#if ", "#elif "})
        {
            if (text.compare(0, std::string(directive).size(), directive) != 0)
                continue;
            const std::string rest = Trim(text.substr(std::string(directive).size()));
            const std::string macro = rest.substr(0, rest.find_first_of(" \t/"));
            if (configured.count(macro) == 0)
                unknown.insert(macro);
        }
    }
    EXPECT_TRUE(unknown.empty()) << "agsdefns.sh tests macros that no configuration of this test sets (add the "
                                    "configurations to Configurations()):\n"
                                 << Listing(unknown);
}

TEST(ScriptApiHeader, HeaderCompilesInEveryConfiguration)
{
    const HeaderData &data = Header();
    ASSERT_TRUE(data.Error.empty()) << data.Error;
    EXPECT_EQ(data.ConfigCount, Configurations().size());
    EXPECT_GT(data.Imports.size(), 1000u);
    NameSet failed;
    std::string errors;
    for (const auto &entry : data.Failed)
    {
        failed.insert(entry.first);
        errors += "  " + entry.first + ": " + entry.second + "\n";
    }
    SCOPED_TRACE("the header does not compile in:\n" + errors);
    ExpectMatchesList(kSectionNoCompile, failed);
}

TEST(ScriptApiHeader, EveryImportIsRegistered)
{
    ASSERT_TRUE(Header().Error.empty()) << Header().Error;
    const NameSet registered = ReadRegisteredNames();
    ASSERT_GT(registered.size(), 1000u) << "missing list " << SCRIPT_EXPORTS_SNAPSHOT;
    ExpectMatchesList(kSectionDeclared, DeclaredNotRegistered(Header().Imports, registered));
}

TEST(ScriptApiHeader, ReadonlyAttributesHaveNoSetter)
{
    ASSERT_TRUE(Header().Error.empty()) << Header().Error;
    const NameSet registered = ReadRegisteredNames();
    ASSERT_GT(registered.size(), 1000u) << "missing list " << SCRIPT_EXPORTS_SNAPSHOT;
    EXPECT_FALSE(Header().ReadonlyAttributes.empty());
    ExpectMatchesList(kSectionReadonly, ReadonlyWithSetter(Header().ReadonlyAttributes, registered));
}

TEST(ScriptApiHeader, RegisteredNamesAreDeclared)
{
    ASSERT_TRUE(Header().Error.empty()) << Header().Error;
    const NameSet registered = ReadRegisteredNames();
    ASSERT_GT(registered.size(), 1000u) << "missing list " << SCRIPT_EXPORTS_SNAPSHOT;
    ExpectMatchesList(kSectionRegistered, RegisteredNotDeclared(registered, Header().Imports));
}

TEST(ScriptApiHeader, EveryNameOfTheListHasAReason)
{
    const DriftList list = ParseDriftList(ReadFile(SCRIPT_API_DRIFT_LIST));
    ASSERT_FALSE(list.empty()) << "missing list " << SCRIPT_API_DRIFT_LIST;
    NameSet without_reason;
    for (const auto &section : list)
    {
        EXPECT_TRUE(section.first == kSectionNoCompile || section.first == kSectionDeclared ||
                    section.first == kSectionReadonly || section.first == kSectionRegistered)
            << "unknown section '" << section.first << "'";
        for (const auto &entry : section.second)
        {
            if (entry.second.empty())
                without_reason.insert(section.first + ": " + entry.first);
        }
    }
    EXPECT_TRUE(without_reason.empty()) << "names without a reason:\n" << Listing(without_reason);
}
