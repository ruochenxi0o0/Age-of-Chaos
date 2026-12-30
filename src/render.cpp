// 乱纪·七响 — software canvas & GDI text renderer
#include "render.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

static inline uint32_t blend(uint32_t a, uint32_t b, float t) {
    if (t <= 0.f) return a;
    if (t >= 1.f) return b;
    int ar = (int)((a >> 16) & 255), ag = (int)((a >> 8) & 255), ab = (int)(a & 255);
    int br = (int)((b >> 16) & 255), bg = (int)((b >> 8) & 255), bb = (int)(b & 255);
    int r = (int)(ar + (br - ar) * t), g = (int)(ag + (bg - ag) * t), bl = (int)(ab + (bb - ab) * t);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static float jitter() {
    static uint32_t s = 0x2468ACE1u;
    s = hash32(s + 0x9E3779B9u);
    return (float)(s & 0xFFFFu) / 32768.f - 1.f;
}

// ---------------------------------------------------------------------------
// Canvas
// ---------------------------------------------------------------------------
void Canvas::clear(uint32_t c) {
    for (int i = 0; i < W * H; ++i) px[i] = c;
}

void Canvas::blendPx(int x, int y, uint32_t c, float a) {
    if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return;
    if (a <= 0.f) return;
    uint32_t* p = &px[y * W + x];
    if (a >= 1.f) *p = c; else *p = blend(*p, c, a);
}

void Canvas::rect(int x, int y, int w, int h, uint32_t c, float a) {
    int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(W, x + w), y1 = std::min(H, y + h);
    if (x0 >= x1 || y0 >= y1) return;
    if (a >= 1.f) {
        for (int yy = y0; yy < y1; ++yy) { uint32_t* row = px + yy * W; for (int xx = x0; xx < x1; ++xx) row[xx] = c; }
    } else if (a > 0.f) {
        for (int yy = y0; yy < y1; ++yy) { uint32_t* row = px + yy * W; for (int xx = x0; xx < x1; ++xx) row[xx] = blend(row[xx], c, a); }
    }
}

void Canvas::frame(int x, int y, int w, int h, uint32_t c, float a) {
    rect(x, y, w, 1, c, a); rect(x, y + h - 1, w, 1, c, a);
    rect(x, y, 1, h, c, a); rect(x + w - 1, y, 1, h, c, a);
}

void Canvas::line(float x0, float y0, float x1, float y1, uint32_t c, float a, int thick) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = std::sqrt(dx * dx + dy * dy);
    int steps = (int)len + 1;
    if (steps > 4000) steps = 4000;
    for (int i = 0; i <= steps; ++i) {
        float t = (float)i / (float)steps;
        int x = (int)(x0 + dx * t), y = (int)(y0 + dy * t);
        if (thick <= 1) blendPx(x, y, c, a);
        else {
            float r = thick * 0.5f;
            int r2 = (int)(r * r);
            int ir = (int)r;
            for (int oy = -ir; oy <= ir; ++oy) for (int ox = -ir; ox <= ir; ++ox)
                if (ox * ox + oy * oy <= r2) blendPx(x + ox, y + oy, c, a);
        }
    }
}

void Canvas::circleFill(float cx, float cy, float r, uint32_t c, float a, bool ring) {
    if (r <= 0.f) return;
    int x0 = (int)std::floor(cx - r), x1 = (int)std::ceil(cx + r);
    int y0 = (int)std::floor(cy - r), y1 = (int)std::ceil(cy + r);
    x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(W - 1, x1); y1 = std::min(H - 1, y1);
    float r2 = r * r, ri2 = (r - 1.2f) * (r - 1.2f);
    for (int y = y0; y <= y1; ++y) {
        float dy = (float)y - cy;
        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x - cx;
            float d2 = dx * dx + dy * dy;
            if (d2 <= r2 && (!ring || d2 >= ri2)) blendPx(x, y, c, a);
        }
    }
}

void Canvas::circleLine(float cx, float cy, float r, uint32_t c, float a, int thick) {
    if (r <= 0.f) return;
    int steps = (int)(TAU * r * 0.9f) + 8;
    if (steps > 3000) steps = 3000;
    for (int i = 0; i < steps; ++i) {
        float t = TAU * (float)i / (float)steps;
        int x = (int)(cx + std::cos(t) * r), y = (int)(cy + std::sin(t) * r);
        if (thick <= 1) blendPx(x, y, c, a); else circleFill((float)x, (float)y, thick * 0.5f, c, a);
    }
}

void Canvas::ringArc(float cx, float cy, float r, float a0, float a1, uint32_t c, float a, int thick) {
    if (r <= 0.f || a1 <= a0) return;
    int steps = (int)((a1 - a0) * r * 0.9f) + 4;
    if (steps > 3000) steps = 3000;
    for (int i = 0; i <= steps; ++i) {
        float t = a0 + (a1 - a0) * (float)i / (float)steps;
        int x = (int)(cx + std::cos(t) * r), y = (int)(cy + std::sin(t) * r);
        if (thick <= 1) blendPx(x, y, c, a); else circleFill((float)x, (float)y, thick * 0.5f, c, a);
    }
}

void Canvas::poly(const Vec2* pts, int n, uint32_t c, float a) {
    if (n < 3) return;
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < n; ++i) { minx = std::min(minx, pts[i].x); maxx = std::max(maxx, pts[i].x); miny = std::min(miny, pts[i].y); maxy = std::max(maxy, pts[i].y); }
    int y0 = std::max(0, (int)std::floor(miny)), y1 = std::min(H - 1, (int)std::ceil(maxy));
    int x0 = std::max(0, (int)std::floor(minx)), x1 = std::min(W - 1, (int)std::ceil(maxx));
    for (int y = y0; y <= y1; ++y) {
        float fy = (float)y + 0.5f;
        for (int x = x0; x <= x1; ++x) {
            float fx = (float)x + 0.5f;
            bool inside = false;
            for (int i = 0, j = n - 1; i < n; j = i++) {
                float xi = pts[i].x, yi = pts[i].y, xj = pts[j].x, yj = pts[j].y;
                if (((yi > fy) != (yj > fy)) && (fx < (xj - xi) * (fy - yi) / (yj - yi) + xi)) inside = !inside;
            }
            if (inside) blendPx(x, y, c, a);
        }
    }
}

void Canvas::diamond(float cx, float cy, float r, uint32_t c, float a) {
    Vec2 p[4] = { Vec2(cx, cy - r), Vec2(cx + r, cy), Vec2(cx, cy + r), Vec2(cx - r, cy) };
    poly(p, 4, c, a);
}

void Canvas::glow(float cx, float cy, float r, uint32_t c, float a) {
    if (r <= 0.f) return;
    int x0 = std::max(0, (int)(cx - r)), x1 = std::min(W - 1, (int)(cx + r));
    int y0 = std::max(0, (int)(cy - r)), y1 = std::min(H - 1, (int)(cy + r));
    for (int y = y0; y <= y1; ++y) {
        float dy = (float)y - cy;
        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x - cx;
            float d = std::sqrt(dx * dx + dy * dy) / r;
            if (d < 1.f) blendPx(x, y, c, a * (1.f - d) * (1.f - d));
        }
    }
}

// ---------------------------------------------------------------------------
// Text helpers (GDI into the DIB memory DC)
// ---------------------------------------------------------------------------
namespace {
struct FontEntry { int size; bool bold; HFONT h; };
std::vector<FontEntry>& fontCache() { static std::vector<FontEntry> v; return v; }

HFONT getFont(int size, bool bold) {
    for (auto& f : fontCache()) if (f.size == size && f.bold == bold) return f.h;
    HFONT h = CreateFontW(-size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                          L"Microsoft YaHei UI");
    fontCache().push_back({ size, bold, h });
    return h;
}

struct ScopedFont {
    HDC dc; HFONT old;
    ScopedFont(HDC d, int size, bool bold) : dc(d) { old = (HFONT)SelectObject(dc, getFont(size, bold)); }
    ~ScopedFont() { SelectObject(dc, old); }
};
}

int Renderer::textWidth(const wchar_t* s, int size, bool bold) {
    if (!memDC) return 0;
    ScopedFont sf(memDC, size, bold);
    SIZE sz; sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32W(memDC, s, (int)wcslen(s), &sz);
    return sz.cx;
}

void Renderer::drawText(int x, int y, const wchar_t* s, int size, uint32_t col, int align, bool bold) {
    if (!memDC || !s || !*s) return;
    ScopedFont sf(memDC, size, bold);
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB((col >> 16) & 255, (col >> 8) & 255, col & 255));
    SIZE sz; sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32W(memDC, s, (int)wcslen(s), &sz);
    int tx = x;
    if (align == 1) tx = x - sz.cx / 2;
    else if (align == 2) tx = x - sz.cx;
    TextOutW(memDC, tx, y, s, (int)wcslen(s));
}

// ---------------------------------------------------------------------------
// Renderer lifetime
// ---------------------------------------------------------------------------
bool Renderer::init(HWND h) {
    hwnd = h;
    windowDC = GetDC(hwnd);
    if (!windowDC) return false;
    memDC = CreateCompatibleDC(windowDC);
    if (!memDC) { ReleaseDC(hwnd, windowDC); windowDC = nullptr; hwnd = nullptr; return false; }
    BITMAPINFO bi;
    std::memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    bmp = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) { DeleteObject(bmp); bmp = nullptr; }
        DeleteDC(memDC); memDC = nullptr;
        ReleaseDC(hwnd, windowDC); windowDC = nullptr; hwnd = nullptr;
        return false;
    }
    canvas.px = (uint32_t*)bits;
    oldBmp = SelectObject(memDC, bmp);
    SetBkMode(memDC, TRANSPARENT);
    return true;
}

void Renderer::shutdown() {
    for (auto& f : fontCache()) if (f.h) DeleteObject(f.h);
    fontCache().clear();
    if (memDC && oldBmp) { SelectObject(memDC, oldBmp); oldBmp = nullptr; }
    if (bmp) DeleteObject(bmp);
    if (memDC) DeleteDC(memDC);
    if (windowDC) ReleaseDC(hwnd, windowDC);
    bmp = nullptr; memDC = nullptr; windowDC = nullptr; hwnd = nullptr;
    canvas.px = nullptr;
}

// ---------------------------------------------------------------------------
// Shape helpers
// ---------------------------------------------------------------------------
static void polyReg(Canvas& cv, Vec2 c, float r, int n, float rotA, uint32_t col, float alpha = 1.f) {
    Vec2 pts[32];
    if (n > 32) n = 32;
    for (int i = 0; i < n; ++i) { float a = rotA + TAU * (float)i / (float)n; pts[i] = c + vfromAngle(a) * r; }
    cv.poly(pts, n, col, alpha);
}

static void polyStar(Canvas& cv, Vec2 c, float r1, float r2, int n, float rotA, uint32_t col, float alpha = 1.f) {
    Vec2 pts[32]; int m = n * 2; if (m > 32) m = 32;
    for (int i = 0; i < m; ++i) { float a = rotA + TAU * (float)i / (float)m; float r = (i & 1) ? r2 : r1; pts[i] = c + vfromAngle(a) * r; }
    cv.poly(pts, m, col, alpha);
}

static void drawGear(Canvas& cv, Vec2 center, float R, int teeth, float rotA, uint32_t col, float alpha) {
    cv.circleLine(center.x, center.y, R, col, alpha, 2);
    cv.circleLine(center.x, center.y, R * 0.55f, col, alpha, 1);
    for (int i = 0; i < teeth; ++i) {
        float a = rotA + (float)i * TAU / (float)teeth;
        Vec2 p1 = center + vfromAngle(a) * (R * 0.98f), p2 = center + vfromAngle(a) * (R * 1.22f);
        cv.line(p1.x, p1.y, p2.x, p2.y, col, alpha, 4);
    }
    for (int i = 0; i < teeth / 2; ++i) {
        float a = rotA + (float)i * TAU / (float)(teeth / 2);
        Vec2 p = center + vfromAngle(a) * (R * 0.30f);
        cv.circleFill(p.x, p.y, 2.6f, col, alpha);
    }
}

// ---------------------------------------------------------------------------
// Background
// ---------------------------------------------------------------------------
static void drawBackground(Canvas& cv, float t) {
    cv.clear(C_BG);
    // grid
    for (int x = 0; x <= W; x += 64) {
        uint32_t c = (x % 256 == 0) ? 0x16262A : 0x102024;
        cv.rect(x, 0, 1, H, c, 1.f);
    }
    for (int y = 0; y <= H; y += 64) {
        uint32_t c = (y % 256 == 0) ? 0x16262A : 0x102024;
        cv.rect(0, y, W, 1, c, 1.f);
    }
    // large drifting gears in corners (punk-collapse machinery)
    drawGear(cv, Vec2(78.f, 70.f), 52.f, 10, t * 0.25f, 0x1B3438, 0.85f);
    drawGear(cv, Vec2((float)W - 84.f, (float)H - 74.f), 64.f, 12, -t * 0.2f, 0x1B3438, 0.85f);
    // broken seal / 符箓 squares mid-field
    float ra = t * 0.12f;
    for (int k = 0; k < 2; ++k) {
        float R = k == 0 ? 118.f : 96.f;
        Vec2 c((float)W * 0.5f + 250.f, (float)H * 0.5f - 30.f);
        Vec2 pts[4];
        for (int i = 0; i < 4; ++i) { float a = ra * (k ? -1.f : 1.f) + PI * 0.25f + i * TAU / 4.f; pts[i] = c + vfromAngle(a) * R; }
        for (int i = 0; i < 4; ++i) cv.line(pts[i].x, pts[i].y, pts[(i + 1) % 4].x, pts[(i + 1) % 4].y, 0x142A2E, 0.9f, 2);
    }
    // corner rune ticks
    for (int i = 0; i < 6; ++i) {
        cv.rect(18 + i * 10, H - 26, 5, 5, 0x1B3438, 0.9f);
        cv.rect(W - 26 - i * 10, 18, 5, 5, 0x1B3438, 0.9f);
    }
    // crosshair guides
    cv.rect(W / 2 - 1, 0, 2, 40, 0x1E3A3E, 0.8f);
    cv.rect(W / 2 - 1, H - 40, 2, 40, 0x1E3A3E, 0.8f);
    cv.rect(0, H / 2 - 1, 40, 2, 0x1E3A3E, 0.8f);
    cv.rect(W - 40, H / 2 - 1, 40, 2, 0x1E3A3E, 0.8f);
}

// CRT-ish post: scanlines + edge vignette
static void drawPost(Canvas& cv, const Game& g) {
    // every 3rd row darkened
    for (int y = 0; y < H; y += 3) {
        uint32_t* row = cv.px + y * W;
        for (int x = 0; x < W; ++x) row[x] = (row[x] >> 1) & 0x7F7F7F;
    }
    // vignette strips
    const int hb = 70, vb = 40;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < hb; ++x) {
            float a = (1.f - (float)x / (float)hb) * 0.55f;
            if (y < vb) a = std::max(a, (1.f - (float)y / (float)vb) * 0.55f);
            if (y >= H - vb) a = std::max(a, (1.f - (float)(H - y) / (float)vb) * 0.55f);
            if (a > 0.01f) { uint32_t* p = &cv.px[y * W + x]; *p = blend(*p, 0x000000, a); uint32_t* q = &cv.px[y * W + (W - 1 - x)]; *q = blend(*q, 0x000000, a); }
        }
    }
    if (g.hurtFlash > 0.f) {
        float a = clampf(g.hurtFlash / 0.48f, 0.f, 1.f);
        for (int y = 0; y < H; ++y) for (int x = 0; x < 24; ++x) {
            float k = (1.f - (float)x / 24.f) * 0.55f * a;
            uint32_t* p = &cv.px[y * W + x]; *p = blend(*p, C_CRIMSON, k);
            uint32_t* q = &cv.px[y * W + (W - 1 - x)]; *q = blend(*q, C_CRIMSON, k);
        }
    }
}

// ---------------------------------------------------------------------------
// World rendering (play / paused / victory / gameover all share it)
// ---------------------------------------------------------------------------
static void drawEnemy(Canvas& cv, const Enemy& e, const Game& g, Vec2 off) {
    Vec2 p(e.pos.x + off.x, e.pos.y + off.y);
    float r = e.radius;
    uint32_t col = EDEFS[e.type].color;
    if (e.flash > 0.f) col = blend(col, C_BONE, clampf(e.flash * 0.85f, 0.f, 1.f));

    if (e.shard) {
        cv.diamond(p.x, p.y, r + 1.f, col, 1.f);
        cv.diamond(p.x, p.y, r * 0.45f, C_BONE, 0.9f);
        return;
    }
    switch (e.type) {
    case E_WRAITH: {
        cv.circleFill(p.x - e.vel.x * 0.045f, p.y - e.vel.y * 0.045f, r, col, 0.22f);
        cv.circleFill(p.x - e.vel.x * 0.09f, p.y - e.vel.y * 0.09f, r * 0.8f, col, 0.12f);
        polyReg(cv, p, r, 6, e.t * 1.5f + (float)e.id, col, 1.f);
        polyReg(cv, p, r * 0.52f, 3, -e.t * 2.4f, C_BONE, 0.85f);
        Vec2 f = vfromAngle(e.angle), sd = vperp(f);
        Vec2 eyeL = p + f * (r * 0.35f) + sd * 3.6f, eyeR = p + f * (r * 0.35f) - sd * 3.6f;
        cv.circleFill(eyeL.x, eyeL.y, 1.9f, C_AMBER, 1.f);
        cv.circleFill(eyeR.x, eyeR.y, 1.9f, C_AMBER, 1.f);
        break;
    }
    case E_GUNNER: {
        polyReg(cv, p, r, 4, e.angle + PI * 0.25f, col, 1.f);
        polyReg(cv, p, r * 0.52f, 4, e.angle + PI * 0.25f, C_BONE, 0.8f);
        float aimA = e.state == 1 ? e.aimAngle : e.angle;
        Vec2 ad = vfromAngle(aimA), pr = vperp(ad);
        Vec2 a1 = p + ad * (r + 16.f);
        cv.line(p.x + ad.x * (r * 0.5f), p.y + ad.y * (r * 0.5f), a1.x, a1.y, C_BONE, 0.95f, 3);
        Vec2 bow = p + ad * (r + 5.f);
        cv.line((bow + pr * 12.f).x, (bow + pr * 12.f).y, (bow - pr * 12.f).x, (bow - pr * 12.f).y, C_AMBER, 0.95f, 2);
        if (e.state == 1) {
            float k = 1.f - e.timer / 0.42f;
            Vec2 st = p + ad * (r + 7.f);
            float len = 640.f;
            for (int i = 0; i < 14; ++i) {
                float t0 = (float)i / 14.f * len, t1 = t0 + len / 14.f * 0.55f;
                Vec2 q0 = st + ad * t0, q1 = st + ad * t1;
                cv.line(q0.x, q0.y, q1.x, q1.y, e.elite ? C_MAGENTA : C_AMBER, 0.18f + 0.45f * k, 1);
            }
            Vec2 dot = p + ad * (r + 9.f);
            cv.circleFill(dot.x, dot.y, 2.5f + 3.5f * k, C_BONE, 0.9f);
        }
        break;
    }
    case E_DASHER: {
        if (e.state == 2) {
            Vec2 bk = p - vnorm(e.vel) * 40.f;
            cv.line(bk.x, bk.y, p.x, p.y, col, 0.45f, (int)(r * 1.3f));
            cv.line(bk.x, bk.y, p.x, p.y, C_BONE, 0.35f, 2);
        }
        polyReg(cv, p, r * 1.2f, 3, e.angle, col, 1.f);
        polyReg(cv, p, r * 0.55f, 3, e.angle + PI, C_BONE, 0.82f);
        if (e.state == 1) {
            float k = 1.f - e.timer / 0.58f;
            Vec2 ad = vfromAngle(e.aimAngle);
            float base = r + 10.f + std::fmod(g.simTime * 70.f, 22.f);
            for (int i = 0; i < 8; ++i) {
                float t0 = base + i * 22.f, t1 = t0 + 12.f + 10.f * k;
                Vec2 q0 = p + ad * t0, q1 = p + ad * t1;
                cv.line(q0.x, q0.y, q1.x, q1.y, col, 0.25f + 0.5f * k, 2);
            }
            cv.circleLine(p.x, p.y, r + 9.f + 4.f * (float)((int)(g.simTime * 30.f) % 2), C_BONE, 0.55f, 1);
        }
        break;
    }
    case E_MATRON: {
        cv.glow(p.x, p.y, r * 2.0f, col, 0.18f);
        cv.circleFill(p.x, p.y, r, col, 1.f);
        polyReg(cv, p, r * 0.64f, 4, e.angle, C_BONE, 0.85f);
        cv.circleFill(p.x, p.y, r * 0.3f, C_CRIMSON, 0.9f);
        for (int i = 0; i < 3; ++i) {
            Vec2 q = p + vfromAngle(e.t * 2.2f + (float)i * TAU / 3.f) * (r + 7.f);
            cv.circleFill(q.x, q.y, 4.f, C_ORANGE, 0.95f);
        }
        cv.circleLine(p.x, p.y, r + 9.f + 2.f * std::sin(e.pulse * 5.f), col, 0.35f, 1);
        break;
    }
    case E_TANK: {
        if (e.state == 1) {
            float k = 1.f - e.timer / 0.82f;
            for (int i = 0; i < 24; i += 2) {
                float a0 = (float)i * TAU / 24.f, a1 = a0 + TAU / 24.f;
                cv.ringArc(p.x, p.y, 162.f, a0, a1, e.elite ? C_MAGENTA : C_AMBER, 0.30f + 0.35f * k, 3);
            }
            cv.circleLine(p.x, p.y, 162.f, C_AMBER, 0.16f + 0.18f * k, 1);
            cv.circleLine(p.x, p.y, 40.f + 122.f * k, C_AMBER, 0.25f + 0.45f * (1.f - k), 1);
        }
        polyReg(cv, p, r, 8, e.angle + PI * 0.125f, col, 1.f);
        polyReg(cv, p, r * 0.72f, 4, PI * 0.25f, 0x3A2E18, 1.f);
        polyReg(cv, p, r * 0.42f, 4, PI * 0.25f, C_AMBER, 0.9f);
        cv.line(p.x - r * 0.9f, p.y, p.x + r * 0.9f, p.y, C_BONE, 0.22f, 1);
        cv.line(p.x, p.y - r * 0.9f, p.x, p.y + r * 0.9f, C_BONE, 0.22f, 1);
        break;
    }
    }
    if (e.elite) {
        cv.circleLine(p.x, p.y, r + 7.f, C_AMBER, 0.6f, 1);
        cv.diamond(p.x, p.y - r - 14.f, 4.f, C_AMBER, 0.95f);
        cv.diamond(p.x - r - 10.f, p.y, 2.5f, C_AMBER, 0.7f);
        cv.diamond(p.x + r + 10.f, p.y, 2.5f, C_AMBER, 0.7f);
    }
    if (e.flash > 0.05f) cv.circleFill(p.x, p.y, r * 1.02f, C_BONE, e.flash * 0.45f);
    if (e.hp < e.maxHp) {
        float w = std::max(22.f, r * 2.f + 6.f);
        int x = (int)(p.x - w * 0.5f), y = (int)(p.y - r - 12.f);
        cv.rect(x, y, (int)w, 3, 0x0A1012, 0.85f);
        float k = clampf(e.hp / e.maxHp, 0.f, 1.f);
        uint32_t hc = k > 0.5f ? C_GREEN : (k > 0.25f ? C_AMBER : C_CRIMSON);
        cv.rect(x, y, (int)(w * k), 3, hc, 1.f);
    }
}

static void drawWorld(Canvas& cv, const Game& g) {
    float t = g.simTime;
    drawBackground(cv, t);
    int ox = 0, oy = 0;
    if (g.shake > 0.05f) { ox = (int)(jitter() * g.shake); oy = (int)(jitter() * g.shake); }
    Vec2 off((float)ox, (float)oy);

    // spawn portals telegraph
    if (g.state == ST_PLAYING && !g.waveEnding) {
        for (size_t i = g.spawnCursor; i < g.plan.spawns.size(); ++i) {
            float dtl = g.plan.spawns[i].delay - g.waveTimer;
            if (dtl > 1.25f) break;
            if (dtl < 0.f) continue;
            Vec2 p(g.plan.spawns[i].pos.x + off.x, g.plan.spawns[i].pos.y + off.y);
            float k = 1.f - dtl / 1.25f;
            uint32_t col = EDEFS[g.plan.spawns[i].type].color;
            cv.circleLine(p.x, p.y, 15.f + 11.f * k, col, 0.30f + 0.45f * k, 2);
            cv.ringArc(p.x, p.y, 32.f - 13.f * k, 0.f, TAU * k, col, 0.65f, 2);
            cv.diamond(p.x, p.y, 6.f * (0.4f + 0.6f * k), col, 0.7f);
            if (g.plan.spawns[i].elite) cv.circleLine(p.x, p.y, 40.f - 12.f * k, C_AMBER, 0.75f, 1);
        }
    }

    // tank shockwaves
    for (auto& s : g.shocks) {
        float k = clampf(s.t / s.dur, 0.f, 1.f);
        float rr = lerpf(16.f, s.maxR, 1.f - (1.f - k) * (1.f - k));
        Vec2 p(s.pos.x + off.x, s.pos.y + off.y);
        cv.circleLine(p.x, p.y, rr, s.color, (1.f - k) * 0.9f, 4);
        cv.circleLine(p.x, p.y, rr * 0.84f, s.color, (1.f - k) * 0.35f, 2);
        for (int i = 0; i < 12; ++i) {
            float a = (float)i * TAU / 12.f + k * 1.5f;
            Vec2 q1 = p + vfromAngle(a) * (rr + 5.f), q2 = p + vfromAngle(a) * (rr + 17.f);
            cv.line(q1.x, q1.y, q2.x, q2.y, s.color, (1.f - k) * 0.6f, 2);
        }
    }

    // enemy bullets
    for (auto& b : g.bullets) {
        if (b.owner != 1) continue;
        Vec2 p(b.pos.x + off.x, b.pos.y + off.y);
        cv.glow(p.x, p.y, b.radius * 2.8f, b.color, 0.4f);
        cv.circleFill(p.x, p.y, b.radius, b.color, 1.f);
        cv.circleFill(p.x, p.y, b.radius * 0.42f, C_BONE, 1.f);
    }
    // player bullets
    for (auto& b : g.bullets) {
        if (b.owner != 0) continue;
        Vec2 p(b.pos.x + off.x, b.pos.y + off.y);
        Vec2 tail = p - vnorm(b.vel) * 13.f;
        cv.line(tail.x, tail.y, p.x, p.y, b.color, 0.85f, 5);
        cv.line(tail.x, tail.y, p.x, p.y, C_BONE, 0.95f, 2);
        cv.circleFill(p.x, p.y, 3.f, C_BONE, 1.f);
    }

    // enemies
    for (auto& e : g.enemies) drawEnemy(cv, e, g, off);

    // player
    {
        Vec2 pp(g.player.x + off.x, g.player.y + off.y);
        bool blink = g.playerInvuln > 0.f && (((int)(g.playerT * 22.f)) % 2 == 0);
        uint32_t body = blink ? C_BONE : 0xE9E2CC;
        float rotA = g.playerT * 1.5f;
        cv.circleFill(pp.x, pp.y + 3.f, PLAYER_RADIUS + 7.f, 0x000000, 0.28f);
        cv.ringArc(pp.x, pp.y, PLAYER_RADIUS + 6.f, rotA, rotA + 1.0f, C_TEAL, 0.85f, 2);
        cv.ringArc(pp.x, pp.y, PLAYER_RADIUS + 6.f, rotA + TAU / 3.f, rotA + TAU / 3.f + 1.0f, C_TEAL, 0.85f, 2);
        cv.ringArc(pp.x, pp.y, PLAYER_RADIUS + 6.f, rotA + 2.f * TAU / 3.f, rotA + 2.f * TAU / 3.f + 1.0f, C_TEAL, 0.85f, 2);
        if (g.level > 0) {
            uint32_t lc = WEAPONS[g.level].color;
            int nodes = g.level;
            for (int i = 0; i < nodes; ++i) {
                Vec2 q = pp + vfromAngle(rotA * 2.f + (float)i * TAU / (float)nodes) * 19.f;
                cv.circleFill(q.x, q.y, 3.f, lc, 0.95f);
            }
        }
        Vec2 ad = vfromAngle(g.aim);
        uint32_t wc = WEAPONS[g.level].color;
        float wl = 22.f + g.level * 2.f;
        Vec2 g0 = pp + ad * 6.f, g1 = pp + ad * (PLAYER_RADIUS + wl);
        cv.line(g0.x, g0.y, g1.x, g1.y, wc, 1.f, 5);
        cv.line(g0.x, g0.y, g1.x, g1.y, C_BONE, 0.9f, 2);
        if (g.muzzle > 0.05f) {
            Vec2 tip = pp + ad * (PLAYER_RADIUS + wl + 4.f);
            cv.circleFill(tip.x, tip.y, 5.f + 6.f * g.muzzle, C_BONE, 0.85f);
            cv.circleFill(tip.x, tip.y, 10.f * g.muzzle, wc, 0.5f);
        }
        cv.circleFill(pp.x, pp.y, PLAYER_RADIUS, body, 1.f);
        cv.circleFill(pp.x, pp.y, PLAYER_RADIUS - 4.f, 0x2A3A3E, 1.f);
        cv.circleFill(pp.x + ad.x * 4.f, pp.y + ad.y * 4.f, 4.6f, wc, 0.95f);
        if (g.playerInvuln > 0.f) cv.circleLine(pp.x, pp.y, PLAYER_RADIUS + 10.f, C_BONE, 0.22f + 0.28f * (float)((int)(g.playerT * 12.f) % 2), 1);
        // aim reticle
        Vec2 rm = pp + ad * 74.f;
        uint32_t rc = (g.state == ST_PLAYING) ? C_TEAL : C_DIM;
        cv.circleLine(rm.x, rm.y, 8.f, rc, 0.9f, 1);
        cv.line(rm.x - 13.f, rm.y, rm.x - 6.f, rm.y, rc, 0.9f, 1);
        cv.line(rm.x + 6.f, rm.y, rm.x + 13.f, rm.y, rc, 0.9f, 1);
        cv.line(rm.x, rm.y - 13.f, rm.x, rm.y - 6.f, rc, 0.9f, 1);
        cv.line(rm.x, rm.y + 6.f, rm.x, rm.y + 13.f, rc, 0.9f, 1);
    }

    // particles
    for (auto& pa : g.parts) {
        float k = clampf(pa.life / pa.maxLife, 0.f, 1.f);
        Vec2 p(pa.pos.x + off.x, pa.pos.y + off.y);
        float sz = pa.size * (0.4f + 0.6f * k);
        if (pa.kind == 1) cv.line(p.x, p.y, p.x - pa.vel.x * 0.02f, p.y - pa.vel.y * 0.02f, pa.color, k, (int)std::max(1.f, sz * 0.7f));
        else if (pa.kind == 2) cv.diamond(p.x, p.y, sz + 1.5f, pa.color, k);
        else cv.rect((int)(p.x - sz * 0.5f), (int)(p.y - sz * 0.5f), (int)sz + 1, (int)sz + 1, pa.color, k);
    }
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------
static std::wstring waveModTitle(int mod) {
    switch (mod) {
    case MOD_HASTE: return L"乱象 · 疾潮";
    case MOD_FURY: return L"乱象 · 狂怒";
    case MOD_SWARM: return L"乱象 · 蜂拥";
    }
    return L"稳定波次";
}
static std::wstring waveModDesc(int mod) {
    switch (mod) {
    case MOD_HASTE: return L"所有敌人移速 +15%";
    case MOD_FURY: return L"弩箭与震地更频繁、更快";
    case MOD_SWARM: return L"敌人数量预算 +20%";
    }
    return L"无修正";
}

static void drawHud(Renderer& R, const Game& g) {
    Canvas& cv = R.canvas;
    // HP
    int hx = 26, hy = 26, hw = 280, hh = 18;
    cv.rect(hx - 2, hy - 2, hw + 4, hh + 4, 0x060B0D, 0.85f);
    cv.frame(hx - 2, hy - 2, hw + 4, hh + 4, 0x2A4448, 1.f);
    float hk = clampf(g.playerHp / PLAYER_MAXHP, 0.f, 1.f);
    uint32_t hpc = hk > 0.5f ? C_CRIMSON : (hk > 0.25f ? C_ORANGE : C_CRIMSON);
    if (g.hurtFlash > 0.2f) hpc = C_BONE;
    cv.rect(hx, hy, (int)(hw * hk), hh, hpc, 1.f);
    for (int i = 1; i < 5; ++i) cv.rect(hx + hw * i / 5, hy, 1, hh, 0x060B0D, 0.7f);
    for (int i = 0; i < (int)(hw * hk); i += 3) cv.rect(hx + i, hy, 1, hh, 0x000000, 0.12f);
    wchar_t buf[128];
    swprintf(buf, 128, L"生命  %d / %d", (int)std::ceil(g.playerHp), (int)PLAYER_MAXHP);
    R.drawText(hx + hw + 12, hy - 1, buf, 16, C_BONE, 0, true);
    // XP
    int xb = 26, xy = 54, xw = 440, xhh = 12;
    int xpMax = XP_T3;
    cv.rect(xb - 2, xy - 2, xw + 4, xhh + 4, 0x060B0D, 0.85f);
    cv.frame(xb - 2, xy - 2, xw + 4, xhh + 4, 0x2A4448, 1.f);
    float xk = clampf((float)g.xp / (float)xpMax, 0.f, 1.f);
    uint32_t xpc = g.upgradeFlash > 0.05f ? C_BONE : C_TEAL;
    cv.rect(xb, xy, (int)(xw * xk), xhh, xpc, 1.f);
    cv.rect(xb + xw * XP_T2 / xpMax, xy - 3, 2, xhh + 6, C_BONE, 0.8f);
    cv.rect(xb + xw - 1, xy - 3, 2, xhh + 6, C_BONE, 0.8f);
    int need = xpForNextStage(g.level);
    if (need > 0) swprintf(buf, 128, L"经验  %d / %d   ·   下一阶：%s", g.xp, need, WEAPONS[g.level + 1].name);
    else swprintf(buf, 128, L"经验  %d  ·  已满阶", g.xp);
    R.drawText(xb + 4, xy + 15, buf, 16, C_DIM, 0, false);
    // weapon badge
    swprintf(buf, 128, L"武器 T%d · %s", g.level + 1, WEAPONS[g.level].name);
    int bw = R.textWidth(buf, 17, true) + 24;
    int bx = W - 26 - bw, by = 24;
    cv.rect(bx, by, bw, 30, 0x081012, 0.82f);
    cv.frame(bx, by, bw, 30, WEAPONS[g.level].color, 0.9f);
    cv.rect(bx + 8, by + 8, 12, 14, WEAPONS[g.level].color, 1.f);
    R.drawText(bx + 26, by + 5, buf, 17, C_BONE, 0, true);
    // stats top right
    swprintf(buf, 128, L"击杀 %d  精英 %d  得分 %d", g.kills, g.eliteKills, g.score);
    R.drawText(W - 26, 66, buf, 16, C_DIM, 2, false);
    int secs = (int)g.playTime;
    swprintf(buf, 128, L"命中率 %d%%  用时 %d:%02d", g.shots > 0 ? (int)(100.f * g.hits / g.shots) : 0, secs / 60, secs % 60);
    R.drawText(W - 26, 88, buf, 16, C_DIM, 2, false);
    // wave counter top center
    swprintf(buf, 128, L"第 %d / %d 波", g.wave, NUM_WAVES);
    R.drawText(W / 2, 22, buf, 26, C_BONE, 1, true);
    std::wstring mt = waveModTitle(g.waveMod);
    if (g.waveMod != MOD_NONE) R.drawText(W / 2, 56, mt.c_str(), 16, C_AMBER, 1, true);
    // remaining enemy pips
    int total = (int)g.plan.spawns.size();
    int alive = 0;
    for (const Enemy& e : g.enemies) if (!e.dead && !e.shard) alive++;
    int remain = total - (int)g.spawnCursor + alive;
    if (remain < 0) remain = 0;
    if (remain > total) remain = total;
    swprintf(buf, 128, L"本波敌人：%d / %d 已清除", total - remain, total);
    R.drawText(W / 2, 78, buf, 15, C_DIM, 1, false);
    // bottom hint (hidden under result overlays to avoid overlap)
    if (g.state == ST_PLAYING)
        R.drawText(26, H - 24, L"WASD/方向键 移动 · 鼠标瞄准 · 左键/空格 射击 · P/Esc 暂停 · F11 全屏 · M 静音", 15, C_DIM, 0, false);
}

static void drawBanner(Renderer& R, const Game& g) {
    Canvas& cv = R.canvas;
    if (g.bannerT > 0.f) {
        float remain = g.bannerT, total = g.bannerDur;
        float elapsed = total - remain;
        float a = clampf(std::min(elapsed * 6.f, remain * 2.5f), 0.f, 1.f);
        if (a > 0.01f) {
            int jitter = g.glitch > 0.05f ? (int)(std::sin(g.simTime * 70.f) * 3.f * g.glitch) : 0;
            std::wstring title = L"第 " + std::to_wstring(g.bannerWave) + L" 波";
            int cy = 196;
            // backdrop strip
            cv.rect(0, cy - 16, W, 112, 0x050A0C, 0.55f * a);
            cv.rect(0, cy - 16, W, 2, C_TEAL, 0.4f * a);
            cv.rect(0, cy + 94, W, 2, C_TEAL, 0.4f * a);
            uint32_t glitchC = blend(C_BG, C_MAGENTA, 0.55f * a);
            uint32_t mainC = blend(C_BG, C_BONE, a);
            R.drawText(W / 2 + 3 + jitter, cy, title.c_str(), 46, glitchC, 1, true);
            R.drawText(W / 2 - 3 - jitter, cy, title.c_str(), 46, blend(C_BG, C_TEAL, 0.6f * a), 1, true);
            R.drawText(W / 2, cy, title.c_str(), 46, mainC, 1, true);
            std::wstring sub = waveModTitle(g.bannerMod) + L" — " + waveModDesc(g.bannerMod);
            uint32_t subC = g.bannerMod != MOD_NONE ? blend(C_BG, C_AMBER, a) : blend(C_BG, C_DIM, a);
            R.drawText(W / 2, cy + 62, sub.c_str(), 20, subC, 1, true);
        }
    }
    if (g.clearBannerT > 0.f) {
        float a = clampf(g.clearBannerT * 2.f, 0.f, 1.f);
        R.drawText(W / 2, 300, L"波 次 肃 清", 34, blend(C_BG, C_TEAL, a), 1, true);
        if (g.wave < NUM_WAVES) R.drawText(W / 2, 344, L"整备中……下一波即将到来", 18, blend(C_BG, C_DIM, a), 1, false);
    }
}

// ---------------------------------------------------------------------------
// Title / overlays
// ---------------------------------------------------------------------------
static void drawTitle(Renderer& R, const Game& g) {
    Canvas& cv = R.canvas;
    drawBackground(cv, g.titleT);
    // giant faint rune seal behind title
    float ra = g.titleT * 0.25f;
    for (int i = 0; i < 3; ++i) cv.circleLine(W * 0.5f, 196.f, 150.f + i * 26.f, 0x163034, 0.6f, i == 1 ? 2 : 1);
    for (int i = 0; i < 8; ++i) {
        float a = ra + i * TAU / 8.f;
        Vec2 p = Vec2(W * 0.5f, 196.f) + vfromAngle(a) * 230.f;
        cv.diamond(p.x, p.y, 5.f, 0x1E3A3E, 0.9f);
    }
    // title with glitch layers
    int jitter = (int)(std::sin(g.titleT * 3.1f) * 2.f);
    R.drawText(W / 2 + 4, 140 + jitter, L"乱纪·七响", 76, blend(C_BG, C_MAGENTA, 0.55f), 1, true);
    R.drawText(W / 2 - 4, 140, L"乱纪·七响", 76, blend(C_BG, C_TEAL, 0.6f), 1, true);
    R.drawText(W / 2, 140, L"乱纪·七响", 76, C_BONE, 1, true);
    R.drawText(W / 2, 232, L"极 简 俯 视 角 P V E 射 击   ·   单文件   ·   纯代码绘制", 19, C_TEAL, 1, true);
    // tagline strip
    cv.rect(W / 2 - 300, 264, 600, 2, 0x2A4448, 1.f);
    R.drawText(W / 2, 274, L"齿轮咬合符箓，霓虹照见残印 —— 七波乱象，一轮到底。", 17, C_DIM, 1, false);

    // start prompt pulsing
    float pulse = 0.55f + 0.45f * (float)std::sin(g.titleT * 4.f);
    if (((int)(g.titleT * 2.2f)) % 5 != 4) {
        R.drawText(W / 2, 334, L"按 [ 空格 ] 或 [ 回车 ] 开始", 28, blend(C_BG, C_AMBER, 0.55f + 0.45f * pulse), 1, true);
    }
    // controls panel
    int px = 160, py = 398, pw = W - 320, ph = 150;
    cv.rect(px, py, pw, ph, 0x05090B, 0.72f);
    cv.frame(px, py, pw, ph, 0x244044, 1.f);
    R.drawText(px + 18, py + 10, L"操作", 18, C_TEAL, 0, true);
    R.drawText(px + 18, py + 40, L"WASD / 方向键 移动     鼠标 瞄准     鼠标左键 / 空格 射击", 18, C_BONE, 0, false);
    R.drawText(px + 18, py + 68, L"P / Esc 暂停     F11 全屏     M 静音     R 重开（暂停或结算时）", 18, C_BONE, 0, false);
    R.drawText(px + 18, py + 96, L"敌人越多越密；击杀积攒唯一的「经验」，自动升阶武器三次（T1→T3）。", 17, C_DIM, 0, false);
    R.drawText(px + 18, py + 121, L"7 波 · 每局随机编成 · 随机精英 · 随机「乱象」修正 · 单局约 2–3 分钟", 17, C_DIM, 0, false);
    // enemy legend row
    int ly = 574;
    const wchar_t* names[5] = { L"锈徒", L"机弩", L"刹影", L"分形母", L"瓮城铁卫" };
    int lx = 150;
    for (int i = 0; i < 5; ++i) {
        cv.circleFill((float)lx, (float)ly, 7.f, EDEFS[i].color, 1.f);
        cv.circleFill((float)lx, (float)ly, 3.f, C_BONE, 0.85f);
        R.drawText(lx + 14, ly - 9, names[i], 16, C_DIM, 0, false);
        lx += 150;
    }
    R.drawText(W - 26, H - 24, L"v1.0 · 全程序化视觉与音效", 14, C_DIM, 2, false);
    drawPost(cv, g);
}

static void drawStatLines(Renderer& R, const Game& g, int x, int y, bool victory) {
    wchar_t buf[192];
    int step = 40;
    swprintf(buf, 192, victory ? L"通关波次    7 / 7" : L"止步波次    %d / 7", g.wave > 7 ? 7 : g.wave);
    R.drawText(x, y, buf, 22, C_BONE, 0, false);
    swprintf(buf, 192, L"击杀         %d（精英 %d）", g.kills, g.eliteKills);
    R.drawText(x, y + step, buf, 22, C_BONE, 0, false);
    swprintf(buf, 192, L"得分         %d", g.score);
    R.drawText(x, y + step * 2, buf, 22, C_BONE, 0, false);
    int secs = (int)g.playTime;
    swprintf(buf, 192, L"用时         %d 分 %02d 秒", secs / 60, secs % 60);
    R.drawText(x, y + step * 3, buf, 22, C_BONE, 0, false);
    swprintf(buf, 192, L"命中率       %d%%   最终武器 T%d", g.shots > 0 ? (int)(100.f * g.hits / g.shots) : 0, g.level + 1);
    R.drawText(x, y + step * 4, buf, 22, C_BONE, 0, false);
    swprintf(buf, 192, L"累计承伤     %d", (int)std::ceil(g.damageTaken));
    R.drawText(x, y + step * 5, buf, 22, C_BONE, 0, false);
}

static void drawOverlay(Renderer& R, const Game& g) {
    Canvas& cv = R.canvas;
    cv.rect(0, 0, W, H, 0x05090B, 0.74f);
    if (g.state == ST_PAUSED) {
        R.drawText(W / 2, 150, L"暂 停", 56, C_BONE, 1, true);
        R.drawText(W / 2, 238, L"乱纪未息，按 P 或 Esc 返回战场", 20, C_TEAL, 1, false);
        const wchar_t* lines[] = {
            L"WASD / 方向键 移动    鼠标 瞄准    左键 / 空格 射击",
            L"P / Esc 继续    R 重新开始    M 静音    F11 全屏",
            L"松手即停火；受击后有 0.75 秒无敌时间。"
        };
        for (int i = 0; i < 3; ++i) R.drawText(W / 2, 322 + i * 40, lines[i], 20, C_DIM, 1, false);
        drawHud(R, g);
        return;
    }
    bool win = g.state == ST_VICTORY;
    uint32_t accent = win ? C_AMBER : C_CRIMSON;
    R.drawText(W / 2, 84, win ? L"胜 利" : L"崩 解", 72, accent, 1, true);
    {
        std::wstring sub = win ? std::wstring(L"七波乱象，尽数平定 —— 这座错乱的城暂时安静了。")
                               : (std::wstring(L"这一局构装在第 ") + std::to_wstring(g.wave) + L" 波被击穿了。");
        R.drawText(W / 2, 184, sub.c_str(), 21, C_BONE, 1, false);
    }
    int pw = 560, ph = 330, px = (W - pw) / 2, py = 244;
    cv.rect(px, py, pw, ph, 0x081012, 0.9f);
    cv.frame(px, py, pw, ph, blend(C_BG, accent, 0.9f), 1.f);
    cv.rect(px, py, pw, 3, accent, 1.f);
    drawStatLines(R, g, px + 54, py + 32, win);
    float pulse = 0.6f + 0.4f * (float)std::sin(g.stateTime * 4.f + 1.f);
    R.drawText(W / 2, 604, L"按 [ R ] 再战一局      [ Esc ] 退出", 26, blend(C_BG, C_BONE, 0.55f + 0.45f * pulse), 1, true);
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------
void Renderer::render(const Game& g) {
    if (!memDC || !canvas.px) return;
    if (g.state == ST_TITLE) { drawTitle(*this, g); return; }
    drawWorld(canvas, g);
    drawHud(*this, g);
    // banner & floating texts only while actively playing (keeps pause/result overlays clean)
    if (g.state == ST_PLAYING) {
        drawBanner(*this, g);
        for (auto& ft : g.texts) {
            float k = clampf(ft.life / ft.maxLife, 0.f, 1.f);
            uint32_t c = blend(C_BG, ft.color, k);
            drawText((int)ft.pos.x, (int)ft.pos.y, ft.txt, 16, c, 1, true);
        }
    }
    if (g.state == ST_PAUSED || g.state == ST_VICTORY || g.state == ST_GAMEOVER) drawOverlay(*this, g);
    drawPost(canvas, g);
}
