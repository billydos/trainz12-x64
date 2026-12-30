#pragma once

#include <jet/DynamicArray.h>

namespace Jet::GL {

// Display::VideoMode and VideoFormat as exchanged with RenderSystem's selector.
struct VideoMode {
    unsigned width, height, colorBits, frequency;
};

struct VideoFormat {
    unsigned id, auxiliary, colorBits, depthBits, stencilBits, alphaBits, samples, flags;
};

using Modes = Array<VideoMode, 20>;
using Formats = Array<VideoFormat, 20>;
JET_LAYOUT32(sizeof(VideoMode) == 0x10 && sizeof(VideoFormat) == 0x20);
JET_LAYOUT32(sizeof(Modes) == 0xc && sizeof(Formats) == 0xc);

void InstallModeSlots(void** table, bool xterm);

}  // namespace Jet::GL
