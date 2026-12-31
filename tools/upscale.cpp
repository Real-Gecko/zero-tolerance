// Builds data/hd: the wall and sprite sheets at 4x (MMPX applied twice), block
// by block so no block bleeds into its neighbour in the sheet. Output keeps the
// source's palette, colour 0 transparent. Usage: upscale [data dir]
#include "../src/upscale.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <string>
#include <vector>

static bool convert(const std::string& data, const std::string& file, int cols, bool wrap_x = false) {
    const std::string in = data + "/" + file, out = data + "/hd/" + file;
    SDL_Surface* s = SDL_LoadPNG(in.c_str());
    SDL_Palette* pal = s ? SDL_GetSurfacePalette(s) : nullptr;
    if (!s || !pal || s->format != SDL_PIXELFORMAT_INDEX8) {
        std::fprintf(stderr, "%s: not an indexed PNG\n", in.c_str());
        return false;
    }
    auto argb = [&](int i) -> uint32_t {
        if (!i || i >= pal->ncolors) return 0;
        SDL_Color c = pal->colors[i];
        return 0xFF000000u | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | c.b;
    };
    const int size = s->w / cols, rows = s->h / size;
    SDL_Surface* d = SDL_CreateSurface(s->w * 4, s->h * 4, SDL_PIXELFORMAT_INDEX8);
    SDL_SetSurfacePalette(d, pal);
    std::vector<uint32_t> a(size_t(size) * size), b(a.size() * 4), c(a.size() * 16);
    for (int n = 0; n < cols * rows; n++) {
        const int x0 = n % cols * size, y0 = n / cols * size;
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++)
                a[size_t(y * size + x)] = argb(static_cast<uint8_t*>(s->pixels)[(y0 + y) * s->pitch + x0 + x]);
        upscale::mmpx2(a.data(), size, size, b.data(), wrap_x);
        upscale::mmpx2(b.data(), size * 2, size * 2, c.data(), wrap_x);
        for (int y = 0; y < size * 4; y++)
            for (int x = 0; x < size * 4; x++) {
                uint32_t p = c[size_t(y * size * 4 + x)];
                int i = 0;
                if (p)
                    for (i = 1; i < pal->ncolors && argb(i) != p; i++) {}
                static_cast<uint8_t*>(d->pixels)[(y0 * 4 + y) * d->pitch + x0 * 4 + x] = uint8_t(i);
            }
    }
    bool ok = SDL_SavePNG(d, out.c_str());
    if (!ok) std::fprintf(stderr, "%s: %s\n", out.c_str(), SDL_GetError());
    else std::printf("%s: %dx%d -> %dx%d\n", out.c_str(), s->w, s->h, d->w, d->h);
    SDL_DestroySurface(d);
    SDL_DestroySurface(s);
    return ok;
}

int main(int argc, char** argv) {
    const std::string data = argc > 1 ? argv[1] : "data";
    SDL_CreateDirectory((data + "/hd/gfx").c_str());
    SDL_CreateDirectory((data + "/hd/view").c_str());
    bool ok = convert(data, "gfx/wallblocks.png", 16, true) && convert(data, "view/objects.png", 1);
    int count = 0;
    char** sets = SDL_GlobDirectory((data + "/view").c_str(), "set_*.png", 0, &count);
    for (int i = 0; sets && i < count; i++) ok = convert(data, std::string("view/") + sets[i], 1) && ok;
    SDL_free(sets);
    return ok && count ? 0 : 1;
}
