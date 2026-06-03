/******************************************************************
 * 草原之王之旅 — C 语言 GDI 图形版 v4.0
 * 灵感来源：星露谷物语(Stardew Valley)街机小游戏 "草原之王之旅"
 *
 * 特性：
 *   - 纯 C 语言 + Windows GDI（无 C++、无 EasyX）
 *   - 全屏自适应窗口（根据显示器分辨率自动缩放）
 *   - BOSS 三阶段战斗系统
 *   - 双缓冲渲染 + 粒子特效 + 屏幕震动
 *   - 30 FPS 锁定，平滑移动动画
 *
 * 编译：
 *   gcc -o prairie_king_final.exe prairie_king_final.c -lgdi32 -mwindows -Wall -O2
 ******************************************************************/

#include <windows.h>
#include <time.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* ======================= 游戏常量 ======================= */
#define GAME_W      40
#define GAME_H      20
#define MAX_ENEMIES 40
#define MAX_BULLETS 80
#define MAX_POWERUPS 12
#define MAX_EFFECTS 60
#define MAX_LIVES   5
#define MAX_GRASS   100
#define FRAME_MS    33

#define STATE_WELCOME    0
#define STATE_PLAYING    2
#define STATE_GAME_OVER  3
#define STATE_LEVEL_CLEAR 4
#define STATE_WIN        5

#define DIFF_EASY   0
#define DIFF_NORMAL 1
#define DIFF_HARD   2

#define ENEMY_SLIME  0
#define ENEMY_BAT    1
#define ENEMY_GHOST  2
#define ENEMY_BOSS   3

#define PUP_COIN   0
#define PUP_SPEED  1
#define PUP_RAPID  2
#define PUP_HEART  3
#define PUP_SHIELD 4
#define PUP_BOMB   5

#define BOSS_PHASE1 1
#define BOSS_PHASE2 2
#define BOSS_PHASE3 3

#define LERP(a, b, t) ((a) + ((b) - (a)) * (t))

/* ======================= 全局缩放变量 ======================= */
int g_cellSize = 18;
int g_offsetX = 20, g_offsetY = 30;
int g_hudX;
int g_winW = 964, g_winH = 414;
int g_gamePxW = 720, g_gamePxH = 360;

/* GDI 全局变量 */
HWND g_hwnd;
HDC g_memDC = NULL;
HBITMAP g_memBitmap = NULL, g_oldBitmap = NULL;
int g_screenW, g_screenH;
int g_running = 1;

/* ======================= 数据结构 ======================= */
typedef struct {
    int x, y, dx, dy;
    int is_player;
    int active;
} Bullet;

typedef struct {
    int x, y;
    int type, hp;
    int move_timer, shoot_timer, shoot_cd;
    int hit_flash, active;
    float dx, dy;
    int boss_phase, boss_phase_timer, boss_maxHp, boss_angle;
} Enemy;

typedef struct {
    int x, y;
    int type, active, timer;
    float dy;
} PowerUp;

typedef struct {
    float x, y, vx, vy;
    int timer, max_timer, active;
    COLORREF color;
} Particle;

typedef struct {
    int x, y, lives, bombs;
    int last_dx, last_dy;
    int shoot_cd, shoot_timer;
    int move_cd, move_timer;
    int inv_timer, shield_timer, speed_timer, rapid_timer;
    int shoot_flash;
    float dx, dy;
} Player;

typedef struct {
    int x, topY, width, height;
    COLORREF color;
} GrassBlade;

typedef struct {
    Player player;
    Enemy enemies[MAX_ENEMIES];
    Bullet bullets[MAX_BULLETS];
    PowerUp powerups[MAX_POWERUPS];
    Particle particles[MAX_EFFECTS];
    int score, level, state, difficulty;
    int kills_needed, max_active, killed, total_kills;
    int max_spawned, spawned;
    int spawn_timer, wave_pause, frame;
    int boss_active, boss_spawned;
    int player_moved;
    int shake_timer;
} Game;

Game game;

/* ======================= 前向声明 ======================= */
void spawnParticles(int gx, int gy, int count, COLORREF c);
void spawnPowerUp(int x, int y);
void playerShoot(int dx, int dy);
int  countActiveEnemies(void);
void checkBossPhaseTransition(Enemy *boss);
int  getBossPhaseReal(Enemy *boss);
int  getBossPhase(Enemy *boss);
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

/* ======================= GDI 绘图辅助 ======================= */
COLORREF grgb(int r, int g, int b) { return RGB(r, g, b); }

void gdiSetColor(HDC hdc, COLORREF c) { SetDCBrushColor(hdc, c); SetDCPenColor(hdc, c); }

void gdiSolidCircle(HDC hdc, int cx, int cy, int r, COLORREF fill) {
    HBRUSH br = CreateSolidBrush(fill); HBRUSH ob = SelectObject(hdc, br);
    HPEN pn = GetStockObject(NULL_PEN); HPEN op = SelectObject(hdc, pn);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(br);
}

void gdiCircle(HDC hdc, int cx, int cy, int r, int thickness, COLORREF lineC) {
    HPEN pn = CreatePen(PS_SOLID, thickness, lineC); HPEN op = SelectObject(hdc, pn);
    HBRUSH br = GetStockObject(NULL_BRUSH); HBRUSH ob = SelectObject(hdc, br);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, op); SelectObject(hdc, ob); DeleteObject(pn);
}

void gdiSolidRect(HDC hdc, int x1, int y1, int x2, int y2, COLORREF fill) {
    HBRUSH br = CreateSolidBrush(fill); HBRUSH ob = SelectObject(hdc, br);
    HPEN pn = GetStockObject(NULL_PEN); HPEN op = SelectObject(hdc, pn);
    Rectangle(hdc, x1, y1, x2, y2);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(br);
}

void gdiRect(HDC hdc, int x1, int y1, int x2, int y2, int thickness, COLORREF lineC) {
    HPEN pn = CreatePen(PS_SOLID, thickness, lineC); HPEN op = SelectObject(hdc, pn);
    HBRUSH br = GetStockObject(NULL_BRUSH); HBRUSH ob = SelectObject(hdc, br);
    Rectangle(hdc, x1, y1, x2, y2);
    SelectObject(hdc, op); SelectObject(hdc, ob); DeleteObject(pn);
}

void gdiLine(HDC hdc, int x1, int y1, int x2, int y2, int thickness, COLORREF c) {
    HPEN pn = CreatePen(PS_SOLID, thickness, c); HPEN op = SelectObject(hdc, pn);
    MoveToEx(hdc, x1, y1, NULL); LineTo(hdc, x2, y2);
    SelectObject(hdc, op); DeleteObject(pn);
}

void gdiFillEllipse(HDC hdc, int x1, int y1, int x2, int y2, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill); HBRUSH ob = SelectObject(hdc, br);
    HPEN pn = CreatePen(PS_SOLID, 1, border); HPEN op = SelectObject(hdc, pn);
    Ellipse(hdc, x1, y1, x2, y2);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(br); DeleteObject(pn);
}

void gdiSolidPolygon(HDC hdc, POINT *pts, int n, COLORREF fill) {
    HBRUSH br = CreateSolidBrush(fill); HBRUSH ob = SelectObject(hdc, br);
    HPEN pn = GetStockObject(NULL_PEN); HPEN op = SelectObject(hdc, pn);
    Polygon(hdc, pts, n);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(br);
}

void gdiSolidPolygonB(HDC hdc, POINT *pts, int n, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill); HBRUSH ob = SelectObject(hdc, br);
    HPEN pn = CreatePen(PS_SOLID, 1, border); HPEN op = SelectObject(hdc, pn);
    Polygon(hdc, pts, n);
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(br); DeleteObject(pn);
}

void gdiText(HDC hdc, int x, int y, const char *text, COLORREF color) {
    SetTextColor(hdc, color); SetBkMode(hdc, TRANSPARENT); TextOut(hdc, x, y, text, lstrlen(text));
}

void gdiTextCentered(HDC hdc, RECT *r, const char *text, COLORREF color) {
    SetTextColor(hdc, color); SetBkMode(hdc, TRANSPARENT);
    DrawText(hdc, text, -1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void toScreen(int gx, int gy, int *sx, int *sy) {
    *sx = g_offsetX + gx * g_cellSize + g_cellSize / 2;
    *sy = g_offsetY + gy * g_cellSize + g_cellSize / 2;
}

void computeScaling(void) {
    g_screenW = GetSystemMetrics(SM_CXSCREEN);
    g_screenH = GetSystemMetrics(SM_CYSCREEN);
    int targetHeight = (int)(g_screenH * 0.85f);
    g_cellSize = targetHeight / GAME_H;
    if (g_cellSize < 18) g_cellSize = 18;
    if (g_cellSize > 60) g_cellSize = 60;
    g_gamePxW = GAME_W * g_cellSize;
    g_gamePxH = GAME_H * g_cellSize;
    g_offsetX = 20;
    g_offsetY = 30;
    g_hudX = g_offsetX + g_gamePxW + 24;
    g_winW = g_hudX + 220;
    g_winH = g_offsetY + g_gamePxH + 24;
    if (g_winW > g_screenW) {
        float ratio = (float)g_screenW / (float)g_winW;
        g_cellSize = (int)(g_cellSize * ratio * 0.9f);
        if (g_cellSize < 14) g_cellSize = 14;
        g_gamePxW = GAME_W * g_cellSize;
        g_gamePxH = GAME_H * g_cellSize;
        g_hudX = g_offsetX + g_gamePxW + 24;
        g_winW = g_hudX + 220;
        g_winH = g_offsetY + g_gamePxH + 24;
    }
}

/* ======================= 粒子特效 ======================= */
void spawnParticles(int gx, int gy, int count, COLORREF c) {
    int cx, cy, i, j;
    toScreen(gx, gy, &cx, &cy);
    for (i = 0; i < count; i++) {
        for (j = 0; j < MAX_EFFECTS; j++) {
            if (!game.particles[j].active) {
                float angle = (float)(rand() % 360) * 3.14159f / 180.0f;
                float speed = (float)(rand() % 40 + 20) / 10.0f;
                game.particles[j].x = (float)cx; game.particles[j].y = (float)cy;
                game.particles[j].vx = cosf(angle) * speed; game.particles[j].vy = sinf(angle) * speed;
                game.particles[j].timer = 15 + rand() % 15;
                game.particles[j].max_timer = game.particles[j].timer;
                game.particles[j].active = 1; game.particles[j].color = c;
                break;
            }
        }
    }
}

void updateParticles(void) {
    int i;
    for (i = 0; i < MAX_EFFECTS; i++) {
        if (!game.particles[i].active) continue;
        game.particles[i].x += game.particles[i].vx;
        game.particles[i].y += game.particles[i].vy;
        game.particles[i].vx *= 0.92f; game.particles[i].vy *= 0.92f;
        game.particles[i].timer--;
        if (game.particles[i].timer <= 0) game.particles[i].active = 0;
    }
}

void renderParticles(HDC hdc) {
    int i;
    for (i = 0; i < MAX_EFFECTS; i++) {
        if (!game.particles[i].active) continue;
        float t = (float)game.particles[i].timer / (float)game.particles[i].max_timer;
        int r = (int)(GetRValue(game.particles[i].color) * t);
        int g = (int)(GetGValue(game.particles[i].color) * t);
        int b = (int)(GetBValue(game.particles[i].color) * t);
        int alpha = (int)(255 * t);
        r = (r * alpha) / 255; g = (g * alpha) / 255; b = (b * alpha) / 255;
        float sz = 1.5f + t * 2.5f;
        int isz = (int)sz;
        if (isz < 1) isz = 1;
        gdiSolidCircle(hdc, (int)game.particles[i].x, (int)game.particles[i].y, isz, RGB(r, g, b));
    }
}

/* ======================= 初始化 ======================= */
void initPlayer(void) {
    Player *p = &game.player;
    p->x = GAME_W / 2; p->y = GAME_H / 2; p->dx = (float)p->x; p->dy = (float)p->y;
    p->lives = 3; p->bombs = 1; p->last_dx = 1; p->last_dy = 0;
    p->shoot_cd = 12; p->shoot_timer = 0; p->move_cd = 3; p->move_timer = 0;
    p->inv_timer = 0; p->shield_timer = 0; p->speed_timer = 0; p->rapid_timer = 0;
    p->shoot_flash = 0;
}

void resetEntities(void) {
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) { game.enemies[i].active = 0; game.enemies[i].dx = 0; game.enemies[i].dy = 0; }
    for (i = 0; i < MAX_BULLETS; i++) game.bullets[i].active = 0;
    for (i = 0; i < MAX_POWERUPS; i++) { game.powerups[i].active = 0; game.powerups[i].dy = 0; }
    for (i = 0; i < MAX_EFFECTS; i++) game.particles[i].active = 0;
    game.boss_active = 0; game.shake_timer = 0;
}

void initLevel(void) {
    float diffMult = (game.difficulty == DIFF_EASY) ? 0.7f : (game.difficulty == DIFF_HARD) ? 1.4f : 1.0f;
    int baseKills;
    switch (game.level) {
    case 1: baseKills = 15; break; case 2: baseKills = 25; break;
    case 3: baseKills = 40; break; default: baseKills = 10; break;
    }
    game.kills_needed = (int)((float)baseKills * diffMult);
    float spawnMult = (game.difficulty == DIFF_EASY) ? 0.8f : (game.difficulty == DIFF_HARD) ? 1.5f : 1.0f;
    game.max_spawned = (int)((float)baseKills * spawnMult) + 5; game.spawned = 0;
    int baseMax = (game.level <= 2) ? 8 : 12;
    game.max_active = (int)((float)baseMax * (game.difficulty == DIFF_EASY ? 0.7f : game.difficulty == DIFF_HARD ? 1.3f : 1.0f));
    if (game.max_active < 4) game.max_active = 4;
    int baseLives = (game.difficulty == DIFF_EASY) ? 5 : (game.difficulty == DIFF_HARD) ? 2 : 3;
    if (game.level == 1 || game.player.lives < baseLives) game.player.lives = baseLives;
    game.player.bombs = (game.difficulty == DIFF_EASY) ? 2 : 1;
    game.killed = 0; game.spawn_timer = 0; game.wave_pause = 90; game.frame = 0;
    game.player_moved = 0; game.boss_spawned = 0; game.boss_active = 0;
    resetEntities();
}

void initGame(void) {
    game.score = 0; game.level = 1; game.total_kills = 0;
    game.difficulty = DIFF_NORMAL; game.state = STATE_WELCOME;
    initPlayer(); resetEntities();
}

/* ======================= 射击系统 ======================= */
void spawnSingleBullet(int x, int y, int dx, int dy, int is_player) {
    int i;
    for (i = 0; i < MAX_BULLETS; i++) {
        if (!game.bullets[i].active) {
            game.bullets[i].x = x; game.bullets[i].y = y;
            game.bullets[i].dx = dx; game.bullets[i].dy = dy;
            game.bullets[i].is_player = is_player; game.bullets[i].active = 1;
            return;
        }
    }
}

void bossShoot4Way(Enemy *e) {
    int dirs[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}}; int d;
    for (d = 0; d < 4; d++) spawnSingleBullet(e->x, e->y, dirs[d][0], dirs[d][1], 0);
}

void bossShoot8Way(Enemy *e) {
    int dirs[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}}; int d;
    for (d = 0; d < 8; d++) spawnSingleBullet(e->x, e->y, dirs[d][0], dirs[d][1], 0);
}

void bossShootSpiral(Enemy *e) {
    int i;
    for (i = 0; i < 12; i++) {
        float rad = (float)((e->boss_angle + i * 30) % 360) * 3.14159f / 180.0f;
        int sdx = 0, sdy = 0;
        float cs = cosf(rad), sn = sinf(rad);
        if (cs > 0.4f) sdx = 1; else if (cs < -0.4f) sdx = -1;
        if (sn > 0.4f) sdy = 1; else if (sn < -0.4f) sdy = -1;
        if (sdx == 0 && sdy == 0) { sdx = 1; sdy = 0; }
        spawnSingleBullet(e->x, e->y, sdx, sdy, 0);
    }
    e->boss_angle = (e->boss_angle + 15) % 360;
}

void playerShoot(int dx, int dy) {
    if (game.player.shoot_timer > 0) return;
    spawnSingleBullet(game.player.x, game.player.y, dx, dy, 1);
    game.player.shoot_flash = 5;
    game.player.shoot_timer = game.player.rapid_timer > 0 ? 3 : game.player.shoot_cd;
    spawnParticles(game.player.x + dx, game.player.y + dy, 2, RGB(255, 255, 100));
}

void enemyShoot(int idx) {
    Enemy *e = &game.enemies[idx];
    if (e->type == ENEMY_BOSS) {
        int phase = (e->boss_phase_timer > 0) ? e->boss_phase : getBossPhaseReal(e);
        switch (phase) {
        case BOSS_PHASE1: bossShoot4Way(e); break;
        case BOSS_PHASE2: bossShoot8Way(e); break;
        default: bossShootSpiral(e); break;
        }
    } else {
        int dx = (game.player.x > e->x) ? 1 : ((game.player.x < e->x) ? -1 : 0);
        int dy = (game.player.y > e->y) ? 1 : ((game.player.y < e->y) ? -1 : 0);
        if (dx == 0 && dy == 0) { dx = 1; dy = 0; }
        spawnSingleBullet(e->x, e->y, dx, dy, 0);
    }
}

/* ======================= 生成函数 ======================= */
void spawnPowerUp(int x, int y) {
    int i;
    for (i = 0; i < MAX_POWERUPS; i++) {
        if (!game.powerups[i].active) {
            int r = rand() % 100;
            game.powerups[i].x = x; game.powerups[i].y = y; game.powerups[i].dy = (float)y;
            game.powerups[i].active = 1; game.powerups[i].timer = 450;
            if (r < 40) game.powerups[i].type = PUP_COIN;
            else if (r < 55) game.powerups[i].type = PUP_SPEED;
            else if (r < 70) game.powerups[i].type = PUP_RAPID;
            else if (r < 80) game.powerups[i].type = PUP_HEART;
            else if (r < 90) game.powerups[i].type = PUP_SHIELD;
            else game.powerups[i].type = PUP_BOMB;
            break;
        }
    }
}

void spawnEnemy(void) {
    int i;
    if (game.spawned >= game.max_spawned) return;
    if (game.level > 3 && game.boss_active) return;
    if (game.level > 3 && game.killed >= game.kills_needed && !game.boss_active && !game.boss_spawned) return;
    if (countActiveEnemies() >= game.max_active) return;
    if (game.killed >= game.kills_needed && countActiveEnemies() == 0) return;
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (!game.enemies[i].active) {
            int side = rand() % 4, r = rand() % 100;
            switch (side) {
            case 0: game.enemies[i].x = rand() % GAME_W; game.enemies[i].y = 0; break;
            case 1: game.enemies[i].x = rand() % GAME_W; game.enemies[i].y = GAME_H - 1; break;
            case 2: game.enemies[i].x = 0; game.enemies[i].y = rand() % GAME_H; break;
            case 3: game.enemies[i].x = GAME_W - 1; game.enemies[i].y = rand() % GAME_H; break;
            }
            game.enemies[i].dx = (float)game.enemies[i].x; game.enemies[i].dy = (float)game.enemies[i].y;
            if (game.level == 1) { game.enemies[i].type = ENEMY_SLIME; game.enemies[i].hp = 1; }
            else if (game.level == 2) { game.enemies[i].type = (r < 60) ? ENEMY_SLIME : ENEMY_BAT; game.enemies[i].hp = 1; }
            else if (r < 40) { game.enemies[i].type = ENEMY_SLIME; game.enemies[i].hp = 1; }
            else if (r < 75) { game.enemies[i].type = ENEMY_BAT; game.enemies[i].hp = 1; }
            else { game.enemies[i].type = ENEMY_GHOST; game.enemies[i].hp = 2; }
            game.enemies[i].move_timer = 0; game.enemies[i].shoot_timer = rand() % 90 + 45;
            game.enemies[i].shoot_cd = 60 + rand() % 60; game.enemies[i].hit_flash = 0;
            game.enemies[i].active = 1;
            game.enemies[i].boss_phase = 0; game.enemies[i].boss_phase_timer = 0;
            game.enemies[i].boss_maxHp = 0; game.enemies[i].boss_angle = 0;
            game.spawned++; break;
        }
    }
}

void spawnBoss(void) {
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (!game.enemies[i].active) {
            game.enemies[i].x = GAME_W / 2; game.enemies[i].y = 3;
            game.enemies[i].dx = (float)game.enemies[i].x; game.enemies[i].dy = (float)game.enemies[i].y;
            game.enemies[i].type = ENEMY_BOSS;
            game.enemies[i].hp = 10 + game.level * 3; game.enemies[i].boss_maxHp = game.enemies[i].hp;
            game.enemies[i].move_timer = 0; game.enemies[i].shoot_timer = 45; game.enemies[i].shoot_cd = 20;
            game.enemies[i].hit_flash = 0; game.enemies[i].active = 1;
            game.enemies[i].boss_phase = BOSS_PHASE1; game.enemies[i].boss_phase_timer = 0;
            game.enemies[i].boss_angle = 0;
            game.boss_active = 1; game.boss_spawned = 1; break;
        }
    }
}

/* ======================= BOSS 阶段系统 ======================= */
int getBossPhaseReal(Enemy *boss) {
    float ratio;
    if (boss->type != ENEMY_BOSS || boss->boss_maxHp <= 0) return BOSS_PHASE1;
    ratio = (float)boss->hp / (float)boss->boss_maxHp;
    if (ratio > 0.66f) return BOSS_PHASE1;
    if (ratio > 0.33f) return BOSS_PHASE2;
    return BOSS_PHASE3;
}

int getBossPhase(Enemy *boss) {
    if (boss->boss_phase > 0) return boss->boss_phase;
    return getBossPhaseReal(boss);
}

void checkBossPhaseTransition(Enemy *boss) {
    int oldPhase, newPhase, count, i;
    if (boss->type != ENEMY_BOSS || boss->boss_phase_timer > 0) return;
    oldPhase = boss->boss_phase;
    newPhase = getBossPhaseReal(boss);
    if (newPhase > oldPhase) {
        boss->boss_phase = newPhase; boss->boss_phase_timer = 60;
        count = 3 + rand() % 3;
        for (i = 0; i < count; i++) spawnPowerUp(rand() % GAME_W, rand() % GAME_H / 2 + GAME_H / 4);
        spawnParticles(boss->x, boss->y, 30, RGB(255, 255, 255));
        game.shake_timer = 15; boss->boss_angle = 0;
    }
}

/* ======================= 输入处理 ======================= */
void handleInput(void) {
    int mx = 0, my = 0, nx, ny, speed, i;
    static int p_up = 0, p_down = 0, p_left = 0, p_right = 0, p_space = 0;
    if (game.state != STATE_PLAYING) return;

    if (GetAsyncKeyState('W') & 0x8000) my = -1;
    if (GetAsyncKeyState('S') & 0x8000) my = 1;
    if (GetAsyncKeyState('A') & 0x8000) mx = -1;
    if (GetAsyncKeyState('D') & 0x8000) mx = 1;

    game.player_moved = (mx != 0 || my != 0);
    if (game.player_moved) { game.player.last_dx = mx; game.player.last_dy = my; }

    speed = game.player.speed_timer > 0 ? 1 : game.player.move_cd;
    if (game.player.move_timer <= 0 && game.player_moved) {
        nx = game.player.x + mx; ny = game.player.y + my;
        if (nx >= 0 && nx < GAME_W && ny >= 0 && ny < GAME_H) {
            game.player.x = nx; game.player.y = ny; game.player.move_timer = speed;
        }
    }

    { int up = (GetAsyncKeyState(VK_UP) & 0x8000) ? 1 : 0;
    int down = (GetAsyncKeyState(VK_DOWN) & 0x8000) ? 1 : 0;
    int left = (GetAsyncKeyState(VK_LEFT) & 0x8000) ? 1 : 0;
    int right = (GetAsyncKeyState(VK_RIGHT) & 0x8000) ? 1 : 0;
    if (up    && !p_up)    playerShoot(0, -1);
    if (down  && !p_down)  playerShoot(0, 1);
    if (left  && !p_left)  playerShoot(-1, 0);
    if (right && !p_right) playerShoot(1, 0);
    p_up = up; p_down = down; p_left = left; p_right = right; }

    { int space = (GetAsyncKeyState(VK_SPACE) & 0x8000) ? 1 : 0;
    if (space && !p_space && game.player.bombs > 0) {
        game.player.bombs--; game.shake_timer = 12;
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (game.enemies[i].active && game.enemies[i].type != ENEMY_BOSS) {
                spawnParticles(game.enemies[i].x, game.enemies[i].y, 6, RGB(255,200,50));
                game.enemies[i].active = 0; game.killed++; game.total_kills++; game.score += 5;
                if (rand() % 100 < 15) spawnPowerUp(game.enemies[i].x, game.enemies[i].y);
            }
        }
        for (i = 0; i < MAX_ENEMIES; i++) {
            if (game.enemies[i].active && game.enemies[i].type == ENEMY_BOSS) {
                game.enemies[i].hp -= 5; game.enemies[i].hit_flash = 6;
                spawnParticles(game.enemies[i].x, game.enemies[i].y, 10, RGB(255,100,50));
                if (game.enemies[i].hp <= 0) {
                    spawnParticles(game.enemies[i].x, game.enemies[i].y, 30, RGB(255,50,50));
                    game.enemies[i].active = 0; game.killed++; game.total_kills++;
                    game.score += 500; game.boss_active = 0;
                    spawnPowerUp(game.enemies[i].x, game.enemies[i].y);
                } else checkBossPhaseTransition(&game.enemies[i]);
            }
        }
        for (i = 0; i < MAX_BULLETS; i++) game.bullets[i].active = 0;
    }
    p_space = space; }

    if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) game.state = STATE_GAME_OVER;
}

/* ======================= 游戏逻辑更新 ======================= */
int countActiveEnemies(void) { int n = 0, i; for (i = 0; i < MAX_ENEMIES; i++) if (game.enemies[i].active) n++; return n; }

void updatePlayer(void) {
    Player *p = &game.player;
    if (p->move_timer > 0) p->move_timer--;
    if (p->shoot_timer > 0) p->shoot_timer--;
    if (p->inv_timer > 0) p->inv_timer--;
    if (p->shield_timer > 0) p->shield_timer--;
    if (p->speed_timer > 0) p->speed_timer--;
    if (p->rapid_timer > 0) p->rapid_timer--;
    if (p->shoot_flash > 0) p->shoot_flash--;
    p->dx = LERP(p->dx, (float)p->x, 0.45f);
    p->dy = LERP(p->dy, (float)p->y, 0.45f);
}

void updateEnemies(void) {
    int i, j;
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (!game.enemies[i].active) continue;
        Enemy *e = &game.enemies[i];
        if (e->hit_flash > 0) e->hit_flash--;
        e->dx = LERP(e->dx, (float)e->x, 0.4f); e->dy = LERP(e->dy, (float)e->y, 0.4f);
        if (e->type == ENEMY_BOSS && e->boss_phase_timer > 0) { e->boss_phase_timer--; continue; }
        if (e->move_timer <= 0) {
            int mx = 0, my = 0, spd = 0;
            if (e->type == ENEMY_SLIME) {
                mx = (game.player.x > e->x) ? 1 : ((game.player.x < e->x) ? -1 : 0);
                my = (game.player.y > e->y) ? 1 : ((game.player.y < e->y) ? -1 : 0);
                if (rand() % 2 == 0 && mx != 0 && my != 0) { if (rand() % 2) mx = 0; else my = 0; }
                spd = 8;
            } else if (e->type == ENEMY_BAT) {
                mx = (game.player.x > e->x) ? 1 : ((game.player.x < e->x) ? -1 : 0);
                my = (game.player.y > e->y) ? 1 : ((game.player.y < e->y) ? -1 : 0);
                spd = 5;
            } else if (e->type == ENEMY_GHOST) {
                int dist = abs(e->x - game.player.x) + abs(e->y - game.player.y);
                if (dist > 5) { mx = (game.player.x > e->x) ? 1 : ((game.player.x < e->x) ? -1 : 0);
                                my = (game.player.y > e->y) ? 1 : ((game.player.y < e->y) ? -1 : 0); }
                else if (dist < 3) { mx = (game.player.x > e->x) ? -1 : ((game.player.x < e->x) ? 1 : 0);
                                     my = (game.player.y > e->y) ? -1 : ((game.player.y < e->y) ? 1 : 0); }
                spd = 6;
            } else if (e->type == ENEMY_BOSS) {
                int phase = getBossPhase(e);
                switch (phase) {
                case BOSS_PHASE1: if (e->x <= 2) mx = 1; else if (e->x >= GAME_W-3) mx = -1; else mx = (rand()%3)-1;
                                  my = (rand()%3)-1; spd = 6; break;
                case BOSS_PHASE2: if (rand()%100<60) { mx=(game.player.x>e->x)?1:((game.player.x<e->x)?-1:0);
                                                     my=(game.player.y>e->y)?1:((game.player.y<e->y)?-1:0); }
                                  else { if(e->x<=2)mx=1; else if(e->x>=GAME_W-3)mx=-1; else mx=(rand()%3)-1;
                                         my=(rand()%3)-1; } spd = 4; break;
                case BOSS_PHASE3: mx=(game.player.x>e->x)?1:((game.player.x<e->x)?-1:0);
                                  my=(game.player.y>e->y)?1:((game.player.y<e->y)?-1:0); spd = 3; break;
                }
            }
            { int nx = e->x + mx, ny = e->y + my, blocked = 0;
            if (nx<0||nx>=GAME_W||ny<0||ny>=GAME_H) blocked = 1;
            for (j=0;j<MAX_ENEMIES;j++) if (j!=i&&game.enemies[j].active&&game.enemies[j].x==nx&&game.enemies[j].y==ny)
                if (e->type!=ENEMY_BOSS&&game.enemies[j].type!=ENEMY_BOSS) blocked = 1;
            if (!blocked) { e->x = nx; e->y = ny; }
            { float sM=(game.difficulty==DIFF_EASY)?1.3f:(game.difficulty==DIFF_HARD)?0.7f:1.0f;
              e->move_timer = (int)((float)spd * sM); } }
        }
        e->move_timer--;
        if ((e->type==ENEMY_GHOST||e->type==ENEMY_BOSS) && e->shoot_timer <= 0) {
            int cd; enemyShoot(i);
            if (e->type==ENEMY_BOSS) { int ph=getBossPhase(e);
                switch(ph){case BOSS_PHASE1:cd=20;break;case BOSS_PHASE2:cd=15;break;default:cd=12;break;} }
            else cd = e->shoot_cd;
            e->shoot_timer = cd + rand()%10;
        }
        e->shoot_timer--;
    }
}

void updateBullets(void) {
    int i;
    for (i=0;i<MAX_BULLETS;i++) {
        if(!game.bullets[i].active) continue;
        game.bullets[i].x+=game.bullets[i].dx; game.bullets[i].y+=game.bullets[i].dy;
        if (game.bullets[i].x<0||game.bullets[i].x>=GAME_W||game.bullets[i].y<0||game.bullets[i].y>=GAME_H)
            game.bullets[i].active=0;
    }
}

void updatePowerUps(void) {
    int i;
    for (i=0;i<MAX_POWERUPS;i++) {
        if(!game.powerups[i].active) continue;
        game.powerups[i].dy = LERP(game.powerups[i].dy,
            (float)game.powerups[i].y+sinf((float)game.frame*0.08f)*0.3f, 0.2f);
        game.powerups[i].timer--;
        if(game.powerups[i].timer<=0) game.powerups[i].active=0;
    }
}

/* ======================= 碰撞检测 ======================= */
void checkBulletEnemyCollision(void) {
    int b, e;
    for (b=0;b<MAX_BULLETS;b++) {
        if(!game.bullets[b].active||!game.bullets[b].is_player) continue;
        for (e=0;e<MAX_ENEMIES;e++) {
            if(!game.enemies[e].active) continue;
            if(game.bullets[b].x==game.enemies[e].x&&game.bullets[b].y==game.enemies[e].y) {
                game.bullets[b].active=0; game.enemies[e].hp--; game.enemies[e].hit_flash=4;
                spawnParticles(game.bullets[b].x,game.bullets[b].y,3,RGB(255,255,200));
                if(game.enemies[e].hp<=0) {
                    int et=game.enemies[e].type,sx=game.enemies[e].x,sy=game.enemies[e].y;
                    game.enemies[e].active=0; game.killed++; game.total_kills++;
                    { int pts=(et==ENEMY_SLIME)?10:(et==ENEMY_BAT)?20:(et==ENEMY_GHOST)?30:500; game.score+=pts; }
                    { int pc=(et==ENEMY_BOSS)?40:8;
                    COLORREF cc=(et==ENEMY_BOSS)?RGB(255,50,50):(et==ENEMY_SLIME)?RGB(100,255,100):
                               (et==ENEMY_BAT)?RGB(255,100,100):RGB(200,100,255);
                    spawnParticles(sx,sy,pc,cc); }
                    if(et==ENEMY_BOSS){game.boss_active=0;game.shake_timer=20;spawnPowerUp(sx,sy);}
                    else if(rand()%100<20) spawnPowerUp(sx,sy);
                } else if(game.enemies[e].type==ENEMY_BOSS) checkBossPhaseTransition(&game.enemies[e]);
                break;
            }
        }
    }
}

void checkBulletPlayerCollision(void) {
    int b;
    if(game.player.inv_timer>0||game.player.shield_timer>0) return;
    for(b=0;b<MAX_BULLETS;b++) {
        if(!game.bullets[b].active||game.bullets[b].is_player) continue;
        if(game.bullets[b].x==game.player.x&&game.bullets[b].y==game.player.y) {
            game.bullets[b].active=0; game.player.lives--; game.player.inv_timer=90; game.shake_timer=8;
            spawnParticles(game.player.x,game.player.y,10,RGB(255,100,100));
            if(game.player.lives<=0) game.state=STATE_GAME_OVER;
        }
    }
}

void checkPlayerPowerUpCollision(void) {
    int p;
    for(p=0;p<MAX_POWERUPS;p++) {
        if(!game.powerups[p].active) continue;
        if(game.powerups[p].x==game.player.x&&game.powerups[p].y==game.player.y) {
            int pt=game.powerups[p].type; game.powerups[p].active=0;
            spawnParticles(game.player.x,game.player.y,5,RGB(255,255,150));
            switch(pt) {
            case PUP_COIN: game.score+=100; break;
            case PUP_SPEED: game.player.speed_timer=450; break;
            case PUP_RAPID: game.player.rapid_timer=450; break;
            case PUP_HEART: if(game.player.lives<MAX_LIVES)game.player.lives++; break;
            case PUP_SHIELD: game.player.shield_timer=450; break;
            case PUP_BOMB: game.player.bombs++; break;
            }
        }
    }
}

void checkPlayerEnemyCollision(void) {
    int e;
    if(game.player.inv_timer>0||game.player.shield_timer>0) return;
    for(e=0;e<MAX_ENEMIES;e++) {
        if(!game.enemies[e].active) continue;
        if(game.enemies[e].x==game.player.x&&game.enemies[e].y==game.player.y) {
            game.player.lives--; game.player.inv_timer=90; game.shake_timer=8;
            spawnParticles(game.player.x,game.player.y,10,RGB(255,100,100));
            if(game.player.lives<=0) game.state=STATE_GAME_OVER;
        }
    }
}

/* ======================= 主更新循环 ======================= */
void updateGame(void) {
    int sr;
    if(game.state!=STATE_PLAYING) return;
    game.frame++; if(game.shake_timer>0) game.shake_timer--;
    if(game.wave_pause>0){game.wave_pause--;return;}
    handleInput(); updatePlayer();
    updateBullets(); checkBulletEnemyCollision();   /* bullets hit before enemies dodge */
    updateEnemies(); checkBulletEnemyCollision();    /* also check after enemy move */
    updatePowerUps(); updateParticles();
    checkBulletPlayerCollision();
    checkPlayerPowerUpCollision(); checkPlayerEnemyCollision();
    game.spawn_timer++;
    { float dS=(game.difficulty==DIFF_EASY)?1.3f:(game.difficulty==DIFF_HARD)?0.7f:1.0f;
    sr=(int)(((game.level==1)?30:((game.level==2)?22:15))*dS); }
    if(game.spawn_timer>=sr){spawnEnemy();game.spawn_timer=0;}
    if(game.killed>=game.kills_needed&&countActiveEnemies()==0){
        if(game.level>3){if(game.boss_spawned)game.state=STATE_WIN;
            else{spawnBoss();game.boss_spawned=1;game.wave_pause=135;}}
        else game.state=STATE_LEVEL_CLEAR;
    }
}

/* ======================= 图形渲染 ======================= */
void renderGrid(HDC hdc) {
    int x, y;
    gdiSolidRect(hdc, g_offsetX-2, g_offsetY-2, g_offsetX+g_gamePxW+2, g_offsetY+g_gamePxH+2, RGB(30,40,20));
    for(x=0;x<=GAME_W;x++){int px=g_offsetX+x*g_cellSize;
        gdiLine(hdc,px,g_offsetY,px,g_offsetY+g_gamePxH,1,RGB(50,60,40));}
    for(y=0;y<=GAME_H;y++){int py=g_offsetY+y*g_cellSize;
        gdiLine(hdc,g_offsetX,py,g_offsetX+g_gamePxW,py,1,RGB(50,60,40));}
    gdiRect(hdc,g_offsetX-2,g_offsetY-2,g_offsetX+g_gamePxW+2,g_offsetY+g_gamePxH+2,3,RGB(80,120,60));
}

/* ======================= 角色绘制 ======================= */

void renderPlayer(HDC hdc) {
    Player *p=&game.player;
    int s=g_cellSize;
    int cx,cy,ldx,ldy,walk,bob,y,w,h;
    if(p->inv_timer>0&&game.frame%4<2) return;
    cx=g_offsetX+(int)(p->dx*s)+s/2;
    cy=g_offsetY+(int)(p->dy*s)+s/2;
    ldx=p->last_dx; ldy=p->last_dy;
    if(ldx==0&&ldy==0){ldx=1;ldy=0;}
    walk=game.player_moved?1:0;
    bob=walk?(int)(sinf((float)game.frame*1.0f)*1.5f):0;
     w=s*13/20; h=s-2;
    y=cy-h/2;

    /* Auras */
    if(p->shield_timer>0) gdiCircle(hdc,cx,cy,w/2+4,3,RGB(0,180,255));
    if(p->speed_timer>0) gdiCircle(hdc,cx,cy,w/2+3,1,RGB(0,255,200));

    /* ---- Legs ---- */
    { int lW=w/6, lH=h/5, bH=h/6, bW=lW+w/12;
    int ly=y+h-lH-bH+h/16;
    int legOff=w/4;
    int spread=walk?w/10:0;
    if(walk&&game.frame/10%2) spread=-spread;
    /* Left */
    gdiSolidRect(hdc,cx-legOff-lW/2+spread,ly,cx-legOff+lW/2+spread,ly+lH,RGB(48,58,78));
    gdiSolidRect(hdc,(cx-legOff-bW/2+spread),ly+lH,(cx-legOff+bW/2+spread),ly+lH+bH,RGB(65,42,28));
    /* Right */
    gdiSolidRect(hdc,cx+legOff-lW/2-spread,ly,cx+legOff+lW/2-spread,ly+lH,RGB(48,58,78));
    gdiSolidRect(hdc,(cx+legOff-bW/2-spread),ly+lH,(cx+legOff+bW/2-spread),ly+lH+bH,RGB(65,42,28)); }

    /* ---- Boot spurs ---- */
    { int spY=y+h-h/6-h/16+h/5+h/6-h/24;
    gdiSolidRect(hdc,cx-w/4-w/16,spY,cx-w/4,spY+h/30,RGB(190,155,60));
    gdiSolidRect(hdc,cx+w/4+w/16,spY,cx+w/4,spY+h/30,RGB(190,155,60)); }

    /* ---- Coat body (narrower) ---- */
    { int bodyY=y+h/4+bob, bodyH=h/3;
    int coatL=cx-w/4, coatR=cx+w/4;
    gdiSolidRect(hdc,coatL,bodyY,coatR,bodyY+bodyH,RGB(130,80,50));
    /* Coat front opening line */
    gdiSolidRect(hdc,cx-w/30,bodyY,cx+w/30,bodyY+bodyH,RGB(105,55,30));
    /* Pocket flaps */
    gdiSolidRect(hdc,coatL+w/10,bodyY+bodyH/3,coatL+w/10+w/6,bodyY+bodyH/3+h/30,RGB(110,60,35));
    gdiSolidRect(hdc,coatR-w/10-w/6,bodyY+bodyH/3,coatR-w/10,bodyY+bodyH/3+h/30,RGB(110,60,35));
    /* Collar / lapels */
    gdiSolidRect(hdc,cx-w/7,bodyY-h/30,cx+w/7,bodyY+h/24,RGB(145,95,60));
    /* Shoulder epaulettes (gold trim) */
    gdiSolidRect(hdc,coatL-w/25,bodyY+h/20,coatL+w/8,bodyY+h/20+h/30,RGB(190,155,60));
    gdiSolidRect(hdc,coatR-w/8,bodyY+h/20,coatR+w/25,bodyY+h/20+h/30,RGB(190,155,60));
    /* Star badge on left chest */
    gdiSolidRect(hdc,cx-w/8-w/24,bodyY+h/10,cx-w/8+w/24,bodyY+h/10+h/18,RGB(220,200,50)); }

    /* ---- Belt ---- */
    { int beltY=y+h/4+h/3-h/18+bob;
    gdiSolidRect(hdc,cx-w/4,beltY,cx+w/4,beltY+h/18,RGB(55,35,22));
    gdiSolidRect(hdc,cx-w/14,beltY-h/30,cx+w/14,beltY+h/18+h/30,RGB(220,180,50)); }

    /* ---- Gun holster ---- */
    { int holY=y+h/4+bob+h/30;
    gdiSolidRect(hdc,cx+w/4-w/6,holY,cx+w/4+w/12,holY+h/4-h/30,RGB(100,100,105));
    gdiSolidRect(hdc,cx+w/4-w/6-w/30,holY+h/10,cx+w/4+1,holY+h/10+h/8+h/16,RGB(180,155,60)); }

    /* ---- Arms ---- */

    /* ---- Arms ---- */
    { int armW=w/10, armY=y+h/4+bob+h/24;
    gdiSolidRect(hdc,cx-w/4-armW,armY,cx-w/4,armY+h/5,RGB(130,80,50));
    { int swing=walk?(game.frame/8%2?w/20:-w/20):0;
    gdiSolidRect(hdc,cx+w/4,armY+swing,cx+w/4+armW,armY+h/5-swing,RGB(150,100,65));
    gdiSolidRect(hdc,cx+w/4,armY+h/5-swing-2,cx+w/4+armW+w/20,armY+h/5-swing+h/16,RGB(224,192,144)); }}

    /* ---- Bandana ---- */
    { int bandY=y+h/4-h/18+bob;
    gdiSolidRect(hdc,cx-w/5,bandY,cx+w/5,bandY+h/16,RGB(195,35,25));
    gdiSolidRect(hdc,cx+w/5-w/18,bandY-h/28,cx+w/5+w/16,bandY,RGB(175,25,18)); }

    /* ---- Neck ---- */
    { int nkY=y+h/4-h/20-h/32+bob;
    gdiSolidRect(hdc,cx-w/12,nkY,cx+w/12,y+h/4-h/18+bob,RGB(224,192,144)); }

    /* ---- Head ---- */
    { int headY=y+h/14+bob, headH=h/5, headW=w/2-w/12;
    gdiSolidRect(hdc,cx-headW/2,headY,cx+headW/2,headY+headH,RGB(224,192,144));
    /* Eyes (white + pupil) */
    { int eY=headY+headH/3, eS=headW/8;
    int ex=(ldx>0)?w/24:(ldx<0)?-w/24:0;
    gdiSolidRect(hdc,cx-headW/4+ex-eS/2,eY,cx-headW/4+ex+eS/2,eY+eS,RGB(255,255,255));
    gdiSolidRect(hdc,cx+headW/4+ex-eS/2,eY,cx+headW/4+ex+eS/2,eY+eS,RGB(255,255,255));
    gdiSolidRect(hdc,cx-headW/4+ex+(ldx>0?eS/4:-eS/4),eY+eS/4,cx-headW/4+ex+eS/2-(ldx<0?eS/4:-eS/4),eY+eS-eS/4,RGB(25,20,15));
    gdiSolidRect(hdc,cx+headW/4+ex+(ldx>0?eS/4:-eS/4),eY+eS/4,cx+headW/4+ex+eS/2-(ldx<0?eS/4:-eS/4),eY+eS-eS/4,RGB(25,20,15)); }
    /* Mouth */
    gdiSolidRect(hdc,cx-w/30,headY+headH*2/3,cx+w/30,headY+headH*2/3+h/36,RGB(190,140,100)); }

    /* ---- Hair ---- */
    { int hairY=y+h/14-h/28+bob, hairW=(w/2-w/12)+w/8;
    gdiSolidRect(hdc,cx-hairW/2,hairY,cx+hairW/2,hairY+h/26,RGB(70,35,20)); }

    /* ---- Hat ---- */
    { int brimY=y+h/14-h/24+bob, brimW=w/2+w/8, brimH=h/28;
    int crownW=w/3, crownH=h/12;
    /* Brim underside (darker) */
    gdiSolidRect(hdc,cx-brimW/2,brimY,cx+brimW/2,brimY+brimH,RGB(100,50,25));
    /* Brim top */
    gdiSolidRect(hdc,cx-brimW/2,brimY-brimH,cx+brimW/2,brimY,RGB(130,70,35));
    /* Crown */
    gdiSolidRect(hdc,cx-crownW/2,brimY-brimH-crownH,cx+crownW/2,brimY-brimH,RGB(175,115,60));
    /* Crown top */
    gdiSolidRect(hdc,cx-crownW/4,brimY-brimH-crownH-h/30,cx+crownW/4,brimY-brimH-crownH,RGB(190,155,60)); }

    /* ---- Gun in hand (on top of everything) ---- */
    { int gunY=y+h/4+h/3-h/18+bob-h/24, gunLen=w*5/8, gunH=h/16, gunX;
    if(ldx>=0) gunX=cx+w/5; else gunX=cx-w/5-gunLen;
    /* Barrel */
    gdiSolidRect(hdc,gunX,gunY,gunX+gunLen,gunY+gunH,RGB(140,140,145));
    /* Barrel top highlight */
    gdiSolidRect(hdc,gunX+gunLen/8,gunY,gunX+gunLen-gunLen/8,gunY+gunH/3,RGB(170,170,175));
    /* Muzzle */
    if(ldx>=0) gdiSolidRect(hdc,gunX+gunLen,gunY-gunH/6,gunX+gunLen+gunLen/10,gunY+gunH+gunH/6,RGB(90,90,95));
    else       gdiSolidRect(hdc,gunX-gunLen/10,gunY-gunH/6,gunX,gunY+gunH+gunH/6,RGB(90,90,95));
    /* Trigger guard */
    gdiSolidRect(hdc,(ldx>=0?gunX+gunLen/4:gunX+gunLen-gunLen/4-gunLen/8),gunY+gunH,
                  (ldx>=0?gunX+gunLen/4+gunLen/8:gunX+gunLen-gunLen/4),gunY+gunH+gunH/2,RGB(190,155,60));
    /* Grip */
    { int gx=(ldx>=0)?gunX+gunLen/6:gunX+gunLen-gunLen/6-gunLen/10;
    gdiSolidRect(hdc,gx,gunY-gunH/4,gx+gunLen/10,gunY+gunH+gunH/2,RGB(140,100,50)); }}

    /* ---- Muzzle flash ---- */
    if(p->shoot_flash>0){
        int fx=cx+ldx*w/2, fy=cy+ldy*h/5;
        int mr=w/14+p->shoot_flash;
        gdiSolidCircle(hdc,fx,fy,mr,RGB(255,255,150));
        gdiSolidCircle(hdc,fx,fy,mr/2,RGB(255,255,255)); }

    if(p->inv_timer>0) gdiCircle(hdc,cx,cy,w/2,1,RGB(255,255,255));
}

void renderEnemies(HDC hdc) {
    int i; float f=(float)g_cellSize/18.0f;
    for(i=0;i<MAX_ENEMIES;i++) {
        if(!game.enemies[i].active) continue;
        Enemy *e=&game.enemies[i];
        int cx=g_offsetX+(int)(e->dx*g_cellSize)+g_cellSize/2;
        int cy=g_offsetY+(int)(e->dy*g_cellSize)+g_cellSize/2,sz=g_cellSize/2-(int)(2*f);
        COLORREF bc,dc;
        if(e->hit_flash>0){bc=RGB(255,255,255);dc=RGB(200,200,200);}
        else switch(e->type){
            case ENEMY_SLIME:bc=RGB(100,220,80);dc=RGB(50,140,40);break;
            case ENEMY_BAT:bc=RGB(230,80,60);dc=RGB(160,40,30);break;
            case ENEMY_GHOST:bc=RGB(180,100,220);dc=RGB(100,50,140);break;
            case ENEMY_BOSS:bc=RGB(220,40,40);dc=RGB(140,20,20);break;
            default:bc=RGB(255,255,255);dc=RGB(150,150,150);break;}

        switch(e->type){
        case ENEMY_SLIME:{
            float sq=1.0f+sinf((float)game.frame*0.25f+(float)i)*0.2f;
            int rx=(int)((float)sz*sq),ry=(int)((float)sz/sq);
            int eR=(int)(3*f),pR=(int)(1*f),eY=cy-(int)(2*f);
            gdiFillEllipse(hdc,cx-rx,cy-ry,cx+rx,cy+ry,bc,dc);
            gdiSolidCircle(hdc,cx-(int)(3*f),eY,eR,RGB(255,255,255));
            gdiSolidCircle(hdc,cx+(int)(3*f),eY,eR,RGB(255,255,255));
            gdiSolidCircle(hdc,cx-(int)(2*f),eY,pR,RGB(0,0,0));
            gdiSolidCircle(hdc,cx+(int)(4*f),eY,pR,RGB(0,0,0)); break;}
        case ENEMY_BAT:{
            float fp=sinf((float)game.frame*0.4f+(float)i)*0.5f+0.5f;
            int wg=(int)((float)sz*1.5f*fp);
            POINT pts[3]={{cx,cy-sz},{cx-wg,cy+sz},{cx+wg,cy+sz}};
            gdiSolidPolygonB(hdc,pts,3,bc,dc);
            gdiSolidCircle(hdc,cx,cy,(int)(2*f),RGB(255,255,255)); break;}
        case ENEMY_GHOST:{
            float bb=sinf((float)game.frame*0.2f+(float)i)*(1.5f*f);
            int by=cy+(int)bb,r=sz;
            POINT pts[4]={{cx,by-r},{cx+r,by},{cx,by+r},{cx-r,by}};
            gdiSolidPolygonB(hdc,pts,4,bc,dc);
            gdiSolidCircle(hdc,cx-(int)(2*f),by-(int)(1*f),(int)(2*f),RGB(255,255,255));
            gdiSolidCircle(hdc,cx+(int)(2*f),by-(int)(1*f),(int)(2*f),RGB(255,255,255));
            gdiSolidCircle(hdc,cx-(int)(2*f),by-(int)(1*f),(int)(1*f),RGB(0,0,0));
            gdiSolidCircle(hdc,cx+(int)(2*f),by-(int)(1*f),(int)(1*f),RGB(0,0,0)); break;}
        case ENEMY_BOSS:{
            int bsz=sz+(int)(4*f),bfx=cx-bsz,bfy=cy-bsz,btx=cx+bsz,bty=cy+bsz,j;
            int spOff=(int)(5*f), eR=(int)(4*f),pR=(int)(2*f),eY=cy-(int)(3*f);
            gdiSolidRect(hdc,bfx,bfy,btx,bty,bc);
            for(j=-1;j<=1;j+=2){POINT sp[3]={{cx+j*bsz,bfy},{cx+j*(bsz+spOff),cy},{cx+j*bsz,bty}};
                gdiSolidPolygon(hdc,sp,3,RGB(255,100,0));}
            gdiSolidCircle(hdc,cx-(int)(4*f),eY,eR,RGB(255,255,255));
            gdiSolidCircle(hdc,cx+(int)(4*f),eY,eR,RGB(255,255,255));
            gdiSolidCircle(hdc,cx-(int)(3*f),eY,pR,RGB(0,0,0));
            gdiSolidCircle(hdc,cx+(int)(5*f),eY,pR,RGB(0,0,0));
            { int ph=e->boss_phase>0?e->boss_phase:BOSS_PHASE1; COLORREF aur;
            switch(ph){case BOSS_PHASE1:aur=RGB(255,200,0);break;case BOSS_PHASE2:aur=RGB(255,100,0);break;
                       default:aur=RGB(255,0,50);break;}
            gdiRect(hdc,bfx-2,bfy-2,btx+2,bty+2,2+ph,aur); }
            if(e->boss_phase_timer>0&&e->boss_phase_timer%6<3)
                gdiSolidRect(hdc,bfx,bfy,btx,bty,RGB(255,255,255));
            break;}
        }
    }
}

void renderBullets(HDC hdc) {
    int i; float f=(float)g_cellSize/18.0f; int br=(int)(3*f),tr=(int)(6*f),tb=(int)(2*f);
    for(i=0;i<MAX_BULLETS;i++){
        if(!game.bullets[i].active) continue;
        int cx,cy,tx,ty; toScreen(game.bullets[i].x,game.bullets[i].y,&cx,&cy);
        if(game.bullets[i].is_player){
            gdiSolidCircle(hdc,cx,cy,br,RGB(255,255,100));
            gdiSolidCircle(hdc,cx,cy,(int)(1*f),RGB(255,255,255));
            tx=cx-game.bullets[i].dx*tr;ty=cy-game.bullets[i].dy*tr;
            gdiSolidCircle(hdc,tx,ty,tb,RGB(255,200,50));
        } else {
            int er=(int)(5*f),em=(int)(3*f),ei=(int)(1.5f*f);
            gdiSolidCircle(hdc,cx,cy,er,RGB(255,100,20));
            gdiSolidCircle(hdc,cx,cy,em,RGB(255,50,10));
            gdiSolidCircle(hdc,cx,cy,ei,RGB(255,220,180));
            tx=cx-game.bullets[i].dx*(int)(5*f);ty=cy-game.bullets[i].dy*(int)(5*f);
            gdiSolidCircle(hdc,tx,ty,em,RGB(255,80,30));
        }
    }
}

void renderPowerUps(HDC hdc) {
    int i; float f=(float)g_cellSize/18.0f;
    for(i=0;i<MAX_POWERUPS;i++){
        if(!game.powerups[i].active) continue;
        if(game.powerups[i].timer<90&&game.frame%8<4) continue;
        int cx,cy,sz=(int)((float)g_cellSize/2.0f-(3*f)); COLORREF c; const char *label;
        toScreen(game.powerups[i].x,0,&cx,&cy);
        cy=g_offsetY+(int)(game.powerups[i].dy*g_cellSize)+g_cellSize/2;
        switch(game.powerups[i].type){
        case PUP_COIN:c=RGB(255,215,0);label="$";break;
        case PUP_SPEED:c=RGB(0,220,220);label="S";break;
        case PUP_RAPID:c=RGB(0,200,255);label="R";break;
        case PUP_HEART:c=RGB(255,80,100);label="+";break;
        case PUP_SHIELD:c=RGB(100,150,255);label="O";break;
        case PUP_BOMB:c=RGB(255,150,50);label="B";break;
        default:c=RGB(255,255,255);label="?";break;}
        gdiCircle(hdc,cx,cy,sz+(int)(2*f),2,c); gdiSolidCircle(hdc,cx,cy,sz,c);
        { RECT r={cx-(int)(6*f),cy-(int)(7*f),cx+(int)(6*f),cy+(int)(7*f)};
        SetTextColor(hdc,RGB(0,0,0));
        DrawText(hdc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE); }
    }
}

void renderHUD(HDC hdc) {
    char buf[64]; int ly=50;
    gdiText(hdc,g_hudX,10,"草原之王之旅 v4.0",RGB(255,200,50));
    { const char *diffStr=(game.difficulty==DIFF_EASY)?"简单":(game.difficulty==DIFF_HARD)?"困难":"普通";
    COLORREF dc=(game.difficulty==DIFF_EASY)?RGB(100,255,100):(game.difficulty==DIFF_HARD)?RGB(255,80,80):RGB(255,200,50);
    sprintf(buf,"关卡: %d (%s)",game.level,diffStr); gdiText(hdc,g_hudX,ly,buf,dc); ly+=22; }
    sprintf(buf,"分数: %d",game.score); gdiText(hdc,g_hudX,ly,buf,RGB(200,200,200)); ly+=22;
    sprintf(buf,"击杀: %d",game.total_kills); gdiText(hdc,g_hudX,ly,buf,RGB(200,200,200)); ly+=30;
    gdiText(hdc,g_hudX,ly,"生命:",RGB(255,80,80));
    { int hi; for(hi=0;hi<game.player.lives;hi++) gdiSolidCircle(hdc,g_hudX+48+hi*22,ly+9,7,RGB(255,40,60)); }
    ly+=30; sprintf(buf,"炸弹: %d",game.player.bombs); gdiText(hdc,g_hudX,ly,buf,RGB(255,180,50)); ly+=30;
    { const char *st="正常";
    if(game.player.shield_timer>0){sprintf(buf,"护盾 %.1fs",game.player.shield_timer/30.0f);st=buf;}
    else if(game.player.speed_timer>0){sprintf(buf,"加速 %.1fs",game.player.speed_timer/30.0f);st=buf;}
    else if(game.player.rapid_timer>0){sprintf(buf,"速射 %.1fs",game.player.rapid_timer/30.0f);st=buf;}
    gdiText(hdc,g_hudX,ly,"状态:",RGB(150,220,255)); gdiText(hdc,g_hudX+48,ly,st,RGB(150,220,255)); }
    ly+=26;
    { int act=countActiveEnemies(); sprintf(buf,"场上敌人: %d",act); gdiText(hdc,g_hudX,ly,buf,RGB(255,200,100)); ly+=22; }
    { int rem=game.kills_needed-game.killed,spL=game.max_spawned-game.spawned;
    if(rem>0){sprintf(buf,"还需击杀: %d",rem);gdiText(hdc,g_hudX,ly,buf,RGB(200,200,200));ly+=20;}
    if(spL>0){sprintf(buf,"剩余出怪: %d",spL);gdiText(hdc,g_hudX,ly,buf,RGB(150,150,150));} }
    ly+=30;
    if(game.boss_active){int ii;
        for(ii=0;ii<MAX_ENEMIES;ii++) if(game.enemies[ii].active&&game.enemies[ii].type==ENEMY_BOSS){
            Enemy *bs=&game.enemies[ii]; int hp=bs->hp,mHp=bs->boss_maxHp,bW=180;
            gdiText(hdc,g_hudX,ly,"=== BOSS ===",RGB(255,50,50)); ly+=20;
            gdiSolidRect(hdc,g_hudX,ly,g_hudX+bW,ly+12,RGB(60,60,60));
            { int gn=(int)(255.0f*hp/mHp),rd=255-gn;
            gdiSolidRect(hdc,g_hudX,ly,g_hudX+bW*hp/mHp,ly+12,RGB(rd,gn,0)); }
            sprintf(buf,"HP: %d/%d",hp,mHp); gdiText(hdc,g_hudX+4,ly+1,buf,RGB(255,255,255)); ly+=16;
            { int ph=getBossPhase(bs); const char *pn[]={"","Phase 1 - 十字弹幕","Phase 2 - 八方弹幕","Phase 3 - 螺旋弹幕"};
            gdiText(hdc,g_hudX,ly,pn[ph>0?ph:1],RGB(255,150,50)); ly+=18; }
            break;
        }
    }
}

void renderFrame(void) {
    HDC hdc;
    int shakeX=0,shakeY=0;
    if(game.state!=STATE_PLAYING) return;
    if(game.shake_timer>0){shakeX=(rand()%5)-2; shakeY=(rand()%5)-2;}

    /* Clear memory DC */
    { HBRUSH bgBr=CreateSolidBrush(RGB(15,20,10));
    RECT cr={0,0,g_winW,g_winH}; FillRect(g_memDC,&cr,bgBr); DeleteObject(bgBr); }

    /* Apply shake */
    SetViewportOrgEx(g_memDC,shakeX,shakeY,NULL);
    renderGrid(g_memDC); renderPowerUps(g_memDC); renderBullets(g_memDC);
    renderEnemies(g_memDC); renderPlayer(g_memDC); renderParticles(g_memDC);
    if(game.wave_pause>0){RECT wr={0,g_offsetY+g_gamePxH/2-30,g_gamePxW+g_offsetX,g_offsetY+g_gamePxH/2+10};
        gdiTextCentered(g_memDC,&wr,"准备...",RGB(255,255,100));}
    SetViewportOrgEx(g_memDC,0,0,NULL);
    renderHUD(g_memDC);

    /* Blit to screen */
    hdc=GetDC(g_hwnd);
    BitBlt(hdc,0,0,g_winW,g_winH,g_memDC,0,0,SRCCOPY);
    ReleaseDC(g_hwnd,hdc);
}

/* ======================= UI 界面 ======================= */
int showScreen(const char *title, const char *subtitle, int showStats, COLORREF tc) {
    MSG msg; HDC hdc;
    /* Clear */
    { HBRUSH bg=CreateSolidBrush(RGB(15,20,10)); RECT cr={0,0,g_winW,g_winH};
    FillRect(g_memDC,&cr,bg); DeleteObject(bg); }
    { RECT r={0,60,g_winW,110}; gdiTextCentered(g_memDC,&r,title,tc); }
    { RECT r2={0,120,g_winW,160}; gdiTextCentered(g_memDC,&r2,subtitle,RGB(200,200,200)); }
    if(showStats){char buf[128];RECT r3={0,180,g_winW,204};
        sprintf(buf,"关卡: %d    得分: %d    击杀: %d",game.level,game.score,game.total_kills);
        gdiTextCentered(g_memDC,&r3,buf,RGB(180,180,180));}
    { RECT r4={0,g_winH-50,g_winW,g_winH-30};
    gdiTextCentered(g_memDC,&r4,"按回车键继续   按ESC退出",RGB(150,150,150)); }
    hdc=GetDC(g_hwnd); BitBlt(hdc,0,0,g_winW,g_winH,g_memDC,0,0,SRCCOPY); ReleaseDC(g_hwnd,hdc);
    while(PeekMessage(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
    while(1){
        if(PeekMessage(&msg,NULL,0,0,PM_REMOVE)){
            if(msg.message==WM_KEYDOWN){
                if(msg.wParam==VK_RETURN||msg.wParam==VK_SPACE) return 1;
                if(msg.wParam==VK_ESCAPE) return 0;
            }
        }
        Sleep(16);
    }
}

void showMainMenu(void) {
    int selection=1,prev_up=0,prev_down=0,confirmed=0,layer,i,y,isSel,grassCount=0;
    GrassBlade grass[MAX_GRASS];
    const char *dn[]={"简单 (EASY)","普通 (NORMAL)","困难 (HARD)"};
    const char *dd[]={"5条生命 - 敌人较少较慢 - 2个炸弹","3条生命 - 标准难度 - 1个炸弹","2条生命 - 敌人更多更快 - 1个炸弹"};
    COLORREF dc[]={RGB(100,255,100),RGB(255,200,50),RGB(255,80,80)};
    MSG msg; HDC hdc;

    for(layer=0;layer<3;layer++){int cnt=20+layer*15,bY=g_winH-30-layer*8;
        for(i=0;i<cnt&&grassCount<MAX_GRASS;i++){grass[grassCount].x=rand()%g_winW;
            grass[grassCount].height=8+rand()%(14+layer*8);
            grass[grassCount].topY=bY-grass[grassCount].height+rand()%6;
            grass[grassCount].width=3+rand()%(8-layer);
            {int gn=30+rand()%60+layer*25;grass[grassCount].color=RGB(5+layer*5,gn,5+rand()%8);}
            grassCount++;}}

    while(!confirmed){
        { HBRUSH bg=CreateSolidBrush(RGB(10,15,8)); RECT cr={0,0,g_winW,g_winH};
        FillRect(g_memDC,&cr,bg); DeleteObject(bg); }
        for(i=0;i<grassCount;i++) gdiSolidRect(g_memDC,grass[i].x,grass[i].topY,
            grass[i].x+grass[i].width,g_winH,grass[i].color);
        gdiLine(g_memDC,0,g_winH-28,g_winW,g_winH-28,2,RGB(40,80,25));
        { RECT tr={0,30,g_winW,80}; gdiTextCentered(g_memDC,&tr,"草原之王之旅",RGB(255,200,50)); }
        { RECT sr={0,80,g_winW,110}; gdiTextCentered(g_memDC,&sr,"Journey of the Prairie King",RGB(180,160,100)); }
        { int mY=150;
        for(i=0;i<3;i++){y=mY+i*60;isSel=(i==selection);
            if(isSel){gdiSolidRect(g_memDC,g_winW/2-180,y-2,g_winW/2+180,y+46,RGB(40,50,25));
                gdiRect(g_memDC,g_winW/2-180,y-2,g_winW/2+180,y+46,2,dc[i]);}
            { RECT nr={g_winW/2-160,y,g_winW/2+160,y+26};
            gdiTextCentered(g_memDC,&nr,dn[i],isSel?dc[i]:RGB(180,180,180));}
            { RECT dr={g_winW/2-160,y+26,g_winW/2+160,y+46};
            gdiTextCentered(g_memDC,&dr,dd[i],isSel?RGB(200,200,200):RGB(130,130,130));}
            if(isSel){RECT ar={g_winW/2-190,y,g_winW/2-170,y+26};
                gdiTextCentered(g_memDC,&ar,">",dc[i]);}
        }}
        { RECT br={0,g_winH-80,g_winW,g_winH-55};
        gdiTextCentered(g_memDC,&br,"上下箭头 选择难度   回车 开始游戏   ESC 退出",RGB(150,150,150)); }
        { RECT cr={0,g_winH-50,g_winW,g_winH-30};
        gdiTextCentered(g_memDC,&cr,"WASD移动 | 方向键射击 | 空格炸弹",RGB(120,120,120)); }
        hdc=GetDC(g_hwnd);BitBlt(hdc,0,0,g_winW,g_winH,g_memDC,0,0,SRCCOPY);ReleaseDC(g_hwnd,hdc);

        { int up=(GetAsyncKeyState(VK_UP)&0x8000)?1:0,down=(GetAsyncKeyState(VK_DOWN)&0x8000)?1:0;
        if(up&&!prev_up)selection=(selection+2)%3;
        if(down&&!prev_down)selection=(selection+1)%3;
        prev_up=up;prev_down=down; }
        while(PeekMessage(&msg,NULL,0,0,PM_REMOVE)){
            if(msg.message==WM_KEYDOWN){
                if(msg.wParam==VK_RETURN||msg.wParam==VK_SPACE){game.difficulty=selection;confirmed=1;}
                if(msg.wParam==VK_ESCAPE) { g_running=0; PostQuitMessage(0); return; }
            }
        }
        Sleep(30);
    }

    { HBRUSH bg=CreateSolidBrush(RGB(10,15,8)); RECT cr2={0,0,g_winW,g_winH};
    FillRect(g_memDC,&cr2,bg); DeleteObject(bg); }
    { const char *dnn=(game.difficulty==DIFF_EASY)?"简单":(game.difficulty==DIFF_HARD)?"困难":"普通";
    char bf[64];sprintf(bf,"难度: %s   准备开始...",dnn);RECT fr={0,g_winH/2-20,g_winW,g_winH/2+20};
    gdiTextCentered(g_memDC,&fr,bf,RGB(255,200,50)); }
    hdc=GetDC(g_hwnd);BitBlt(hdc,0,0,g_winW,g_winH,g_memDC,0,0,SRCCOPY);ReleaseDC(g_hwnd,hdc);
    Sleep(600);
}

void showLevelClear(void) {
    char buf[128]; sprintf(buf,"关卡 %d 完成！ 按回车进入下一关",game.level);
    if(showScreen("★ 关卡通过 ★",buf,1,RGB(100,255,100)))
    {game.level++;initLevel();game.state=STATE_PLAYING;}
    else game.state=STATE_GAME_OVER;
}

void showGameOver(void) {
    char buf[128]; sprintf(buf,"最终关卡: %d    最终得分: %d    击杀: %d",game.level,game.score,game.total_kills);
    if(showScreen("游戏结束",buf,0,RGB(255,80,80))){initGame();initLevel();game.state=STATE_PLAYING;}
    else { g_running = 0; PostQuitMessage(0); }
}

void showWin(void) {
    char buf[128]; sprintf(buf,"得分: %d    击杀: %d    剩余生命: %d",game.score,game.total_kills,game.player.lives);
    if(showScreen("★☆ 恭喜通关 ☆★",buf,0,RGB(255,220,50))){initGame();initLevel();game.state=STATE_PLAYING;}
    else { g_running = 0; PostQuitMessage(0); }
}

/* ======================= 窗口过程 ======================= */
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case WM_CLOSE: case WM_DESTROY: g_running = 0; PostQuitMessage(0); return 0;
    case WM_KEYDOWN: if(wp==VK_ESCAPE) { g_running = 0; PostQuitMessage(0); } break;
    default: return DefWindowProc(hwnd,msg,wp,lp);
    }
    return 0;
}

/* ======================= 主函数 ======================= */
int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    WNDCLASS wc={0}; HDC hdc;
    (void)hi;(void)hp;(void)cmd;(void)show;

    srand((unsigned)time(NULL));
    computeScaling();

    wc.style=CS_HREDRAW|CS_VREDRAW; wc.lpfnWndProc=WndProc; wc.hInstance=GetModuleHandle(NULL);
    wc.hCursor=LoadCursor(NULL,IDC_ARROW); wc.hbrBackground=GetStockObject(BLACK_BRUSH);
    wc.lpszClassName="PrairieKing";
    RegisterClass(&wc);

    { RECT wr={0,0,g_winW,g_winH};
    AdjustWindowRect(&wr,WS_OVERLAPPEDWINDOW,FALSE);
    g_hwnd=CreateWindow("PrairieKing","草原之王之旅 v4.0 - C GDI",
        WS_OVERLAPPEDWINDOW&~(WS_THICKFRAME|WS_MAXIMIZEBOX),(g_screenW-(wr.right-wr.left))/2,
        (g_screenH-(wr.bottom-wr.top))/2,wr.right-wr.left,wr.bottom-wr.top,NULL,NULL,wc.hInstance,NULL); }
    ShowWindow(g_hwnd,show); UpdateWindow(g_hwnd);

    /* Create double buffer */
    hdc=GetDC(g_hwnd); g_memDC=CreateCompatibleDC(hdc);
    g_memBitmap=CreateCompatibleBitmap(hdc,g_winW,g_winH);
    g_oldBitmap=SelectObject(g_memDC,g_memBitmap); ReleaseDC(g_hwnd,hdc);

    initGame();

    /* Game loop */
    { DWORD last=GetTickCount(); MSG msg;
    while(g_running){
        DWORD now=GetTickCount(); if(now-last<FRAME_MS){Sleep(1);continue;} last=now;
        while(PeekMessage(&msg,NULL,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT){g_running=0;break;}
            TranslateMessage(&msg);DispatchMessage(&msg);
        }
        if(!g_running) break;
        switch(game.state){
        case STATE_WELCOME: showMainMenu(); initLevel(); game.state=STATE_PLAYING; break;
        case STATE_PLAYING: updateGame(); renderFrame(); break;
        case STATE_LEVEL_CLEAR: showLevelClear(); break;
        case STATE_GAME_OVER: showGameOver(); break;
        case STATE_WIN: showWin(); break;
        }
    } }

    SelectObject(g_memDC,g_oldBitmap); DeleteObject(g_memBitmap); DeleteDC(g_memDC);
    return 0;
}
