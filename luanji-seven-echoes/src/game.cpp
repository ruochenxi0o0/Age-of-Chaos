// 乱纪·七响 — simulation core implementation
#include "game.h"

std::mt19937& Game::r() { return rng; }

const wchar_t* stateName(GameState s) {
    switch (s) {
        case ST_TITLE: return L"标题";
        case ST_PLAYING: return L"战斗中";
        case ST_PAUSED: return L"暂停";
        case ST_VICTORY: return L"胜利";
        case ST_GAMEOVER: return L"失败";
    }
    return L"?";
}

// ---------------------------------------------------------------------------
// Random wave director
//  - 7 waves, budget = threat points; composition is drawn every run from
//    weighted allowed types, with random elite promotions and a random
//    "乱象" (modifier) from wave 3 on. Nothing about a wave is hard-coded.
// ---------------------------------------------------------------------------
WavePlan generateWave(uint32_t seed, int wave) {
    WavePlan p;
    wave = (int)clampf((float)wave, 1.f, (float)NUM_WAVES);
    int idx = wave - 1;
    uint32_t mix = seed ^ (0x9E3779B9u * (uint32_t)(wave * 7919) + 0x85EBCA6Bu);
    std::mt19937 rng(hash32(mix));
    auto fr = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    auto ir = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };

    // modifier: waves 1-2 are clean onboarding, 3-7 draw at random (72% chance of one of three)
    int mod = MOD_NONE;
    if (wave >= 3 && fr(0.f, 1.f) < 0.72f) mod = 1 + ir(0, 2);
    p.mod = mod;

    float budgetLimit = WAVE_BUDGET[idx];
    if (mod == MOD_SWARM) budgetLimit *= 1.20f;

    int maxType = 4;
    if (wave == 1) maxType = 0;
    else if (wave == 2) maxType = 1;
    else if (wave == 3) maxType = 2;
    else if (wave == 4) maxType = 3;

    // base weights, jittered every wave so the mix shifts run to run
    const float baseW[E_TYPE_COUNT] = {42.f, 20.f, 16.f, 11.f, 11.f};
    float w[E_TYPE_COUNT] = {0, 0, 0, 0, 0};
    for (int t = 0; t <= maxType; ++t) w[t] = baseW[t] * fr(0.55f, 1.45f);

    struct Item { int type; bool elite; };
    std::vector<Item> items;
    float spent = 0.f;

    // waves 3+: guarantee one random specialist so the wave is not just chaff
    if (wave >= 3) {
        int forced = ir(2, maxType);
        if (EDEFS[forced].cost <= budgetLimit) {
            items.push_back({forced, false});
            spent += EDEFS[forced].cost;
        }
    }
    // diversity guard: for wave >= 3, make sure at least two archetypes appear when affordable
    auto distinctCount = [&]() {
        bool seen[E_TYPE_COUNT] = {false};
        for (auto& it : items) seen[it.type] = true;
        int n = 0; for (int t = 0; t < E_TYPE_COUNT; ++t) n += seen[t] ? 1 : 0; return n;
    };
    if (wave >= 3 && distinctCount() < 2) {
        for (int tries = 0; tries < 6 && distinctCount() < 2; ++tries) {
            int t = ir(1, maxType);
            bool present = false; for (auto& it : items) if (it.type == t) present = true;
            if (!present && spent + EDEFS[t].cost <= budgetLimit + 2.6f) {
                items.push_back({t, false}); spent += EDEFS[t].cost; break;
            }
        }
    }
    // weighted budget fill
    while (spent < budgetLimit - 0.35f && items.size() < 140) {
        float rem = budgetLimit - spent + 0.30f;
        float total = 0, cw[E_TYPE_COUNT] = {0, 0, 0, 0, 0};
        for (int t = 0; t <= maxType; ++t) {
            if (EDEFS[t].cost <= rem) { cw[t] = w[t]; total += cw[t]; }
        }
        if (total <= 0.f) break;
        float roll = fr(0.f, total);
        int pick = 0;
        for (int t = 0; t <= maxType; ++t) {
            if (cw[t] > 0) { roll -= cw[t]; if (roll <= 0.f) { pick = t; break; } }
        }
        items.push_back({pick, false});
        spent += EDEFS[pick].cost;
    }
    p.budget = spent;

    // random elite promotions (waves 2+): +70% HP, +8% speed, x2.2 XP
    int eliteCount = 0;
    if (wave >= 2 && fr(0.f, 1.f) < 0.32f + 0.06f * wave) eliteCount = 1;
    if (wave >= 5 && fr(0.f, 1.f) < 0.32f) eliteCount++;
    if (wave >= 7 && eliteCount < 2) eliteCount = 2;
    if (eliteCount > (int)items.size()) eliteCount = (int)items.size();
    if (eliteCount > 0) {
        std::vector<int> order(items.size());
        for (size_t i = 0; i < items.size(); ++i) order[i] = (int)i;
        std::shuffle(order.begin(), order.end(), rng);
        for (int k = 0; k < eliteCount; ++k) items[order[k]].elite = true;
    }

    // shuffle spawn order, build staggered schedule and random arena positions
    std::shuffle(items.begin(), items.end(), rng);
    float delay = 0.85f;
    for (auto& it : items) {
        WaveSpawn s;
        s.type = it.type; s.elite = it.elite;
        s.pos = Vec2(fr(54.f, (float)W - 54.f), fr(52.f, (float)H - 52.f));
        s.delay = delay;
        p.spawns.push_back(s);
        float cost = EDEFS[it.type].cost;
        delay += fr(0.16f, 0.44f) + (cost >= 3.4f ? fr(0.20f, 0.55f) : 0.f);
    }
    return p;
}

// ---------------------------------------------------------------------------
// Game helpers
// ---------------------------------------------------------------------------
void Game::resetAll() {
    enemies.clear(); bullets.clear(); parts.clear(); texts.clear(); shocks.clear(); sfx.clear();
    wave = 0; waveMod = MOD_NONE; plan = WavePlan(); spawnCursor = 0; waveTimer = 0; waveEndTimer = 0;
    waveEnding = false; bannerT = 0; clearBannerT = 0; bannerWave = 0; bannerMod = 0;
    player = Vec2(W * 0.5f, H * 0.56f); playerVel = Vec2();
    playerHp = PLAYER_MAXHP; playerInvuln = 0; fireCd = 0; aim = 0; muzzle = 0; playerT = 0;
    hurtFlash = 0; pxpulse = 0; xp = 0; level = 0; upgradeFlash = 0;
    kills = 0; score = 0; shots = 0; hits = 0; eliteKills = 0; playTime = 0; damageTaken = 0;
    shake = 0; glitch = 0; stateTime = 0; simTime = 0; seq = 0;
}

void Game::startRun(uint32_t newSeed) {
    seed = newSeed ? newSeed : 0x1234567u;
    rng.seed(seed ^ 0xA5A5A5A5u);
    resetAll();
    state = ST_PLAYING;
    playerInvuln = 1.0f;
    beginWave(1);
}

void Game::beginWave(int w) {
    wave = (int)clampf((float)w, 1.f, (float)NUM_WAVES);
    plan = generateWave(seed, wave);
    waveMod = plan.mod;
    spawnCursor = 0; waveTimer = 0; waveEnding = false; waveEndTimer = 0;
    bannerT = bannerDur = 2.3f; bannerWave = wave; bannerMod = waveMod;
    clearBannerT = 0;
    sfx.push_back(SFX_WAVE);
    glitch = std::max(glitch, 0.45f);
}

void Game::addXp(int amount) {
    if (amount <= 0) return;
    xp += amount;
    while (level < 2) {
        int need = xpForNextStage(level);
        if (need > 0 && xp >= need) {
            level++;
            upgradeFlash = 1.0f; pxpulse = 1.0f;
            sfx.push_back(SFX_UPGRADE);
            burst(player, 30, WEAPONS[level].color, 90, 360, 0.75f, 1);
            burst(player, 10, C_BONE, 60, 200, 0.6f, 2);
            addText(player + Vec2(0, -40), (std::wstring(L"武器升阶 · ") + WEAPONS[level].name).c_str(), WEAPONS[level].color, 1.4f);
            shake = std::max(shake, 4.f);
            glitch = std::max(glitch, 0.5f);
        } else break;
    }
}

void Game::spawnBullet(Vec2 pos, Vec2 vel, float radius, float dmg, int owner, uint32_t color, float life) {
    Bullet b;
    b.pos = pos; b.vel = vel; b.radius = radius; b.dmg = dmg; b.owner = owner; b.color = color; b.life = life;
    bullets.push_back(b);
}

void Game::addText(Vec2 pos, const wchar_t* s, uint32_t color, float life) {
    FloatText t;
    t.pos = pos; t.life = t.maxLife = life; t.color = color;
    wcsncpy(t.txt, s, 23); t.txt[23] = 0;
    texts.push_back(t);
}

void Game::burst(Vec2 pos, int count, uint32_t color, float speedMin, float speedMax, float life, int kind) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        float a = frand(0.f, TAU);
        Vec2 d = vfromAngle(a);
        p.pos = pos + d * frand(0.f, 4.f);
        p.vel = d * frand(speedMin, speedMax);
        p.life = p.maxLife = frand(life * 0.55f, life);
        p.size = kind == 2 ? frand(2.5f, 5.5f) : frand(1.4f, 3.2f);
        p.kind = kind;
        p.color = color;
        p.drag = 1.8f;
        p.rot = frand(0.f, TAU);
        p.spin = frand(-9.f, 9.f);
        parts.push_back(p);
    }
}

void Game::spawnEnemy(const WaveSpawn& s) {
    const EnemyDef& d = EDEFS[s.type];
    Enemy e;
    e.type = s.type; e.id = seq++; e.elite = s.elite;
    float hpMul = (1.f + 0.055f * (wave - 1)) * (s.elite ? 1.7f : 1.f);
    float dmgMul = 1.f + 0.05f * (wave - 1);
    float spdMul = (1.f + 0.015f * (wave - 1)) * (s.elite ? 1.08f : 1.f) * (waveMod == MOD_HASTE ? 1.15f : 1.f);
    e.maxHp = e.hp = d.hp * hpMul;
    e.radius = d.radius * (s.elite ? 1.12f : 1.f);
    e.speed = d.speed * spdMul; e.speedMul = spdMul;
    e.dmg = d.damage * dmgMul; e.dmgMul = dmgMul;
    e.xp = (int)std::lround(d.xp * (s.elite ? 2.2f : 1.f));
    e.cost = d.cost;
    e.pos = s.pos;
    // never materialise right on top of the player: clamp to the arena first, then
    // push the portal 170px away and re-clamp until the distance holds (edge/corner safe).
    {
        float minX = e.radius + 10.f, maxX = (float)W - e.radius - 10.f;
        float minY = e.radius + 10.f, maxY = (float)H - e.radius - 10.f;
        for (int it = 0; it < 4; ++it) {
            e.pos.x = clampf(e.pos.x, minX, maxX);
            e.pos.y = clampf(e.pos.y, minY, maxY);
            Vec2 delta = e.pos - player; float dd = vlen(delta);
            if (dd >= 170.f) break;
            Vec2 dir = dd > 1.f ? delta / dd : Vec2(1.f, 0.f);
            e.pos = player + dir * 170.f;
        }
        e.pos.x = clampf(e.pos.x, minX, maxX);
        e.pos.y = clampf(e.pos.y, minY, maxY);
        if (vlen(e.pos - player) < 170.f) {
            // corner fallback: axis-aligned candidates, keep the farthest in-bounds one
            Vec2 cand[4] = { player + Vec2(170.f, 0.f), player + Vec2(-170.f, 0.f),
                             player + Vec2(0.f, 170.f), player + Vec2(0.f, -170.f) };
            float best = vlen(e.pos - player); Vec2 bp = e.pos;
            for (int k = 0; k < 4; ++k) {
                Vec2 c(clampf(cand[k].x, minX, maxX), clampf(cand[k].y, minY, maxY));
                float dd = vlen(c - player);
                if (dd > best) { best = dd; bp = c; }
            }
            e.pos = bp;
        }
    }
    Vec2 toP = player - e.pos;
    e.angle = e.aimAngle = vangle(toP);
    if (s.type == E_GUNNER) { e.state = 0; e.cd = frand(0.8f, 1.6f); }
    if (s.type == E_DASHER) { e.state = 0; e.cd = 0.5f; }
    if (s.type == E_TANK) { e.state = 0; e.cd = frand(1.1f, 2.0f); }
    enemies.push_back(e);
    sfx.push_back(SFX_SPAWN);
    burst(e.pos, 7, d.color, 20.f, 90.f, 0.38f, 0);
    if (s.elite) burst(e.pos, 10, C_AMBER, 60.f, 200.f, 0.6f, 1);
}

void Game::hurtPlayer(float dmg, Vec2 from) {
    if (state != ST_PLAYING || playerInvuln > 0.f || playerHp <= 0.f) return;
    playerHp -= dmg;
    damageTaken += dmg;
    playerInvuln = PLAYER_IFRAMES;
    hurtFlash = 0.48f; shake = std::max(shake, 9.f); glitch = std::max(glitch, 0.35f);
    sfx.push_back(SFX_HURT);
    burst(player, 10, C_CRIMSON, 60.f, 240.f, 0.45f, 0);
    Vec2 dir = vnorm(player - from);
    player += dir * 15.f;
    player.x = clampf(player.x, PLAYER_RADIUS + 8.f, W - PLAYER_RADIUS - 8.f);
    player.y = clampf(player.y, PLAYER_RADIUS + 8.f, H - PLAYER_RADIUS - 8.f);
    if (playerHp <= 0.f) {
        playerHp = 0.f;
        state = ST_GAMEOVER; stateTime = 0;
        sfx.push_back(SFX_DEFEAT);
        burst(player, 46, C_BONE, 60.f, 420.f, 1.1f, 2);
        burst(player, 18, C_CRIMSON, 40.f, 280.f, 0.9f, 1);
        shake = 18.f; glitch = 0.9f;
    }
}

// ---------------------------------------------------------------------------
// Main simulation step
// ---------------------------------------------------------------------------
void Game::update(float dt, const InputState& in) {
    if (dt <= 0.f) return;
    if (state == ST_TITLE) { titleT += dt; return; }
    if (state == ST_PAUSED) return;
    stateTime += dt;
    shake = std::max(0.f, shake - dt * 34.f);
    hurtFlash = std::max(0.f, hurtFlash - dt * 1.9f);
    glitch = std::max(0.f, glitch - dt * 2.4f);
    upgradeFlash = std::max(0.f, upgradeFlash - dt * 0.9f);
    pxpulse = std::max(0.f, pxpulse - dt * 3.f);
    muzzle = std::max(0.f, muzzle - dt * 10.f);
    if (bannerT > 0.f) bannerT -= dt;
    if (clearBannerT > 0.f) clearBannerT -= dt;
    playerT += dt; simTime += dt;

    auto updFx = [&](float d) {
        for (auto& p : parts) {
            p.life -= d;
            if (p.life > 0.f) { p.pos += p.vel * d; p.vel *= std::max(0.f, 1.f - p.drag * d); p.rot += p.spin * d; }
        }
        parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle& p) { return p.life <= 0.f; }), parts.end());
        for (auto& t : texts) { t.life -= d; if (t.life > 0.f) t.pos.y -= 26.f * d; }
        texts.erase(std::remove_if(texts.begin(), texts.end(), [](const FloatText& t) { return t.life <= 0.f; }), texts.end());
    };
    if (state != ST_PLAYING) { updFx(dt); return; }

    playTime += dt; waveTimer += dt;
    playerInvuln = std::max(0.f, playerInvuln - dt);
    if (fireCd > 0.f) fireCd -= dt;

    // --- aim / movement ---
    aim = std::atan2(in.aim.y - player.y, in.aim.x - player.x);
    Vec2 mv = in.move; if (vlen(mv) > 1.f) mv = vnorm(mv);
    playerVel = mv * PLAYER_SPEED;
    player += playerVel * dt;
    player.x = clampf(player.x, PLAYER_RADIUS + 8.f, (float)W - PLAYER_RADIUS - 8.f);
    player.y = clampf(player.y, PLAYER_RADIUS + 8.f, (float)H - PLAYER_RADIUS - 8.f);

    // --- firing ---
    if (in.fire && fireCd <= 0.f) {
        const WeaponDef& wd = WEAPONS[level];
        Vec2 adir = vnorm(in.aim - player);
        float base = vangle(adir);
        for (int i = 0; i < wd.pellets; ++i) {
            float off = (wd.pellets > 1) ? ((float)i - (wd.pellets - 1) * 0.5f) * wd.spread : 0.f;
            Vec2 d = vfromAngle(base + off + frand(-0.012f, 0.012f));
            spawnBullet(player + d * (PLAYER_RADIUS + 8.f), d * wd.speed, 4.f, wd.dmg, 0, wd.color, 1.15f);
        }
        shots += wd.pellets;
        fireCd = wd.interval;
        muzzle = 1.f;
        for (int k = 0; k < 4; ++k) {
            Vec2 d = vfromAngle(base + frand(-0.45f, 0.45f));
            Particle p;
            p.pos = player + adir * 20.f + d * frand(0.f, 6.f);
            p.vel = d * frand(120.f, 300.f);
            p.life = p.maxLife = frand(0.10f, 0.22f);
            p.size = 2.2f; p.kind = 1; p.color = wd.color; p.drag = 3.f;
            parts.push_back(p);
        }
        sfx.push_back(SFX_SHOT);
    }

    // --- spawn schedule ---
    while (spawnCursor < plan.spawns.size() && waveTimer >= plan.spawns[spawnCursor].delay) {
        spawnEnemy(plan.spawns[spawnCursor]);
        spawnCursor++;
    }

    // --- enemy behaviours ---
    for (auto& e : enemies) {
        if (e.dead) continue;
        e.t += dt;
        e.flash = std::max(0.f, e.flash - dt * 7.f);
        Vec2 toP = player - e.pos; float d = vlen(toP); Vec2 dir = d > 0.001f ? toP / d : Vec2(1.f, 0.f);
        float spd = e.speed;
        switch (e.type) {
        case E_WRAITH: {
            float wob = std::sin(e.t * 4.2f + (float)e.id * 1.7f) * 34.f;
            Vec2 want = dir * spd + vperp(dir) * wob;
            e.vel += (want - e.vel) * std::min(1.f, dt * 6.5f);
            e.pos += e.vel * dt;
            if (vlen2(e.vel) > 4.f) e.angle = vangle(e.vel);
            break;
        }
        case E_GUNNER: {
            float strafe = (e.id & 1) ? 1.f : -1.f;
            Vec2 want;
            if (d > 285.f) want = dir * spd;
            else if (d < 195.f) want = dir * (-spd);
            else want = vperp(dir) * (strafe * spd * 0.75f);
            want += vperp(dir) * (strafe * spd * 0.30f);
            if (vlen(want) > spd) want = vnorm(want) * spd;
            e.vel += (want - e.vel) * std::min(1.f, dt * 4.f);
            e.pos += e.vel * dt;
            e.angle = vangle(dir);
            float cdBase = (waveMod == MOD_FURY) ? 1.30f : 1.60f;
            if (e.state == 0) {
                e.cd -= dt;
                if (e.cd <= 0.f && d < 640.f) { e.state = 1; e.timer = 0.42f; }
            } else {
                e.timer -= dt;
                e.aimAngle = vangle(dir);
                if (e.timer <= 0.f) {
                    float bs = 258.f * (waveMod == MOD_FURY ? 1.25f : 1.f);
                    spawnBullet(e.pos + dir * (e.radius + 6.f), dir * bs, 6.f, 13.f * e.dmgMul, 1, e.elite ? C_MAGENTA : C_AMBER, 5.0f);
                    e.cd = cdBase; e.state = 0;
                    sfx.push_back(SFX_ESHOT);
                }
            }
            break;
        }
        case E_DASHER: {
            if (e.state == 0) {
                Vec2 want = dir * spd + vperp(dir) * std::sin(e.t * 2.3f + (float)e.id) * spd * 0.25f;
                e.vel += (want - e.vel) * std::min(1.f, dt * 5.f);
                e.pos += e.vel * dt;
                e.angle = vangle(dir);
                e.cd -= dt;
                if (d < 330.f && e.cd <= 0.f) { e.state = 1; e.timer = 0.58f; e.aimAngle = vangle(dir); }
            } else if (e.state == 1) {
                e.vel *= std::max(0.f, 1.f - dt * 6.f);
                e.timer -= dt;
                if (e.timer > 0.10f) e.aimAngle = vangle(dir);
                if (e.timer <= 0.f) { e.state = 2; e.timer = 0.30f; e.vel = vfromAngle(e.aimAngle) * 690.f; sfx.push_back(SFX_DASH); }
            } else if (e.state == 2) {
                e.pos += e.vel * dt;
                e.timer -= dt;
                if (e.timer <= 0.f) { e.state = 3; e.timer = 0.55f; e.vel = e.vel * 0.1f; }
            } else {
                e.timer -= dt; e.vel *= std::max(0.f, 1.f - dt * 7.f);
                if (e.timer <= 0.f) { e.state = 0; e.cd = 0.35f; }
            }
            break;
        }
        case E_MATRON: {
            float wob = std::sin(e.t * 1.7f + (float)e.id) * 26.f;
            Vec2 want = dir * spd + vperp(dir) * wob;
            e.vel += (want - e.vel) * std::min(1.f, dt * 2.5f);
            e.pos += e.vel * dt;
            e.angle += dt * 0.7f; e.pulse += dt;
            break;
        }
        case E_TANK: {
            Vec2 want = dir * spd;
            if (e.state == 1) want = Vec2();
            e.vel += (want - e.vel) * std::min(1.f, dt * 3.5f);
            e.pos += e.vel * dt;
            e.angle = vangle(dir);
            float interval = 2.7f * (waveMod == MOD_FURY ? 0.8f : 1.f);
            if (e.state == 0) {
                e.cd -= dt;
                if (e.cd <= 0.f && d < 560.f) { e.state = 1; e.timer = 0.82f; }
            } else {
                e.timer -= dt;
                if (e.timer <= 0.f) {
                    Shockwave sw;
                    sw.pos = e.pos; sw.maxR = 168.f; sw.t = 0.f; sw.dur = 0.46f;
                    sw.dmg = 21.f * e.dmgMul; sw.hitRadius = 17.f; sw.hit = false;
                    sw.color = e.elite ? C_MAGENTA : C_AMBER;
                    shocks.push_back(sw);
                    e.cd = interval + frand(0.f, 0.5f); e.state = 0;
                    sfx.push_back(SFX_SLAM);
                    shake = std::max(shake, 6.f);
                    burst(e.pos, 16, C_AMBER, 120.f, 380.f, 0.45f, 1);
                }
            }
            break;
        }
        }
        e.pos.x = clampf(e.pos.x, e.radius + 6.f, (float)W - e.radius - 6.f);
        e.pos.y = clampf(e.pos.y, e.radius + 6.f, (float)H - e.radius - 6.f);

        // contact damage
        float rr = e.radius + PLAYER_RADIUS - 2.f;
        if (vlen2(player - e.pos) < rr * rr && playerInvuln <= 0.f) {
            float cdmg = e.dmg * (e.type == E_DASHER && e.state == 2 ? 1.15f : 1.f);
            if (e.type == E_DASHER && e.state == 2) { e.state = 3; e.timer = 0.5f; e.vel = e.vel * 0.12f; }
            hurtPlayer(cdmg, e.pos);
        }
    }

    // --- soft separation so melee swarms do not stack into one blob ---
    for (size_t i = 0; i < enemies.size(); ++i) {
        for (size_t j = i + 1; j < enemies.size(); ++j) {
            Enemy& a = enemies[i]; Enemy& b = enemies[j];
            if (a.dead || b.dead) continue;
            Vec2 dv = b.pos - a.pos; float dl = vlen(dv); float minD = a.radius + b.radius + 2.f;
            if (dl < minD && dl > 0.01f) {
                Vec2 n = dv / dl;
                float push = (minD - dl) * 0.5f * std::min(1.f, dt * 14.f);
                a.pos -= n * push; b.pos += n * push;
            }
        }
    }

    // --- bullets ---
    for (auto& b : bullets) {
        if (b.dead) continue;
        b.pos += b.vel * dt; b.life -= dt;
        if (b.life <= 0.f || b.pos.x < -30.f || b.pos.x > (float)W + 30.f || b.pos.y < -30.f || b.pos.y > (float)H + 30.f) { b.dead = true; continue; }
        if (b.owner == 0) {
            for (auto& e : enemies) {
                if (e.dead) continue;
                float rr = e.radius + b.radius;
                if (vlen2(e.pos - b.pos) < rr * rr) {
                    e.hp -= b.dmg; e.flash = 1.f; hits++;
                    e.pos += vnorm(b.vel) * 4.f;
                    burst(b.pos, 3, b.color, 60.f, 220.f, 0.22f, 1);
                    sfx.push_back(SFX_HIT);
                    b.dead = true; break;
                }
            }
        } else {
            float rr = PLAYER_RADIUS + b.radius - 1.f;
            if (vlen2(player - b.pos) < rr * rr && playerInvuln <= 0.f) {
                hurtPlayer(b.dmg, b.pos);
                b.dead = true;
                burst(b.pos, 5, b.color, 60.f, 180.f, 0.3f, 0);
                if (state != ST_PLAYING) { /* keep processing for cleanup */ }
            }
        }
    }

    // --- deaths, XP, splitter spawn ---
    size_t before = enemies.size();
    for (size_t i = 0; i < before; ++i) {
        Enemy& e = enemies[i];
        if (e.dead || e.hp > 0.f) continue;
        int type = e.type; Vec2 pos = e.pos; bool elite = e.elite; float r = e.radius; float spdMul = e.speedMul; float dmgMul = e.dmgMul;
        e.dead = true;
        kills++; if (elite) eliteKills++;
        score += elite ? 25 : 10;
        int gain = e.xp;
        addXp(gain);
        addText(pos + Vec2(0.f, -r - 6.f), (L"+" + std::to_wstring(gain) + L" 经验").c_str(), elite ? C_AMBER : C_TEAL, 0.95f);
        burst(pos, type == E_TANK ? 26 : 12, EDEFS[type].color, 40.f, 330.f, 0.6f, 2);
        burst(pos, 6, C_BONE, 30.f, 200.f, 0.4f, 1);
        sfx.push_back(SFX_KILL);
        if (type == E_MATRON) {
            for (int k = 0; k < 2; ++k) {
                Enemy s;
                s.type = E_WRAITH; s.shard = true; s.elite = false; s.id = seq++;
                s.radius = 9.f;
                float baseHp = 14.f * (1.f + 0.055f * (wave - 1)) * 0.85f;
                s.maxHp = s.hp = baseHp;
                s.dmgMul = dmgMul; s.dmg = 8.f * dmgMul;
                s.speed = 122.f * (1.f + 0.015f * (wave - 1)) * (waveMod == MOD_HASTE ? 1.15f : 1.f);
                s.speedMul = spdMul; s.cost = 0.5f; s.xp = 4;
                float side = (k == 0) ? -1.f : 1.f;
                s.pos = pos + vperp(vnorm(player - pos)) * (16.f * side) + Vec2(side * 4.f, 0.f);
                s.pos.x = clampf(s.pos.x, 16.f, (float)W - 16.f);
                s.pos.y = clampf(s.pos.y, 16.f, (float)H - 16.f);
                s.angle = s.aimAngle = vangle(player - s.pos);
                enemies.push_back(s);
            }
        }
    }
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) { return e.dead; }), enemies.end());
    bullets.erase(std::remove_if(bullets.begin(), bullets.end(), [](const Bullet& b) { return b.dead; }), bullets.end());

    // --- tank shockwaves ---
    for (auto& s : shocks) {
        s.t += dt;
        float k = clampf(s.t / s.dur, 0.f, 1.f);
        s.r = lerpf(16.f, s.maxR, 1.f - (1.f - k) * (1.f - k));
        if (!s.hit && s.t > 0.04f) {
            float dd = vlen(player - s.pos);
            if (std::fabs(dd - s.r) < s.hitRadius + PLAYER_RADIUS * 0.5f) {
                s.hit = true;
                hurtPlayer(s.dmg, s.pos);
            }
        }
    }
    shocks.erase(std::remove_if(shocks.begin(), shocks.end(), [](const Shockwave& s) { return s.t >= s.dur; }), shocks.end());

    // --- wave end / transition / victory ---
    if (state == ST_PLAYING) {
        if (!waveEnding && spawnCursor >= plan.spawns.size() && enemies.empty()) {
            waveEnding = true; waveEndTimer = WAVE_END_DELAY;
            sfx.push_back(SFX_CLEAR);
            clearBannerT = 1.5f;
            for (auto& b : bullets) {
                if (b.owner == 1 && !b.dead) { b.dead = true; burst(b.pos, 2, b.color, 20.f, 80.f, 0.3f, 0); }
            }
            bullets.erase(std::remove_if(bullets.begin(), bullets.end(), [](const Bullet& b) { return b.dead; }), bullets.end());
            shocks.clear();
        }
        if (waveEnding) {
            waveEndTimer -= dt;
            if (waveEndTimer <= 0.f) {
                if (wave == NUM_WAVES) {
                    state = ST_VICTORY; stateTime = 0;
                    sfx.push_back(SFX_VICTORY);
                    burst(player, 50, C_AMBER, 60.f, 380.f, 1.2f, 2);
                    burst(player, 30, C_TEAL, 50.f, 300.f, 1.0f, 1);
                    shake = 8.f;
                } else {
                    wave++;
                    if (playerHp < PLAYER_MAXHP) {
                        playerHp = std::min(PLAYER_MAXHP, playerHp + WAVE_HEAL);
                        wchar_t hb[48];
                        swprintf(hb, 48, L"整备 · 生命 +%d", (int)WAVE_HEAL);
                        addText(player + Vec2(0.f, -32.f), hb, C_GREEN, 1.2f);
                    }
                    beginWave(wave);
                }
            }
        }
    }
    updFx(dt);
}
