// 乱纪·七响 —entry point: Win32 shell, input, selftest, offline bot simulation, screenshot mode
#include <windows.h>
#include <mmsystem.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include "game.h"
#include "render.h"
#include "audio.h"

// ---------------------------------------------------------------------------
// Window / input globals
// ---------------------------------------------------------------------------
static bool g_keyDown[256];
static bool g_pressed[256];
static bool g_mouseDown = false;
static bool g_lButtonPressed = false;
static bool g_running = true;
static bool g_fullscreen = false;
static RECT g_savedRect;
static LONG g_savedStyle = 0;
static Renderer* g_renderer = nullptr;
static bool g_needPresent = true;

// Full-size offscreen back buffer used for the scaled (fullscreen) presentation.
// The letterboxed frame is composed here and then pushed to the window in ONE BitBlt;
// filling black + stretching directly on the window surface made the compositor show
// black frames between the two operations (visible flicker in fullscreen).
static HDC g_backDC = nullptr;
static HBITMAP g_backBmp = nullptr;
static HGDIOBJ g_backOld = nullptr;
static int g_backW = 0, g_backH = 0;

static void freeBackBuffer() {
    if (g_backDC && g_backOld) SelectObject(g_backDC, g_backOld);
    if (g_backBmp) DeleteObject(g_backBmp);
    if (g_backDC) DeleteDC(g_backDC);
    g_backDC = nullptr; g_backBmp = nullptr; g_backOld = nullptr; g_backW = g_backH = 0;
}

static bool ensureBackBuffer(HDC refDC, int cw, int ch) {
    if (g_backDC && g_backW == cw && g_backH == ch) return true;
    freeBackBuffer();
    g_backDC = CreateCompatibleDC(refDC);
    if (!g_backDC) return false;
    BITMAPINFO bi; std::memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    g_backBmp = CreateDIBSection(g_backDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!g_backBmp || !bits) { freeBackBuffer(); return false; }
    g_backOld = SelectObject(g_backDC, g_backBmp);
    g_backW = cw; g_backH = ch;
    return true;
}

static void presentTo(HDC dc, Renderer& R) {
    RECT rc; GetClientRect(R.hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    if (cw == W && ch == H) {
        freeBackBuffer();
        BitBlt(dc, 0, 0, W, H, R.memDC, 0, 0, SRCCOPY);
        return;
    }
    // Compose the letterboxed frame off-screen, then present it in a single blit.
    if (!ensureBackBuffer(dc, cw, ch)) return;
    float sx = (float)cw / (float)W, sy = (float)ch / (float)H;
    float s = std::min(sx, sy);
    int dw = (int)(W * s), dh = (int)(H * s);
    int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
    HBRUSH blk = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RECT all = { 0, 0, cw, ch };
    FillRect(g_backDC, &all, blk);
    SetStretchBltMode(g_backDC, HALFTONE);
    SetBrushOrgEx(g_backDC, 0, 0, nullptr);
    StretchBlt(g_backDC, dx, dy, dw, dh, R.memDC, 0, 0, W, H, SRCCOPY);
    BitBlt(dc, 0, 0, cw, ch, g_backDC, 0, 0, SRCCOPY);
}

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (g_renderer) presentTo(dc, *g_renderer);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        if (msg == WM_SYSKEYDOWN && wp == VK_F4 && (lp & (1 << 29))) break; // Alt+F4 -> DefWindowProc -> close
        int vk = (int)wp;
        if (vk >= 0 && vk < 256) {
            if (!(lp & 0x40000000)) g_pressed[vk] = true;
            g_keyDown[vk] = true;
        }
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        int vk = (int)wp;
        if (vk >= 0 && vk < 256) g_keyDown[vk] = false;
        return 0;
    }
    case WM_LBUTTONDOWN:
        g_mouseDown = true; g_lButtonPressed = true;
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP:
        g_mouseDown = false;
        ReleaseCapture();
        return 0;
    case WM_KILLFOCUS:
        std::memset(g_keyDown, 0, sizeof(g_keyDown));
        g_mouseDown = false;
        ReleaseCapture();
        return 0;
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        g_mouseDown = false;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void toggleFullscreen(HWND hwnd) {
    if (!g_fullscreen) {
        g_savedStyle = GetWindowLongW(hwnd, GWL_STYLE);
        GetWindowRect(hwnd, &g_savedRect);
        MONITORINFO mi; std::memset(&mi, 0, sizeof(mi)); mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
        g_fullscreen = true;
    } else {
        SetWindowLongW(hwnd, GWL_STYLE, g_savedStyle);
        SetWindowPos(hwnd, nullptr, g_savedRect.left, g_savedRect.top, g_savedRect.right - g_savedRect.left, g_savedRect.bottom - g_savedRect.top, SWP_FRAMECHANGED);
        g_fullscreen = false;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    g_needPresent = true;
}

static uint32_t newSeed() {
    LARGE_INTEGER li; QueryPerformanceCounter(&li);
    uint32_t s = (uint32_t)GetTickCount64() ^ (uint32_t)(li.QuadPart * 2654435761u) ^ 0xC0FFEE11u;
    return s ? s : 0x13579BDFu;
}

static void drainSfx(Game& g, Audio& audio) {
    for (int id : g.sfx) audio.play(id);
    g.sfx.clear();
}

// ---------------------------------------------------------------------------
// Offline bot used for balance simulation & screenshot staging (not used in play)
// ---------------------------------------------------------------------------
static InputState botInput(const Game& g, float t) {
    InputState in;
    Vec2 p = g.player;
    const Enemy* tgt = nullptr; float best = 1e9f;
    for (auto& e : g.enemies) {
        if (e.dead) continue;
        float d = vlen(e.pos - p);
        if (d < best) { best = d; tgt = &e; }
    }
    in.aim = tgt ? tgt->pos : p + Vec2(100.f, 0.f);
    in.fire = tgt != nullptr;
    Vec2 mv(0.f, 0.f);
    for (auto& e : g.enemies) {
        Vec2 dv = p - e.pos; float d = std::max(12.f, vlen(dv));
        float range = e.type == E_TANK ? 230.f : (e.type == E_DASHER ? 300.f : (e.type == E_GUNNER ? 230.f : 160.f));
        if (d < range) mv += vnorm(dv) * ((range - d) / range) * (e.type == E_TANK ? 2.6f : 1.7f);
        if (e.type == E_DASHER && e.state == 1) {
            Vec2 perp = vperp(vfromAngle(e.aimAngle));
            Vec2 rel = p - e.pos;
            float side = (rel.x * perp.x + rel.y * perp.y) >= 0.f ? 1.f : -1.f;
            mv += perp * side * 2.8f;
        }
    }
    for (auto& b : g.bullets) {
        if (b.owner != 1) continue;
        Vec2 rela = p - b.pos; float d = vlen(rela);
        Vec2 bn = vnorm(b.vel);
        float ahead = rela.x * bn.x + rela.y * bn.y;
        if (ahead > 0.f && ahead < 260.f && d < 150.f) {
            Vec2 perp = vperp(bn);
            float side = (rela.x * perp.x + rela.y * perp.y) >= 0.f ? 1.f : -1.f;
            mv += perp * side * (2.6f - d / 100.f) + vnorm(rela) * 0.4f;
        }
    }
    for (auto& s : g.shocks) {
        Vec2 dv = p - s.pos; float d = vlen(dv);
        if (d < s.maxR + 34.f) mv += vnorm(dv) * (d < s.maxR - 26.f ? -2.4f : 2.4f);
    }
    if (tgt) {
        Vec2 td = vnorm(tgt->pos - p);
        mv += vperp(td) * 0.85f * (((int)(t * 0.9f)) & 1 ? 1.f : -1.f);
    }
    Vec2 c((float)W * 0.5f, (float)H * 0.5f);
    Vec2 dc = c - p;
    if (vlen(dc) > 30.f) mv += vnorm(dc) * 0.30f;
    if (p.x < 90.f) mv.x += 1.3f;
    if (p.x > (float)W - 90.f) mv.x -= 1.3f;
    if (p.y < 84.f) mv.y += 1.3f;
    if (p.y > (float)H - 84.f) mv.y -= 1.3f;
    float ml = vlen(mv); if (ml > 1.f) mv = mv / ml;
    in.move = mv;
    return in;
}

struct SimResult {
    int state = ST_TITLE; int wave = 1; float time = 0.f; int kills = 0, eliteKills = 0, score = 0, xp = 0, level = 0;
    int shots = 0, hits = 0; float hp = 0.f, dmgTaken = 0.f;
};

static SimResult runSim(uint32_t seed, float maxSeconds) {
    Game g;
    g.resize(W, H);
    g.startRun(seed);
    SimResult r;
    const float dt = 1.f / 60.f;
    float t = 0.f;
    while (t < maxSeconds && g.state == ST_PLAYING) {
        InputState in = botInput(g, t);
        g.update(dt, in);
        g.sfx.clear();
        t += dt;
    }
    r.state = (int)g.state; r.wave = g.wave; r.time = g.playTime; r.kills = g.kills; r.eliteKills = g.eliteKills;
    r.score = g.score; r.xp = g.xp; r.level = g.level; r.shots = g.shots; r.hits = g.hits; r.hp = g.playerHp; r.dmgTaken = g.damageTaken;
    return r;
}

// ---------------------------------------------------------------------------
// BMP screenshot
// ---------------------------------------------------------------------------
static bool saveBMP(const wchar_t* path, const uint32_t* px) {
    FILE* f = _wfopen(path, L"wb");
    if (!f) return false;
    BITMAPFILEHEADER fh; std::memset(&fh, 0, sizeof(fh));
    BITMAPINFOHEADER ih; std::memset(&ih, 0, sizeof(ih));
    ih.biSize = sizeof(ih); ih.biWidth = W; ih.biHeight = H; ih.biPlanes = 1; ih.biBitCount = 32; ih.biCompression = BI_RGB;
    ih.biSizeImage = W * H * 4;
    fh.bfType = 0x4D42; fh.bfOffBits = (DWORD)(sizeof(fh) + sizeof(ih)); fh.bfSize = fh.bfOffBits + ih.biSizeImage;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    std::vector<uint32_t> row(W);
    for (int y = H - 1; y >= 0; --y) {
        std::memcpy(row.data(), px + y * W, W * 4);
        fwrite(row.data(), 4, W, f);
    }
    fclose(f);
    return true;
}

static bool shotMode(const std::wstring& mode, const std::wstring& outPath, uint32_t seed) {
    Renderer R;
    if (!R.init(nullptr)) return false;
    Game g;
    g.resize(W, H);
    const float dt = 1.f / 60.f;
    if (mode == L"title") {
        for (int i = 0; i < 70; ++i) g.update(dt, InputState());
    } else {
        g.startRun(seed);
        g.sfx.clear();
        if (mode == L"play" || mode == L"pause" || mode == L"victory" || mode == L"defeat") {
            float t = 0.f;
            int guard = 0;
            while (t < 240.f && guard < 20000 && g.state == ST_PLAYING) {
                if (mode == L"play" && g.wave >= 2 && g.enemies.size() >= 4 && g.kills >= 8) break;
                if (mode == L"victory" && g.state == ST_VICTORY) break;
                if (mode == L"defeat" && t > 20.f) break;
                InputState in = botInput(g, t);
                g.update(dt, in);
                g.sfx.clear();
                t += dt; guard++;
            }
            if (mode == L"pause") g.state = ST_PAUSED;
            if (mode == L"defeat") {
                if (g.state == ST_PLAYING) {
                    g.plan.spawns.clear(); g.spawnCursor = 0; g.enemies.clear(); g.bullets.clear(); g.shocks.clear();
                    g.playerInvuln = 0.f; g.hurtPlayer(130.f, g.player + Vec2(10.f, 0.f));
                }
                g.stateTime = 1.2f;
            }
            if (mode == L"victory") g.stateTime = 1.2f;
        } else if (mode == L"wave5" || mode == L"wave7") {
            int w = (mode == L"wave5") ? 5 : 7;
            g.wave = w - 1;
            g.beginWave(w);
            if (w == 5) g.addXp(XP_T2 + 10); else g.addXp(XP_T3 + 40);
            g.sfx.clear();
            float t = 0.f;
            for (int i = 0; i < 260 && g.state == ST_PLAYING; ++i) {
                InputState in = botInput(g, t);
                g.update(dt, in);
                g.sfx.clear();
                t += dt;
            }
        }
    }
    if (mode == L"title") { /* g.state == ST_TITLE, titleT advanced */ }
    R.render(g);
    bool ok = saveBMP(outPath.c_str(), R.canvas.px);
    R.shutdown();
    return ok;
}

// ---------------------------------------------------------------------------
// Headless selftest
// ---------------------------------------------------------------------------
static std::wstring waveSig(const WavePlan& p) {
    std::wstring s = L"M" + std::to_wstring(p.mod) + L":";
    for (auto& sp : p.spawns) {
        s += (wchar_t)(L'A' + sp.type);
        if (sp.elite) s += L'!';
    }
    return s;
}

static int runSelftest(const std::wstring& outPath) {
    std::string log;
    int checks = 0, fails = 0;
    auto check = [&](bool ok, const char* name) {
        checks++;
        log += ok ? "[PASS] " : "[FAIL] ";
        log += name; log += "\n";
        if (!ok) fails++;
    };

    // 1. wave director: determinism, bounds, schedule, diversity, allowed types
    {
        bool det = true, bounds = true, schedule = true, nonEmpty = true, allowed = true, diverse = true, eliteOk = true;
        int distinctWave5 = 0;
        std::vector<std::wstring> sigs;
        for (uint32_t seed = 1; seed <= 160; ++seed) {
            for (int wave = 1; wave <= NUM_WAVES; ++wave) {
                WavePlan a = generateWave(seed, wave), b = generateWave(seed, wave);
                if (waveSig(a) != waveSig(b)) det = false;
                if (a.spawns.empty()) nonEmpty = false;
                float limit = WAVE_BUDGET[wave - 1] * (a.mod == MOD_SWARM ? 1.20f : 1.f);
                if (a.budget > limit * 1.05f + 0.40f || a.budget < limit * 0.55f) bounds = false;
                int maxType = wave == 1 ? 0 : wave == 2 ? 1 : wave == 3 ? 2 : wave == 4 ? 3 : 4;
                int elites = 0; bool seen[E_TYPE_COUNT] = { false };
                float last = -1.f;
                for (auto& sp : a.spawns) {
                    if (sp.delay < last) schedule = false;
                    last = sp.delay;
                    if (sp.delay < 0.5f) schedule = false;
                    if (sp.pos.x < 30.f || sp.pos.x > W - 30.f || sp.pos.y < 30.f || sp.pos.y > H - 30.f) schedule = false;
                    if (sp.type < 0 || sp.type > maxType) allowed = false;
                    if (sp.elite) elites++;
                    if (sp.type >= 0 && sp.type < E_TYPE_COUNT) seen[sp.type] = true;
                }
                if (elites > 2) eliteOk = false;
                if (wave >= 3) {
                    int dc = 0; for (int i = 0; i < E_TYPE_COUNT; ++i) dc += seen[i] ? 1 : 0;
                    if (dc < 2) diverse = false;
                }
                if (wave == 5) sigs.push_back(waveSig(a));
            }
        }
        std::sort(sigs.begin(), sigs.end()); sigs.erase(std::unique(sigs.begin(), sigs.end()), sigs.end());
        distinctWave5 = (int)sigs.size();
        check(det, "wave director deterministic per seed");
        check(nonEmpty, "every wave has enemies");
        check(bounds, "every wave respects threat-point budget (+tolerance)");
        check(schedule, "spawn schedule monotonic, delayed >= 0.5s, in-bounds positions");
        check(allowed, "enemy type pool unlocks progressively per wave");
        check(diverse, "waves 3-7 always contain at least two enemy archetypes");
        check(eliteOk, "at most two elites per wave");
        check(distinctWave5 >= 30, "wave 5 composition varies strongly across seeds (>=30 distinct of 160)");
    }
    // 2. modifiers distribution
    {
        int cnt[4] = { 0, 0, 0, 0 };
        for (uint32_t seed = 1; seed <= 300; ++seed) { WavePlan p = generateWave(seed, 4 + (int)(seed % 4)); if (p.mod >= 0 && p.mod < 4) cnt[p.mod]++; }
        check(cnt[MOD_HASTE] > 15 && cnt[MOD_FURY] > 15 && cnt[MOD_SWARM] > 15, "all three swarm modifiers occur across random waves");
    }
    // 3. enemy differentiation table
    {
        bool distinct = true;
        for (int i = 0; i < E_TYPE_COUNT; ++i) for (int j = i + 1; j < E_TYPE_COUNT; ++j) {
            const EnemyDef& a = EDEFS[i]; const EnemyDef& b = EDEFS[j];
            if (a.hp == b.hp && a.speed == b.speed && a.damage == b.damage && a.radius == b.radius) distinct = false;
        }
        check(distinct, "enemy archetypes differ in stats");
        check(EDEFS[E_GUNNER].speed < EDEFS[E_DASHER].speed && EDEFS[E_DASHER].speed > EDEFS[E_WRAITH].speed, "dasher is faster than both wraith and gunner");
        check(EDEFS[E_TANK].hp > EDEFS[E_WRAITH].hp * 4.f, "tank is far tankier than wraith");
        check(WEAPONS[1].interval < WEAPONS[0].interval && WEAPONS[2].pellets == 3, "weapon stages differ in cadence / pellets");
    }
    // 4. single XP variable -> automatic three-stage weapon upgrade
    {
        Game g; g.resize(W, H); g.startRun(42);
        bool ok0 = g.level == 0 && std::wstring(WEAPONS[g.level].name) == L"残响 · 单发";
        g.addXp(XP_T2 - 1);
        bool stay = g.level == 0;
        g.addXp(1);
        bool up1 = g.level == 1;
        g.addXp(XP_T3 - XP_T2 - 1);
        bool hold1 = g.level == 1;
        g.addXp(1);
        bool up2 = g.level == 2;
        g.addXp(5000);
        bool cap = g.level == 2;
        check(ok0 && stay && up1 && hold1 && up2 && cap, "single XP pool triggers T1->T2 at 150 and T2->T3 at 520, level capped at 2");
        check(g.xp >= XP_T3, "XP keeps accumulating past final stage");
    }
    // 5. kill -> XP, score, kill count
    {
        Game g; g.resize(W, H); g.startRun(7);
        g.plan.spawns.clear(); g.spawnCursor = 0; g.enemies.clear(); g.bullets.clear();
        WaveSpawn ws; ws.type = E_WRAITH; ws.elite = false; ws.pos = g.player + Vec2(220.f, 0.f); ws.delay = 0.f;
        g.spawnEnemy(ws);
        int xp0 = g.xp;
        g.spawnBullet(g.enemies[0].pos, Vec2(0, 0), 5.f, 999.f, 0, C_TEAL, 2.f);
        InputState in; in.aim = g.player + Vec2(100.f, 0.f);
        g.update(1.f / 60.f, in);
        check(g.kills == 1 && g.score == 10 && g.xp == xp0 + 8 && g.enemies.empty(), "killing a wraith adds +8 XP, +10 score, +1 kill and removes it");
        // elite wraith grants more XP than a normal one
        Game g2; g2.resize(W, H); g2.startRun(7);
        g2.plan.spawns.clear(); g2.spawnCursor = 0; g2.enemies.clear();
        ws.type = E_MATRON; ws.elite = false; ws.pos = g2.player + Vec2(220.f, 0.f); g2.spawnEnemy(ws);
        g2.spawnBullet(g2.enemies[0].pos, Vec2(0, 0), 5.f, 999.f, 0, C_TEAL, 2.f);
        g2.update(1.f / 60.f, in);
        check(g2.enemies.size() == 2, "killing a matron splits it into exactly two shards");
    }
    // 6. damage & invulnerability frames & defeat
    {
        Game g; g.resize(W, H); g.startRun(9);
        g.playerInvuln = 0.f;
        float hp0 = g.playerHp;
        g.hurtPlayer(10.f, g.player + Vec2(5.f, 0.f));
        bool one = std::fabs(g.playerHp - (hp0 - 10.f)) < 0.01f;
        g.hurtPlayer(10.f, g.player + Vec2(5.f, 0.f));
        bool iframe = std::fabs(g.playerHp - (hp0 - 10.f)) < 0.01f;
        check(one && iframe, "player damage applies once and i-frames block immediate repeat hits");
        Game g2; g2.resize(W, H); g2.startRun(9);
        g2.playerInvuln = 0.f;
        g2.hurtPlayer(999.f, g2.player + Vec2(5.f, 0.f));
        check(g2.state == ST_GAMEOVER && g2.playerHp == 0.f, "lethal damage ends the run in game over");
    }
    // 7. enemy bullet collision
    {
        Game g; g.resize(W, H); g.startRun(9);
        g.plan.spawns.clear(); g.spawnCursor = 0; g.enemies.clear(); g.playerInvuln = 0.f;
        g.spawnBullet(g.player + Vec2(8.f, 0.f), Vec2(0, 0), 6.f, 11.f, 1, C_AMBER, 1.f);
        InputState in; in.aim = g.player + Vec2(100.f, 0.f);
        g.update(1.f / 60.f, in);
        check(std::fabs(g.playerHp - (PLAYER_MAXHP - 11.f)) < 0.01f, "enemy projectile damages the player for its listed damage");
    }
    // 8. every enemy archetype can hurt a stationary player within 7 seconds
    {
        const wchar_t* names[E_TYPE_COUNT] = { L"wraith", L"gunner", L"dasher", L"matron", L"tank" };
        for (int type = 0; type < E_TYPE_COUNT; ++type) {
            Game g; g.resize(W, H); g.startRun(21);
            g.plan.spawns.clear(); g.spawnCursor = 0; g.enemies.clear(); g.bullets.clear(); g.shocks.clear();
            g.playerInvuln = 0.f;
            WaveSpawn ws; ws.type = type; ws.elite = false; ws.pos = g.player + Vec2(250.f, 0.f); ws.delay = 0.f;
            g.spawnEnemy(ws);
            InputState in; in.aim = g.player + Vec2(100.f, 0.f);
            float t = 0.f;
            while (t < 8.f && g.state == ST_PLAYING && g.playerHp >= PLAYER_MAXHP) { g.update(1.f / 60.f, in); g.sfx.clear(); t += 1.f / 60.f; }
            std::string nm = "stationary player is damaged by ";
            nm += (type == 0 ? "wraith" : type == 1 ? "gunner" : type == 2 ? "dasher" : type == 3 ? "matron" : "tank");
            nm += " within 8s";
            (void)names;
            check(g.playerHp < PLAYER_MAXHP || g.state != ST_PLAYING, nm.c_str());
        }
    }
    // 9. wave clear -> next wave, and wave 7 clear -> victory
    {
        Game g; g.resize(W, H); g.startRun(5);
        g.plan.spawns.clear(); g.spawnCursor = 0; g.enemies.clear();
        InputState in; in.aim = g.player + Vec2(100.f, 0.f);
        for (int i = 0; i < 120; ++i) { g.update(1.f / 60.f, in); g.sfx.clear(); }
        check(g.wave == 2 && g.state == ST_PLAYING, "clearing wave 1 advances to wave 2 with a fresh plan");
        Game g2; g2.resize(W, H); g2.startRun(5);
        g2.plan.spawns.clear(); g2.spawnCursor = 0; g2.enemies.clear();
        g2.wave = NUM_WAVES;
        for (int i = 0; i < 120; ++i) { g2.update(1.f / 60.f, in); g2.sfx.clear(); }
        check(g2.state == ST_VICTORY, "clearing the 7th wave enters victory state");
    }
    // 10. bot simulation smoke + report victories / defeats exist
    {
        int victories = 0, defeats = 0, timeouts = 0; int bestWave = 0;
        std::string simlog;
        for (uint32_t seed = 100; seed < 112; ++seed) {
            SimResult r = runSim(seed, 420.f);
            if (r.state == ST_VICTORY) victories++; else if (r.state == ST_GAMEOVER) defeats++; else timeouts++;
            if (r.wave > bestWave) bestWave = r.wave;
            char buf[256];
            snprintf(buf, sizeof(buf), "  sim seed=%u state=%d wave=%d time=%.1f kills=%d elites=%d level=%d shots=%d hits=%d hp=%.0f taken=%.0f\n", seed, r.state, r.wave, r.time, r.kills, r.eliteKills, r.level, r.shots, r.hits, r.hp, r.dmgTaken);
            simlog += buf;
        }
        log += "Bot simulation (12 seeds, max 420s):\n" + simlog;
        check(victories > 0, "bot can fully clear all 7 waves (victory reachable)");
        check(defeats > 0 || timeouts == 0, "simulation terminates cleanly (no hang)");
    }

    log += "\nSELFTEST checks=" + std::to_string(checks) + " failures=" + std::to_string(fails) + "\n";
    FILE* f = _wfopen(outPath.c_str(), L"wb");
    if (f) { fwrite(log.c_str(), 1, log.size(), f); fclose(f); }
    return fails;
}

// ---------------------------------------------------------------------------
// GUI run
// ---------------------------------------------------------------------------
static int runGUI() {
    SetProcessDPIAware();
    WNDCLASSW wc; std::memset(&wc, 0, sizeof(wc));
        wc.style = 0;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"LXWuQiPveWindow";
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int wx = wa.left + ((wa.right - wa.left) - ww) / 2;
    int wy = wa.top + ((wa.bottom - wa.top) - wh) / 2;
    if (wy < wa.top) wy = wa.top;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"乱纪·七响 — PVE Arena", style, wx, wy, ww, wh, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 1;

    Renderer R;
    if (!R.init(hwnd)) { DestroyWindow(hwnd); return 1; }
    g_renderer = &R;
    Audio audio;
    bool audioOk = audio.init();
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    Game g;
    g.resize(W, H);
    float aimX = (float)W * 0.5f, aimY = (float)H * 0.4f;
    LARGE_INTEGER freq, prev; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&prev);
    double acc = 0.0;
    const double STEP = 1.0 / 60.0;

    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        if (g_pressed[VK_F11]) toggleFullscreen(hwnd);
        if (g_pressed['M']) {
            audio.setMuted(!audio.muted());
            if (!audio.muted()) audio.play(SFX_UI);
        }
        bool startPressed = g_pressed[VK_SPACE] || g_pressed[VK_RETURN] || g_lButtonPressed;
        if (g.state == ST_TITLE && startPressed) {
            g.startRun(newSeed());
            audio.play(SFX_UI);
            drainSfx(g, audio);
        } else if (g.state == ST_PLAYING && (g_pressed['P'] || g_pressed[VK_ESCAPE])) {
            g.state = ST_PAUSED;
            audio.play(SFX_UI);
        } else if (g.state == ST_PAUSED) {
            if (g_pressed['P'] || g_pressed[VK_ESCAPE]) { g.state = ST_PLAYING; audio.play(SFX_UI); }
            else if (g_pressed['R']) { g.startRun(newSeed()); drainSfx(g, audio); }
        } else if (g.state == ST_VICTORY || g.state == ST_GAMEOVER) {
            if (g_pressed['R']) { g.startRun(newSeed()); drainSfx(g, audio); }
            else if (g_pressed[VK_ESCAPE]) g_running = false;
        }

        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        {
            // map client pixels to 1024x640 canvas coordinates (inverse of presentTo's letterbox scale)
            RECT rc; GetClientRect(hwnd, &rc);
            int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
            if (cw > 0 && ch > 0) {
                float sc = std::min((float)cw / (float)W, (float)ch / (float)H);
                int dw = (int)(W * sc), dh = (int)(H * sc);
                int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
                if (sc > 0.f) { aimX = ((float)pt.x - dx) / sc; aimY = ((float)pt.y - dy) / sc; }
            }
        }

        InputState in;
        in.move = Vec2(
            ((g_keyDown['D'] || g_keyDown[VK_RIGHT]) ? 1.f : 0.f) - ((g_keyDown['A'] || g_keyDown[VK_LEFT]) ? 1.f : 0.f),
            ((g_keyDown['S'] || g_keyDown[VK_DOWN]) ? 1.f : 0.f) - ((g_keyDown['W'] || g_keyDown[VK_UP]) ? 1.f : 0.f));
        in.aim = Vec2(aimX, aimY);
        in.fire = g_mouseDown || g_keyDown[VK_SPACE];

        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        double dt = (double)(now.QuadPart - prev.QuadPart) / (double)freq.QuadPart;
        prev = now;
        if (dt > 0.1) dt = 0.1;
        if (dt < 0.0) dt = 0.0;
        acc += dt;
        int steps = 0;
        while (acc >= STEP && steps < 4) {
            g.update((float)STEP, in);
            drainSfx(g, audio);
            acc -= STEP; steps++;
        }
        if (acc > STEP * 2.0) acc = 0.0;
        audio.update();
        // Render/present only when the fixed-step simulation advanced (about 60 Hz) or
        // when the window explicitly needs a redraw (mode switch / expose).
        if (steps > 0 || g_needPresent) {
            R.render(g);
            HDC dc = GetDC(hwnd);
            if (dc) { presentTo(dc, R); ReleaseDC(hwnd, dc); }
            g_needPresent = false;
        }
        std::memset(g_pressed, 0, sizeof(g_pressed));
        g_lButtonPressed = false;

        Sleep(1);
    }
    (void)audioOk;
    audio.shutdown();
    g_renderer = nullptr;
    R.shutdown();
    freeBackBuffer();
    DestroyWindow(hwnd);
    return 0;
}

// ---------------------------------------------------------------------------
// Scripted real-message-loop UI test: drives the actual window procedure with
// posted Win32 key/mouse messages and checks state transitions.
// Usage: PVEShooter.exe --uitest <report.txt>
// ---------------------------------------------------------------------------
static int runUIAutoTest(const std::wstring& outPath) {
    SetProcessDPIAware();
    WNDCLASSW wc; std::memset(&wc, 0, sizeof(wc));
    wc.style = 0;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"LXWuQiPveAutoWindow";
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = { 0, 0, W, H };
    AdjustWindowRect(&rc, style, FALSE);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"乱纪·七响 — PVE Arena", style, 80, 60, ww, wh, nullptr, nullptr, wc.hInstance, nullptr);
    std::string log;
    int fails = 0, checks = 0;
    auto check = [&](bool ok, const char* name) {
        checks++;
        if (!ok) fails++;
        log += std::string(ok ? "[PASS] " : "[FAIL] ") + name + "\n";
    };
    auto writeReport = [&]() {
        log += "UIAUTO checks=" + std::to_string(checks) + " failures=" + std::to_string(fails) + "\n";
        FILE* f = _wfopen(outPath.c_str(), L"wb");
        if (f) { fwrite(log.c_str(), 1, log.size(), f); fclose(f); }
    };
    if (!hwnd) { log += "[FAIL] create window\n"; writeReport(); return 1; }
    Renderer R;
    if (!R.init(hwnd)) { log += "[FAIL] renderer init\n"; writeReport(); DestroyWindow(hwnd); return 1; }
    g_renderer = &R;
    Audio audio;
    bool audioOk = audio.init();
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    Game g;
    g.resize(W, H);
    LARGE_INTEGER freq, start, now, prev;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    prev = start;
    double acc = 0.0;
    const double STEP = 1.0 / 60.0;
    bool posted[32] = {false};
    float px0 = 0.f, wt0 = 0.f; int shots0 = 0;
    auto postKey = [&](UINT vk, bool down) {
        PostMessageW(hwnd, down ? WM_KEYDOWN : WM_KEYUP, (WPARAM)vk, (LPARAM)(down ? 0 : 0xC0000001));
    };
    auto postDown = [&](int idx) { if (!posted[idx]) posted[idx] = true; }; // marker helper
    (void)postDown;
    double el = 0.0;
    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;
        QueryPerformanceCounter(&now);
        el = (double)(now.QuadPart - start.QuadPart) / (double)freq.QuadPart;
        if (el > 12.0) break;

        // ---- scripted input (real posted Win32 messages) ----
        if (el > 0.60 && !posted[0]) { posted[0] = true; postKey(VK_RETURN, true); }
        if (el > 0.66 && !posted[1]) { posted[1] = true; postKey(VK_RETURN, false); }
        if (el > 1.30 && !posted[2]) {
            posted[2] = true;
            check(g.state == ST_PLAYING && g.wave == 1, "Enter on title starts a run (state=PLAYING, wave=1)");
            px0 = g.player.x; postKey('D', true);
        }
        if (el > 1.90 && !posted[3]) { posted[3] = true; postKey('D', false); }
        if (el > 1.95 && !posted[4]) {
            posted[4] = true;
            check(g.player.x > px0 + 15.f, "holding D moves the player right (posted key messages)");
            PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
        }
        if (el > 2.45 && !posted[5]) { posted[5] = true; check(g.shots > 0, "left mouse button fires (shots counter grows)"); PostMessageW(hwnd, WM_LBUTTONUP, 0, 0); }
        if (el > 2.55 && !posted[6]) { posted[6] = true; postKey('P', true); }
        if (el > 2.62 && !posted[7]) { posted[7] = true; postKey('P', false); }
        if (el > 2.95 && !posted[8]) {
            posted[8] = true;
            check(g.state == ST_PAUSED, "P pauses the run");
            wt0 = g.waveTimer; shots0 = g.shots;
        }
        if (el > 3.45 && !posted[9]) {
            posted[9] = true;
            check(g.state == ST_PAUSED && g.waveTimer == wt0 && g.shots == shots0, "paused simulation is frozen (wave timer and shots unchanged)");
            postKey('P', true);
        }
        if (el > 3.52 && !posted[10]) { posted[10] = true; postKey('P', false); }
        if (el > 3.85 && !posted[11]) { posted[11] = true; check(g.state == ST_PLAYING, "P resumes the run"); postKey('M', true); }
        if (el > 3.92 && !posted[12]) { posted[12] = true; postKey('M', false); }
        if (el > 4.20 && !posted[13]) { posted[13] = true; check(audio.muted(), "M mutes audio"); postKey('M', true); }
        if (el > 4.27 && !posted[14]) { posted[14] = true; postKey('M', false); }
        if (el > 4.55 && !posted[15]) { posted[15] = true; check(!audio.muted(), "M unmutes audio"); postKey(VK_F11, true); }
        if (el > 4.62 && !posted[16]) { posted[16] = true; postKey(VK_F11, false); }
        if (el > 4.95 && !posted[25]) {
            posted[25] = true;
            RECT cr; GetClientRect(hwnd, &cr);
            int cw = cr.right - cr.left, ch = cr.bottom - cr.top;
            bool canvasSized = (cw == W && ch == H);
            check(g_fullscreen && !canvasSized && g_backW == cw && g_backH == ch,
                  "fullscreen presents through an offscreen full-client back buffer");
        }
        if (el > 5.05 && !posted[17]) { posted[17] = true; check(g_fullscreen, "F11 enters fullscreen"); postKey(VK_F11, true); }
        if (el > 5.12 && !posted[18]) { posted[18] = true; postKey(VK_F11, false); }
        if (el > 5.60 && !posted[19]) {
            posted[19] = true;
            check(!g_fullscreen, "F11 restores windowed mode");
            g.playerInvuln = 0.f; g.hurtPlayer(999.f, g.player + Vec2(10.f, 0.f));
        }
        if (el > 6.05 && !posted[20]) { posted[20] = true; check(g.state == ST_GAMEOVER, "lethal damage enters game over"); postKey('R', true); }
        if (el > 6.12 && !posted[21]) { posted[21] = true; postKey('R', false); }
        if (el > 6.50 && !posted[22]) {
            posted[22] = true;
            check(g.state == ST_PLAYING && g.wave == 1 && g.kills == 0 && g.score == 0, "R restarts a fresh run from game over");
            g.state = ST_VICTORY; g.stateTime = 0.f;
        }
        if (el > 6.95 && !posted[23]) { posted[23] = true; postKey(VK_ESCAPE, true); }
        if (el > 7.02 && !posted[24]) { posted[24] = true; postKey(VK_ESCAPE, false); }
        if (!g_running) break;

        // ---- same per-frame pipeline as the interactive loop ----
        if (g_pressed[VK_F11]) toggleFullscreen(hwnd);
        if (g_pressed['M']) { audio.setMuted(!audio.muted()); if (!audio.muted()) audio.play(SFX_UI); }
        bool startPressed = g_pressed[VK_SPACE] || g_pressed[VK_RETURN] || g_lButtonPressed;
        if (g.state == ST_TITLE && startPressed) { g.startRun(newSeed()); audio.play(SFX_UI); drainSfx(g, audio); }
        else if (g.state == ST_PLAYING && (g_pressed['P'] || g_pressed[VK_ESCAPE])) { g.state = ST_PAUSED; audio.play(SFX_UI); }
        else if (g.state == ST_PAUSED) {
            if (g_pressed['P'] || g_pressed[VK_ESCAPE]) { g.state = ST_PLAYING; audio.play(SFX_UI); }
            else if (g_pressed['R']) { g.startRun(newSeed()); drainSfx(g, audio); }
        } else if (g.state == ST_VICTORY || g.state == ST_GAMEOVER) {
            if (g_pressed['R']) { g.startRun(newSeed()); drainSfx(g, audio); }
            else if (g_pressed[VK_ESCAPE]) g_running = false;
        }
        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        InputState in;
        in.move = Vec2(((g_keyDown['D'] || g_keyDown[VK_RIGHT]) ? 1.f : 0.f) - ((g_keyDown['A'] || g_keyDown[VK_LEFT]) ? 1.f : 0.f),
                       ((g_keyDown['S'] || g_keyDown[VK_DOWN]) ? 1.f : 0.f) - ((g_keyDown['W'] || g_keyDown[VK_UP]) ? 1.f : 0.f));
        in.aim = Vec2((float)pt.x, (float)pt.y);
        in.fire = g_mouseDown || g_keyDown[VK_SPACE];
        QueryPerformanceCounter(&now);
        double dt = (double)(now.QuadPart - prev.QuadPart) / (double)freq.QuadPart;
        prev = now;
        if (dt > 0.1) dt = 0.1;
        if (dt < 0.0) dt = 0.0;
        acc += dt;
        int steps = 0;
        while (acc >= STEP && steps < 4) { g.update((float)STEP, in); drainSfx(g, audio); acc -= STEP; steps++; }
        if (acc > STEP * 2.0) acc = 0.0;
        audio.update();
        if (steps > 0 || g_needPresent) {
            R.render(g);
            HDC dc = GetDC(hwnd);
            if (dc) { presentTo(dc, R); ReleaseDC(hwnd, dc); }
            g_needPresent = false;
        }
        std::memset(g_pressed, 0, sizeof(g_pressed));
        g_lButtonPressed = false;
        Sleep(1);
    }
    check(!g_running && posted[23], "Esc on the result screen closes the window loop");
    check(audioOk, "audio device initialised");
    g_running = true;
    audio.shutdown();
    g_renderer = nullptr;
    R.shutdown();
    freeBackBuffer();
    DestroyWindow(hwnd);
    writeReport();
    return fails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------
static std::vector<std::wstring> splitArgs(const wchar_t* cmd) {
    std::vector<std::wstring> out;
    std::wstring cur;
    bool inQ = false;
    for (const wchar_t* p = cmd; *p; ++p) {
        wchar_t c = *p;
        if (c == L'"') { inQ = !inQ; continue; }
        if (!inQ && (c == L' ' || c == L'\t')) { if (!cur.empty()) { out.push_back(cur); cur.clear(); } continue; }
        cur += c;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

int main() {
    SetProcessDPIAware();
    auto args = splitArgs(GetCommandLineW());
    if (args.size() >= 2 && args[1] == L"--selftest") {
        std::wstring out = args.size() >= 3 ? args[2] : L"selftest_report.txt";
        int fails = runSelftest(out);
        return fails == 0 ? 0 : 1;
    }
    if (args.size() >= 4 && args[1] == L"--simulate") {
        if (args.size() < 5) return 2; // --simulate <seed> <maxSeconds> <out.json>
        uint32_t seed = (uint32_t)wcstoul(args[2].c_str(), nullptr, 10);
        float secs = (float)wcstod(args[3].c_str(), nullptr);
        SimResult r = runSim(seed, secs);
        FILE* f = _wfopen(args[4].c_str(), L"wb");
        if (f) {
            fprintf(f, "{\"seed\":%u,\"state\":%d,\"victory\":%s,\"wave\":%d,\"time\":%.2f,\"kills\":%d,\"eliteKills\":%d,\"score\":%d,\"xp\":%d,\"level\":%d,\"shots\":%d,\"hits\":%d,\"hp\":%.1f,\"damageTaken\":%.1f}\n",
                    seed, r.state, r.state == ST_VICTORY ? "true" : "false", r.wave, r.time, r.kills, r.eliteKills, r.score, r.xp, r.level, r.shots, r.hits, r.hp, r.dmgTaken);
            fclose(f);
        }
        return 0;
    }
    if (args.size() >= 4 && args[1] == L"--shot") {
        uint32_t seed = args.size() >= 5 ? (uint32_t)wcstoul(args[4].c_str(), nullptr, 10) : 777u;
        bool ok = shotMode(args[2], args[3], seed);
        return ok ? 0 : 1;
    }
    if (args.size() >= 3 && args[1] == L"--uitest") {
        return runUIAutoTest(args[2]);
    }
    return runGUI();
}
