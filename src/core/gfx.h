#pragma once
#include <windows.h>
#include <cmath>

namespace gfx {

using ARGB = DWORD;

inline ARGB ToArgb(COLORREF c, BYTE alpha = 255) {
    return (static_cast<ARGB>(alpha) << 24) |
           (static_cast<ARGB>(GetRValue(c)) << 16) |
           (static_cast<ARGB>(GetGValue(c)) << 8) |
           static_cast<ARGB>(GetBValue(c));
}

inline COLORREF Blend(COLORREF a, COLORREF b, int alpha255) {
    int inv = 255 - alpha255;
    int r = (GetRValue(a) * inv + GetRValue(b) * alpha255) / 255;
    int g = (GetGValue(a) * inv + GetGValue(b) * alpha255) / 255;
    int bl = (GetBValue(a) * inv + GetBValue(b) * alpha255) / 255;
    return RGB(r, g, bl);
}

inline int Luminance(COLORREF c) {
    return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
}

inline COLORREF ContrastText(COLORREF bg) {
    return Luminance(bg) > 152 ? RGB(18, 18, 22) : RGB(255, 255, 255);
}

inline COLORREF HarmonizeAccent(COLORREF accent, bool dark) {
    int lum = Luminance(accent);
    if (dark) {
        if (lum < 115) return Blend(accent, RGB(255, 255, 255), 110);
        if (lum < 150) return Blend(accent, RGB(255, 255, 255), 60);
        return accent;
    } else {
        if (lum > 155) return Blend(accent, RGB(0, 0, 0), 95);
        if (lum > 125) return Blend(accent, RGB(0, 0, 0), 40);
        return accent;
    }
}

inline void DrawStr(HDC dc, HFONT font, COLORREF color, const wchar_t* text, RECT r, UINT format) {
    if (!text || !text[0]) return;
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &r, format | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

inline void DrawWrapStr(HDC dc, HFONT font, COLORREF color, const wchar_t* text, RECT r, UINT format) {
    if (!text || !text[0]) return;
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &r, format | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
}

inline void FillRectSolid(HDC dc, const RECT& r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

inline void FrameRect1px(HDC dc, const RECT& r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

class DoubleBuffer {
public:
    DoubleBuffer(HDC targetDC, int w, int h) : target_(targetDC), w_(w), h_(h) {
        if (!target_ || w_ <= 0 || h_ <= 0) return;
        dc_ = CreateCompatibleDC(target_);
        if (dc_) bmp_ = CreateCompatibleBitmap(target_, w_, h_);
        if (dc_ && bmp_) {
            old_ = SelectObject(dc_, bmp_);
            if (!old_ || old_ == HGDI_ERROR) {
                Cleanup();
            }
        } else {
            Cleanup();
        }
    }

    ~DoubleBuffer() {
        if (dc_ && target_) {
            BitBlt(target_, 0, 0, w_, h_, dc_, 0, 0, SRCCOPY);
        }
        Cleanup();
    }

    DoubleBuffer(const DoubleBuffer&) = delete;
    DoubleBuffer& operator=(const DoubleBuffer&) = delete;

    bool Valid() const { return dc_ != nullptr; }
    HDC Dc() const { return dc_; }

private:
    void Cleanup() {
        if (dc_) {
            if (old_ && old_ != HGDI_ERROR) SelectObject(dc_, old_);
            DeleteDC(dc_);
            dc_ = nullptr;
        }
        if (bmp_) {
            DeleteObject(bmp_);
            bmp_ = nullptr;
        }
        old_ = nullptr;
    }

    HDC target_ = nullptr;
    HDC dc_ = nullptr;
    HBITMAP bmp_ = nullptr;
    HGDIOBJ old_ = nullptr;
    int w_ = 0, h_ = 0;
};

struct GdiplusStartupInput {
    UINT32 GdiplusVersion;
    void* DebugEventCallback;
    BOOL SuppressBackgroundThread;
    BOOL SuppressExternalCodecs;
};

struct GdiPlusApi {
    HMODULE mod = nullptr;
    ULONG_PTR token = 0;
    bool ready = false;

    using FnStartup = int(WINAPI*)(ULONG_PTR*, const GdiplusStartupInput*, void*);
    using FnShutdown = void(WINAPI*)(ULONG_PTR);
    using FnCreateFromHDC = int(WINAPI*)(HDC, void**);
    using FnDeleteGraphics = int(WINAPI*)(void*);
    using FnSetSmoothingMode = int(WINAPI*)(void*, int);
    using FnCreatePath = int(WINAPI*)(int, void**);
    using FnDeletePath = int(WINAPI*)(void*);
    using FnAddPathArc = int(WINAPI*)(void*, float, float, float, float, float, float);
    using FnClosePathFigure = int(WINAPI*)(void*);
    using FnCreateSolidFill = int(WINAPI*)(ARGB, void**);
    using FnDeleteBrush = int(WINAPI*)(void*);
    using FnFillPath = int(WINAPI*)(void*, void*, void*);
    using FnFillEllipse = int(WINAPI*)(void*, void*, float, float, float, float);
    using FnCreatePen1 = int(WINAPI*)(ARGB, float, int, void**);
    using FnDeletePen = int(WINAPI*)(void*);
    using FnSetPenCap = int(WINAPI*)(void*, int);
    using FnDrawPath = int(WINAPI*)(void*, void*, void*);
    using FnDrawLine = int(WINAPI*)(void*, void*, float, float, float, float);

    FnStartup pStartup = nullptr;
    FnShutdown pShutdown = nullptr;
    FnCreateFromHDC pCreateFromHDC = nullptr;
    FnDeleteGraphics pDeleteGraphics = nullptr;
    FnSetSmoothingMode pSetSmoothingMode = nullptr;
    FnCreatePath pCreatePath = nullptr;
    FnDeletePath pDeletePath = nullptr;
    FnAddPathArc pAddPathArc = nullptr;
    FnClosePathFigure pClosePathFigure = nullptr;
    FnCreateSolidFill pCreateSolidFill = nullptr;
    FnDeleteBrush pDeleteBrush = nullptr;
    FnFillPath pFillPath = nullptr;
    FnFillEllipse pFillEllipse = nullptr;
    FnCreatePen1 pCreatePen1 = nullptr;
    FnDeletePen pDeletePen = nullptr;
    FnSetPenCap pSetPenStartCap = nullptr;
    FnSetPenCap pSetPenEndCap = nullptr;
    FnDrawPath pDrawPath = nullptr;
    FnDrawLine pDrawLine = nullptr;

    template <typename T>
    static void Resolve(HMODULE m, const char* name, T& out) {
        out = reinterpret_cast<T>(GetProcAddress(m, name));
    }

    void Init() {
        if (ready || mod) return;
        mod = LoadLibraryW(L"gdiplus.dll");
        if (!mod) return;
        Resolve(mod, "GdiplusStartup", pStartup);
        Resolve(mod, "GdiplusShutdown", pShutdown);
        Resolve(mod, "GdipCreateFromHDC", pCreateFromHDC);
        Resolve(mod, "GdipDeleteGraphics", pDeleteGraphics);
        Resolve(mod, "GdipSetSmoothingMode", pSetSmoothingMode);
        Resolve(mod, "GdipCreatePath", pCreatePath);
        Resolve(mod, "GdipDeletePath", pDeletePath);
        Resolve(mod, "GdipAddPathArc", pAddPathArc);
        Resolve(mod, "GdipClosePathFigure", pClosePathFigure);
        Resolve(mod, "GdipCreateSolidFill", pCreateSolidFill);
        Resolve(mod, "GdipDeleteBrush", pDeleteBrush);
        Resolve(mod, "GdipFillPath", pFillPath);
        Resolve(mod, "GdipFillEllipse", pFillEllipse);
        Resolve(mod, "GdipCreatePen1", pCreatePen1);
        Resolve(mod, "GdipDeletePen", pDeletePen);
        Resolve(mod, "GdipSetPenStartCap", pSetPenStartCap);
        Resolve(mod, "GdipSetPenEndCap", pSetPenEndCap);
        Resolve(mod, "GdipDrawPath", pDrawPath);
        Resolve(mod, "GdipDrawLine", pDrawLine);

        if (!pStartup || !pShutdown || !pCreateFromHDC || !pDeleteGraphics || !pSetSmoothingMode ||
            !pCreatePath || !pDeletePath || !pAddPathArc || !pClosePathFigure ||
            !pCreateSolidFill || !pDeleteBrush || !pFillPath || !pFillEllipse ||
            !pCreatePen1 || !pDeletePen || !pDrawPath || !pDrawLine) {
            FreeLibrary(mod);
            mod = nullptr;
            return;
        }
        GdiplusStartupInput input{1, nullptr, FALSE, FALSE};
        if (pStartup(&token, &input, nullptr) == 0) {
            ready = true;
        } else {
            FreeLibrary(mod);
            mod = nullptr;
        }
    }

    void Shutdown() {
        if (ready && pShutdown) pShutdown(token);
        ready = false;
        token = 0;
        if (mod) {
            FreeLibrary(mod);
            mod = nullptr;
        }
    }
};

inline GdiPlusApi& Api() {
    static GdiPlusApi s;
    return s;
}

inline void* MakeRoundRectPath(float x, float y, float w, float h, float r) {
    auto& a = Api();
    if (!a.ready || w <= 0.0f || h <= 0.0f) return nullptr;
    if (r < 0.0f) r = 0.0f;
    float maxR = (w < h ? w : h) * 0.5f;
    if (r > maxR) r = maxR;
    void* path = nullptr;
    if (a.pCreatePath(0, &path) != 0 || !path) return nullptr;
    float d = r * 2.0f;
    if (d < 0.5f) {
        a.pAddPathArc(path, x, y, 0.5f, 0.5f, 180.0f, 90.0f);
        a.pAddPathArc(path, x + w - 0.5f, y, 0.5f, 0.5f, 270.0f, 90.0f);
        a.pAddPathArc(path, x + w - 0.5f, y + h - 0.5f, 0.5f, 0.5f, 0.0f, 90.0f);
        a.pAddPathArc(path, x, y + h - 0.5f, 0.5f, 0.5f, 90.0f, 90.0f);
    } else {
        a.pAddPathArc(path, x, y, d, d, 180.0f, 90.0f);
        a.pAddPathArc(path, x + w - d, y, d, d, 270.0f, 90.0f);
        a.pAddPathArc(path, x + w - d, y + h - d, d, d, 0.0f, 90.0f);
        a.pAddPathArc(path, x, y + h - d, d, d, 90.0f, 90.0f);
    }
    a.pClosePathFigure(path);
    return path;
}

class Canvas {
public:
    explicit Canvas(HDC dc) : dc_(dc) {
        auto& a = Api();
        if (a.ready && dc_) {
            if (a.pCreateFromHDC(dc_, &g_) == 0 && g_) {
                a.pSetSmoothingMode(g_, 4);
            } else {
                g_ = nullptr;
            }
        }
    }

    ~Canvas() {
        auto& a = Api();
        if (g_ && a.ready) a.pDeleteGraphics(g_);
    }

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    void FillRoundRect(const RECT& rc, float radius, COLORREF color, BYTE alpha = 255) {
        auto& a = Api();
        if (g_ && a.ready) {
            void* path = MakeRoundRectPath(
                static_cast<float>(rc.left), static_cast<float>(rc.top),
                static_cast<float>(rc.right - rc.left) - 0.5f,
                static_cast<float>(rc.bottom - rc.top) - 0.5f, radius);
            void* brush = nullptr;
            if (path && a.pCreateSolidFill(ToArgb(color, alpha), &brush) == 0 && brush) {
                a.pFillPath(g_, brush, path);
                a.pDeleteBrush(brush);
            }
            if (path) a.pDeletePath(path);
            return;
        }
        HBRUSH b = CreateSolidBrush(color);
        HPEN p = CreatePen(PS_NULL, 0, color);
        HGDIOBJ ob = SelectObject(dc_, b), op = SelectObject(dc_, p);
        int d = static_cast<int>(radius * 2.0f);
        RoundRect(dc_, rc.left, rc.top, rc.right, rc.bottom, d, d);
        SelectObject(dc_, ob); SelectObject(dc_, op);
        DeleteObject(b); DeleteObject(p);
    }

    void DrawRoundRect(const RECT& rc, float radius, COLORREF color, float strokeWidth = 1.0f, BYTE alpha = 255) {
        auto& a = Api();
        if (g_ && a.ready) {
            float inset = strokeWidth * 0.5f;
            void* path = MakeRoundRectPath(
                static_cast<float>(rc.left) + inset, static_cast<float>(rc.top) + inset,
                static_cast<float>(rc.right - rc.left) - strokeWidth - 0.5f,
                static_cast<float>(rc.bottom - rc.top) - strokeWidth - 0.5f,
                radius > inset ? radius - inset : 0.0f);
            void* pen = nullptr;
            if (path && a.pCreatePen1(ToArgb(color, alpha), strokeWidth, 2, &pen) == 0 && pen) {
                a.pDrawPath(g_, pen, path);
                a.pDeletePen(pen);
            }
            if (path) a.pDeletePath(path);
            return;
        }
        HPEN p = CreatePen(PS_SOLID, static_cast<int>(strokeWidth + 0.5f), color);
        HGDIOBJ ob = SelectObject(dc_, GetStockObject(HOLLOW_BRUSH)), op = SelectObject(dc_, p);
        int d = static_cast<int>(radius * 2.0f);
        RoundRect(dc_, rc.left, rc.top, rc.right, rc.bottom, d, d);
        SelectObject(dc_, ob); SelectObject(dc_, op);
        DeleteObject(p);
    }

    void FillCircle(float cx, float cy, float radius, COLORREF color, BYTE alpha = 255) {
        auto& a = Api();
        if (g_ && a.ready) {
            void* brush = nullptr;
            if (a.pCreateSolidFill(ToArgb(color, alpha), &brush) == 0 && brush) {
                a.pFillEllipse(g_, brush, cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
                a.pDeleteBrush(brush);
            }
            return;
        }
        HBRUSH b = CreateSolidBrush(color);
        HPEN p = CreatePen(PS_NULL, 0, color);
        HGDIOBJ ob = SelectObject(dc_, b), op = SelectObject(dc_, p);
        Ellipse(dc_, static_cast<int>(cx - radius), static_cast<int>(cy - radius),
                static_cast<int>(cx + radius + 0.5f), static_cast<int>(cy + radius + 0.5f));
        SelectObject(dc_, ob); SelectObject(dc_, op);
        DeleteObject(b); DeleteObject(p);
    }

    void DrawSmoothLine(float x1, float y1, float x2, float y2, COLORREF color, float strokeWidth = 1.5f, BYTE alpha = 255) {
        auto& a = Api();
        if (g_ && a.ready) {
            void* pen = nullptr;
            if (a.pCreatePen1(ToArgb(color, alpha), strokeWidth, 2, &pen) == 0 && pen) {
                if (a.pSetPenStartCap) a.pSetPenStartCap(pen, 2);
                if (a.pSetPenEndCap) a.pSetPenEndCap(pen, 2);
                a.pDrawLine(g_, pen, x1, y1, x2, y2);
                a.pDeletePen(pen);
            }
            return;
        }
        HPEN p = CreatePen(PS_SOLID, static_cast<int>(strokeWidth + 0.5f), color);
        HGDIOBJ op = SelectObject(dc_, p);
        MoveToEx(dc_, static_cast<int>(x1), static_cast<int>(y1), nullptr);
        LineTo(dc_, static_cast<int>(x2), static_cast<int>(y2));
        SelectObject(dc_, op);
        DeleteObject(p);
    }

    void DrawChevron(const RECT& r, int dir, COLORREF color, float size, float stroke = 1.6f) {
        float cx = (r.left + r.right) * 0.5f;
        float cy = (r.top + r.bottom) * 0.5f;
        float h = size * 0.55f;
        if (dir == 0) {
            DrawSmoothLine(cx - size, cy + h * 0.5f, cx, cy - h * 0.5f, color, stroke);
            DrawSmoothLine(cx, cy - h * 0.5f, cx + size, cy + h * 0.5f, color, stroke);
        } else if (dir == 1) {
            DrawSmoothLine(cx - size, cy - h * 0.5f, cx, cy + h * 0.5f, color, stroke);
            DrawSmoothLine(cx, cy + h * 0.5f, cx + size, cy - h * 0.5f, color, stroke);
        } else if (dir == 2) {
            DrawSmoothLine(cx + h * 0.5f, cy - size, cx - h * 0.5f, cy, color, stroke);
            DrawSmoothLine(cx - h * 0.5f, cy, cx + h * 0.5f, cy + size, color, stroke);
        } else {
            DrawSmoothLine(cx - h * 0.5f, cy - size, cx + h * 0.5f, cy, color, stroke);
            DrawSmoothLine(cx + h * 0.5f, cy, cx - h * 0.5f, cy + size, color, stroke);
        }
    }

    void DrawToggleSwitch(const RECT& rc, bool on, COLORREF accent,
                          COLORREF trackOff, COLORREF borderOff, COLORREF knobOff, float scale) {
        float h = static_cast<float>(rc.bottom - rc.top);
        float rad = h * 0.5f;
        if (on) {
            FillRoundRect(rc, rad, accent);
        } else {
            FillRoundRect(rc, rad, trackOff);
            DrawRoundRect(rc, rad, borderOff, 1.2f * scale);
        }
        float pad = 3.2f * scale;
        float kr = (h - pad * 2.0f) * 0.5f;
        float cy = (rc.top + rc.bottom) * 0.5f;
        float cx = on ? (rc.right - pad - kr) : (rc.left + pad + kr);
        FillCircle(cx, cy, kr, on ? ContrastText(accent) : knobOff);
    }

    void DrawCloseGlyph(const RECT& r, COLORREF color, float radius, float stroke = 1.5f) {
        float cx = (r.left + r.right) * 0.5f;
        float cy = (r.top + r.bottom) * 0.5f;
        DrawSmoothLine(cx - radius, cy - radius, cx + radius, cy + radius, color, stroke);
        DrawSmoothLine(cx + radius, cy - radius, cx - radius, cy + radius, color, stroke);
    }

    void DrawMinimizeGlyph(const RECT& r, COLORREF color, float halfW, float stroke = 1.5f) {
        float cx = (r.left + r.right) * 0.5f;
        float cy = (r.top + r.bottom) * 0.5f;
        DrawSmoothLine(cx - halfW, cy, cx + halfW, cy, color, stroke);
    }

private:
    HDC dc_ = nullptr;
    void* g_ = nullptr;
};

}
