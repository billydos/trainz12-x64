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

void Exercise(const fs::path& root)
{
    LocalConfig config;
    const auto validate = [&](std::string_view error = {}) {
        config.errors.clear();
        assert(ValidateLocalScript(root, config) == error.empty());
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
    Write(helper, "class Base isclass Trackside {}; class Marker {};");
    config.record.text6c = "TO;?WA";
    validate("Script class does not match asset kind (signal).");
    Write(helper, "class Base isclass Signal {}; class Marker {};");
    validate();
    config.record.text6c = "SY;SCEN";
    validate("Script class does not match asset kind (trackside).");
    Write(helper, "class Marker {}; final class Base {};");
    validate("Cannot extend final class Base");
    Write(helper, "class Marker {}; class Base {};");
    validate();

    Write(main, "include \"other.gs\"\nclass Demo isclass Imported {};");
    config.hasScriptIncludes = true;
    config.record.build = 2.8f;
    validate("Could not read file other.gs");
    config.record.build = 3.7f;
    validate();
    config.hasScriptIncludes = false;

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
    assert(ValidateLocalScript(root, config) && config.errors.back() == "earlier config error");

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
    Write(main, "include \"../outside.gs\"\nclass Demo {};");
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
    Exercise(root);
    fs::remove_all(root);
    std::puts("Local script validation passed");
}
