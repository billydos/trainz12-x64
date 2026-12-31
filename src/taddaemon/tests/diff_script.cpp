#undef NDEBUG
#include "../LocalScript.h"
#include "../LocalConfig.h"

#include <windows.h>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;

void Write(const fs::path& path, std::string_view text)
{
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    assert(out.good());
}

void Exercise(const fs::path& root, const fs::path& profile)
{
    const auto scripts = profile.parent_path() / "scripts";
    assert(fs::create_directory(scripts));
    Write(scripts / "trackside.gs", "game class Trackside {};");
    Write(scripts / "vehicle.gs", "include \"trackside.gs\"\ninclude \"train.gs\"\ngame class Vehicle isclass Trackside {};");
    Write(scripts / "train.gs", "include \"locomotive.gs\"\nfinal game class Train {};");
    Write(scripts / "locomotive.gs", "include \"vehicle.gs\"\ngame class Locomotive isclass Vehicle {};");
    Write(scripts / "signal.gs", "include \"trackside.gs\"\ngame class Signal isclass Trackside {};");
    Write(scripts / "trackcircuit.gs", "include \"trackside.gs\"\ngame class TrackCircuitDetector isclass Trackside {};");
    Write(scripts / "worldcoordinate.gs", "final class WorldCoordinate {};");
    LocalConfig config;
    const auto validate = [&](std::string_view error = {}) {
        config.errors.clear();
        assert(ValidateLocalScript(root, config, profile) == error.empty());
        if (error.empty()) assert(config.errors.empty());
        else assert(!config.errors.empty() && config.errors.front().find(error) != std::string::npos);
    };
    const auto main = root / "Demo.gs", helper = root / "Base.gs";
    Write(main, "unreferenced text");
    validate();
    config.script = "Demo.gsl";
    validate("parse error");
    Write(main, R"gs(include "BASE.GS"
        // class Ignored {};
        class Demo isclass Base, Marker {
            public string[] names;
            define int limit = 3;
            public void Init(void) {
                inherited();
                int i;
                names = new string[limit];
                for (i = 0; i < names.size(); ++i) names[i] = "/* } */ \"";
                if (limit > 0 and names != null) names[0] = (string)limit;
            }
            thread void Listen() {
                wait () { on "Test", "Event", null: { break; } }
            }
        };
    )gs");
    validate("Could not read file base.gs");
    Write(helper, "include \"vehicle.gs\"\nclass Marker {}; class Base isclass Locomotive {};\n");
    validate("Script class does not match asset kind (vehicle).");
    config.record.text6c = "TR;TV;LOCO";
    validate();
    config.className = "demo";
    validate("Unable to link compiled script class.");
    config.className = "Base";
    validate("Unable to link compiled script class.");
    config.className.clear();
    Write(helper, "include \"trackside.gs\"\nclass Base isclass Trackside {}; class Marker {};");
    config.record.text6c = "TO;?WA";
    validate("Script class does not match asset kind (signal).");
    Write(helper, "include \"signal.gs\"\nclass Base isclass Signal {}; class Marker {};");
    validate();
    config.record.text6c = "SY;SCEN";
    validate("Script class does not match asset kind (trackside).");
    Write(helper, "class Marker {}; final class Base {};");
    validate("Cannot extend final class Base");
    Write(helper, "class Marker {}; class Base {};");
    validate();

    Write(main, "include \"other.gs\"\nclass Demo isclass Imported {};");
    config.scriptIncludes.push_back({31, 5, 0});
    const auto dependency = profile / "local/hash-1a/kuid 31 5";
    assert(fs::create_directories(dependency));
    Write(dependency / "other.gs", "include \"trackcircuit.gs\"\nclass Imported isclass TrackCircuitDetector {};");
    config.record.build = 2.8f;
    validate("Could not read file other.gs");
    config.record.build = 3.7f;
    validate("Script class does not match asset kind (trackside).");
    config.record.text6c = "TO";
    validate();
    Write(dependency / "other.gs", "class Different {};");
    validate("Class Imported has not been declared");
    Write(dependency / "other.gs", "class Imported {}; class Unused isclass Missing {};");
    validate("Class Missing has not been declared");
    Write(main, "include \"missing.gs\"\nclass Demo isclass Imported {};");
    validate("Could not read file missing.gs");
    config.scriptIncludes.clear();
    config.record.text6c = "SY;SCEN";
    Write(main, "include \"other.gs\"\nclass Demo {};");
    validate("Could not read file other.gs");
    Write(main, "include \"worldcoordinate.gs\"\nclass Demo { WorldCoordinate point; };");
    validate();
    Write(main, "include \"worldcoordinate.gs\"\nclass Demo isclass WorldCoordinate {};");
    validate("Cannot extend final class WorldCoordinate");
    Write(main, "class Demo isclass Vehicle {};");
    validate("Class Vehicle has not been declared");

    // Every immediate source is compiled, not just files reachable from the primary one.
    Write(main, "class Demo {};\n");
    Write(helper, "\xef\xbb\xbf" "class Base {};\n");
    validate("please resave as ANSI");
    fs::remove(helper);
    fs::create_directory(root / "nested");
    Write(root / "nested/Bad.gs", "class Bad {");
    validate();
    config.script = "nested/Bad";
    validate("Unable to locate primary script source file");
    config.script = "Demo";
    Write(main, "class Demo {};");
    config.errors.emplace_back("earlier config error");
    assert(ValidateLocalScript(root, config, profile) && config.errors.back() == "earlier config error");

    for (const char* invalid : {"class Demo {}", "class Demo { void Init() { int i = ; } };",
                                "class Demo { void Init() { if (x && y) return; } };",
                                "class Demo { void Init() { a(1,); } };", "class Demo {}; include \"gs.gs\"",
                                "class Demo { public string name = \"unclosed; };"}) {
        Write(main, invalid);
        validate("parse error");
    }
    Write(main, "class Demo { thread int Run() { return 1; } };");
    validate("thread function must return void");
    Write(main, "class Demo { void Run() { break; } };");
    validate("illegal break");
    Write(main, "class Demo isclass Other {}; class Other isclass Demo {};");
    validate("cyclic derivation");
    Write(main, "class Demo {}; class Demo {};");
    validate("already been declared");
    Write(main, "class Demo isclass Missing {};");
    validate("has not been declared");
    Write(main, R"gs(
        class Demo isclass Parent {
            public int Value(int n);
            public int Value(int n) { { int n = 1; } return n; }
            public string Value(string s) { return s; }
            void Run() { Child c = new Child(); if (c.isclass(Child)) Later(); count = Value(1); }
            void Later() {}
        };
        class Parent { int count; };
        class Child {};
    )gs");
    validate();
    const auto reject = [&](std::string_view body, std::string_view error) {
        Write(main, "class Demo { " + std::string(body) + " };");
        validate(error);
    };
    reject("Missing[] names;", "object<Missing> not declared");
    reject("void Run() { Missing item; }", "object<Missing> not declared");
    reject("void Run(Missing item) {}", "object<Missing> not declared");
    reject("void Run() { new Missing(); }", "cannot find class Missing");
    reject("void Run() { me.isclass(Missing); }", "not declared for .isclass operator");
    reject("void Run() { cast<Missing>me; }", "class Missing not defined");
    reject("void Run() { int n; int n; }", "Variable n already declared");
    reject("int n, n;", "Variable n already declared");
    reject("void Run(int n, int n) {}", "Variable n already declared");
    reject("void Run() { value = 5; }", "variable value not declared");
    reject("void Run() { { int n; } n = 5; }", "variable n not declared");
    reject("void Run() { Missing(); }", "function Missing not declared");
    reject("void Run() {} void Run(void) {}", "Function Run already declared");
    reject("void Run(); int Run() { return 1; }", "differs only by return type");
    reject("public void Run(); void Run() {}", "specifiers differ from prototype");
    reject("void Run() { new Demo(1); }", "constructors not yet supported");
    reject("void Run() { new int[1.5]; }", "non-integral expression for new[]");
    reject("void Run() { 1 = 3; }", "illegal l-value");
    reject("void Run() { return 1; }", "return type mismatch");
    reject("int Run() { return; }", "return type mismatch");
    reject("int Run() { return \"bad\"; }", "return type mismatch");
    reject("int Run() {}", "expecting return type");
    Write(main, "game class Example {}; class Demo { void Run() { new Example(); } };");
    validate("cannot new static or game class");
    Write(main, "static class Demo { void Run() { me; } };");
    validate("me keyword invalid in static");
    Write(main, "class Base { final void Run() {} }; class Demo isclass Base { void Run() {} };");
    validate("Cannot override final function");
    Write(main, "include \"../outside.gs\"\nclass Demo {};");
    validate("Could not read file");
    Write(main, "include \"C:\\\\outside.gs\"\nclass Demo {};");
    validate("Could not read file");
    Write(main, "include \"other.gse\"\nclass Demo {};");
    validate("Could not read file");
    Write(main, "class Demo { void Run() { " + std::string(500, '(') + "1; } };");
    validate("parser stack overflow");
    fs::remove(main);
    validate("Unable to locate primary script source file 'demo.gs'");
}
}  // namespace

int main()
{
    const auto root = fs::temp_directory_path() / ("Trainz-script-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    assert(fs::create_directories(root / "asset") && fs::create_directory(root / "UserData"));
    Exercise(root / "asset", root / "UserData");
    fs::remove_all(root);
    std::puts("Local script validation passed");
}
