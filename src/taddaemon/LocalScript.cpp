#include "LocalScript.h"
#include "LocalConfig.h"

#include <algorithm>
#include <initializer_list>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace Trainz {
namespace {
namespace fs = std::filesystem;
using View = std::string_view;

using LocalAsset::Lower;

struct ScriptError { std::string message; };

// 424DE0: keywords and class names are case-sensitive; source file names are not.
bool Letter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool Digit(char c) { return c >= '0' && c <= '9'; }

bool OneOf(View word, std::initializer_list<View> words)
{
    return std::find(words.begin(), words.end(), word) != words.end();
}

constexpr View whitespace = " \t\r\n\v\f";

struct Scanner {
    View rest, token;
    unsigned line = 1;

    char At(size_t i) const { return i < rest.size() ? rest[i] : '\0'; }

    void Skip(size_t n)
    {
        const auto text = rest.substr(0, n);
        line += static_cast<unsigned>(std::count(text.begin(), text.end(), '\n'));
        rest.remove_prefix(text.size());
    }

    void Next()
    {
        for (;;) {
            Skip(rest.find_first_not_of(whitespace));
            if (rest.starts_with("//")) Skip(rest.find('\n'));
            else if (rest.starts_with("/*")) {
                const auto end = rest.find("*/", 2);
                Skip(end == View::npos ? rest.size() : end + 2);
            } else break;
        }
        if (rest.empty()) { token = {}; return; }
        const char c = rest.front();
        size_t n = 1;
        if (Letter(c)) {
            while (Letter(At(n)) || Digit(At(n))) ++n;
        } else if (c == '"' || c == '\'') {
            while (n < rest.size() && At(n) != c) {
                if (At(n) == '\\') ++n;
                ++n;
            }
            if (n < rest.size() && (c == '"' || n > 1)) ++n;
            else n = 1;
        } else if (rest.starts_with("0x") || rest.starts_with("0X")) {
            n = 2;
            while (Digit(At(n)) || (At(n) >= 'A' && At(n) <= 'F') || (At(n) >= 'a' && At(n) <= 'f')) ++n;
            if (n == 2) n = 1;
        } else if (Digit(c) || (c == '.' && Digit(At(1)))) {
            while (Digit(At(n))) ++n;
            if (c == '.' || At(n) == '.') {
                if (c != '.') ++n;
                while (Digit(At(n))) ++n;
                if (At(n) == 'f') ++n;
            }
        } else if (c == '[') {
            const auto end = rest.find_first_not_of(whitespace, 1);
            if (end != View::npos && rest[end] == ']') n = end + 1;
        } else if (OneOf(rest.substr(0, 2), {"<<", ">>", "++", "--", "<=", ">=", "==", "!="})) n = 2;
        token = rest.substr(0, n);
        Skip(n);
    }

    bool Take(View value)
    {
        if (token != value) return false;
        Next();
        return true;
    }

    bool Array() const { return token.starts_with('[') && token.ends_with(']'); }
    bool Primitive() const { return OneOf(token, {"void", "bool", "int", "float", "string", "object"}); }
    bool Literal() const
    {
        return OneOf(token, {"true", "false"}) || (!token.empty() && (Digit(token.front()) ||
            (token.size() > 1 && OneOf(token.substr(0, 1), {".", "\"", "'"}))));
    }
    bool Identifier() const
    {
        return !token.empty() && Letter(token.front()) && !Primitive() && !OneOf(token, {
            "break", "case", "continue", "default", "else", "for", "goto", "if", "null", "return", "switch",
            "while", "and", "or", "true", "false", "class", "include", "define", "static", "public", "native",
            "final", "thread", "game", "secured", "size", "isclass", "copy", "new", "me", "cast", "wait", "on"});
    }
};

struct Class {
    unsigned specifiers = 0;
    std::vector<std::string> bases;
};

struct Source {
    std::vector<std::string> includes;
    std::map<std::string, Class, std::less<>> classes;
};

// 425BC0, productions at 5DD458/5DD5B0. Parse declarations and bodies, not VM code.
struct Parser : Scanner {
    View file;
    unsigned loops = 0;
    struct Labels { bool hasCase = false, hasDefault = false, hasOn = false; };
    Labels* selection = nullptr;
    Labels* wait = nullptr;

    [[noreturn]] void Error(std::string message = "parse error") const
    {
        const auto number = std::to_string(line);
        throw ScriptError{std::string(file) + "(" + number + ") : " + message + ", line " + number};
    }

    void Require(View value) { if (!Take(value)) Error(); }
    View Name()
    {
        if (!Identifier()) Error();
        const auto name = token;
        Next();
        return name;
    }

    bool Type()
    {
        const bool isVoid = token == "void";
        if (!Primitive() && !Identifier()) Error();
        Next();
        if (!Array()) return isVoid;
        Next();
        return false;
    }

    unsigned Specifiers()
    {
        unsigned flags = 0;
        for (;;) {
            // Bit values from 4262E2..42632D.
            if (Take("public")) flags |= 1;
            else if (Take("native")) flags |= 2;
            else if (Take("static")) flags |= 4;
            else if (Take("final")) flags |= 8;
            else if (Take("thread")) flags |= 16;
            else if (Take("game")) flags |= 64;
            else if (Take("define")) flags |= 128;
            else if (Take("secured")) flags |= 256;
            else return flags;
        }
    }

    void Arguments(unsigned depth)
    {
        if (!Take(")")) {
            Expression(depth, true);
            Require(")");
        }
    }

    // The binary precedence levels have the same acceptance language without code generation.
    void Expression(unsigned depth, bool comma = false, bool assign = true)
    {
        if (depth > 128) Error("parser stack overflow");
        bool unary = true;
        for (;;) {
            while (OneOf(token, {"+", "-", "!", "~", "++", "--", "cast", "("})) {
                if (Take("cast")) { Require("<"); Type(); Require(">"); }
                else if (token == "(") {
                    Scanner after = *this;
                    after.Next();
                    if (!after.Primitive()) break;
                    Next(); Type(); Require(")");
                } else Next();
            }
            if (Take("(")) { Expression(depth + 1, true); Require(")"); }
            else if (Take("new")) {
                if (!Identifier() && !Primitive()) Error();
                Next();
                if (Take("(")) Arguments(depth + 1);
                else { Require("["); Expression(depth + 1, true); Require("]"); }
            } else if (Identifier() || Literal() || token == "me" || token == "null") Next();
            else Error();
            for (;;) {
                if (Take("(")) Arguments(depth + 1);
                else if (Take("[")) {
                    if (Take(",")) Expression(depth + 1);
                    else {
                        Expression(depth + 1);
                        if (Take(",") && token != "]") Expression(depth + 1);
                    }
                    Require("]");
                } else if (Take(".")) {
                    if (Take("size")) { Require("("); Require(")"); }
                    else if (Take("isclass")) { Require("("); Name(); Require(")"); }
                    else if (Take("copy")) { Require("("); Expression(depth + 1); Require(")"); }
                    else Name();
                } else if (!Take("++") && !Take("--")) break;
            }
            if (comma && Take(",")) unary = true;
            else if (assign && unary && Take("=")) continue;
            else if (OneOf(token, {"or", "and", "|", "^", "&", "==", "!=", "<", ">", "<=", ">=",
                                    "<<", ">>", "+", "-", "*", "/", "%"})) { unary = false; Next(); }
            else break;
        }
    }

    void Variables(unsigned depth, bool define = false)
    {
        for (;;) {
            if (Take("=")) Expression(depth, false, false);
            else if (define) Error("define variable must have a const assignment");
            if (!Take(",")) break;
            Name();
        }
        Require(";");
    }

    void Block(unsigned depth)
    {
        Require("{");
        while (!Take("}")) Statement(depth + 1);
    }

    void Statement(unsigned depth)
    {
        if (depth > 128) Error("parser stack overflow");
        if (Take(";")) return;
        if (token == "{") { Block(depth); return; }
        if (OneOf(token, {"if", "while", "for", "switch", "wait"})) {
            const auto command = token;
            Next();
            Require("(");
            if (command == "for") {
                for (int i = 0; i < 2; ++i) {
                    if (token != ";") Expression(depth, true);
                    Require(";");
                }
                if (token != ")") Expression(depth, true);
            } else if (command != "wait") Expression(depth, true);
            Require(")");
            if (command == "switch" || command == "wait") {
                Labels labels;
                auto& context = command == "wait" ? wait : selection;
                auto* previous = std::exchange(context, &labels);
                Block(depth);
                context = previous;
                if (command == "wait") {
                    if (!labels.hasOn) Error("wait statement must have at least 1 on statement");
                } else {
                    if (!labels.hasCase) Error("switch statement without case");
                    if (!labels.hasDefault) Error("switch statement without default");
                }
            } else if (command == "if") {
                Statement(depth + 1);
                if (Take("else")) Statement(depth + 1);
            } else {
                ++loops;
                Statement(depth + 1);
                --loops;
            }
            return;
        }
        if (Take("case")) {
            if (!selection) Error("illegal case");
            selection->hasCase = true;
            Expression(depth, false, false);
        } else if (Take("default")) {
            if (!selection) Error("illegal default");
            if (selection->hasDefault) Error("switch already has default");
            selection->hasDefault = true;
        } else if (Take("on")) {
            if (wait) wait->hasOn = true;
            for (int i = 0; i < 2; ++i) {
                if (i) Require(",");
                if (!token.starts_with('"') || !Literal()) Error("on statement requires string constant for major and minor message types");
                Next();
            }
            if (Take(",")) Expression(depth, false, false);
        } else {
            if (Take("goto")) Name();
            else if (Take("break")) { if (!selection && !loops && !wait) Error("illegal break"); }
            else if (Take("continue")) { if (!loops && !wait) Error("illegal continue"); }
            else if (Take("return")) { if (token != ";") Expression(depth, true); }
            else {
                Scanner after = *this;
                after.Next();
                if (Identifier() && after.token == ":") { Next(); Next(); Statement(depth + 1); return; }
                if (Primitive() || (Identifier() && (after.Identifier() || after.Array()))) {
                    Type(); Name(); Variables(depth); return;
                }
                Expression(depth, true);
            }
            Require(";");
            return;
        }
        Require(":");
        Statement(depth + 1);
    }

    void Member()
    {
        const unsigned spec = Specifiers();
        const bool isVoid = Type();
        Name();
        if (!Take("(")) {
            if (spec & 0x15e) Error("member declaration has invalid specifiers");
            Variables(0, (spec & 128) != 0);
            return;
        }
        if ((spec & 0x1c4) || (spec & 18) == 18) Error("Function has illegal declaration specifiers");
        if ((spec & 16) && !isVoid) Error("thread function must return void");
        if (!Take(")")) {
            const bool empty = Type() && token == ")";
            if (!empty) {
                Name();
                while (Take(",")) { Type(); Name(); }
            }
            Require(")");
        }
        if (!Take(";")) Block(0);
    }

    void Parse(Source& out)
    {
        if (rest.starts_with("\xef\xbb\xbf"))
            throw ScriptError{"'" + std::string(file) + "' appears to be UTF-8 encoded, please resave as ANSI."};
        Next();
        while (Take("include")) {
            if (!token.starts_with('"') || !Literal()) Error();
            out.includes.push_back(Lower(token.substr(1, token.size() - 2)));
            Next();
        }
        do {
            const auto spec = Specifiers();
            if (spec & 0x93) Error("Class has illegal declaration specifiers");
            Require("class");
            const auto [it, inserted] = out.classes.try_emplace(std::string(Name()));
            if (!inserted) Error("Class " + it->first + " has already been declared");
            auto& type = it->second;
            type.specifiers = spec;
            if (Take("isclass")) do { type.bases.emplace_back(Name()); } while (Take(","));
            Require("{");
            while (!Take("}")) Member();
            Require(";");
        } while (!token.empty());
    }
};

using Sources = std::map<std::string, Source, std::less<>>;

// 419790: imports contribute symbols, but are not classes defined by the primary library.
// shortcut: the native header inventory and plain local imports are a subset of the core
// library catalog. Replace this list when the shared game library resolver is available.
bool CoreFile(View file)
{
    if (file.starts_with('-')) return false; // HasToken otherwise treats this as negation.
    return HasToken(
        "asset.gs;browser.gs;buildable.gs;cabin.gs;carsignal.gs;common.gs;constructors.gs;crossing.gs;"
        "defaultlocomotivecabin.gs;dlcstore.gs;drivercharacter.gs;drivercommand.gs;drivercommands.gs;"
        "gameplaymenu.gs;gameplaymenubase.gs;gameplaymenumobile.gs;genericpassengerstation.gs;gs.gs;"
        "gstracksearch.gs;htmlbuffer.gs;image.gs;industry.gs;interface.gs;junction.gs;junctionbase.gs;"
        "kuid.gs;kuidlist.gs;library.gs;locomotive.gs;mapobject.gs;menu.gs;meshobject.gs;multiplayergame.gs;"
        "navpoints.gs;onlineaccess.gs;onlinegroup.gs;permit.gs;productfilter.gs;productqueue.gs;"
        "scenariobehavior.gs;scenerywithtrack.gs;schedule.gs;securitytoken.gs;servlet.gs;sessionvariables.gs;"
        "signal.gs;soup.gs;stringtable.gs;track.gs;trackcircuit.gs;trackmark.gs;trackside.gs;train.gs;"
        "trainz.gs;trainzassetsearch.gs;trainzgameobject.gs;trainzscript.gs;trigger.gs;turntable.gs;"
        "vehicle.gs;world.gs;world1.gs", file);
}

enum Kind : unsigned { Trackside = 1, Vehicle = 2, Signal = 4, External = 8 };

struct Translation {
    const Sources& files;
    bool externalLibraries;
    std::set<const Source*> imported;
    std::map<View, const Class*> classes;
    std::map<View, unsigned> resolved;
    bool external = false;

    void Import(const Source& source, unsigned depth = 0)
    {
        if (!imported.insert(&source).second) return;
        if (depth > 128) throw ScriptError{"Stack overflow; code nested too deep."};
        for (const auto& file : source.includes) {
            const auto it = files.find(file);
            if (it != files.end()) Import(it->second, depth + 1);
            else if (!CoreFile(file)) {
                if (!externalLibraries || file.empty() || file.find_first_of("/\\:") != file.npos)
                    throw ScriptError{"Could not read file " + file};
                external = true;
            }
        }
        for (const auto& [name, type] : source.classes)
            if (!classes.emplace(name, &type).second)
                throw ScriptError{"Class " + name + " has already been declared"};
    }

    // 423E10/42D570: follow all declared bases. Never infer an external library's hierarchy.
    unsigned Resolve(View name, unsigned depth = 0)
    {
        if (depth > 128) throw ScriptError{"Stack overflow; code nested too deep."};
        const auto it = classes.find(name);
        if (it == classes.end()) {
            // gs_native_api.tsv: Locomotive -> Vehicle -> Trackside, Signal -> Trackside.
            if (name == "Locomotive" || name == "Vehicle") return Vehicle | Trackside;
            if (name == "Signal") return Signal | Trackside;
            if (name == "CarSignal" || name == "Trackside") return Trackside;
            if (external || name == "TrackMark" || name == "Trigger") return External;
            if (OneOf(name, {"GSObject", "GameObject", "TrainzGameObject", "PropertyObject", "ModuleScript",
                             "DriverCommand", "DriverScheduleCommand", "CustomCommand", "DefaultLocomotiveCabin",
                             "SceneryWithTrack", "ScenarioBehavior", "Library", "TrainzScriptBase", "MeshObject",
                             "MapObject", "Buildable", "Cabin", "CabinData", "Industry", "Crossing", "Turntable",
                             "DriverCharacter", "Servlet", "Browser", "BrowserInterface", "CabinControl", "Asset",
                             "ProductFilter", "ProductQueue", "Soup", "KUID", "Train", "Track", "Junction"})) return 0;
            throw ScriptError{"Class " + std::string(name) + " has not been declared"};
        }
        constexpr unsigned pending = 0x80;
        auto [entry, first] = resolved.emplace(name, pending);
        if (!first) {
            if (entry->second == pending) throw ScriptError{"Class " + std::string(name) + " causes cyclic derivation"};
            return entry->second;
        }
        unsigned kind = name == "Vehicle" ? Vehicle : name == "Signal" ? Signal : name == "Trackside" ? Trackside : 0u;
        for (const auto& base : it->second->bases) {
            const auto parent = classes.find(base);
            if (parent != classes.end()) {
                if (parent->second->specifiers & 4) throw ScriptError{"Cannot extend static class " + base};
                if (parent->second->specifiers & 8) throw ScriptError{"Cannot extend final class " + base};
            }
            kind |= Resolve(base, depth + 1);
        }
        return entry->second = kind;
    }
};

// 4C43F0: the three ancestry tests run in this order and compare in both directions.
void CheckKind(View tags, unsigned kind)
{
    const bool vehicle = HasToken(tags, "TR") && HasToken(tags, "TV");
    const bool signal = HasToken(tags, "?WA");
    const bool trackside = vehicle || signal || HasToken(tags, "TO");
    const auto mismatch = [kind](bool expected, unsigned bit) {
        return expected ? !(kind & (bit | External)) : (kind & bit) != 0;
    };
    if (mismatch(vehicle, Vehicle)) throw ScriptError{"Script class does not match asset kind (vehicle)."};
    if (mismatch(trackside, Trackside)) throw ScriptError{"Script class does not match asset kind (trackside)."};
    if (mismatch(signal, Signal)) throw ScriptError{"Script class does not match asset kind (signal)."};
}

void Validate(const fs::path& directory, const LocalConfig& config)
{
    // 4BB400/4C27A0: default class precedes path folding. A leading '/' selects a system library.
    if (config.script.empty() || config.script.starts_with('/')) return;
    const View stem = View(config.script).substr(0, config.script.rfind('.'));
    const auto primary = Lower(stem) + ".gs";
    const View name = config.className.empty() ? stem : View(config.className);

    // 4C35BF: validate every direct child source. Never open a path taken from script text.
    Sources files;
    std::string bytes;
    for (const auto& entry : fs::directory_iterator(directory)) {
        const auto path = entry.path().filename();
        if (Lower(path.extension().string()) != ".gs" || entry.is_directory()) continue;
        const auto file = Lower(path.string());
        if (!LocalAsset::ReadFileBytes(entry.path(), bytes))
            throw ScriptError{"Unable to read script source file '" + file + "'"};
        Parser{Scanner{bytes, {}}, file}.Parse(files[file]);
    }
    const auto main = files.find(primary);
    if (main == files.end()) throw ScriptError{"Unable to locate primary script source file '" + primary + "'"};
    unsigned kind = 0;
    for (const auto& [file, source] : files) {
        Translation unit{files, config.hasScriptIncludes && config.record.build >= 2.9f, {}, {}, {}};
        unit.Import(source);
        for (const auto& entry : source.classes) {
            const auto flags = unit.Resolve(entry.first);
            if (file == primary && name == entry.first) kind = flags;
        }
    }
    if (!main->second.classes.contains(name)) throw ScriptError{"Unable to link compiled script class."};
    CheckKind(config.record.text6c, kind);
}

}  // namespace

bool ValidateLocalScript(const std::filesystem::path& directory, LocalConfig& config)
{
    try {
        Validate(directory, config);
        return true;
    } catch (ScriptError& error) {
        config.errors.push_back(std::move(error.message));
    } catch (const std::filesystem::filesystem_error& error) {
        config.errors.emplace_back(error.what());
    }
    return false;
}

}  // namespace Trainz
