// 乱纪·七响 — simulation core (no platform / rendering dependencies)
#pragma once
#include "common.h"

static constexpr int NUM_WAVES = 7;

// ---- palette (0xAARRGGBB) ----
static constexpr uint32_t C_INK    = 0xFF090C11u;
static constexpr uint32_t C_TEAL   = 0xFF3EE6D0u;
static constexpr uint32_t C_MAGENTA= 0xFFFF54A8u;
static constexpr uint32_t C_CRIMSON= 0xFFFF3D6Eu;
static constexpr uint32_t C_AMBER  = 0xFFFFC15Eu;
static constexpr uint32_t C_BRASS  = 0xFFD9A441u;
static constexpr uint32_t C_BONE   = 0xFFEFE6D2u;
static constexpr uint32_t C_GREEN  = 0xFF5BF0A0u;
static constexpr uint32_t C_VIOLET = 0xFF9B7BFFu;
static constexpr uint32_t C_BG     = 0xFF0A1014u;
static constexpr uint32_t C_DIM    = 0xFF8FA3A8u;
static constexpr uint32_t C_ORANGE = 0xFFFF7A3Du;

static constexpr float PLAYER_SPEED = 275.f;
static constexpr float PLAYER_RADIUS = 13.f;
static constexpr float PLAYER_MAXHP = 100.f;
static constexpr float PLAYER_IFRAMES = 0.75f;
static constexpr float WAVE_HEAL = 6.f;
static constexpr float WAVE_END_DELAY = 1.05f;

// Weapon stages: one experience variable, three automatic stages.
static constexpr int XP_T2 = 150;
static constexpr int XP_T3 = 520;
struct WeaponDef {
    float interval, dmg, speed, spread;
    int pellets;
    const wchar_t* name;
    uint32_t color;
};
static const WeaponDef WEAPONS[3] = {
    {0.235f, 14.f, 760.f, 0.00f, 1, L"残响 · 单发", C_TEAL},
    {0.155f, 17.f, 820.f, 0.00f, 1, L"机括 · 连发", C_AMBER},
    {0.200f, 16.f, 840.f, 0.16f, 3, L"崩世 · 散射", C_MAGENTA},
};
inline int xpForNextStage(int level) { return level == 0 ? XP_T2 : (level == 1 ? XP_T3 : -1); }

// ---- enemy catalogue: five differentiated archetypes ----
enum EnemyType { E_WRAITH = 0, E_GUNNER, E_DASHER, E_MATRON, E_TANK, E_TYPE_COUNT };
struct EnemyDef {
    const wchar_t* name;
    float hp, speed, radius, damage;
    int xp;
    float cost;
    uint32_t color;
};
static const EnemyDef EDEFS[E_TYPE_COUNT] = {
    {L"锈徒",     26.f, 105.f, 12.f, 12.f,  8, 1.0f, C_CRIMSON},
    {L"机弩",     44.f,  78.f, 15.f, 11.f, 14, 2.2f, C_AMBER},
    {L"刹影",     36.f, 150.f, 12.f, 18.f, 18, 2.6f, C_BONE},
    {L"分形母",   95.f,  55.f, 22.f, 12.f, 24, 3.4f, C_GREEN},
    {L"瓮城铁卫",170.f,  42.f, 26.f, 15.f, 34, 4.8f, C_BRASS},
};

// ---- random wave director ----
static constexpr float WAVE_BUDGET[NUM_WAVES] = {7.5f, 13.f, 22.f, 34.f, 50.f, 68.f, 92.f};
enum WaveMod { MOD_NONE = 0, MOD_HASTE, MOD_FURY, MOD_SWARM };
inline const wchar_t* modName(int m) {
    switch (m) {
        case MOD_HASTE: return L"乱象 · 疾（敌速 +15%）";
        case MOD_FURY:  return L"乱象 · 炽（敌方弹速与攻势 +25%）";
        case MOD_SWARM: return L"乱象 · 繁（敌潮 +20%）";
        default:        return L"乱象 · 寂（无额外变数）";
    }
}
struct WaveSpawn { int type; bool elite; float delay; Vec2 pos; };
struct WavePlan { int mod = MOD_NONE; float budget = 0; std::vector<WaveSpawn> spawns; };
// Pure function: composition / counts / positions / timing / modifier are all drawn at runtime per seed.
WavePlan generateWave(uint32_t seed, int wave);

enum GameState { ST_TITLE = 0, ST_PLAYING, ST_PAUSED, ST_VICTORY, ST_GAMEOVER };
enum SfxId {
    SFX_SHOT = 0, SFX_HIT, SFX_KILL, SFX_HURT, SFX_UPGRADE, SFX_WAVE, SFX_CLEAR,
    SFX_ESHOT, SFX_DASH, SFX_SLAM, SFX_VICTORY, SFX_DEFEAT, SFX_UI, SFX_SPAWN, SFX_COUNT
};

struct InputState { Vec2 move; Vec2 aim; bool fire = false; };

struct Bullet {
    Vec2 pos, vel;
    float radius = 4, dmg = 0, life = 1.2f;
    int owner = 0;           // 0 = player, 1 = enemy
    uint32_t color = C_TEAL;
    float trail = 0;
    bool alive = true;
    bool dead = false;
};
struct Enemy {
    int type = E_WRAITH;
    int id = 0;
    Vec2 pos, vel;
    float hp = 1, maxHp = 1, radius = 12, speed = 100, dmg = 10, xp = 8, cost = 1;
    float speedMul = 1, dmgMul = 1;
    float t = 0, timer = 0, angle = 0, spin = 0, flash = 0, aimAngle = 0, cd = 0, pulse = 0;
    int state = 0;
    bool elite = false;
    bool shard = false;
    bool dead = false;
};
struct Particle {
    Vec2 pos, vel;
    float life = 0, maxLife = 1, size = 2, drag = 0, rot = 0, spin = 0;
    int kind = 0;            // 0 dot, 1 spark line, 2 shard quad, 3 ring
    uint32_t color = C_BONE;
};
struct FloatText {
    Vec2 pos;
    float life = 0, maxLife = 1;
    uint32_t color = C_BONE;
    wchar_t txt[24] = {};
};
struct Shockwave {
    Vec2 pos;
    float r = 16, maxR = 160, t = 0, dur = 0.42f, dmg = 18, hitRadius = 17;
    bool hit = false;
    uint32_t color = C_AMBER;
    bool hitPlayer = false;
};

struct Game {
    GameState state = ST_TITLE;
    uint32_t seed = 1;
    std::mt19937 rng;

    // wave director
    int wave = 0;
    int waveMod = MOD_NONE;
    WavePlan plan;
    size_t spawnCursor = 0;
    float waveTimer = 0, waveEndTimer = 0;
    bool waveEnding = false;
    float bannerT = 0, bannerDur = 2.2f;
    int bannerWave = 0, bannerMod = MOD_NONE;
    float clearBannerT = 0;

    // player
    Vec2 player, playerVel;
    float playerHp = PLAYER_MAXHP, playerInvuln = 0, fireCd = 0;
    float aim = 0, muzzle = 0, playerT = 0, hurtFlash = 0, pxpulse = 0;
    int xp = 0, level = 0;
    float upgradeFlash = 0;

    // world
    std::vector<Enemy> enemies;
    std::vector<Bullet> bullets;
    std::vector<Particle> parts;
    std::vector<FloatText> texts;
    std::vector<Shockwave> shocks;
    std::vector<int> sfx;

    // meta
    int kills = 0, score = 0, shots = 0, hits = 0, eliteKills = 0;
    float playTime = 0, damageTaken = 0;
    float shake = 0, glitch = 0, stateTime = 0, titleT = 0;
    float simTime = 0;
    int seq = 0;

    std::mt19937& r();
    float frand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(r()); }
    int irand(int a, int b) { return std::uniform_int_distribution<int>(a, b)(r()); }

    void resize(int w, int h) { (void)w; (void)h; }
    void resetAll();
    void startRun(uint32_t newSeed);
    void beginWave(int w);
    void addXp(int amount);
    void update(float dt, const InputState& in);
    void spawnEnemy(const WaveSpawn& s);
    void hurtPlayer(float dmg, Vec2 from);
    void spawnBullet(Vec2 pos, Vec2 vel, float radius, float dmg, int owner, uint32_t color, float life);
    void addText(Vec2 pos, const wchar_t* s, uint32_t color, float life = 0.9f);
    void burst(Vec2 pos, int count, uint32_t color, float speedMin, float speedMax, float life, int kind = 1);
};

const wchar_t* stateName(GameState s);
