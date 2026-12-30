static bool CheckCompression(void* display)
{
    const auto supports = [display](unsigned family) { return VCall<bool>(display, 0x20, family); };
    const auto fallback = [display](const DisplayFormat& input) {
        return VCall<const DisplayFormat*>(display, 0x24, &input);
    };
    const DisplayFormat argb(DFORMAT_DEFAULT);
    const DisplayFormat dxt1(static_cast<DFormatId>(10));
    VCall<void>(display, 0x23c, static_cast<const Options*>(nullptr));
    const auto* basic = fallback(argb);
    const bool disabled = !supports(0) && !supports(1) && basic && basic->id == 2 &&
                          fallback(dxt1) && fallback(dxt1)->id == 2;
    Options options;
    VCall<void>(display, 0x23c, &options);
    if (!disabled || !supports(0) || !supports(1) || supports(2) || supports(5) || supports(7) || supports(8) ||
        fallback(argb) || fallback(dxt1)) return false;

    const Size size{8, 4};
    Bitmap input(size, Bitmap::ARGB, nullptr);
    if (!input.IsValid()) return false;
    const auto roundTrip = [&](int dst, int src, unsigned packed, unsigned expected) {
        const auto target = static_cast<DFormatId>(dst);
        for (int y = 0; y < size.h; ++y)
            for (int x = 0; x < size.w; ++x) input.Pixel({x, y}, PackedColor{packed});
        Bitmap* block = nullptr;
        if (!VCall<bool>(display, 0x148, &block, &input, target, static_cast<DFormatId>(src))) return false;
        std::unique_ptr<Bitmap> compressed(block);
        if (!block || block->width != size.w || block->height != size.h || block->GetFormat() != Bitmap::UNSPECIFIED ||
            block->GetNumBytes() != (dst == 10 ? 16u : 32u)) return false;
        DisplayTextureOpenGL texture(static_cast<Display*>(display));
        DisplayFormat format(target);
        if (!texture.Create(size, format, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, {}) ||
            !texture.Load(0, format, *block, 0)) return false;
        DisplayFormat output;
        std::unique_ptr<Bitmap> decoded(texture.GetBitmap(0, 0, output, DFORMAT_DEFAULT));
        if (!decoded || output.id != DFORMAT_DEFAULT) return false;
        for (int y = 0; y < size.h; ++y)
            for (int x = 0; x < size.w; ++x)
                if ((decoded->Pixel({x, y}).argb & 0xf0f0f0f0u) != (expected & 0xf0f0f0f0u)) return false;
        return glGetError() == GL_NO_ERROR;
    };
    Bitmap* rejected = nullptr;
    const bool invalid = !VCall<bool>(display, 0x148, &rejected, &input, DFORMAT_DEFAULT, DFORMAT_DEFAULT) &&
                         !VCall<bool>(display, 0x148, &rejected, &input, 10, 10) && !rejected;
    delete rejected;
    return invalid && roundTrip(10, 1, 0xffff0000u, 0xffff0000u) && roundTrip(11, 2, 0xffff0000u, 0xff0000ffu) &&
           roundTrip(12, 21, 0x00ff00ffu, 0xff00ff00u);
}
