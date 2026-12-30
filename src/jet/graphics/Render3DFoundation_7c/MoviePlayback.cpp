#include "MoviePlayback.h"

#include <jet/InputSystem.h>
#include <cstring>
#include <new>

namespace Jet {

UId MovieStream::MEDIASUBTYPE_AVI("E436EB88-524F-11CE-9F53-0020AF0BA770");
UId MovieStream::MEDIASUBTYPE_QTMOVIE("E436EB89-524F-11CE-9F53-0020AF0BA770");
UId MovieStream::MEDIASUBTYPE_MPEG1SYSTEM("E436EB84-524F-11CE-9F53-0020AF0BA770");
UId MovieStream::MEDIASUBTYPE_MPEG1VIDEO("E436EB86-524F-11CE-9F53-0020AF0BA770");
UId MovieStream::MEDIASUBTYPE_MPEG1VIDEOCD("E436EB85-524F-11CE-9F53-0020AF0BA770");
UId MoviePlayer::uid("5E6A9290-A0AC-4477-AA3C-D9C7A9D5CC4E");

// The exported results symbol is the array itself, despite its pointer spelling in ResultClass.
struct ResultTable {
    const char* name;
    const char* text;
};

const ResultTable MoviePlayer::resultsTable[] = {
    {"RES_AUDIO_NOT_SUPPORTED", "System could not play audio stream."},
    {"RES_GENERIC", "Unknown movie player error."},
    {"RES_FILENOTFOUND", "Movie file not found."},
    {"RES_PLAYERNOTFOUND", "Player is not found."},
    {"RES_MOVIEPLAYER_NOTSUPPORTED", "System does not support interfaces which is used by this player."},
    {"RES_UNKNOWNFORMAT", "Unknown media format."},
    {"RES_FORMAT_NOTSUPPORTED", "System does not support this media format."},
    {nullptr, nullptr}
};

MovieStream::MovieStream() = default;
MovieStream::~MovieStream() = default;
MovieJetFileReader::MovieJetFileReader() = default;
MovieJetFileReader::~MovieJetFileReader() { file.Close(); }

File::Result MovieJetFileReader::Open(const char* path)
{
    SetSubtype(path);
    return file.Open(path, File::READ, 0);
}

File::Result MovieJetFileReader::Open(const PString& base, const char* path)
{
    SetSubtype(path);
    return file.Open(base, path, File::READ, 0);
}

void MovieJetFileReader::SetSubtype(const char* path)
{
    const char* suffix = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '.' || *p == '/' || *p == '\\') suffix = p;
    }
    if (*suffix != '.') return;
    ++suffix;
    // Unrecognized extensions retain the current subtype, even on an unsuccessful open.
    if (!_stricmp(suffix, "avi")) subtype = MEDIASUBTYPE_AVI;
    else if (!_stricmp(suffix, "mpg")) subtype = MEDIASUBTYPE_MPEG1SYSTEM;
    else if (!_stricmp(suffix, "mov")) subtype = MEDIASUBTYPE_QTMOVIE;
    else if (!_stricmp(suffix, "mpv")) subtype = MEDIASUBTYPE_MPEG1VIDEO;
    else if (!_stricmp(suffix, "dat")) subtype = MEDIASUBTYPE_MPEG1VIDEOCD;
}

void MovieJetFileReader::SetMediaSubtype(const UId& id) { subtype = id; }
const UId& MovieJetFileReader::GetMediaSubtype() { return subtype; }
unsigned long MovieJetFileReader::Alignment() { return 1; }
void MovieJetFileReader::Lock() { mutex.Lock(~0UL); }
void MovieJetFileReader::Unlock() { mutex.Unlock(); }

__int64 MovieJetFileReader::Size(__int64* available)
{
    const __int64 size = file.Size();
    if (available) *available = size;
    return size;
}

int MovieJetFileReader::Read(__int64 offset, unsigned char* data, unsigned long bytes, unsigned long& read)
{
    file.Seek(static_cast<long>(offset), FILE_SEEK_SET);
    read = file.Read(data, bytes, 1);
    return 0;
}

MoviePlayer::MoviePlayer() : state(0) {}
MoviePlayer::~MoviePlayer() = default;

// MSVC no longer generates the complete-object path for abstract classes. The
// plugin constructor passes zero and supplies its own virtual base and offsets.
const int MoviePlayer::baseOffsets[] = {0, 0x10};
#pragma comment(linker, "/alternatename:?ConstructBase@MoviePlayer@Jet@@IAEXH@Z=??0MoviePlayer@Jet@@IAE@XZ")

MoviePlayer* MoviePlayer::Construct(int complete)
{
    if (complete) {
        auto* base = reinterpret_cast<unsigned char*>(this) + sizeof(void*);
        *reinterpret_cast<const int**>(base) = baseOffsets;
        ::new (base + baseOffsets[1]) ReferenceCount;
    }
    ConstructBase(0);
    return this;
}

// The base destructor is entered at the nominal virtual base, not the top of
// the player. Retail restores both tables and the displacement without running
// PluginInstance's out-of-line destructor (which would replace the second table).
extern "C" const void* const MoviePlayerPrimary[];
extern "C" const void* const MoviePlayerInstance[];
#pragma comment(linker, "/alternatename:_MoviePlayerPrimary=??_7MoviePlayer@Jet@@6B01@@")
#pragma comment(linker, "/alternatename:_MoviePlayerInstance=??_7MoviePlayer@Jet@@6BPluginInstance@1@@")

void MoviePlayer::RestoreTables()
{
    auto* reference = static_cast<ReferenceCount*>(this);
    *reinterpret_cast<const void* const**>(this) = MoviePlayerPrimary;
    *reinterpret_cast<const void* const**>(reference) = MoviePlayerInstance;
    reinterpret_cast<int*>(reference)[-1] = static_cast<int>(
        reinterpret_cast<char*>(reference) - reinterpret_cast<char*>(this) - 0x14);
}

void MoviePlayer::DestructBase()
{
    reinterpret_cast<MoviePlayer*>(reinterpret_cast<char*>(this) - 0x14)->RestoreTables();
}

void MoviePlayer::Destruct()
{
    RestoreTables();
    this->ReferenceCount::~ReferenceCount();
}

MoviePlayer* MoviePlayer::CreateInstance(OS* os)
{
    struct Lookup : PluginBase { using PluginBase::LookupPluginType; };
    PString name;
    if (!os->GetOptions()->Get("Movie", name)) return nullptr;
    PluginType* type = nullptr;
    if (Lookup::LookupPluginType(&type, uid, name).code || !type) return nullptr;
    AutoReference<PluginFactoryBase<MoviePlayer>> factory;
    factory = static_cast<PluginFactoryBase<MoviePlayer>*>(type);
    return factory.Get()->CreateInstance();
}

MoviePlayer::Result MoviePlayer::Init(const char* path, Bitmap::Format format, bool alpha)
{
    return Init(PString(), path, format, alpha);
}

void MoviePlayer::Done() { state = 0; }
bool MoviePlayer::IsStarted() const { return (state & Started) != 0; }
bool MoviePlayer::IsPlaying() const { return IsStarted() && (IsLooping() || !(state & Finished)); }
bool MoviePlayer::IsInPause() const { return (state & Paused) != 0; }
bool MoviePlayer::IsLooping() const { return (state & Looping) != 0; }

bool MoviePlayer::SetLooping(bool loop)
{
    if (loop) state |= Looping;
    else state &= ~Looping;
    return true;
}

bool MoviePlayer::Play()
{
    if (!IsStarted() || IsInPause()) state = (state & ~(Paused | Finished)) | Started;
    return true;
}

bool MoviePlayer::Pause()
{
    if (IsStarted()) state |= Paused;
    return true;
}

bool MoviePlayer::Stop()
{
    if (IsStarted()) state &= ~(Started | Paused);
    return true;
}

}  // namespace Jet
