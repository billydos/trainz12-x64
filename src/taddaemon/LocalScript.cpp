#include "LocalScript.h"
#include "LocalConfig.h"
#include "LocalPackages.h"

#include <windows.h>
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
ScriptCompiler compiler = nullptr;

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

enum class Use { Type, Cast, IsClass, Construct, Variable, Call };
struct Reference { View name; Use use; unsigned line; };
struct Method { std::string result; unsigned flags; bool defined; };

struct Class {
    unsigned specifiers = 0;
    std::vector<View> bases;
    std::set<View> members;
    std::map<std::string, Method, std::less<>> methods;
    std::vector<Reference> references;
};

struct Source {
    fs::path path;
    std::string bytes; // Own the storage for all symbol views until linking finishes.
    std::vector<std::string> includes;
    std::map<View, Class> classes;
};

// 425BC0, productions at 5DD458/5DD5B0. Parse declarations and bodies, not VM code.
struct Parser : Scanner {
    View file;
    bool declarationsOnly = false;
    Class* current = nullptr;
    std::vector<std::set<View>> scopes;
    std::string result;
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

    std::string Type(Use use = Use::Type)
    {
        if (Identifier()) {
            if (!declarationsOnly) current->references.push_back({token, use, line});
        } else if (!Primitive()) Error();
        std::string name(token);
        Next();
        if (Array()) { Next(); name += "[]"; }
        return name;
    }

    void Declare(View name)
    {
        auto& scope = scopes.empty() ? current->members : scopes.back();
        if (!scope.insert(name).second) Error("Variable " + std::string(name) + " already declared in this scope");
    }

    // 428860: literal return values must match the declared type, without implicit promotion.
    View LiteralType() const
    {
        if (!Literal() || token.starts_with('\'')) return {};
        if (token.starts_with('"')) return "string";
        if (token == "true" || token == "false") return "bool";
        return token.find('.') == token.npos ? "int" : "float";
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
                if (Take("cast")) { Require("<"); Type(Use::Cast); Require(">"); }
                else if (token == "(") {
                    Scanner after = *this;
                    after.Next();
                    if (!after.Primitive()) break;
                    Next(); Type(); Require(")");
                } else Next();
            }
            if (Take("(")) { Expression(depth + 1, true); Require(")"); }
            else if (Take("new")) {
                const bool primitive = Primitive();
                if (!Identifier() && !primitive) Error();
                const View name = token;
                Next();
                if (name == "object") Error("cannot new unnamed object");
                if (Take("(")) {
                    if (primitive && name != "string") Error("cannot new type " + std::string(name));
                    if (!Take(")")) Error("constructors not yet supported");
                    if (!primitive) current->references.push_back({name, Use::Construct, line});
                } else {
                    Require("[");
                    if (!primitive) current->references.push_back({name, Use::Type, line});
                    const auto literal = LiteralType();
                    Scanner after = *this;
                    after.Next();
                    if (!literal.empty() && literal != "int" && after.token == "]")
                        Error("non-integral expression for new[]");
                    Expression(depth + 1, true);
                    Require("]");
                }
            } else if (Identifier()) {
                const auto refLine = line;
                const auto name = Name();
                if (token == "(") {
                    if (name != "inherited") current->references.push_back({name, Use::Call, refLine});
                } else if (std::none_of(scopes.begin(), scopes.end(), [name](const auto& s) { return s.contains(name); }))
                    current->references.push_back({name, Use::Variable, refLine});
            } else if (Literal() || token == "me" || token == "null") {
                if (token == "me" && (current->specifiers & 4)) Error("me keyword invalid in static");
                Next();
                if (token == "=") Error("illegal l-value for assignment");
            } else Error();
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
                    else if (Take("isclass")) {
                        Require("(");
                        current->references.push_back({Name(), Use::IsClass, line});
                        Require(")");
                    }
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

    void Variables(unsigned depth, View name, bool define = false)
    {
        for (;;) {
            Declare(name);
            if (Take("=")) Expression(depth, false, false);
            else if (define) Error("define variable '" + std::string(name) + "' must have a const assignment");
            if (!Take(",")) break;
            name = Name();
        }
        Require(";");
    }

    void Block(unsigned depth)
    {
        Require("{");
        if (depth) scopes.emplace_back();
        bool endsWithReturn = false;
        while (!Take("}")) {
            endsWithReturn = token == "return";
            Statement(depth + 1);
        }
        if (depth) scopes.pop_back();
        else if (result != "void" && !endsWithReturn) Error("expecting return type of " + result);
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
            else if (Take("return")) {
                const auto literal = LiteralType();
                Scanner after = *this;
                after.Next();
                if ((result == "void") != (token == ";") ||
                    (!literal.empty() && after.token == ";" && literal != result))
                    Error("return type mismatch, expecting " + result);
                if (token != ";") Expression(depth, true);
            }
            else {
                Scanner after = *this;
                after.Next();
                if (Identifier() && after.token == ":") { Next(); Next(); Statement(depth + 1); return; }
                if (Primitive() || (Identifier() && (after.Identifier() || after.Array()))) {
                    Type(); Variables(depth, Name()); return;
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
        result = Type();
        const auto name = Name();
        if (!Take("(")) {
            if (spec & 0x15e) Error("member declaration has invalid specifiers");
            Variables(0, name, (spec & 128) != 0);
            return;
        }
        if ((spec & 0x1c4) || (spec & 18) == 18) Error("Function has illegal declaration specifiers");
        if ((spec & 16) && result != "void") Error("thread function must return void");
        scopes.emplace_back();
        std::string signature(name);
        signature += '(';
        if (!Take(")")) {
            do {
                const auto type = Type();
                if (type == "void" && token == ")" && signature.back() == '(') break;
                signature += type;
                signature += ',';
                Declare(Name());
            } while (Take(","));
            Require(")");
        }
        signature += ')';
        const bool body = !Take(";");
        auto [it, first] = current->methods.try_emplace(std::move(signature), Method{result, spec, body});
        if (!first) {
            auto& previous = it->second;
            if (previous.defined || !body) Error("Function " + std::string(name) + " already declared");
            if (previous.result != result) Error("Function differs only by return type");
            if (previous.flags != spec) Error("Function specifiers differ from prototype");
            previous.defined = true;
        }
        if (body && declarationsOnly) {
            // The core is precompiled; when configured the real compiler checks the main body.
            Require("{");
            unsigned braces = 1;
            while (braces) {
                if (token.empty() || token == "include") Error();
                if (Take("{")) ++braces;
                else if (Take("}")) --braces;
                else Next();
            }
        } else if (body) Block(0);
        scopes.pop_back();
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
            const auto [it, inserted] = out.classes.try_emplace(Name());
            if (!inserted) Error("Class " + std::string(it->first) + " has already been declared");
            auto& type = it->second;
            current = &type;
            type.specifiers = spec;
            if (Take("isclass")) do { type.bases.emplace_back(Name()); } while (Take(","));
            Require("{");
            while (!Take("}")) Member();
            Require(";");
        } while (!token.empty());
    }
};

using Sources = std::map<std::string, Source, std::less<>>;

// Only names observed in a direct directory enumeration can become compiler inputs.
// The compiler also receives those names as plain Windows file names in its staging directory.
bool SourceName(View file)
{
    if (!file.ends_with(".gs") || file.size() <= 3 || (!Letter(file.front()) && !Digit(file.front())) ||
        file.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_. -") != file.npos) return false;
    const auto stem = file.substr(0, file.find('.'));
    return !stem.ends_with(' ') && !OneOf(stem, {"con", "aux", "prn", "nul"}) &&
        !(stem.size() == 4 && Digit(stem.back()) && OneOf(stem.substr(0, 3), {"com", "lpt"}));
}

void IndexDirectory(Sources& files, const fs::path& directory)
{
    if (GetFileAttributesW(directory.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
        throw ScriptError{"Unable to read script directory"};
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (_wcsicmp(entry.path().extension().c_str(), L".gs")) continue;
        const auto attributes = GetFileAttributesW(entry.path().c_str());
        if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) throw ScriptError{"Unable to read script source file"};
        if (attributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const auto [it, first] = files.try_emplace(Lower(entry.path().filename().string()));
        if (first) it->second.path = entry.path();
    }
}

// Only the shipped scripts directory is immutable. Never cache an edited source or a KUID dependency.
Sources& SystemScripts(const fs::path& privateRoot)
{
    static thread_local fs::path indexed;
    static thread_local Sources files;
    const auto directory = privateRoot.parent_path() / "scripts";
    if (indexed != directory) {
        indexed.clear();
        files.clear();
        if (fs::exists(directory)) IndexDirectory(files, directory);
        indexed = directory;
    }
    return files;
}

void Load(View file, Source& source, bool declarationsOnly)
{
    if (!source.classes.empty()) return;
    if (!SourceName(file) || fs::hard_link_count(source.path) != 1 ||
        !LocalAsset::ReadFileBytes(source.path, source.bytes) || source.bytes.find('\0') != source.bytes.npos)
        throw ScriptError{"Unable to read script source file '" + std::string(file) + "'"};
    try {
        Parser{Scanner{source.bytes, {}}, file, declarationsOnly}.Parse(source);
    } catch (const ScriptError&) {
        source.includes.clear();
        source.classes.clear();
        throw;
    }
}

enum Kind : unsigned { Trackside = 1, Vehicle = 2, Signal = 4 };

struct Translation {
    Sources& files;
    Sources& libraries;
    Sources& system;
    View primary;
    std::vector<ScriptSource>* inputs;
    std::set<const Source*> imported;
    std::map<View, const Class*> classes;
    std::map<View, unsigned> resolved;
    std::vector<std::pair<View, const Source*>> dependencies;

    void Import(View filename, Source& source, bool core = false, unsigned depth = 0)
    {
        if (!imported.insert(&source).second) return;
        if (depth > 128) throw ScriptError{"Stack overflow; code nested too deep."};
        Load(filename, source, core || (compiler && filename == primary));
        if (inputs) inputs->push_back({filename, source.bytes});
        for (const auto& file : source.includes) {
            if (auto local = files.find(file); local != files.end()) Import(file, local->second, false, depth + 1);
            else if (auto dep = libraries.find(file); dep != libraries.end()) {
                if (!imported.contains(&dep->second)) dependencies.emplace_back(file, &dep->second);
                Import(file, dep->second, false, depth + 1);
            } else if (auto base = system.find(file); base != system.end()) Import(file, base->second, true, depth + 1);
            else throw ScriptError{"Could not read file " + file};
        }
        for (const auto& [name, type] : source.classes)
            if (!classes.emplace(name, &type).second)
                throw ScriptError{"Class " + std::string(name) + " has already been declared"};
    }

    // 419790/423E10: only symbols in the recursive include closure can supply a base class.
    unsigned Resolve(View name, unsigned depth = 0)
    {
        if (depth > 128) throw ScriptError{"Stack overflow; code nested too deep."};
        const auto it = classes.find(name);
        if (it == classes.end())
            throw ScriptError{"Class " + std::string(name) + " has not been declared"};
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
                if (parent->second->specifiers & 4) throw ScriptError{"Cannot extend static class " + std::string(base)};
                if (parent->second->specifiers & 8) throw ScriptError{"Cannot extend final class " + std::string(base)};
            }
            kind |= Resolve(base, depth + 1);
        }
        return entry->second = kind;
    }

    void Ancestors(const Class& type, std::set<const Class*>& seen, unsigned depth = 0) const
    {
        if (depth > 128) throw ScriptError{"Stack overflow; code nested too deep."};
        for (auto base : type.bases) {
            const auto* parent = classes.at(base);
            if (seen.insert(parent).second) Ancestors(*parent, seen, depth + 1);
        }
    }

    // 420BD0, 4212D0, 422200..422FD0: bind names after declarations, including forward references.
    void Bind(View filename, const Class& type) const
    {
        std::set<const Class*> scope;
        Ancestors(type, scope);
        for (const auto* parent : scope) {
            for (const auto& [signature, method] : parent->methods)
                if ((method.flags & 8) && type.methods.contains(signature))
                    throw ScriptError{"Cannot override final function"};
        }
        scope.insert(&type);
        for (const auto& ref : type.references) {
            const auto found = classes.find(ref.name);
            const auto error = [&](std::string message) {
                throw ScriptError{std::string(filename) + "(" + std::to_string(ref.line) + ") : " + message};
            };
            if (ref.use == Use::Call) {
                const auto prefix = std::string(ref.name) + "(";
                if (std::none_of(scope.begin(), scope.end(), [&](const Class* c) {
                        const auto it = c->methods.lower_bound(prefix);
                        return it != c->methods.end() && it->first.starts_with(prefix);
                    })) error("function " + std::string(ref.name) + " not declared");
            } else if (ref.use == Use::Variable) {
                if (std::any_of(scope.begin(), scope.end(), [&](const Class* c) { return c->members.contains(ref.name); }))
                    continue;
                if (found == classes.end()) error("variable " + std::string(ref.name) + " not declared");
                else if (!(found->second->specifiers & 4)) error("class " + std::string(ref.name) + " is not static");
            } else if (found == classes.end()) {
                const auto name = std::string(ref.name);
                if (ref.use == Use::IsClass) error("class " + name + " not declared for .isclass operator");
                if (ref.use == Use::Cast) error("class " + name + " not defined");
                if (ref.use == Use::Construct) error("cannot find class " + name + " in this translation unit");
                error("object<" + name + "> not declared");
            } else if (ref.use == Use::Construct && (found->second->specifiers & 0x44))
                error("cannot new static or game class");
        }
    }
};

// 4C43F0: the three ancestry tests run in this order and compare in both directions.
void CheckKind(View tags, unsigned kind)
{
    const bool vehicle = HasToken(tags, "TR") && HasToken(tags, "TV");
    const bool signal = HasToken(tags, "?WA");
    const bool trackside = vehicle || signal || HasToken(tags, "TO");
    const auto mismatch = [kind](bool expected, unsigned bit) {
        return expected != ((kind & bit) != 0);
    };
    if (mismatch(vehicle, Vehicle)) throw ScriptError{"Script class does not match asset kind (vehicle)."};
    if (mismatch(trackside, Trackside)) throw ScriptError{"Script class does not match asset kind (trackside)."};
    if (mismatch(signal, Signal)) throw ScriptError{"Script class does not match asset kind (signal)."};
}

bool Validate(const fs::path& directory, LocalConfig& config, const fs::path& privateRoot)
{
    // 4BB400/4C27A0: default class precedes path folding. A leading '/' selects a system library.
    if (config.script.empty() || config.script.starts_with('/')) return true;
    const View stem = View(config.script).substr(0, config.script.rfind('.'));
    const auto primary = Lower(stem) + ".gs";
    const View name = config.className.empty() ? stem : View(config.className);

    // 4C35BF: validate every direct child source. Never open a path taken from script text.
    Sources files, libraries;
    IndexDirectory(files, directory);
    const auto main = files.find(primary);
    if (main == files.end()) throw ScriptError{"Unable to locate primary script source file '" + primary + "'"};
    if (config.record.build >= 2.9f) {
        for (const auto& id : config.scriptIncludes) {
            const auto path = InstalledPackageDirectory(privateRoot, id);
            if (!path.empty()) IndexDirectory(libraries, path);
        }
    }
    auto& system = SystemScripts(privateRoot);
    std::vector<ScriptSource> inputs;
    unsigned kind = 0;
    for (auto& [file, source] : files) {
        Translation unit{files, libraries, system, primary, compiler && file == primary ? &inputs : nullptr};
        unit.Import(file, source);
        for (const auto& [symbol, type] : source.classes) {
            const auto flags = unit.Resolve(symbol);
            if (file == primary && name == symbol) kind = flags;
            if (!compiler || file != primary) unit.Bind(file, type);
        }
        for (const auto& [library, dependency] : unit.dependencies) {
            for (const auto& [symbol, type] : dependency->classes) {
                unit.Resolve(symbol);
                if (!unit.inputs) unit.Bind(library, type);
            }
        }
    }
    if (!main->second.classes.contains(name)) throw ScriptError{"Unable to link compiled script class."};
    CheckKind(config.record.text6c, kind);
    if (!compiler) return true;
    config.scriptCompiled = compiler(privateRoot, inputs, config);
    return config.scriptCompiled;
}

}  // namespace

void SetLocalScriptCompiler(ScriptCompiler callback) { compiler = callback; }

bool ValidateLocalScript(const std::filesystem::path& directory, LocalConfig& config,
                         const std::filesystem::path& privateRoot)
{
    config.scriptCompiled = false;
    try {
        return Validate(directory, config, privateRoot);
    } catch (ScriptError& error) {
        config.errors.push_back(std::move(error.message));
    } catch (const std::filesystem::filesystem_error& error) {
        config.errors.emplace_back(error.what());
    }
    return false;
}

}  // namespace Trainz
