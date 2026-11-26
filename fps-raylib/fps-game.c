/*
 * 靶场突击 · FPS 第一人称射击小游戏 —— C 语言版 (raylib)
 * ---------------------------------------------------------------
 * 由 fps-game.html (JavaScript + Three.js) 逐条移植：
 *   - 40 x 60 靶场房间、5 个障碍箱、第一人称 WASD + 鼠标视角
 *   - 射线命中判定（射线 / 球相交，取最近目标）
 *   - 红靶 / 金靶（22%）、横向反弹 + 上下浮动、超时消失
 *   - 连击倍率 1 + min(combo-1,9)*0.1、命中率、60 秒计时
 *   - 弹药 / 1.2 秒换弹、多武器切换（滚轮 / Q / 数字键 1-9）
 *   - 命中粒子、枪口闪光、后坐力、WebAudio 风格合成枪声
 *   - 开始 / 暂停 / 结算界面与评级
 * 原文件 fps-game.html 未被修改。
 *
 * 编译（Windows + MinGW，需先安装 raylib）：
 *   gcc fps-game.c -o fps-game.exe -I<raylib>/include -L<raylib>/lib \
 *       -lraylib -lopengl32 -lgdi32 -lwinmm -lm
 * 详细见同目录 build.bat。
 */

#include "raylib.h"
#include "raymath.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* ==================== 常量（与原 JS 一致） ==================== */
#define ROOM_W        40.0f
#define ROOM_D        60.0f
#define ROOM_H        8.0f
#define GAME_TIME     60.0f
#define MOVE_SPEED    7.0f
#define EYE_HEIGHT    1.7f
#define CAM_FOV       75.0f
#define MAX_TARGETS   14
#define SPAWN_INTERVAL 0.9f
#define MAX_PARTICLES 400
#define RELOAD_TIME   1.2f
#define MAX_WEAPONS   12

#define CLR_BG      ((Color){12, 17, 25, 255})
#define CLR_FLOOR   ((Color){42, 51, 64, 255})
#define CLR_GRID    ((Color){44, 62, 82, 255})
#define CLR_WALL    ((Color){27, 35, 48, 255})
#define CLR_BOX     ((Color){59, 74, 94, 255})
#define CLR_RED     ((Color){255, 85, 102, 255})
#define CLR_GOLD    ((Color){255, 207, 63, 255})
#define CLR_WHITE   ((Color){245, 250, 255, 255})
#define CLR_ACCENT  ((Color){108, 240, 194, 255})
#define CLR_BLUE    ((Color){78, 161, 255, 255})
#define CLR_DIM     ((Color){159, 179, 200, 255})
#define CLR_WARN    ((Color){255, 93, 93, 255})

/* 所有可能显示的中文字符（供 LoadFontEx 生成字形）——用 UI 文案字面量拼接，确保不漏字 */
#define ALL_UI_ZH \
    "靶场突击" "第一人称射击 · 60 秒极限挑战" \
    "操作说明" "移动" "鼠标" "转动视角" "左键" "开枪射击" \
    "换弹（装填当前弹夹）" "滚轮 / Q" "切换武器" "1-9" "直接选武器" "暂停 / 释放鼠标" \
    "武器库" "选择武器（点击或按数字键 1-9）" \
    "初始枪" "狂徒" "自定义模型" "发" "名额" \
    "开始游戏" "点击开始后鼠标将被锁定" "当前准备就绪" \
    "得分 SCORE" "命中率 ACC" "剩余时间 TIME" "弹药 AMMO" "换弹中…" "武器 WEAPON" \
    "需要换弹!" "连击x" \
    "已暂停" "点击下方按钮回到战斗，或返回主界面" "继续游戏" "返回主界面" \
    "战斗结束" "得分" "命中率" "命中数" "最高连击" \
    "评级：新兵" "评级：合格枪手" "评级：老练战士" "评级：王牌猎手" "评级：神射手" \
    "再来一局" \
    "模型加载失败，将使用内置武器" "提示"

/* ==================== 数据结构 ==================== */
typedef enum { ST_MENU = 0, ST_PLAYING, ST_PAUSED, ST_OVER } GameState;

typedef struct {
    Vector3 pos;
    float radius;
    int gold;
    float vx;
    float baseY;
    float age;
    float life;
    float phase;
    float spin;
} Target;

typedef struct {
    Vector3 pos;
    Vector3 vel;
    float age;
    Color color;
} Particle;

typedef struct {
    char name[48];
    int mag;
    int procedural;      /* 1 = 程序化枪，0 = 外部模型 */
    Model model;
    float scale;
    Vector3 center;
    Color bodyColor;
} Weapon;

typedef struct {
    float x, z, hx, hz;
} Obstacle;

/* ==================== 全局变量 ==================== */
static GameState g_state = ST_MENU;

static Camera3D g_camera;
static float g_yaw = 0.0f, g_pitch = 0.0f;
static float g_elapsed = 0.0f;
static Vector2 g_mouseDelta;
static int   g_skipMouseFrame = 0;   /* 锁定光标瞬间忽略一帧 delta，避免视角跳动 */

static Target   g_targets[MAX_TARGETS];
static int      g_targetCount = 0;
static Particle g_particles[MAX_PARTICLES];
static int      g_particleCount = 0;

static Obstacle g_obstacles[5] = {
    {-8.0f, -12.0f, 1.5f, 1.5f},
    { 9.0f, -18.0f, 2.0f, 1.0f},
    {-12.0f,-28.0f, 1.25f,1.25f},
    { 11.0f,-32.0f, 1.5f, 1.5f},
    { 0.0f, -40.0f, 2.5f, 1.0f},
};

static Weapon g_weapons[MAX_WEAPONS];
static int    g_weaponCount = 0;
static int    g_curWeapon = 0;

static int   g_score = 0, g_hits = 0, g_shots = 0;
static int   g_combo = 0, g_maxCombo = 0;
static int   g_ammo = 12;
static float g_reloadTimer = 0.0f;
static float g_flashTimer = 0.0f;
static float g_kick = 0.0f;
static float g_spawnTimer = 0.0f;
static float g_timeLeft = GAME_TIME;
static int   g_crosshot = 0;

static char  g_toast[64] = {0};
static float g_toastTimer = 0.0f;
static Color g_toastColor = CLR_GOLD;

static Sound g_sndShot, g_sndHit, g_sndEmpty;
static Font  g_font;
static int   g_fontReady = 0;

/* ==================== 自实现向量工具（规避 raylib 4.x/5.x 命名差异） ==================== */
static Vector3 vadd(Vector3 a, Vector3 b) { return (Vector3){a.x+b.x, a.y+b.y, a.z+b.z}; }
static Vector3 vsub(Vector3 a, Vector3 b) { return (Vector3){a.x-b.x, a.y-b.y, a.z-b.z}; }
static Vector3 vscale(Vector3 a, float s) { return (Vector3){a.x*s, a.y*s, a.z*s}; }
static float   vdot(Vector3 a, Vector3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static Vector3 vcross(Vector3 a, Vector3 b)
{
    return (Vector3){a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
static float vlen(Vector3 a) { return sqrtf(vdot(a, a)); }
static Vector3 vnorm(Vector3 a)
{
    float l = vlen(a);
    return l > 1e-6f ? vscale(a, 1.0f / l) : (Vector3){0, 0, 0};
}

/* ==================== 工具函数 ==================== */
static float randF(float lo, float hi) { return lo + (float)rand() / (float)RAND_MAX * (hi - lo); }

static void toast(const char *text, Color c)
{
    snprintf(g_toast, sizeof(g_toast), "%s", text);
    g_toastColor = c;
    g_toastTimer = 0.7f;
}

static void txt(const char *zh, const char *en, float x, float y, float size, Color c)
{
    if (g_fontReady) DrawTextEx(g_font, zh, (Vector2){x, y}, size, 1.0f, c);
    else             DrawText(en, (int)x, (int)y, (int)size, c);
}

static float textWidth(const char *zh, const char *en, float size)
{
    if (g_fontReady) return MeasureTextEx(g_font, zh, size, 1.0f).x;
    return (float)MeasureText(en, (int)size);
}

static void txtCenter(const char *zh, const char *en, float cx, float y, float size, Color c)
{
    txt(zh, en, cx - textWidth(zh, en, size) * 0.5f, y, size, c);
}

/* 射线 / 球相交：返回最近的正 t，未命中返回 -1 */
static float raySphere(Vector3 o, Vector3 d, Vector3 c, float r)
{
    Vector3 oc = vsub(o, c);
    float b = vdot(oc, d);
    float cc = vdot(oc, oc) - r * r;
    float disc = b * b - cc;
    if (disc < 0.0f) return -1.0f;
    float sq = sqrtf(disc);
    float t0 = -b - sq, t1 = -b + sq;
    if (t0 >= 0.0f) return t0;
    if (t1 >= 0.0f) return t1;
    return -1.0f;
}

/* ==================== 音效（内存合成 PCM，仿 WebAudio） ==================== */
static Sound makeBurst(float vol, float lowStart, float lowEnd, float dur)
{
    const int rate = 44100;
    int n = (int)(rate * dur);
    short *data = (short *)malloc((size_t)n * sizeof(short));
    double phase = 0.0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)n;
        float env = powf(1.0f - t, 1.8f);
        float noise = randF(-1.0f, 1.0f) * env * vol;
        float f = lowStart + (lowEnd - lowStart) * t;
        phase += 2.0 * PI * f / rate;
        float low = sinf((float)phase) * env * vol * 0.9f;
        float v = noise * 0.65f + low;
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        data[i] = (short)(v * 32767.0f);
    }
    Wave w = {0};
    w.sampleRate = (unsigned int)rate;
    w.sampleSize = 16;
    w.channels = 1;
    w.frameCount = (unsigned int)n;
    w.data = data;
    Sound s = LoadSoundFromWave(w);
    UnloadWave(w);
    return s;
}

static Sound makeClick(float vol, float dur)
{
    const int rate = 44100;
    int n = (int)(rate * dur);
    short *data = (short *)malloc((size_t)n * sizeof(short));
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)n;
        float env = powf(1.0f - t, 3.0f);
        float v = randF(-1.0f, 1.0f) * env * vol;
        data[i] = (short)(v * 32767.0f);
    }
    Wave w = {0};
    w.sampleRate = (unsigned int)rate;
    w.sampleSize = 16;
    w.channels = 1;
    w.frameCount = (unsigned int)n;
    w.data = data;
    Sound s = LoadSoundFromWave(w);
    UnloadWave(w);
    return s;
}

static void initAudio(void)
{
    g_sndShot  = makeBurst(0.32f, 120.0f, 45.0f, 0.20f);
    g_sndHit   = makeBurst(0.30f, 170.0f, 55.0f, 0.13f);
    g_sndEmpty = makeClick(0.12f, 0.04f);
}

/* ==================== 字体 ==================== */
static void initFont(void)
{
    static const char *candidates[] = {
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/simsun.ttc",
        "/System/Library/Fonts/PingFang.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
        NULL
    };
    for (int i = 0; candidates[i] != NULL; i++) {
        if (!FileExists(candidates[i])) continue;
        int zhCount = 0;
        int *zhCps = LoadCodepoints(ALL_UI_ZH, &zhCount);
        /* raylib 的 LoadFontEx 只加载指定码点：必须同时包含 ASCII 32~126，
           否则数字、英文字母和 "" 等符号会显示不出来 */
        int *cps = (int *)malloc((size_t)(zhCount + 96) * sizeof(int));
        int count = 0;
        for (int c = 32; c < 128; c++) cps[count++] = c;   /* ASCII */
        for (int j = 0; j < zhCount; j++) cps[count++] = zhCps[j];
        g_font = LoadFontEx(candidates[i], 32, cps, count);
        free(cps);
        UnloadCodepoints(zhCps);
        if (g_font.texture.id != 0) {
            SetTextureFilter(g_font.texture, TEXTURE_FILTER_BILINEAR);
            g_fontReady = 1;
            break;
        }
    }
    if (!g_fontReady) g_font = GetFontDefault();
}

/* ==================== 武器 ==================== */
static BoundingBox modelBounds(Model m)
{
    BoundingBox bb = {{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    for (int i = 0; i < m.meshCount; i++) {
        Mesh mesh = m.meshes[i];
        if (!mesh.vertices) continue;
        Vector3 *v = (Vector3 *)mesh.vertices;
        for (int j = 0; j < mesh.vertexCount; j++) {
            bb.min.x = fminf(bb.min.x, v[j].x);
            bb.min.y = fminf(bb.min.y, v[j].y);
            bb.min.z = fminf(bb.min.z, v[j].z);
            bb.max.x = fmaxf(bb.max.x, v[j].x);
            bb.max.y = fmaxf(bb.max.y, v[j].y);
            bb.max.z = fmaxf(bb.max.z, v[j].z);
        }
    }
    if (bb.min.x > bb.max.x) { bb.min = (Vector3){0,0,0}; bb.max = (Vector3){1,1,1}; }
    return bb;
}

static void addWeapon(const char *name, int mag, int procedural, Model model, Color body)
{
    if (g_weaponCount >= MAX_WEAPONS) return;
    Weapon *w = &g_weapons[g_weaponCount];
    snprintf(w->name, sizeof(w->name), "%s", name);
    w->mag = mag;
    w->procedural = procedural;
    w->model = model;
    w->bodyColor = body;
    w->scale = 1.0f;
    w->center = (Vector3){0, 0, 0};
    if (!procedural && model.meshCount > 0) {
        BoundingBox bb = modelBounds(model);
        Vector3 size = vsub(bb.max, bb.min);
        float maxDim = fmaxf(size.x, fmaxf(size.y, size.z));
        if (maxDim <= 0.0f) maxDim = 1.0f;
        w->scale = 0.7f / maxDim;
        w->center = vscale(vadd(bb.min, bb.max), 0.5f);
    }
    g_weaponCount++;
}

static void initWeapons(int argc, char **argv)
{
    g_weaponCount = 0;
    addWeapon("初始枪", 12, 1, (Model){0}, (Color){34, 42, 51, 255});   /* 新兵 · 12 发 */
    addWeapon("狂徒",   25, 1, (Model){0}, (Color){58, 46, 40, 255});   /* 狂徒 · 25 发 */

    /* 可选：命令行传入 raylib 支持的模型 (.obj/.gltf/.glb/.iqm) 作为第三把武器 */
    if (argc > 1) {
        Model m = LoadModel(argv[1]);
        if (m.meshCount > 0) {
            addWeapon("自定义模型", 30, 0, m, WHITE);
        } else {
            UnloadModel(m);
            toast("模型加载失败，将使用内置武器", CLR_WARN);
        }
    }
    g_ammo = g_weapons[0].mag;
}

static void selectWeapon(int i)
{
    if (i < 0 || i >= g_weaponCount) return;
    g_curWeapon = i;
    g_ammo = g_weapons[i].mag;
    g_reloadTimer = 0.0f;
    if (g_state == ST_PLAYING) toast(g_weapons[i].name, CLR_ACCENT);
}

static void switchWeapon(int dir)
{
    if (g_weaponCount < 2) return;
    selectWeapon((g_curWeapon + dir + g_weaponCount) % g_weaponCount);
}

/* ==================== 靶子 / 粒子 ==================== */
static void spawnTarget(void)
{
    if (g_targetCount >= MAX_TARGETS) return;
    Target *t = &g_targets[g_targetCount++];
    t->gold = ((float)rand() / RAND_MAX) < 0.22f;
    t->radius = t->gold ? 0.5f : 0.7f;
    t->pos.x = randF(-(ROOM_W - 8.0f) * 0.5f, (ROOM_W - 8.0f) * 0.5f);
    t->pos.z = randF(-ROOM_D + 6.0f, -8.0f);
    t->baseY = randF(1.2f, 4.2f);
    t->pos.y = t->baseY;
    float spd = t->gold ? randF(1.5f, 3.0f) : randF(0.4f, 1.4f);
    t->vx = ((float)rand() / RAND_MAX < 0.5f ? -1.0f : 1.0f) * spd;
    t->life = t->gold ? 4.5f : 6.0f;
    t->age = 0.0f;
    t->phase = randF(0.0f, 2.0f * PI);
    t->spin = 0.0f;
}

static void spawnHitEffect(Vector3 pos, Color color)
{
    for (int i = 0; i < 10; i++) {
        if (g_particleCount >= MAX_PARTICLES) break;
        Particle *p = &g_particles[g_particleCount++];
        p->pos = pos;
        p->vel = (Vector3){randF(-2.0f, 2.0f), randF(-2.0f, 2.0f), randF(-2.0f, 2.0f)};
        p->age = 0.0f;
        p->color = color;
    }
}

static void registerHit(int idx)
{
    Target *t = &g_targets[idx];
    g_hits++;
    g_combo++;
    if (g_combo > g_maxCombo) g_maxCombo = g_combo;
    int base = t->gold ? 30 : 10;
    float mult = 1.0f + (float)(g_combo - 1 < 9 ? g_combo - 1 : 9) * 0.1f;
    int gained = (int)lroundf((float)base * mult);
    g_score += gained;
    char msg[48];
    if (g_combo > 2) snprintf(msg, sizeof(msg), "+%d  连击x%d", gained, g_combo);
    else             snprintf(msg, sizeof(msg), "+%d", gained);
    toast(msg, t->gold ? CLR_GOLD : CLR_ACCENT);
    PlaySound(g_sndHit);
    spawnHitEffect(t->pos, t->gold ? CLR_GOLD : (Color){255, 102, 119, 255});
    for (int j = idx; j < g_targetCount - 1; j++) g_targets[j] = g_targets[j + 1];
    g_targetCount--;
}

/* 屏幕中心的射线：方向即相机朝向 */
static Vector3 cameraForward(void)
{
    return vnorm(vsub(g_camera.target, g_camera.position));
}

static void shoot(void)
{
    if (g_reloadTimer > 0.0f) return;
    if (g_ammo <= 0) {
        PlaySound(g_sndEmpty);
        toast("需要换弹!", CLR_WARN);
        return;
    }
    g_ammo--;
    g_shots++;
    PlaySound(g_sndShot);
    g_flashTimer = 0.05f;
    g_kick = 0.08f;

    Vector3 o = g_camera.position;
    Vector3 d = cameraForward();
    float bestT = -1.0f;
    int bestIdx = -1;
    for (int i = 0; i < g_targetCount; i++) {
        float t = raySphere(o, d, g_targets[i].pos, g_targets[i].radius);
        if (t >= 0.0f && (bestT < 0.0f || t < bestT)) { bestT = t; bestIdx = i; }
    }
    if (bestIdx >= 0) registerHit(bestIdx);
    else g_combo = 0;
}

static void reload(void)
{
    if (g_reloadTimer > 0.0f || g_ammo == g_weapons[g_curWeapon].mag) return;
    g_reloadTimer = RELOAD_TIME;
}

/* ==================== 游戏流程 ==================== */
static void startGame(void)
{
    g_score = g_hits = g_shots = g_combo = g_maxCombo = 0;
    g_ammo = g_weapons[g_curWeapon].mag;
    g_reloadTimer = g_flashTimer = g_kick = 0.0f;
    g_timeLeft = GAME_TIME;
    g_targetCount = g_particleCount = 0;
    g_spawnTimer = 0.0f;
    g_elapsed = 0.0f;
    g_yaw = 0.0f;
    g_pitch = 0.0f;
    g_camera.position = (Vector3){0.0f, EYE_HEIGHT, 0.0f};
    g_camera.target = (Vector3){0.0f, EYE_HEIGHT, -1.0f};
    g_toastTimer = 0.0f;
    g_state = ST_PLAYING;
    g_skipMouseFrame = 1;
    DisableCursor();
}

static void endGame(void)
{
    g_state = ST_OVER;
    EnableCursor();
}

static void toMenu(void)
{
    g_state = ST_MENU;
    EnableCursor();
}

static int accuracy(void)
{
    return g_shots == 0 ? 100 : (int)lroundf((float)g_hits / (float)g_shots * 100.0f);
}

/* ==================== 更新 ==================== */
static void updateGame(float dt)
{
    g_elapsed += dt;
    g_mouseDelta = GetMouseDelta();
    if (g_skipMouseFrame) {
        g_mouseDelta = (Vector2){0, 0};
        g_skipMouseFrame = 0;
    }
    g_yaw   += g_mouseDelta.x * 0.0025f;
    g_pitch -= g_mouseDelta.y * 0.0025f;
    if (g_pitch >  1.53f) g_pitch =  1.53f;
    if (g_pitch < -1.53f) g_pitch = -1.53f;
    Vector3 fwd = (Vector3){
        cosf(g_pitch) * sinf(g_yaw),
        sinf(g_pitch),
        -cosf(g_pitch) * cosf(g_yaw)
    };
    g_camera.position = (Vector3){g_camera.position.x, EYE_HEIGHT, g_camera.position.z};
    g_camera.target = vadd(g_camera.position, fwd);

    /* 水平移动（与 JS 一致：forward 投影到 XZ 后归一化） */
    Vector3 flat = vnorm((Vector3){fwd.x, 0.0f, fwd.z});
    Vector3 right = vnorm(vcross(flat, (Vector3){0, 1, 0}));
    Vector3 move = {0};
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    move = vadd(move, flat);
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  move = vsub(move, flat);
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) move = vadd(move, right);
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  move = vsub(move, right);
    if (vdot(move, move) > 0.0f) {
        move = vscale(vnorm(move), MOVE_SPEED * dt);
        g_camera.position = vadd(g_camera.position, move);
    }

    /* 房间边界 */
    float halfW = ROOM_W * 0.5f - 1.0f, halfD = ROOM_D * 0.5f - 1.0f;
    if (g_camera.position.x < -halfW) g_camera.position.x = -halfW;
    if (g_camera.position.x >  halfW) g_camera.position.x =  halfW;
    if (g_camera.position.z < -halfD) g_camera.position.z = -halfD;
    if (g_camera.position.z >  halfD) g_camera.position.z =  halfD;

    /* 障碍物 AABB 推出 */
    for (int i = 0; i < 5; i++) {
        Obstacle *o = &g_obstacles[i];
        float dx = g_camera.position.x - o->x;
        float dz = g_camera.position.z - o->z;
        float ox = o->hx + 0.4f, oz = o->hz + 0.4f;
        if (fabsf(dx) < ox && fabsf(dz) < oz) {
            if (fabsf(dx) / ox > fabsf(dz) / oz)
                g_camera.position.x = o->x + (dx >= 0 ? 1.0f : -1.0f) * ox;
            else
                g_camera.position.z = o->z + (dz >= 0 ? 1.0f : -1.0f) * oz;
        }
    }

    /* 换弹 / 闪光 / 后坐力 */
    if (g_reloadTimer > 0.0f) {
        g_reloadTimer -= dt;
        if (g_reloadTimer <= 0.0f) {
            g_reloadTimer = 0.0f;
            g_ammo = g_weapons[g_curWeapon].mag;
        }
    }
    if (g_flashTimer > 0.0f) g_flashTimer -= dt;
    g_kick *= powf(0.85f, dt * 60.0f);

    /* 生成靶子 */
    g_spawnTimer -= dt;
    if (g_spawnTimer <= 0.0f && g_targetCount < MAX_TARGETS) {
        spawnTarget();
        g_spawnTimer = SPAWN_INTERVAL;
    }

    /* 靶子运动 */
    for (int i = g_targetCount - 1; i >= 0; i--) {
        Target *t = &g_targets[i];
        t->age += dt;
        t->pos.x += t->vx * dt;
        if (t->pos.x >  ROOM_W * 0.5f - 2.0f || t->pos.x < -ROOM_W * 0.5f + 2.0f) t->vx *= -1.0f;
        t->pos.y = t->baseY + sinf(g_elapsed * 2.0f + t->phase) * 0.4f;
        t->spin += dt * 1.5f;
        if (t->age > t->life) {
            for (int j = i; j < g_targetCount - 1; j++) g_targets[j] = g_targets[j + 1];
            g_targetCount--;
            if (g_combo > 0) g_combo = 0;
        }
    }

    /* 粒子 */
    for (int i = g_particleCount - 1; i >= 0; i--) {
        Particle *p = &g_particles[i];
        p->age += dt;
        p->pos = vadd(p->pos, vscale(p->vel, dt));
        p->vel.y -= 4.0f * dt;
        if (p->age >= 0.6f) {
            for (int j = i; j < g_particleCount - 1; j++) g_particles[j] = g_particles[j + 1];
            g_particleCount--;
        }
    }

    /* 准星变色 */
    g_crosshot = 0;
    for (int i = 0; i < g_targetCount; i++) {
        if (raySphere(g_camera.position, cameraForward(), g_targets[i].pos, g_targets[i].radius) >= 0.0f) {
            g_crosshot = 1;
            break;
        }
    }

    if (g_toastTimer > 0.0f) g_toastTimer -= dt;

    g_timeLeft -= dt;
    if (g_timeLeft <= 0.0f) { g_timeLeft = 0.0f; endGame(); }
}

/* ==================== 3D 绘制 ==================== */
static void drawFloorGrid(void)
{
    for (int x = -(int)ROOM_W / 2; x <= (int)ROOM_W / 2; x += 2)
        DrawLine3D((Vector3){(float)x, 0.01f, -ROOM_D / 2}, (Vector3){(float)x, 0.01f, ROOM_D / 2}, CLR_GRID);
    for (int z = -(int)ROOM_D / 2; z <= (int)ROOM_D / 2; z += 2)
        DrawLine3D((Vector3){-ROOM_W / 2, 0.01f, (float)z}, (Vector3){ROOM_W / 2, 0.01f, (float)z}, CLR_GRID);
}

static void drawWeaponModel(void)
{
    Vector3 fwd = cameraForward();
    Vector3 flat = vnorm((Vector3){fwd.x, 0.0f, fwd.z});
    Vector3 right = vnorm(vcross(flat, (Vector3){0, 1, 0}));
    Vector3 up = vnorm(vcross(right, fwd));
    float bob = sinf(g_elapsed * 1.5f) * 0.004f - g_kick;

    Vector3 base = vadd(g_camera.position, vscale(fwd, 0.62f));
    base = vadd(base, vscale(right, 0.26f));
    base = vadd(base, vscale(up, -0.24f + bob));

    Weapon *w = &g_weapons[g_curWeapon];
    if (w->procedural) {
        Color body = w->bodyColor;
        Vector3 bPos = vadd(base, vscale(right, 0.0f));
        DrawCube(bPos, 0.13f, 0.14f, 0.48f, body);                 /* 枪身 */
        Vector3 barrel = vadd(bPos, vscale(fwd, 0.30f));
        DrawCylinderEx(barrel, vadd(barrel, vscale(fwd, 0.34f)), 0.032f, 0.032f, 10, body);
        Vector3 grip = vadd(bPos, vscale(up, -0.11f));
        DrawCube(grip, 0.08f, 0.18f, 0.10f, body);
        if (w->mag > 15) { /* 狂徒：加弹匣与瞄具区分外形 */
            Vector3 mag = vadd(bPos, vadd(vscale(up, -0.10f), vscale(fwd, 0.06f)));
            DrawCube(mag, 0.07f, 0.20f, 0.09f, (Color){24, 28, 34, 255});
            Vector3 sight = vadd(bPos, vscale(up, 0.09f));
            DrawCube(sight, 0.03f, 0.04f, 0.10f, (Color){20, 24, 30, 255});
        }
        if (g_flashTimer > 0.0f) {
            Vector3 muzzle = vadd(bPos, vscale(fwd, 0.66f));
            DrawSphere(muzzle, 0.10f, (Color){255, 221, 136, 255});
        }
    } else if (w->model.meshCount > 0) {
        Vector3 p = vsub(base, vscale(w->center, w->scale));
        DrawModel(w->model, p, w->scale, WHITE);
        if (g_flashTimer > 0.0f) {
            Vector3 muzzle = vadd(base, vscale(fwd, 0.5f));
            DrawSphere(muzzle, 0.09f, (Color){255, 221, 136, 255});
        }
    }
}

static void render3D(void)
{
    BeginMode3D(g_camera);
    ClearBackground(CLR_BG);

    DrawPlane((Vector3){0, 0, 0}, (Vector2){ROOM_W, ROOM_D}, CLR_FLOOR);
    drawFloorGrid();

    DrawCube((Vector3){0, ROOM_H / 2, -ROOM_D / 2}, ROOM_W, ROOM_H, 0.2f, CLR_WALL);
    DrawCube((Vector3){0, ROOM_H / 2,  ROOM_D / 2}, ROOM_W, ROOM_H, 0.2f, CLR_WALL);
    DrawCube((Vector3){-ROOM_W / 2, ROOM_H / 2, 0}, 0.2f, ROOM_H, ROOM_D, CLR_WALL);
    DrawCube((Vector3){ ROOM_W / 2, ROOM_H / 2, 0}, 0.2f, ROOM_H, ROOM_D, CLR_WALL);

    for (int i = 0; i < 5; i++) {
        Obstacle *o = &g_obstacles[i];
        float h = (i == 0 ? 2.5f : i == 1 ? 1.8f : i == 2 ? 3.0f : i == 3 ? 2.2f : 2.6f);
        DrawCube((Vector3){o->x, h / 2, o->z}, o->hx * 2.0f, h, o->hz * 2.0f, CLR_BOX);
        DrawCubeWires((Vector3){o->x, h / 2, o->z}, o->hx * 2.0f, h, o->hz * 2.0f, (Color){90, 110, 132, 255});
    }

    for (int i = 0; i < g_targetCount; i++) {
        Target *t = &g_targets[i];
        Color c = t->gold ? CLR_GOLD : CLR_RED;
        DrawSphere(t->pos, t->radius, c);
        /* 白色光环：绕相机朝向旋转的环 */
        Vector3 fwd = cameraForward();
        Vector3 right = vnorm(vcross(fwd, (Vector3){0, 1, 0}));
        Vector3 up = vnorm(vcross(right, fwd));
        const int seg = 24;
        for (int s = 0; s < seg; s++) {
            float a0 = 2.0f * PI * (float)s / seg + t->spin;
            float a1 = 2.0f * PI * (float)(s + 1) / seg + t->spin;
            Vector3 p0 = vadd(t->pos, vadd(vscale(right, cosf(a0) * (t->radius + 0.12f)), vscale(up, sinf(a0) * (t->radius + 0.12f))));
            Vector3 p1 = vadd(t->pos, vadd(vscale(right, cosf(a1) * (t->radius + 0.12f)), vscale(up, sinf(a1) * (t->radius + 0.12f))));
            DrawLine3D(p0, p1, CLR_WHITE);
        }
    }

    for (int i = 0; i < g_particleCount; i++) {
        Particle *p = &g_particles[i];
        Color c = p->color;
        c.a = (unsigned char)(255 * (1.0f - p->age / 0.6f));
        DrawSphere(p->pos, 0.09f, c);
    }

    drawWeaponModel();
    EndMode3D();
}

/* ==================== UI 绘制 ==================== */
static int button(Rectangle r, const char *zh, const char *en, int size)
{
    Vector2 mp = GetMousePosition();
    int hover = CheckCollisionPointRec(mp, r);
    DrawRectangleRounded(r, 0.45f, 8, hover ? CLR_ACCENT : (Color){38, 54, 70, 240});
    DrawRectangleLinesEx(r, 2.0f, hover ? CLR_WHITE : CLR_BLUE);
    txtCenter(zh, en, r.x + r.width / 2, r.y + (r.height - (float)size) / 2 - 2, (float)size,
              hover ? CLR_BG : CLR_WHITE);
    return hover && IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
}

static void drawHUD(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();

    DrawRectangle(14, 14, 190, 92, (Color){12, 18, 28, 170});
    txt("得分 SCORE", "SCORE", 26, 24, 13, CLR_DIM);
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d", g_score);
        txt(buf, buf, 26, 44, 28, CLR_WHITE);
        txt("命中率 ACC", "ACC", 26, 80, 13, CLR_DIM);
        snprintf(buf, sizeof(buf), "%d%%", accuracy());
        txt(buf, buf, 110, 78, 20, CLR_ACCENT);
    }

    DrawRectangle(sw - 150, 14, 136, 70, (Color){12, 18, 28, 170});
    txt("剩余时间 TIME", "TIME LEFT", sw - 138, 24, 13, CLR_DIM);
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", (int)ceilf(g_timeLeft));
        txt(buf, buf, sw - 138, 44, 28, g_timeLeft <= 10.0f ? CLR_WARN : CLR_ACCENT);
    }

    int mag = g_weapons[g_curWeapon].mag;
    float ammoW = fmaxf(250.0f, mag * 11.0f + 24.0f);
    DrawRectangle(14, sh - 112, (int)ammoW, 98, (Color){12, 18, 28, 170});
    txt("弹药 AMMO", "AMMO", 26, sh - 102, 13, CLR_DIM);
    for (int i = 0; i < mag; i++) {
        Color c = (i < g_ammo) ? CLR_ACCENT : (Color){60, 70, 80, 255};
        DrawRectangle(26 + i * 11, sh - 76, 8, 18, c);
    }
    if (g_reloadTimer > 0.0f) txt("换弹中…", "RELOADING...", 26, sh - 48, 15, CLR_GOLD);

    DrawRectangle(sw - 290, sh - 72, 276, 58, (Color){12, 18, 28, 170});
    txt("武器 WEAPON", "WEAPON", sw - 278, sh - 64, 13, CLR_DIM);
    {
        char buf[80];
        snprintf(buf, sizeof(buf), "%d/%d %s · %d发", g_curWeapon + 1, g_weaponCount,
                 g_weapons[g_curWeapon].name, g_weapons[g_curWeapon].mag);
        txt(buf, buf, sw - 278, sh - 42, 18, CLR_ACCENT);
    }

    /* 准星 */
    Color ch = g_crosshot ? CLR_WARN : CLR_ACCENT;
    int cx = sw / 2, cy = sh / 2;
    DrawLine(cx - 13, cy, cx - 5, cy, ch);
    DrawLine(cx + 5, cy, cx + 13, cy, ch);
    DrawLine(cx, cy - 13, cx, cy - 5, ch);
    DrawLine(cx, cy + 5, cx, cy + 13, ch);

    if (g_toastTimer > 0.0f) {
        txtCenter(g_toast, g_toast, (float)cx, (float)cy - 90, 28, g_toastColor);
    }
}

static void drawMenu(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    ClearBackground(CLR_BG);
    DrawRectangleGradientV(0, 0, sw, sh, (Color){20, 32, 48, 255}, (Color){6, 10, 16, 255});

    txtCenter("靶场突击", "TARGET ASSAULT", sw / 2.0f, 46, 50, CLR_ACCENT);
    txtCenter("第一人称射击 · 60 秒极限挑战", "FIRST-PERSON SHOOTING - 60 SECOND CHALLENGE",
              sw / 2.0f, 112, 16, CLR_DIM);

    /* 操作说明 */
    DrawRectangleRounded((Rectangle){60, 160, 500, 300}, 0.04f, 8, (Color){255, 255, 255, 12});
    txt("操作说明", "CONTROLS", 84, 176, 18, CLR_ACCENT);
    const char *keysZh[] = {"WASD", "鼠标", "左键", "R", "滚轮 / Q", "1-9", "ESC"};
    const char *keysEn[] = {"WASD", "MOUSE", "L-CLICK", "R", "WHEEL / Q", "1-9", "ESC"};
    const char *descZh[] = {"移动", "转动视角", "开枪射击", "换弹（装填当前弹夹）", "切换武器", "直接选武器", "暂停 / 释放鼠标"};
    const char *descEn[] = {"Move", "Look around", "Shoot", "Reload magazine", "Switch weapon", "Select weapon", "Pause / release mouse"};
    for (int i = 0; i < 7; i++) {
        DrawRectangle(84, 212 + i * 32, 80, 26, (Color){28, 39, 53, 255});
        txt(keysZh[i], keysEn[i], 92, 215 + i * 32, 15, CLR_ACCENT);
        txt(descZh[i], descEn[i], 180, 215 + i * 32, 15, (Color){205, 217, 230, 255});
    }

    /* 武器库 */
    DrawRectangleRounded((Rectangle){600, 160, 620, 300}, 0.04f, 8, (Color){255, 255, 255, 12});
    txt("武器库", "ARSENAL", 624, 176, 18, CLR_ACCENT);
    txt("选择武器（点击或按数字键 1-9）", "SELECT WEAPON (CLICK OR NUMBER KEYS 1-9)",
        624, 206, 13, CLR_DIM);
    for (int i = 0; i < g_weaponCount; i++) {
        Rectangle r = {(float)(624 + (i % 3) * 192), (float)(238 + (i / 3) * 52), 178, 42};
        int active = (i == g_curWeapon);
        DrawRectangleRounded(r, 0.2f, 6, active ? (Color){108, 240, 194, 45} : (Color){255, 255, 255, 14});
        DrawRectangleLinesEx(r, 2.0f, active ? CLR_ACCENT : (Color){255, 255, 255, 40});
        char label[64];
        snprintf(label, sizeof(label), "%d  %s · %d发", i + 1, g_weapons[i].name, g_weapons[i].mag);
        txt(label, label, r.x + 12, r.y + 12, 14, active ? CLR_ACCENT : (Color){200, 214, 229, 255});
        if (CheckCollisionPointRec(GetMousePosition(), r) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
            selectWeapon(i);
    }

    if (button((Rectangle){(float)(sw / 2 - 110), 500, 220, 60}, "开始游戏", "START GAME", 22))
        startGame();

    txtCenter("当前准备就绪", "READY - PRESS START", sw / 2.0f, 578, 14, CLR_DIM);

    /* 暂停 / 结算时的返回按钮复用同一绘制函数，此处仅清空提示位 */
}

static void drawPauseOverlay(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){6, 10, 16, 220});
    txtCenter("已暂停", "PAUSED", sw / 2.0f, sh / 2.0f - 110, 46, CLR_ACCENT);
    txtCenter("点击下方按钮回到战斗，或返回主界面", "RESUME TO FIGHT, OR GO BACK TO MENU",
              sw / 2.0f, sh / 2.0f - 48, 15, CLR_DIM);
    if (button((Rectangle){(float)(sw / 2 - 110), sh / 2.0f - 6, 220, 54}, "继续游戏", "RESUME", 20)) {
        g_state = ST_PLAYING;
        g_skipMouseFrame = 1;
        DisableCursor();
    }
    if (button((Rectangle){(float)(sw / 2 - 110), sh / 2.0f + 62, 220, 54}, "返回主界面", "MAIN MENU", 20))
        toMenu();
}

static void drawResultOverlay(void)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, (Color){6, 10, 16, 230});
    txtCenter("战斗结束", "TIME UP", sw / 2.0f, 70, 46, CLR_ACCENT);

    const char *zhLabel[] = {"得分", "命中率", "命中数", "最高连击"};
    const char *enLabel[] = {"SCORE", "ACCURACY", "HITS", "MAX COMBO"};
    char vals[4][24];
    snprintf(vals[0], sizeof(vals[0]), "%d", g_score);
    snprintf(vals[1], sizeof(vals[1]), "%d%%", accuracy());
    snprintf(vals[2], sizeof(vals[2]), "%d", g_hits);
    snprintf(vals[3], sizeof(vals[3]), "%d", g_maxCombo);
    for (int i = 0; i < 4; i++) {
        float x = (float)(sw / 2 - 240 + (i % 2) * 260);
        float y = 170.0f + (i / 2) * 104.0f;
        txt(zhLabel[i], enLabel[i], x, y, 14, CLR_DIM);
        txt(vals[i], vals[i], x, y + 22, 36, CLR_ACCENT);
    }

    const char *rankZh, *rankEn;
    if      (g_score >= 600) { rankZh = "评级：神射手"; rankEn = "RANK: MARKSMAN"; }
    else if (g_score >= 400) { rankZh = "评级：王牌猎手"; rankEn = "RANK: ACE HUNTER"; }
    else if (g_score >= 250) { rankZh = "评级：老练战士"; rankEn = "RANK: VETERAN"; }
    else if (g_score >= 120) { rankZh = "评级：合格枪手"; rankEn = "RANK: QUALIFIED"; }
    else                     { rankZh = "评级：新兵"; rankEn = "RANK: ROOKIE"; }
    txtCenter(rankZh, rankEn, sw / 2.0f, 400, 26, CLR_GOLD);

    if (button((Rectangle){(float)(sw / 2 - 230), 470, 210, 56}, "再来一局", "PLAY AGAIN", 19))
        startGame();
    if (button((Rectangle){(float)(sw / 2 + 20), 470, 210, 56}, "返回主界面", "MAIN MENU", 19))
        toMenu();
}

/* ==================== 输入（全局） ==================== */
static void handleGlobalInput(void)
{
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (g_state == ST_PLAYING) {
            g_state = ST_PAUSED;
            EnableCursor();
        } else if (g_state == ST_PAUSED || g_state == ST_OVER) {
            toMenu();
        }
    }
    if (g_state != ST_PLAYING) return;

    if (IsKeyPressed(KEY_R)) reload();
    if (IsKeyPressed(KEY_Q)) switchWeapon(1);
    int wheel = GetMouseWheelMove();
    if (wheel != 0) switchWeapon(wheel > 0 ? 1 : -1);
    for (int i = 0; i < 9 && i < g_weaponCount; i++) {
        int key = KEY_ONE + i;
        if (IsKeyPressed(key)) selectWeapon(i);
    }
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) shoot();
}

/* ==================== 主程序 ==================== */
int main(int argc, char **argv)
{
    srand((unsigned int)time(NULL));
    InitWindow(1280, 720, "靶场突击 - C / raylib");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);   /* ESC 由我们自己处理 */

    g_camera.position = (Vector3){0.0f, EYE_HEIGHT, 0.0f};
    g_camera.target = (Vector3){0.0f, EYE_HEIGHT, -1.0f};
    g_camera.up = (Vector3){0.0f, 1.0f, 0.0f};
    g_camera.fov = CAM_FOV;
    g_camera.projection = CAMERA_PERSPECTIVE;

    initAudio();
    initFont();
    initWeapons(argc, argv);

    while (!WindowShouldClose()) {
        float dt = fminf(GetFrameTime(), 0.05f);
        handleGlobalInput();

        if (g_state == ST_PLAYING) updateGame(dt);

        BeginDrawing();
        if (g_state == ST_PLAYING || g_state == ST_PAUSED) {
            render3D();
            drawHUD();
            if (g_state == ST_PAUSED) drawPauseOverlay();
        } else {
            drawMenu();
            if (g_state == ST_OVER) drawResultOverlay();
        }
        EndDrawing();
    }

    for (int i = 0; i < g_weaponCount; i++) {
        if (!g_weapons[i].procedural && g_weapons[i].model.meshCount > 0)
            UnloadModel(g_weapons[i].model);
    }
    UnloadSound(g_sndShot);
    UnloadSound(g_sndHit);
    UnloadSound(g_sndEmpty);
    if (g_fontReady) UnloadFont(g_font);
    CloseWindow();
    return 0;
}
