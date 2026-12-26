#pragma once
// Cache printable system glyphs once, at 2x. No font files are distributed.
// The simulator's proportional font remains the fallback without a texture.
#if defined(CREW_FONT_ATLAS) && defined(__APPLE__)
#include <CoreText/CoreText.h>
#endif
namespace crew {
struct PanelFont {
    enum Style { Body, Medium, Caption, Title };
    static constexpr int size = 1024, height = 2048, cell = 64, baseline = 46;
    static constexpr int points[] = {13, 13, 11, 20};
    static_assert(4 * 96 * cell * cell <= size * height);
    float advance[4][96]{};
    int texture = 0;
    bool tried = false;
#ifdef CREW_FONT_ATLAS
    bool raster(std::vector<uint8_t> &pixels) {
#ifdef __APPLE__
        auto gray = CGColorSpaceCreateDeviceGray();
        if (!gray)
            return false;
        auto c = CGBitmapContextCreate(pixels.data(), size, height, 8, size, gray, kCGImageAlphaNone);
        CGColorSpaceRelease(gray);
        if (!c)
            return false;
        CGContextSetGrayFillColor(c, 1, 1);
        for (int f = 0; f < 4; ++f) {
            CTFontRef font = CTFontCreateUIFontForLanguage(
                f ? kCTFontUIFontEmphasizedSystem : kCTFontUIFontSystem, 2 * points[f], nullptr);
            if (!font) {
                CGContextRelease(c);
                return false;
            }
            for (int i = 0; i < 95; ++i) {
                UniChar ch = UniChar(i + 32);
                CGGlyph glyph = 0;
                CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1);
                advance[f][i] = float(
                    CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &glyph, nullptr, 1) * .5);
                int n = f * 96 + i;
                auto p = CGPointMake((n % 16) * cell + 6, height - (n / 16) * cell - baseline);
                CTFontDrawGlyphs(font, &glyph, &p, 1, c);
            }
            CFRelease(font);
        }
        CGContextRelease(c);
        return true;
#else
        auto dc = CreateCompatibleDC(nullptr);
        if (!dc)
            return false;
        BITMAPINFO info{};
        auto &h = info.bmiHeader;
        h.biSize = sizeof h;
        h.biWidth = size;
        h.biHeight = -height;
        h.biPlanes = 1;
        h.biBitCount = 32;
        h.biCompression = BI_RGB;
        void *bits = nullptr;
        auto bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp || !bits) {
            if (bmp)
                DeleteObject(bmp);
            DeleteDC(dc);
            return false;
        }
        auto saved = SelectObject(dc, bmp);
        PatBlt(dc, 0, 0, size, height, BLACKNESS);
        SetTextAlign(dc, TA_LEFT | TA_BASELINE);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        bool ok = true;
        for (int f = 0; f < 4 && ok; ++f) {
            auto font = CreateFontW(-2 * points[f], 0, 0, 0, f ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0,
                                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                    ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            if (!font) {
                ok = false;
                break;
            }
            auto prev = SelectObject(dc, font);
            for (int i = 0; i < 95; ++i) {
                wchar_t ch = wchar_t(i + 32);
                SIZE metric{};
                int n = f * 96 + i;
                if (!GetTextExtentPoint32W(dc, &ch, 1, &metric) ||
                    !TextOutW(dc, (n % 16) * cell + 6, (n / 16) * cell + baseline, &ch, 1)) {
                    ok = false;
                    break;
                }
                advance[f][i] = float(metric.cx) * .5f;
            }
            SelectObject(dc, prev);
            DeleteObject(font);
        }
        GdiFlush();
        if (ok)
            for (size_t i = 0; i < pixels.size(); ++i)
                pixels[i] = static_cast<unsigned char *>(bits)[4 * i + 1];
        SelectObject(dc, saved);
        DeleteObject(bmp);
        DeleteDC(dc);
        return ok;
#endif
    }
    void prepare() {
        if (tried)
            return;
        tried = true;
        std::vector<uint8_t> pixels(size * height, 0);
        if (!raster(pixels))
            return;
        XPLMGenerateTextureNumbers(&texture, 1);
        if (texture <= 0) {
            texture = 0;
            return;
        }
        XPLMSetGraphicsState(0, 1, 0, 0, 1, 0, 0);
        XPLMBindTexture2d(texture, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, size, height, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels.data());
    }
#else
    void prepare() {}
#endif
    int width(const string &s, Style f) const {
        if (!texture)
            return int(std::ceil(XPLMMeasureString(xplmFont_Proportional, s.data(), int(s.size()))));
        float len = 0;
        for (unsigned char c : s)
            len += advance[f][c >= 32 && c <= 126 ? c - 32 : 31];
        return int(std::ceil(len));
    }
    void draw(int x, int y, string &s, float rgb[3], Style f) const {
#ifdef CREW_FONT_ATLAS
        if (texture) {
            XPLMSetGraphicsState(0, 1, 0, 0, 1, 0, 0);
            XPLMBindTexture2d(texture, 0);
            glColor4f(rgb[0], rgb[1], rgb[2], 1);
            glBegin(GL_QUADS);
            float pos = float(x - 3);
            for (unsigned char c : s) {
                int i = c >= 32 && c <= 126 ? c - 32 : 31;
                if (i) {
                    int n = 96 * f + i;
                    float u = float(n % 16) / 16, v = float(n / 16) / 32;
                    constexpr float q = 1.f / 16;
                    float top = float(y + baseline / 2);
                    glTexCoord2f(u, v);
                    glVertex2f(pos, top);
                    glTexCoord2f(u + q, v);
                    glVertex2f(pos + 32, top);
                    glTexCoord2f(u + q, v + q / 2);
                    glVertex2f(pos + 32, top - 32);
                    glTexCoord2f(u, v + q / 2);
                    glVertex2f(pos, top - 32);
                }
                pos += advance[f][i];
            }
            glEnd();
            return;
        }
#else
        (void)f;
#endif
        XPLMDrawString(rgb, x, y, s.data(), nullptr, xplmFont_Proportional);
    }
};
} // namespace crew
