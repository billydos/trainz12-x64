#pragma once

#include "OSD.h"

namespace Jet {

class OSDConsole : public OSD, public Console {
public:
    OSDConsole(const PString& name, int priority);
    OSDConsole(LayerGroup* group, const PString& name, int priority);
    OSDConsole(const OSDConsole&);
    ~OSDConsole() override;
    OSDConsole& operator=(const OSDConsole&);

    void __cdecl Init(const Size& size);
    void __cdecl Init(const FontInstance& instance);
    void __cdecl Init(const PString& name);
    void __cdecl SetBackgroundColor(const Color& value);
    void __cdecl SetBackgroundColor(float red, float blue, float green);
    void __cdecl SetBackgroundOpacity(float opacity);

protected:
    void __cdecl Render() override;
    Color background;
};
JET_LAYOUT32(sizeof(OSDConsole) == 0x84);

class OSDLine : public OSD {
public:
    OSDLine(const PString& name, int priority);
    OSDLine(LayerGroup* group, const PString& name, int priority);
    OSDLine(const OSDLine&);
    ~OSDLine() override;
    OSDLine& operator=(const OSDLine&);
    void __cdecl Print(const char* format, ...);

private:
    void __cdecl Render() override;
    String text;
};
JET_LAYOUT32(sizeof(OSDLine) == 0x5c);

} // namespace Jet
