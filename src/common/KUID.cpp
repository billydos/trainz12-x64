#include "Stream.h"

namespace Trainz {

// 585970 / 5858F0: fallback is per word, not per KUID. The author is signed 25-bit.
KUID TStream::ReadKUID()
{
    const unsigned asset = Read32(0xffffffff);
    const unsigned packed = Read32(0xffffffff);
    return {static_cast<int>(packed << 7) >> 7, static_cast<int>(asset), static_cast<int>(packed >> 25)};
}

unsigned TStream::WriteKUID(const KUID& id)
{
    Write32(id.asset);
    return Write32((id.author & 0x1ffffffu) | (static_cast<unsigned>(id.revision) << 25));
}

}  // namespace Trainz
