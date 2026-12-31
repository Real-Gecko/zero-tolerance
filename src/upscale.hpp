// PC: MMPX 2x magnification (McGuire and Gagiu, "MMPX Style-Preserving Pixel
// Art Magnification", 2021). It only copies existing colours, so palettes,
// dithering and transparency survive. Used by tools/upscale.cpp for the
// sheets in data/hd and by the host for the 2D layers.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace upscale {

// src w x h ARGB -> dst 2w x 2h. Pixels outside the image repeat its edge, or
// with wrap_x come from the other side (walls, which tile).
inline void mmpx2(const uint32_t* src, int w, int h, uint32_t* dst, bool wrap_x = false) {
    auto at = [&](int x, int y) {
        x = wrap_x ? (x % w + w) % w : std::clamp(x, 0, w - 1);
        return src[size_t(std::clamp(y, 0, h - 1)) * w + x];
    };
    auto luma = [](uint32_t c) {
        return ((c >> 16 & 255) + (c >> 8 & 255) + (c & 255) + 1) * (256 - (c >> 24));
    };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t A = at(x - 1, y - 1), B = at(x, y - 1), C = at(x + 1, y - 1);
            const uint32_t D = at(x - 1, y), E = at(x, y), F = at(x + 1, y);
            const uint32_t G = at(x - 1, y + 1), H = at(x, y + 1), I = at(x + 1, y + 1);
            uint32_t J = E, K = E, L = E, M = E;
            if (A != E || B != E || C != E || D != E || F != E || G != E || H != E || I != E) {
                const uint32_t P = at(x, y - 2), S = at(x, y + 2), Q = at(x - 2, y), R = at(x + 2, y);
                const uint32_t Bl = luma(B), Dl = luma(D), El = luma(E), Fl = luma(F), Hl = luma(H);
                auto any3 = [](uint32_t v, uint32_t a, uint32_t b, uint32_t c) { return v == a || v == b || v == c; };
                auto all2 = [](uint32_t v, uint32_t a, uint32_t b) { return v == a && v == b; };
                auto all3 = [](uint32_t v, uint32_t a, uint32_t b, uint32_t c) { return v == a && v == b && v == c; };
                auto all4 = [](uint32_t v, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
                    return v == a && v == b && v == c && v == d;
                };
                auto none2 = [](uint32_t v, uint32_t a, uint32_t b) { return v != a && v != b; };
                auto none4 = [](uint32_t v, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
                    return v != a && v != b && v != c && v != d;
                };
                // 1:1 slopes.
                if (D == B && D != H && D != F && (El >= Dl || E == A) && any3(E, A, C, G) &&
                    (El < Dl || A != D || E != P || E != Q)) J = D;
                if (B == F && B != D && B != H && (El >= Bl || E == C) && any3(E, A, C, I) &&
                    (El < Bl || C != B || E != P || E != R)) K = B;
                if (H == D && H != F && H != B && (El >= Hl || E == G) && any3(E, A, G, I) &&
                    (El < Hl || G != H || E != S || E != Q)) L = H;
                if (F == H && F != B && F != D && (El >= Fl || E == I) && any3(E, C, G, I) &&
                    (El < Fl || I != H || E != R || E != S)) M = F;
                // Intersections.
                if (E != F && all4(E, C, I, D, Q) && all2(F, B, H) && F != at(x + 3, y)) K = M = F;
                if (E != D && all4(E, A, G, F, R) && all2(D, B, H) && D != at(x - 3, y)) J = L = D;
                if (E != H && all4(E, G, I, B, P) && all2(H, D, F) && H != at(x, y + 3)) L = M = H;
                if (E != B && all4(E, A, C, H, S) && all2(B, D, F) && B != at(x, y - 3)) J = K = B;
                // Triangle tips.
                if (Bl < El && all4(E, G, H, I, S) && none4(E, A, D, C, F)) J = K = B;
                if (Hl < El && all4(E, A, B, C, P) && none4(E, D, G, I, F)) L = M = H;
                if (Fl < El && all4(E, A, D, G, Q) && none4(E, B, C, I, H)) K = M = F;
                if (Dl < El && all4(E, C, F, I, R) && none4(E, B, A, G, H)) J = L = D;
                // 2:1 slopes.
                if (H != B) {
                    if (H != A && H != E && H != C) {
                        if (all3(H, G, F, R) && none2(H, D, at(x + 2, y - 1))) L = M;
                        if (all3(H, I, D, Q) && none2(H, F, at(x - 2, y - 1))) M = L;
                    }
                    if (B != I && B != G && B != E) {
                        if (all3(B, A, F, R) && none2(B, D, at(x + 2, y + 1))) J = K;
                        if (all3(B, C, D, Q) && none2(B, F, at(x - 2, y + 1))) K = J;
                    }
                }
                if (F != D) {
                    if (D != I && D != E && D != C) {
                        if (all3(D, A, H, S) && none2(D, B, at(x + 1, y + 2))) J = L;
                        if (all3(D, G, B, P) && none2(D, H, at(x + 1, y - 2))) L = J;
                    }
                    if (F != E && F != A && F != G) {
                        if (all3(F, C, H, S) && none2(F, B, at(x - 1, y + 2))) K = M;
                        if (all3(F, I, B, P) && none2(F, H, at(x - 1, y - 2))) M = K;
                    }
                }
            }
            uint32_t* o = dst + size_t(y) * 4 * w + size_t(x) * 2;
            o[0] = J;
            o[1] = K;
            o[2 * w] = L;
            o[2 * w + 1] = M;
        }
}

} // namespace upscale
