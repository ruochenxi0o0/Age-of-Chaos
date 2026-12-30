// 乱纪·七响 — software canvas + renderer declarations
#pragma once
#include <windows.h>
#include "game.h"

struct Canvas {
    uint32_t* px = nullptr;
    void clear(uint32_t c);
    void blendPx(int x, int y, uint32_t c, float a);
    void rect(int x, int y, int w, int h, uint32_t c, float a = 1.f);
    void frame(int x, int y, int w, int h, uint32_t c, float a = 1.f);
    void line(float x0, float y0, float x1, float y1, uint32_t c, float a = 1.f, int thick = 1);
    void circleFill(float cx, float cy, float r, uint32_t c, float a = 1.f, bool ring = false);
    void circleLine(float cx, float cy, float r, uint32_t c, float a = 1.f, int thick = 1);
    void ringArc(float cx, float cy, float r, float a0, float a1, uint32_t c, float a = 1.f, int thick = 1);
    void poly(const Vec2* pts, int n, uint32_t c, float a = 1.f);
    void diamond(float cx, float cy, float r, uint32_t c, float a = 1.f);
    void glow(float cx, float cy, float r, uint32_t c, float a = 1.f);
};

struct Renderer {
    HWND hwnd = nullptr;
    HDC windowDC = nullptr;
    HDC memDC = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ oldBmp = nullptr;
    Canvas canvas;
    bool init(HWND h);
    void shutdown();
    void render(const Game& g);
    void drawText(int x, int y, const wchar_t* s, int size, uint32_t col, int align = 0, bool bold = false);
    int textWidth(const wchar_t* s, int size, bool bold = false);
};
