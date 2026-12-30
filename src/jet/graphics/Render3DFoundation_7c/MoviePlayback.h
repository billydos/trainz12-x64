#pragma once

#include <jet/Bitmap.h>
#include <jet/DynamicArray.h>
#include <jet/Plugin.h>
#include <jet/RenderSystem.h>

namespace Jet {

template <class T> class AutoReference;
class BitmapBaseResource;
class MovieTexture;
class MovieTextureResource;
class ResourceDatabase;

class MovieStream : public ReferenceCount {
public:
    MovieStream();
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    ~MovieStream() override;
    virtual const UId& __cdecl GetMediaSubtype() = 0;
    virtual unsigned long __cdecl Alignment() = 0;
    virtual __int64 __cdecl Size(__int64* available) = 0;
    virtual int __cdecl Read(__int64 offset, unsigned char* data, unsigned long bytes, unsigned long& read) = 0;
    virtual void __cdecl Lock() = 0;
    virtual void __cdecl Unlock() = 0;

    static UId MEDIASUBTYPE_AVI;
    static UId MEDIASUBTYPE_QTMOVIE;
    static UId MEDIASUBTYPE_MPEG1SYSTEM;
    static UId MEDIASUBTYPE_MPEG1VIDEO;
    static UId MEDIASUBTYPE_MPEG1VIDEOCD;
};

class MovieJetFileReader : public MovieStream {
public:
    MovieJetFileReader();
    ~MovieJetFileReader() override;
    File::Result __cdecl Open(const char* path);
    File::Result __cdecl Open(const PString& base, const char* path);
    void __cdecl SetMediaSubtype(const UId& id);
    const UId& __cdecl GetMediaSubtype() override;
    unsigned long __cdecl Alignment() override;
    __int64 __cdecl Size(__int64* available) override;
    int __cdecl Read(__int64 offset, unsigned char* data, unsigned long bytes, unsigned long& read) override;
    void __cdecl Lock() override;
    void __cdecl Unlock() override;

protected:
    void __cdecl SetSubtype(const char* path);

private:
    CriticalSection mutex;
    File file;
    UId subtype;
};
JET_LAYOUT32(sizeof(MovieStream) == 8 && sizeof(MovieJetFileReader) == 0x160);

class MoviePlayer : public PluginInstance {
public:
    enum Results {};
    static const ResultTable* const results;
    static UId uid;
    using Result = ResultClass<&results, Results>;

    static MoviePlayer* __cdecl CreateInstance(OS* os);
    Result __cdecl Init(const char* path, Bitmap::Format format, bool alpha);
    bool __cdecl IsStarted() const;
    bool __cdecl IsPlaying() const;
    bool __cdecl IsInPause() const;
    bool __cdecl IsLooping() const;

    // MSVC puts virtual overloads into the table in reverse declaration order.
    virtual Result __cdecl Init(const PString& base, const char* path, Bitmap::Format format, bool alpha) = 0;
    virtual Result __cdecl Init(MovieStream* stream, Bitmap::Format format, bool alpha) = 0;
    virtual void __cdecl Done();
    virtual void __cdecl Update(float time) = 0;
    virtual const Size& __cdecl GetSize() const = 0;
    virtual Bitmap::Format __cdecl GetFormat() const = 0;
    virtual const Bitmap* __cdecl GetFrame(const Rect& area) = 0;
    virtual void __cdecl Lock() = 0;
    virtual void __cdecl Unlock() = 0;
    virtual bool __cdecl SetTransparentColor(unsigned long color, unsigned long mask) = 0;
    virtual bool __cdecl SetAlphaImage(const Bitmap* bitmap) = 0;
    virtual bool __cdecl SetAlphaImage(const BitmapBaseResource* resource) = 0;
    virtual bool __cdecl SetRate(float rate) = 0;
    virtual bool __cdecl SetLooping(bool loop);
    virtual float __cdecl GetRate() const = 0;
    virtual bool __cdecl SetTime(float time) = 0;
    virtual float __cdecl GetTime() const = 0;
    virtual float __cdecl GetLength() const = 0;
    virtual bool __cdecl Play();
    virtual bool __cdecl Pause();
    virtual bool __cdecl Stop();
    virtual int __cdecl GetFrameNumber() const = 0;

protected:
    MoviePlayer();
    ~MoviePlayer() override;
    JET_HEAP_ARRAYS
    MoviePlayer* Construct(int complete);
    void ConstructBase(int complete);
    void Destruct();
    void DestructBase();
    void RestoreTables();
    static const int baseOffsets[2];
    static const ResultTable resultsTable[8];
    enum { Started = 1, Paused = 2, Finished = 4, Looping = 8 };
    unsigned int state;
};
JET_LAYOUT32(sizeof(MoviePlayer) == 0x1c);

class MovieCanvas : public Overlay {
public:
    MovieCanvas(const PString& name, int priority, bool flag);
    MovieCanvas(LayerGroup* group, const PString& name, int priority, bool flag);
    MovieCanvas(const MovieCanvas& other);
    MovieCanvas& operator=(const MovieCanvas& other);
    ~MovieCanvas() override;
    JET_HEAP_ARRAYS
    bool __cdecl Open(const ResourceDatabase* database, const PString& name, unsigned long flags);
    bool __cdecl Open(MoviePlayer* source, unsigned long flags);
    void __cdecl Close();
    void __cdecl Update(float time) override;
    void __cdecl Render() override;
    bool __cdecl SetTransparentColor(unsigned long color, unsigned long mask);
    bool __cdecl SetAlphaImage(const Bitmap* bitmap);
    bool __cdecl SetAlphaImage(const BitmapBaseResource* resource);
    bool __cdecl SetRate(float rate);
    bool __cdecl Play(float time);
    bool __cdecl Pause();
    void __cdecl SetPosition(const Vector2& value);
    void __cdecl SetSize(const Vector2& value);
    void __cdecl SetOpacity(float value);
    float __cdecl GetTime() const;
    float __cdecl GetLength() const;
    bool __cdecl IsPlaying() const;
    bool __cdecl IsInPause() const;

protected:
    static unsigned long uniqueTexId;

private:
    void ResetMovie(unsigned long flags);
    void CreateTiles(TextureManager* manager, const AutoReference<const MovieTextureResource>& resource,
                     MoviePlayer* source);

    unsigned long options = 0;
    Size frameSize;
    Size tileSize;
    Vector2 position;
    Vector2 extent;
    float opacity;
    int declaration;
    int columns = 0, rows = 0;
    Array<AutoReference<MovieTexture>, 16> tiles;
    MoviePlayer* player = nullptr;
    unsigned char ownsPlayer : 1 = 0;
};
JET_LAYOUT32(sizeof(MovieCanvas) == 0x84);

}  // namespace Jet
