#pragma once
#include <cwchar>

namespace core {

template <int Cap = 320>
struct FixedStr {
    wchar_t s[Cap];
    int n;

    FixedStr() : n(0) { s[0] = 0; }

    void Clear() { n = 0; s[0] = 0; }

    FixedStr& A(const wchar_t* t) {
        while (t && *t && n < Cap - 1) s[n++] = *t++;
        s[n] = 0;
        return *this;
    }

    FixedStr& C(wchar_t ch) {
        if (n < Cap - 1) {
            s[n++] = ch;
            s[n] = 0;
        }
        return *this;
    }

    FixedStr& N(int v) {
        wchar_t tmp[16];
        int len = 0;
        unsigned u = v < 0 ? static_cast<unsigned>(-v) : static_cast<unsigned>(v);
        do { tmp[len++] = static_cast<wchar_t>(L'0' + u % 10); u /= 10; } while (u);
        if (v < 0 && n < Cap - 1) s[n++] = L'-';
        while (len && n < Cap - 1) s[n++] = tmp[--len];
        s[n] = 0;
        return *this;
    }

    FixedStr& N2(int v) {
        if (v >= 0 && v < 10 && n < Cap - 1) s[n++] = L'0';
        return N(v);
    }
};

using Str = FixedStr<320>;
using LongStr = FixedStr<640>;

inline int MaxI(int a, int b) { return a > b ? a : b; }
inline int ClampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline void CopyWStr(wchar_t* dst, size_t cap, const wchar_t* src) {
    if (!dst || !cap) return;
    size_t i = 0;
    while (src && src[i] && i + 1 < cap) { dst[i] = src[i]; ++i; }
    dst[i] = 0;
}

inline bool IsWideSpace(wchar_t c) {
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
}

inline void TrimWStr(wchar_t* buf) {
    if (!buf || !buf[0]) return;
    wchar_t* start = buf;
    while (*start && IsWideSpace(*start)) ++start;
    wchar_t* end = start + wcslen(start);
    while (end > start && IsWideSpace(end[-1])) --end;
    size_t len = static_cast<size_t>(end - start);
    if (start != buf) {
        for (size_t i = 0; i < len; ++i) buf[i] = start[i];
    }
    buf[len] = 0;
}

}
