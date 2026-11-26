// 图形版 FPS —— 纯 C++ + Windows GDI，无第三方库依赖。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kRenderW = 480;
constexpr int kRenderH = 320;
constexpr int kWindowW = 960;
constexpr int kWindowH = 640;
constexpr int kTexSize = 64;
constexpr int kMaxAmmo = 12;
constexpr int kEnemyHp = 3;

struct RGB { uint8_t r, g, b; };
struct Enemy { double x, y; int hp; double flash; };
struct RayHit { double dist; int side; int mapX, mapY; };

const std::vector<std::string> kMap = {
    "########################",
    "#......................#",
    "#..%%%%..........%%%%..#",
    "#..%MM%..........%DD%..#",
    "#......................#",
    "#.......%%%%%%%%.......#",
    "#.......%......%.......#",
    "#.......%..MM..%.......#",
    "#.......%%%%%%%%.......#",
    "#......................#",
    "#..%%%%..........%%%%..#",
    "#..%DD%..........%MM%..#",
    "#......................#",
    "#.......%%%%%%%%.......#",
    "#.......%......%.......#",
    "#.......%..DD..%.......#",
    "#.......%%%%%%%%.......#",
    "#......................#",
    "#..%%%%..........%%%%..#",
    "#..%MM%..........%DD%..#",
    "#......................#",
    "########################"
};

std::vector<uint32_t> gFrame(kRenderW * kRenderH);
std::vector<double> gZBuffer(kRenderW);
std::vector<RGB> gBrick(kTexSize * kTexSize);
std::vector<RGB> gStone(kTexSize * kTexSize);
std::vector<RGB> gMetal(kTexSize * kTexSize);
std::vector<RGB> gDoor(kTexSize * kTexSize);
std::vector<RGB> gFloor(kTexSize * kTexSize);
std::vector<RGB> gCeiling(kTexSize * kTexSize);
std::vector<uint32_t> gSprite(32 * 32);  // 0 = 透明，否则 0x00BBGGRR

double gPx = 3.5, gPy = 1.5, gYaw = 0.0;
int gHp = 100, gAmmo = kMaxAmmo, gKills = 0;
double gElapsed = 0.0, gShootCd = 0.0, gReloadTimer = 0.0;
double gRecoil = 0.0, gHurtFlash = 0.0, gEnemyAttackCd = 0.0;
bool gWon = false, gLost = false, gPaused = false, gRunning = true;
std::vector<Enemy> gEnemies;
std::string gMessage;
double gMessageTimer = 0.0;

uint8_t clampByte(int v) {
    return static_cast<uint8_t>(std::max(0, std::min(255, v)));
}

uint32_t pack(uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(g) << 8) | r;
}

uint32_t shaded(const RGB& c, double factor) {
    return pack(clampByte(static_cast<int>(c.r * factor)),
                clampByte(static_cast<int>(c.g * factor)),
                clampByte(static_cast<int>(c.b * factor)));
}

void initTextures() {
    for (int y = 0; y < kTexSize; ++y) {
        for (int x = 0; x < kTexSize; ++x) {
            const int i = y * kTexSize + x;
            // 砖墙：错缝砖块 + 灰浆。
            const int row = y / 16;
            const int bx = (x + (row % 2) * 16) % 32;
            if (y % 16 < 3 || bx < 2) {
                gBrick[i] = {120, 120, 125};
            } else {
                const int n = (x * 3 + y * 5) % 17;
                gBrick[i] = {static_cast<uint8_t>(150 + n),
                             static_cast<uint8_t>(75 + n / 2),
                             static_cast<uint8_t>(55 + n / 3)};
            }

            // 石墙：确定性颗粒噪声 + 裂缝。
            const int n = (x * 7 + y * 13 + (x * y) % 7) % 29;
            if ((x + y * 3) % 61 < 2) {
                gStone[i] = {70, 75, 82};
            } else {
                gStone[i] = {static_cast<uint8_t>(105 + n),
                             static_cast<uint8_t>(110 + n),
                             static_cast<uint8_t>(118 + n)};
            }

            // 金属板：铆钉与斜向反光。
            if (x % 16 < 2 || y % 16 < 2) {
                gMetal[i] = {60, 75, 90};
            } else if ((x + y) % 32 < 6) {
                gMetal[i] = {150, 175, 195};
            } else {
                gMetal[i] = {95, 115, 135};
            }

            // 木门：竖木板 + 金属把手。
            if (x % 12 < 2) {
                gDoor[i] = {70, 40, 22};
            } else if (y > 28 && y < 38 && x > 46 && x < 56) {
                gDoor[i] = {220, 190, 70};
            } else {
                gDoor[i] = {static_cast<uint8_t>(130 + (x % 5) * 4), 85, 48};
            }

            // 地板：棋盘石砖 + 缝隙。
            const bool light = ((x / 16) + (y / 16)) % 2 == 0;
            if (x % 16 < 2 || y % 16 < 2) {
                gFloor[i] = {38, 42, 48};
            } else {
                gFloor[i] = light ? RGB{88, 92, 98} : RGB{62, 66, 72};
            }

            // 天花板：暗蓝灰噪声。
            const int m = (x * 5 + y * 11) % 13;
            gCeiling[i] = {static_cast<uint8_t>(30 + m),
                           static_cast<uint8_t>(36 + m),
                           static_cast<uint8_t>(48 + m)};
        }
    }

    // 32x32 敌人精灵：绿色怪物，透明背景。
    std::fill(gSprite.begin(), gSprite.end(), 0);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            bool draw = false;
            uint32_t color = 0;
            const double headDist = std::hypot(x - 16.0, y - 9.0);
            if (headDist < 7.0) {
                draw = true;
                color = pack(60, 200, 90);
            }
            if (y >= 15 && y <= 25 && x >= 8 && x <= 23) {
                draw = true;
                color = pack(40, 160 + (y - 15) * 3, 70);
            }
            if (y > 25 && ((x >= 10 && x <= 13) || (x >= 18 && x <= 21))) {
                draw = true;
                color = pack(35, 130, 60);
            }
            if ((y == 8 || y == 9) && (x == 13 || x == 19)) {
                draw = true;
                color = pack(255, 60, 50);
            }
            if (draw) gSprite[y * 32 + x] = color;
        }
    }
}

void resetGame() {
    gPx = 3.5;
    gPy = 1.5;
    gYaw = 0.0;
    gHp = 100;
    gAmmo = kMaxAmmo;
    gKills = 0;
    gElapsed = 0.0;
    gShootCd = gReloadTimer = gRecoil = gHurtFlash = gEnemyAttackCd = 0.0;
    gWon = gLost = gPaused = false;
    gEnemies.clear();
    gEnemies.push_back({12.5, 1.5, kEnemyHp, 0.0});
    gEnemies.push_back({3.5, 9.5, kEnemyHp, 0.0});
    gEnemies.push_back({20.5, 12.5, kEnemyHp, 0.0});
    gEnemies.push_back({12.5, 17.5, kEnemyHp, 0.0});
    gEnemies.push_back({10.5, 20.5, kEnemyHp, 0.0});
    gMessage = "ELIMINATE ALL 5 ENEMIES";
    gMessageTimer = 2.5;
}

bool isWall(double x, double y) {
    const int mx = static_cast<int>(x);
    const int my = static_cast<int>(y);
    if (my < 0 || my >= static_cast<int>(kMap.size())) return true;
    if (mx < 0 || mx >= static_cast<int>(kMap[my].size())) return true;
    return kMap[my][mx] != '.';
}

bool canStand(double x, double y) {
    constexpr double r = 0.22;
    return !isWall(x - r, y - r) && !isWall(x + r, y - r) &&
           !isWall(x - r, y + r) && !isWall(x + r, y + r);
}

RayHit castRay(double ox, double oy, double dx, double dy) {
    int mx = static_cast<int>(ox);
    int my = static_cast<int>(oy);
    const double ddx = (dx == 0.0) ? 1e30 : std::fabs(1.0 / dx);
    const double ddy = (dy == 0.0) ? 1e30 : std::fabs(1.0 / dy);
    int stepX = 1, stepY = 1;
    double sideX, sideY;
    if (dx < 0) { stepX = -1; sideX = (ox - mx) * ddx; }
    else { sideX = (mx + 1.0 - ox) * ddx; }
    if (dy < 0) { stepY = -1; sideY = (oy - my) * ddy; }
    else { sideY = (my + 1.0 - oy) * ddy; }

    int side = 0;
    for (int i = 0; i < 128; ++i) {
        if (sideX < sideY) { sideX += ddx; mx += stepX; side = 0; }
        else { sideY += ddy; my += stepY; side = 1; }
        if (my < 0 || my >= static_cast<int>(kMap.size()) ||
            mx < 0 || mx >= static_cast<int>(kMap[my].size())) {
            return {1e6, side, mx, my};
        }
        if (kMap[my][mx] != '.') break;
    }
    const double dist = (side == 0) ? sideX - ddx : sideY - ddy;
    return {std::max(0.0, dist), side, mx, my};
}

bool hasLineOfSight(const Enemy& e, double dist) {
    const double dx = e.x - gPx;
    const double dy = e.y - gPy;
    return castRay(gPx, gPy, dx / dist, dy / dist).dist >= dist - 0.15;
}

void setPixel(int x, int y, uint32_t color) {
    if (x < 0 || x >= kRenderW || y < 0 || y >= kRenderH) return;
    gFrame[y * kRenderW + x] = color;
}

void fillRect(int x0, int y0, int x1, int y1, uint32_t color) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) setPixel(x, y, color);
    }
}

const std::vector<RGB>& wallTexture(char type) {
    if (type == '%') return gStone;
    if (type == 'M') return gMetal;
    if (type == 'D') return gDoor;
    return gBrick;
}

void drawFloorCeiling(double dirX, double dirY, double planeX, double planeY) {
    const double rayX0 = dirX - planeX, rayY0 = dirY - planeY;
    const double rayX1 = dirX + planeX, rayY1 = dirY + planeY;
    const int horizon = kRenderH / 2;

    for (int y = 0; y < kRenderH; ++y) {
        if (y == horizon) continue;
        const bool floor = y > horizon;
        const int p = floor ? y - horizon : horizon - y;
        const double rowDist = (0.5 * kRenderH) / p;
        const double stepX = rowDist * (rayX1 - rayX0) / kRenderW;
        const double stepY = rowDist * (rayY1 - rayY0) / kRenderW;
        double wx = gPx + rowDist * rayX0;
        double wy = gPy + rowDist * rayY0;
        const double fog = std::max(0.25, 1.0 - rowDist * 0.09);

        for (int x = 0; x < kRenderW; ++x) {
            const int tx = static_cast<int>((wx - std::floor(wx)) * kTexSize);
            const int ty = static_cast<int>((wy - std::floor(wy)) * kTexSize);
            const RGB& c = floor ? gFloor[ty * kTexSize + tx] : gCeiling[ty * kTexSize + tx];
            setPixel(x, y, shaded(c, fog));
            wx += stepX;
            wy += stepY;
        }
    }
}

void drawWalls(double dirX, double dirY, double planeX, double planeY) {
    for (int x = 0; x < kRenderW; ++x) {
        const double cameraX = 2.0 * x / kRenderW - 1.0;
        const double rayX = dirX + planeX * cameraX;
        const double rayY = dirY + planeY * cameraX;
        const RayHit hit = castRay(gPx, gPy, rayX, rayY);
        gZBuffer[x] = hit.dist;

        const int lineHeight = static_cast<int>(kRenderH / std::max(hit.dist, 0.15));
        const int start = kRenderH / 2 - lineHeight / 2;
        double wallX = (hit.side == 0) ? (gPy + hit.dist * rayY) : (gPx + hit.dist * rayX);
        wallX -= std::floor(wallX);
        const int texX = std::max(0, std::min(kTexSize - 1,
                         static_cast<int>(wallX * kTexSize)));

        char type = '#';
        if (hit.mapY >= 0 && hit.mapY < static_cast<int>(kMap.size()) &&
            hit.mapX >= 0 && hit.mapX < static_cast<int>(kMap[hit.mapY].size())) {
            type = kMap[hit.mapY][hit.mapX];
        }
        const std::vector<RGB>& tex = wallTexture(type);
        const double fog = std::max(0.28, 1.0 - hit.dist * 0.075);
        const double sideFactor = (hit.side == 1) ? 0.72 : 1.0;

        const int yBegin = std::max(0, start);
        const int yEnd = std::min(kRenderH - 1, start + lineHeight);
        for (int y = yBegin; y <= yEnd; ++y) {
            const int texY = std::max(0, std::min(kTexSize - 1,
                static_cast<int>((y - start) * kTexSize / std::max(lineHeight, 1))));
            setPixel(x, y, shaded(tex[texY * kTexSize + texX], fog * sideFactor));
        }
    }
}

void drawSprites(double dirX, double dirY, double planeX, double planeY) {
    const double invDet = 1.0 / (planeX * dirY - dirX * planeY);
    for (const Enemy& e : gEnemies) {
        if (e.hp <= 0) continue;
        const double sx = e.x - gPx;
        const double sy = e.y - gPy;
        const double transformX = invDet * (dirY * sx - dirX * sy);
        const double transformY = invDet * (-planeY * sx + planeX * sy);
        if (transformY <= 0.3) continue;

        const int screenX = static_cast<int>((kRenderW / 2) * (1 + transformX / transformY));
        const int spriteH = static_cast<int>(kRenderH / transformY * 0.95);
        const int spriteW = spriteH;
        const int startY = kRenderH / 2 - spriteH / 2;
        const int startX = screenX - spriteW / 2;
        const double tint = (e.flash > 0.0) ? 1.0 : 0.85;

        for (int sy2 = 0; sy2 < spriteH; ++sy2) {
            const int y = startY + sy2;
            if (y < 0 || y >= kRenderH) continue;
            const int texY = sy2 * 32 / spriteH;
            for (int sx2 = 0; sx2 < spriteW; ++sx2) {
                const int x = startX + sx2;
                if (x < 0 || x >= kRenderW) continue;
                if (transformY >= gZBuffer[x]) continue;
                const int texX = sx2 * 32 / spriteW;
                const uint32_t src = gSprite[texY * 32 + texX];
                if (src == 0) continue;
                const uint8_t r = src & 0xff;
                const uint8_t g = (src >> 8) & 0xff;
                const uint8_t b = (src >> 16) & 0xff;
                setPixel(x, y, pack(static_cast<uint8_t>(r * tint),
                                    static_cast<uint8_t>(g * tint),
                                    static_cast<uint8_t>(b * tint)));
            }
        }

        // 敌人血条。
        if (spriteH > 12 && startY > 6) {
            const int bw = std::min(30, spriteH / 2);
            fillRect(screenX - bw / 2, startY - 5, screenX + bw / 2, startY - 2,
                     pack(40, 40, 40));
            fillRect(screenX - bw / 2, startY - 5,
                     screenX - bw / 2 + bw * e.hp / kEnemyHp, startY - 2,
                     pack(220, 50, 50));
        }
    }
}

void drawWeapon() {
    const int cx = kRenderW / 2;
    const int y = kRenderH - 74 + (gRecoil > 0.0 ? 6 : 0);
    const uint32_t dark = pack(45, 50, 58);
    const uint32_t mid = pack(95, 105, 120);
    const uint32_t light = pack(160, 175, 190);

    fillRect(cx - 12, y, cx + 12, y + 8, dark);      // 枪管
    fillRect(cx - 8, y + 1, cx + 8, y + 3, mid);
    fillRect(cx - 30, y + 8, cx + 30, y + 26, mid);  // 机匣
    fillRect(cx - 26, y + 10, cx + 26, y + 13, light);
    fillRect(cx - 18, y + 26, cx + 18, y + 52, dark); // 握把
    fillRect(cx - 34, y + 18, cx - 26, y + 34, dark);
    fillRect(cx + 26, y + 18, cx + 34, y + 34, dark);

    if (gRecoil > 0.0) {
        fillRect(cx - 10, y - 16, cx + 10, y - 2, pack(255, 200, 60));
        fillRect(cx - 5, y - 26, cx + 5, y - 12, pack(255, 120, 40));
    }
}

void drawMinimap() {
    const int cell = 5;
    const int ox = kRenderW - 24 * cell - 8;
    const int oy = 8;
    fillRect(ox - 3, oy - 3, ox + 24 * cell + 2, oy + 22 * cell + 2, pack(20, 22, 28));

    for (int my = 0; my < 22; ++my) {
        for (int mx = 0; mx < 24; ++mx) {
            const char t = kMap[my][mx];
            if (t == '.') continue;
            uint32_t color = pack(90, 95, 110);
            if (t == '%') color = pack(130, 135, 140);
            if (t == 'M') color = pack(80, 160, 200);
            if (t == 'D') color = pack(190, 140, 70);
            fillRect(ox + mx * cell, oy + my * cell,
                     ox + mx * cell + cell - 1, oy + my * cell + cell - 1, color);
        }
    }
    for (const Enemy& e : gEnemies) {
        if (e.hp <= 0) continue;
        const int mx = static_cast<int>(e.x) * cell;
        const int my = static_cast<int>(e.y) * cell;
        fillRect(ox + mx - 1, oy + my - 1, ox + mx + 5, oy + my + 5, pack(60, 230, 90));
    }
    const int px = static_cast<int>(gPx) * cell;
    const int py = static_cast<int>(gPy) * cell;
    fillRect(ox + px - 2, oy + py - 2, ox + px + 6, oy + py + 6, pack(255, 90, 70));
}

void render(double dirX, double dirY, double planeX, double planeY) {
    drawFloorCeiling(dirX, dirY, planeX, planeY);
    drawWalls(dirX, dirY, planeX, planeY);
    drawSprites(dirX, dirY, planeX, planeY);
    drawWeapon();
    drawMinimap();

    // 准星。
    const int cx = kRenderW / 2;
    const int cy = kRenderH / 2;
    fillRect(cx - 6, cy, cx - 2, cy, pack(255, 255, 255));
    fillRect(cx + 2, cy, cx + 6, cy, pack(255, 255, 255));
    fillRect(cx, cy - 6, cx, cy - 2, pack(255, 255, 255));
    fillRect(cx, cy + 2, cx, cy + 6, pack(255, 255, 255));

    if (gHurtFlash > 0.0) {
        const uint32_t red = pack(200, 30, 30);
        fillRect(0, 0, kRenderW - 1, 3, red);
        fillRect(0, kRenderH - 4, kRenderW - 1, kRenderH - 1, red);
        fillRect(0, 0, 3, kRenderH - 1, red);
        fillRect(kRenderW - 4, 0, kRenderW - 1, kRenderH - 1, red);
    }
}

void shoot() {
    if (gAmmo <= 0) {
        gMessage = "OUT OF AMMO - PRESS R";
        gMessageTimer = 0.8;
        return;
    }
    --gAmmo;
    gRecoil = 0.12;
    const double dirX = std::cos(gYaw);
    const double dirY = std::sin(gYaw);
    Enemy* target = nullptr;
    double best = 1e9;
    for (Enemy& e : gEnemies) {
        if (e.hp <= 0) continue;
        const double dx = e.x - gPx;
        const double dy = e.y - gPy;
        const double dist = std::hypot(dx, dy);
        if (dist > 12 || dist < 0.001) continue;
        if ((dirX * dx + dirY * dy) / dist < 0.985) continue;
        if (!hasLineOfSight(e, dist)) continue;
        if (dist < best) { best = dist; target = &e; }
    }
    if (target == nullptr) {
        gMessage = "MISS";
        gMessageTimer = 0.4;
        return;
    }
    --target->hp;
    target->flash = 0.18;
    if (target->hp <= 0) {
        ++gKills;
        gMessage = "ENEMY DOWN!";
        gMessageTimer = 0.9;
    } else {
        gMessage = "HIT!";
        gMessageTimer = 0.5;
    }
}

void update(double dt) {
    gElapsed += dt;
    gShootCd = std::max(0.0, gShootCd - dt);
    gRecoil = std::max(0.0, gRecoil - dt);
    gHurtFlash = std::max(0.0, gHurtFlash - dt);
    gEnemyAttackCd = std::max(0.0, gEnemyAttackCd - dt);
    gMessageTimer = std::max(0.0, gMessageTimer - dt);

    double forward = 0, strafe = 0, turn = 0;
    if (GetAsyncKeyState('W') & 0x8000) forward += 1;
    if (GetAsyncKeyState('S') & 0x8000) forward -= 1;
    if (GetAsyncKeyState('A') & 0x8000) strafe -= 1;
    if (GetAsyncKeyState('D') & 0x8000) strafe += 1;
    if (GetAsyncKeyState(VK_LEFT) & 0x8000) turn -= 1;
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) turn += 1;

    gYaw += turn * 2.6 * dt;
    const double dirX = std::cos(gYaw), dirY = std::sin(gYaw);
    const double rightX = -dirY, rightY = dirX;
    const double len = std::hypot(forward, strafe);
    if (len > 1) { forward /= len; strafe /= len; }
    const double speed = 3.2;
    const double vx = (dirX * forward + rightX * strafe) * speed * dt;
    const double vy = (dirY * forward + rightY * strafe) * speed * dt;
    if (canStand(gPx + vx, gPy)) gPx += vx;
    if (canStand(gPx, gPy + vy)) gPy += vy;

    if (GetAsyncKeyState('R') & 0x8000 && gAmmo < kMaxAmmo && gReloadTimer <= 0) {
        gReloadTimer = 1.1;
        gMessage = "RELOADING...";
        gMessageTimer = 1.1;
    }
    if (gReloadTimer > 0) {
        gReloadTimer -= dt;
        if (gReloadTimer <= 0) {
            gReloadTimer = 0;
            gAmmo = kMaxAmmo;
            gMessage = "RELOADED";
            gMessageTimer = 0.8;
        }
    }
    if ((GetAsyncKeyState(VK_SPACE) & 0x8000) && gShootCd <= 0 && gReloadTimer <= 0) {
        shoot();
        gShootCd = 0.22;
    }

    for (Enemy& e : gEnemies) {
        if (e.hp <= 0) continue;
        e.flash = std::max(0.0, e.flash - dt);
        const double dx = gPx - e.x;
        const double dy = gPy - e.y;
        const double dist = std::hypot(dx, dy);
        if (dist < 0.75) {
            if (gEnemyAttackCd <= 0) {
                gHp = std::max(0, gHp - 12);
                gHurtFlash = 0.35;
                gEnemyAttackCd = 0.75;
                gMessage = "OUCH! -12 HP";
                gMessageTimer = 0.7;
            }
        } else if (dist < 8 && hasLineOfSight(e, dist)) {
            const double step = 0.9 * dt;
            const double nx = e.x + dx / dist * step;
            const double ny = e.y + dy / dist * step;
            if (canStand(nx, ny)) { e.x = nx; e.y = ny; }
        }
    }

    if (gHp <= 0) gLost = true;
    if (std::all_of(gEnemies.begin(), gEnemies.end(),
                    [](const Enemy& e) { return e.hp <= 0; })) {
        gWon = true;
    }
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_DESTROY: gRunning = false; PostQuitMessage(0); return 0;
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_KEYDOWN:
            if (wParam == 'P') gPaused = !gPaused;
            if ((wParam == 'R') && (gWon || gLost)) resetGame();
            if (wParam == VK_ESCAPE) DestroyWindow(hwnd);
            return 0;
        default: return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

void writeBmp(const char* path) {
    const int rowSize = ((kRenderW * 3 + 3) / 4) * 4;
    std::vector<uint8_t> data(rowSize * kRenderH, 0);
    for (int y = 0; y < kRenderH; ++y) {
        for (int x = 0; x < kRenderW; ++x) {
            const uint32_t c = gFrame[(kRenderH - 1 - y) * kRenderW + x];
            data[y * rowSize + x * 3 + 0] = (c >> 16) & 0xff;  // B
            data[y * rowSize + x * 3 + 1] = (c >> 8) & 0xff;   // G
            data[y * rowSize + x * 3 + 2] = c & 0xff;          // R
        }
    }

    uint8_t header[54] = {};
    const uint32_t fileSize = 54 + static_cast<uint32_t>(data.size());
    header[0] = 'B'; header[1] = 'M';
    for (int i = 0; i < 4; ++i) header[2 + i] = (fileSize >> (8 * i)) & 0xff;
    header[10] = 54;
    header[14] = 40;
    for (int i = 0; i < 4; ++i) header[18 + i] = (kRenderW >> (8 * i)) & 0xff;
    for (int i = 0; i < 4; ++i) header[22 + i] = (kRenderH >> (8 * i)) & 0xff;
    header[26] = 1;
    header[28] = 24;
    for (int i = 0; i < 4; ++i) header[34 + i] = (static_cast<uint32_t>(data.size()) >> (8 * i)) & 0xff;

    FILE* file = std::fopen(path, "wb");
    if (file != nullptr) {
        std::fwrite(header, 1, sizeof(header), file);
        std::fwrite(data.data(), 1, data.size(), file);
        std::fclose(file);
    }
}

}  // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
    initTextures();
    resetGame();

    // 命令行传入 --screenshot 时只渲染一帧并保存 BMP，方便验证渲染结果。
    if (std::string(lpCmdLine).find("--screenshot") != std::string::npos) {
        render(std::cos(gYaw), std::sin(gYaw), -std::sin(gYaw) * 0.66,
               std::cos(gYaw) * 0.66);
        writeBmp("frame.bmp");
        return 0;
    }

    WNDCLASSA wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "GraphicsFPSWindow";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);

    RECT rect{0, 0, kWindowW, kWindowH};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowA("GraphicsFPSWindow", "FPS - C++ / Win32 GDI",
                              WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                              rect.right - rect.left, rect.bottom - rect.top,
                              nullptr, nullptr, hInstance, nullptr);
    if (hwnd == nullptr) return 1;
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    HFONT font = CreateFontA(20, 0, 0, 0, FW_NORMAL, 0, 0, 0,
                             DEFAULT_CHARSET, 0, 0, 0, 0, "Consolas");
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = kRenderW;
    bi.bmiHeader.biHeight = -kRenderH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    auto last = std::chrono::steady_clock::now();
    MSG msg{};
    while (gRunning) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!gRunning) break;

        const auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        dt = std::max(0.0, std::min(0.1, dt));

        if (!gPaused && !gWon && !gLost) update(dt);

        const double dirX = std::cos(gYaw);
        const double dirY = std::sin(gYaw);
        const double planeX = -dirY * 0.66;
        const double planeY = dirX * 0.66;
        render(dirX, dirY, planeX, planeY);

        HDC hdc = GetDC(hwnd);
        StretchDIBits(hdc, 0, 0, kWindowW, kWindowH, 0, 0, kRenderW, kRenderH,
                      gFrame.data(), &bi, DIB_RGB_COLORS, SRCCOPY);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, font);
        std::ostringstream hud;
        hud << "HP " << gHp << "/100    AMMO " << gAmmo << "/" << kMaxAmmo
            << "    KILLS " << gKills << "/5    TIME " << static_cast<int>(gElapsed) << "s";
        SetTextColor(hdc, RGB(255, 220, 90));
        TextOutA(hdc, 16, kWindowH - 32, hud.str().c_str(),
                 static_cast<int>(hud.str().size()));
        SetTextColor(hdc, RGB(220, 220, 220));
        TextOutA(hdc, 16, kWindowH - 60,
                 "WASD move | <- -> turn | SPACE shoot | R reload | P pause | ESC quit", 68);

        if (gWon || gLost || gPaused || gMessageTimer > 0) {
            std::string text = gPaused ? "PAUSED - PRESS P TO RESUME"
                             : gWon ? "YOU WIN! - PRESS R TO RESTART"
                             : gLost ? "GAME OVER - PRESS R TO RESTART" : gMessage;
            SetTextColor(hdc, RGB(255, 120, 120));
            RECT textRect{0, 60, kWindowW, 110};
            DrawTextA(hdc, text.c_str(), static_cast<int>(text.size()), &textRect,
                      DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        }
        ReleaseDC(hwnd, hdc);

        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }

    DeleteObject(font);
    DestroyWindow(hwnd);
    return 0;
}
