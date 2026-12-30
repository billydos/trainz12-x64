#pragma once

namespace Jet::ProjectorDetail {

// A plain SSE move would leave signaling NaNs untouched, unlike retail FLD/FSTP.
inline float Stored(float value)
{
#if defined(_M_IX86)
    __asm {
        fld value
        fstp value
    }
#endif
    return value;
}

}
