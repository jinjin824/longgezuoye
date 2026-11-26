#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>

namespace cfps {
namespace {

// 24 x 22 的关卡。不同字符代表不同墙面贴图：
//   '#' 砖墙   '%' 石墙   'M' 金属板   'D' 木门   '.' 地面
const std::vector<std::string> kLevel = {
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

}  // namespace

Game::Game() : m_map(kLevel), m_frame(kWidth * kHeight), m_zBuffer(kWidth) {
}

void Game::reset() {
    m_px = 3.5;
    m_py = 1.5;
    m_yaw = 0.0;
    m_hp = 100;
    m_ammo = kMaxAmmo;
    m_kills = 0;
    m_shootCd = 0.0;
    m_reloadTimer = 0.0;
    m_hurtFlash = 0.0;
    m_hitFlash = 0.0;
    m_recoil = 0.0;
    m_enemyAttackCd = 0.0;
    m_elapsed = 0.0;
    m_state = State::Playing;

    m_enemies.clear();
    m_enemies.push_back({12.5, 1.5, kEnemyHp, 0.0});
    m_enemies.push_back({3.5, 9.5, kEnemyHp, 0.0});
    m_enemies.push_back({20.5, 12.5, kEnemyHp, 0.0});
    m_enemies.push_back({12.5, 17.5, kEnemyHp, 0.0});
    m_enemies.push_back({10.5, 20.5, kEnemyHp, 0.0});

    setMessage("ELIMINATE ALL 5 ENEMIES", 2.5);
}

void Game::run() {
    Input::enableVirtualTerminal();
    std::cout << "\x1b[?25l\x1b[2J\x1b[H" << std::flush;  // 隐藏光标并清屏

    reset();
    auto last = std::chrono::steady_clock::now();

    while (!m_quit) {
        const auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        dt = clamp(dt, 0.0, 0.1);

        m_input.poll();
        if (m_input.pressed(Key::Quit)) {
            break;
        }

        if (m_state == State::Won || m_state == State::Lost) {
            if (m_input.pressed(Key::Restart)) {
                reset();
            }
        } else if (m_input.pressed(Key::Pause)) {
            m_state = (m_state == State::Paused) ? State::Playing : State::Paused;
        }

        if (m_state == State::Playing) {
            update(dt);
        }

        render();
        present();
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }

    std::cout << "\x1b[0m\x1b[?25h\x1b[2J\x1b[H" << std::flush;
}

void Game::update(double dt) {
    m_elapsed += dt;
    m_shootCd = std::max(0.0, m_shootCd - dt);
    m_hurtFlash = std::max(0.0, m_hurtFlash - dt);
    m_hitFlash = std::max(0.0, m_hitFlash - dt);
    m_recoil = std::max(0.0, m_recoil - dt);
    m_enemyAttackCd = std::max(0.0, m_enemyAttackCd - dt);
    m_messageTimer = std::max(0.0, m_messageTimer - dt);

    // 转向与移动。
    double forward = 0.0;
    double strafe = 0.0;
    double turn = 0.0;
    if (m_input.down(Key::Forward)) forward += 1.0;
    if (m_input.down(Key::Back)) forward -= 1.0;
    if (m_input.down(Key::StrafeRight)) strafe += 1.0;
    if (m_input.down(Key::StrafeLeft)) strafe -= 1.0;
    if (m_input.down(Key::TurnRight)) turn += 1.0;
    if (m_input.down(Key::TurnLeft)) turn -= 1.0;

    m_yaw += turn * 2.6 * dt;
    const double dirX = std::cos(m_yaw);
    const double dirY = std::sin(m_yaw);
    const double rightX = -dirY;
    const double rightY = dirX;

    const double length = std::hypot(forward, strafe);
    if (length > 1.0) {
        forward /= length;
        strafe /= length;
    }
    const double speed = 3.2;
    const double vx = (dirX * forward + rightX * strafe) * speed * dt;
    const double vy = (dirY * forward + rightY * strafe) * speed * dt;
    if (canStand(m_px + vx, m_py)) m_px += vx;
    if (canStand(m_px, m_py + vy)) m_py += vy;

    // 换弹与射击。
    if (m_input.pressed(Key::Reload) && m_ammo < kMaxAmmo && m_reloadTimer <= 0.0) {
        m_reloadTimer = 1.1;
        setMessage("RELOADING...", 1.1);
    }
    if (m_reloadTimer > 0.0) {
        m_reloadTimer -= dt;
        if (m_reloadTimer <= 0.0) {
            m_reloadTimer = 0.0;
            m_ammo = kMaxAmmo;
            setMessage("RELOADED", 0.8);
        }
    }
    if (m_input.down(Key::Shoot) && m_shootCd <= 0.0 && m_reloadTimer <= 0.0) {
        shoot();
        m_shootCd = 0.22;
    }

    // 敌人 AI：看到玩家后靠近，贴身时造成伤害。
    for (Enemy& enemy : m_enemies) {
        if (enemy.hp <= 0) continue;
        enemy.flash = std::max(0.0, enemy.flash - dt);

        const double dx = m_px - enemy.x;
        const double dy = m_py - enemy.y;
        const double dist = std::hypot(dx, dy);
        if (dist < 0.75) {
            if (m_enemyAttackCd <= 0.0) {
                m_hp = std::max(0, m_hp - 12);
                m_hurtFlash = 0.35;
                m_enemyAttackCd = 0.75;
                setMessage("OUCH! -12 HP", 0.7);
            }
        } else if (dist < 8.0 && hasLineOfSight(enemy, dist)) {
            const double step = 0.9 * dt;
            const double nx = enemy.x + dx / dist * step;
            const double ny = enemy.y + dy / dist * step;
            if (canStand(nx, ny)) {
                enemy.x = nx;
                enemy.y = ny;
            }
        }
    }

    if (m_hp <= 0) {
        m_state = State::Lost;
    } else if (std::all_of(m_enemies.begin(), m_enemies.end(),
                          [](const Enemy& enemy) { return enemy.hp <= 0; })) {
        m_state = State::Won;
    }
}

void Game::shoot() {
    if (m_ammo <= 0) {
        setMessage("OUT OF AMMO - PRESS R", 0.8);
        return;
    }
    --m_ammo;
    m_recoil = 0.12;

    const double dirX = std::cos(m_yaw);
    const double dirY = std::sin(m_yaw);
    Enemy* target = nullptr;
    double bestDist = 1e9;

    for (Enemy& enemy : m_enemies) {
        if (enemy.hp <= 0) continue;
        const double dx = enemy.x - m_px;
        const double dy = enemy.y - m_py;
        const double dist = std::hypot(dx, dy);
        if (dist > 12.0 || dist < 0.001) continue;

        // 准星附近约 10 度内才算命中。
        const double alignment = (dirX * dx + dirY * dy) / dist;
        if (alignment < 0.985) continue;
        if (!hasLineOfSight(enemy, dist)) continue;

        if (dist < bestDist) {
            bestDist = dist;
            target = &enemy;
        }
    }

    if (target == nullptr) {
        setMessage("MISS", 0.4);
        return;
    }

    --target->hp;
    target->flash = 0.18;
    m_hitFlash = 0.15;
    if (target->hp <= 0) {
        ++m_kills;
        setMessage("ENEMY DOWN!", 0.9);
    } else {
        setMessage("HIT!", 0.5);
    }
}

void Game::setMessage(const std::string& text, double seconds) {
    m_message = text;
    m_messageTimer = seconds;
}

bool Game::isWall(double x, double y) const {
    const int mx = static_cast<int>(x);
    const int my = static_cast<int>(y);
    if (my < 0 || my >= static_cast<int>(m_map.size())) return true;
    if (mx < 0 || mx >= static_cast<int>(m_map[my].size())) return true;
    return m_map[my][mx] != '.';  // 除地面外都视为墙
}

bool Game::canStand(double x, double y) const {
    constexpr double radius = 0.22;
    return !isWall(x - radius, y - radius) && !isWall(x + radius, y - radius) &&
           !isWall(x - radius, y + radius) && !isWall(x + radius, y + radius);
}

Game::RayHit Game::castRay(double ox, double oy, double dx, double dy) const {
    int mapX = static_cast<int>(ox);
    int mapY = static_cast<int>(oy);
    const double deltaX = (dx == 0.0) ? 1e30 : std::fabs(1.0 / dx);
    const double deltaY = (dy == 0.0) ? 1e30 : std::fabs(1.0 / dy);

    int stepX = 1;
    int stepY = 1;
    double sideX = 0.0;
    double sideY = 0.0;
    if (dx < 0.0) {
        stepX = -1;
        sideX = (ox - mapX) * deltaX;
    } else {
        sideX = (mapX + 1.0 - ox) * deltaX;
    }
    if (dy < 0.0) {
        stepY = -1;
        sideY = (oy - mapY) * deltaY;
    } else {
        sideY = (mapY + 1.0 - oy) * deltaY;
    }

    int side = 0;
    for (int i = 0; i < 128; ++i) {
        if (sideX < sideY) {
            sideX += deltaX;
            mapX += stepX;
            side = 0;
        } else {
            sideY += deltaY;
            mapY += stepY;
            side = 1;
        }
        if (mapY < 0 || mapY >= static_cast<int>(m_map.size()) ||
            mapX < 0 || mapX >= static_cast<int>(m_map[mapY].size())) {
            return {1e6, side, mapX, mapY};
        }
        if (m_map[mapY][mapX] != '.') break;
    }

    const double dist = (side == 0) ? sideX - deltaX : sideY - deltaY;
    return {std::max(0.0, dist), side, mapX, mapY};
}

bool Game::hasLineOfSight(const Enemy& enemy, double dist) const {
    const double dx = enemy.x - m_px;
    const double dy = enemy.y - m_py;
    const RayHit hit = castRay(m_px, m_py, dx / dist, dy / dist);
    return hit.dist >= dist - 0.15;
}

void Game::put(int x, int y, char ch, int color) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return;
    m_frame[static_cast<size_t>(y) * kWidth + static_cast<size_t>(x)] = Cell{ch, color};
}

void Game::render() {
    std::fill(m_frame.begin(), m_frame.end(), Cell{});
    drawFloorCeiling();  // 先铺带透视的地板/天花板，墙面随后覆盖
    drawRaycasting();
    drawSprites();
    drawWeapon();
    drawMinimap();

    // 准星。
    put(kWidth / 2, kViewHeight / 2, '+', COLOR_CROSSHAIR);

    // 受伤时闪红框。
    if (m_hurtFlash > 0.0) {
        for (int x = 0; x < kWidth; ++x) {
            put(x, 0, '#', COLOR_HIT);
            put(x, kViewHeight - 1, '#', COLOR_HIT);
        }
        for (int y = 0; y < kViewHeight; ++y) {
            put(0, y, '#', COLOR_HIT);
            put(kWidth - 1, y, '#', COLOR_HIT);
        }
    }

    drawHud();
    drawOverlay();
}

void Game::drawFloorCeiling() {
    const double dirX = std::cos(m_yaw);
    const double dirY = std::sin(m_yaw);
    const double planeX = -dirY * 0.66;
    const double planeY = dirX * 0.66;
    const double rayX0 = dirX - planeX;
    const double rayY0 = dirY - planeY;
    const double rayX1 = dirX + planeX;
    const double rayY1 = dirY + planeY;
    const int horizon = kViewHeight / 2;
    constexpr int tex = 16;

    // 逐行反投影：屏幕下方是地板，上方是天花板。
    for (int y = 0; y < kViewHeight; ++y) {
        const bool isFloor = (y > horizon);
        const int p = isFloor ? (y - horizon) : (horizon - y);
        if (p == 0) continue;

        const double rowDistance = (0.5 * kViewHeight) / p;
        const double stepX = rowDistance * (rayX1 - rayX0) / kWidth;
        const double stepY = rowDistance * (rayY1 - rayY0) / kWidth;
        double worldX = m_px + rowDistance * rayX0;
        double worldY = m_py + rowDistance * rayY0;

        for (int x = 0; x < kWidth; ++x) {
            const int cellX = static_cast<int>(std::floor(worldX));
            const int cellY = static_cast<int>(std::floor(worldY));
            const int tx = static_cast<int>((worldX - cellX) * tex);
            const int ty = static_cast<int>((worldY - cellY) * tex);

            if (isFloor) {
                char ch = ((cellX + cellY) & 1) ? ':' : '.';
                if ((tx + ty) % 13 == 0) ch = '+';
                const int fade = static_cast<int>(clamp(rowDistance * 1.6, 0.0, 6.0));
                if (fade >= 4) ch = '.';
                put(x, y, ch, (fade >= 3) ? COLOR_FLOOR_DARK : COLOR_FLOOR);
            } else {
                const char ch = ((tx + ty) % 11 < 2) ? ':' : ' ';
                put(x, y, ch, COLOR_CEIL);
            }
            worldX += stepX;
            worldY += stepY;
        }
    }
}

void Game::drawRaycasting() {
    const double dirX = std::cos(m_yaw);
    const double dirY = std::sin(m_yaw);
    const double planeX = -dirY * 0.66;
    const double planeY = dirX * 0.66;
    constexpr int tex = 16;

    for (int x = 0; x < kWidth; ++x) {
        const double cameraX = 2.0 * x / kWidth - 1.0;
        const double rayX = dirX + planeX * cameraX;
        const double rayY = dirY + planeY * cameraX;
        const RayHit hit = castRay(m_px, m_py, rayX, rayY);
        m_zBuffer[x] = hit.dist;

        const int lineHeight = static_cast<int>(kViewHeight / std::max(hit.dist, 0.15));
        const int start = kViewHeight / 2 - lineHeight / 2;

        // 计算射线打在墙面上的横向位置，用来采样 16x16 程序化贴图。
        double wallX = (hit.side == 0) ? (m_py + hit.dist * rayY) : (m_px + hit.dist * rayX);
        wallX -= std::floor(wallX);
        const int texX = static_cast<int>(clamp(wallX * tex, 0.0, tex - 1.0));

        char wallType = '#';
        if (hit.mapY >= 0 && hit.mapY < static_cast<int>(m_map.size()) &&
            hit.mapX >= 0 && hit.mapX < static_cast<int>(m_map[hit.mapY].size())) {
            wallType = m_map[hit.mapY][hit.mapX];
        }

        const int yBegin = std::max(0, start);
        const int yEnd = std::min(kViewHeight - 1, start + lineHeight);
        for (int y = yBegin; y <= yEnd; ++y) {
            const int texY = static_cast<int>(
                clamp((y - start) * tex / std::max(lineHeight, 1), 0.0, tex - 1.0));
            char ch = sampleTexture(wallType, texX, texY);
            if (ch == ' ') ch = '.';
            put(x, y, ch, wallColor(wallType, ch, hit.side));
        }
    }
}

char Game::sampleTexture(char wallType, int tx, int ty) {
    constexpr int tex = 16;
    tx = static_cast<int>(clamp(tx, 0, tex - 1));
    ty = static_cast<int>(clamp(ty, 0, tex - 1));
    switch (wallType) {
        case '%': {  // 石墙：带裂缝的颗粒噪声
            const int n = (tx * 7 + ty * 13 + (tx * ty) % 5) % 17;
            if (ty % 6 == 0 && tx % 5 < 2) return ':';
            if (n < 3) return '@';
            if (n < 8) return '#';
            if (n < 13) return '+';
            return ':';
        }
        case 'M':  // 金属板：铆钉与斜向反光
            if (tx % 5 == 0 || ty % 8 == 0) return '@';
            if ((tx + ty) % 7 == 0) return ':';
            return '+';
        case 'D':  // 木门：竖木板与把手
            if (tx < 1 || tx > 14) return '@';
            if (tx % 3 == 0) return ':';
            if (ty >= 6 && ty <= 9 && tx >= 11 && tx <= 13) return '@';
            return '+';
        case '#':
        default: {  // 砖墙：错缝砖块
            if (ty % 5 == 0) return (tx % 8 < 4) ? '@' : '%';
            const int row = ty / 5;
            const int offset = (row % 2) ? 4 : 0;
            const int bx = (tx + offset) % 8;
            if (bx == 0 || bx == 7) return ':';
            if (ty % 5 == 1) return '+';
            return '#';
        }
    }
}

int Game::wallColor(char wallType, char ch, int side) {
    int level = (ch == '@') ? 3 : (ch == '#') ? 2 : (ch == '+') ? 1 : 0;
    if (side == 1) level = std::max(0, level - 1);  // 侧面暗一些
    switch (wallType) {
        case '%':
            return (level >= 3) ? COLOR_STONE_HI : (level >= 2) ? COLOR_STONE : COLOR_STONE_DARK;
        case 'M':
            return (level >= 2) ? COLOR_METAL_HI : COLOR_METAL;
        case 'D':
            return (level >= 2) ? COLOR_DOOR_HI : COLOR_DOOR;
        case '#':
        default:
            return (level >= 3) ? COLOR_WALL_HI : (level >= 2) ? COLOR_WALL_X : COLOR_WALL_Y;
    }
}

void Game::drawSprites() {
    const double dirX = std::cos(m_yaw);
    const double dirY = std::sin(m_yaw);
    const double planeX = -dirY * 0.66;
    const double planeY = dirX * 0.66;
    const double invDet = 1.0 / (planeX * dirY - dirX * planeY);
    // 两帧 9x9 的行走动画，近看能看出头、眼睛和四肢。
    static const char kArt[2][9][10] = {
        {
            "   .-.   ",
            "  (o o)  ",
            " ==\\|/== ",
            "   /|\\   ",
            "  / | \\  ",
            "   / \\   ",
            "   | |   ",
            "  /   \\  ",
            "         "
        },
        {
            "   .-.   ",
            "  (o o)  ",
            " ==\\|/== ",
            "   /|\\   ",
            "  / | \\  ",
            "   / \\   ",
            "  |   |  ",
            " /     \\ ",
            "         "
        }
    };

    for (const Enemy& enemy : m_enemies) {
        if (enemy.hp <= 0) continue;

        const double spriteX = enemy.x - m_px;
        const double spriteY = enemy.y - m_py;
        const double transformX = invDet * (dirY * spriteX - dirX * spriteY);
        const double transformY = invDet * (-planeY * spriteX + planeX * spriteY);
        if (transformY <= 0.2) continue;  // 在玩家背后

        const int screenX = static_cast<int>((kWidth / 2) * (1.0 + transformX / transformY));
        const int spriteHeight = static_cast<int>(kViewHeight / transformY * 1.35);
        const int spriteWidth = std::max(4, spriteHeight);
        const int startY = kViewHeight / 2 - spriteHeight / 2;
        const int startX = screenX - spriteWidth / 2;
        const int frame = (static_cast<int>(m_elapsed * 4) +
                           static_cast<int>(enemy.x * 3)) % 2;
        const int color = (enemy.flash > 0.0) ? COLOR_HIT : COLOR_ENEMY;

        for (int sy = 0; sy < spriteHeight; ++sy) {
            const int row = startY + sy;
            if (row < 0 || row >= kViewHeight) continue;
            const int artRow = sy * 9 / spriteHeight;
            for (int sx = 0; sx < spriteWidth; ++sx) {
                const int col = startX + sx;
                if (col < 0 || col >= kWidth) continue;
                if (transformY >= m_zBuffer[col]) continue;  // 被墙挡住

                const int artCol = sx * 9 / spriteWidth;
                const char ch = kArt[frame][artRow][artCol];
                if (ch != ' ') put(col, row, ch, color);
            }
        }

        // 敌人头顶的小血条。
        if (spriteHeight > 4 && startY > 0) {
            const int barWidth = std::min(6, spriteHeight / 3);
            const int bx = screenX - barWidth / 2;
            for (int i = 0; i < barWidth; ++i) {
                const bool filled = i < barWidth * enemy.hp / kEnemyHp;
                put(bx + i, startY - 1, filled ? '#' : '.',
                    filled ? COLOR_HIT : COLOR_STONE_DARK);
            }
        }
    }
}

void Game::drawWeapon() {
    // 屏幕下方的第一人称武器视图，开火时上抬并出现枪口火焰。
    const int recoil = (m_recoil > 0.0) ? 1 : 0;
    const int cx = kWidth / 2;
    const int baseY = kViewHeight - 6 + recoil;

    for (int x = cx - 2; x <= cx + 2; ++x) put(x, baseY, '=', COLOR_METAL_HI);
    for (int x = cx - 5; x <= cx + 5; ++x) put(x, baseY + 1, '#', COLOR_METAL);
    put(cx, baseY + 1, '+', COLOR_HIT);
    for (int x = cx - 4; x <= cx + 4; ++x) put(x, baseY + 2, '|', COLOR_METAL);
    put(cx - 1, baseY + 3, '|', COLOR_METAL);
    put(cx + 1, baseY + 3, '|', COLOR_METAL);
    for (int x = cx - 3; x <= cx + 3; ++x) {
        put(x, baseY + 4, (x == cx) ? ':' : '\\', COLOR_STONE_DARK);
    }

    if (m_recoil > 0.0) {
        put(cx - 1, baseY - 2, '*', COLOR_DOOR_HI);
        put(cx, baseY - 3, '@', COLOR_DOOR_HI);
        put(cx + 1, baseY - 2, '*', COLOR_DOOR_HI);
    }
}

void Game::drawMinimap() {
    const int col0 = kWidth - 16;
    const int row0 = 1;
    const int cols = 13;
    const int rows = 13;

    for (int c = 0; c < cols; ++c) {
        put(col0 + c, row0, '-', COLOR_HUD);
        put(col0 + c, row0 + rows - 1, '-', COLOR_HUD);
    }
    for (int r = 0; r < rows; ++r) {
        put(col0, row0 + r, '|', COLOR_HUD);
        put(col0 + cols - 1, row0 + r, '|', COLOR_HUD);
    }
    put(col0, row0, '+', COLOR_HUD);
    put(col0 + cols - 1, row0, '+', COLOR_HUD);
    put(col0, row0 + rows - 1, '+', COLOR_HUD);
    put(col0 + cols - 1, row0 + rows - 1, '+', COLOR_HUD);

    for (int r = 1; r < rows - 1; ++r) {
        for (int c = 1; c < cols - 1; ++c) {
            const int mx = (c - 1) * 2;
            const int my = (r - 1) * 2;
            char ch = ' ';
            int color = COLOR_DEFAULT;
            if (my < static_cast<int>(m_map.size()) &&
                mx < static_cast<int>(m_map[my].size())) {
                const char type = m_map[my][mx];
                if (type != '.') {
                    ch = type;
                    color = (type == '#') ? COLOR_WALL_X
                          : (type == '%') ? COLOR_STONE
                          : (type == 'M') ? COLOR_METAL : COLOR_DOOR;
                }
            }
            put(col0 + c, row0 + r, ch, color);
        }
    }

    for (const Enemy& enemy : m_enemies) {
        if (enemy.hp <= 0) continue;
        put(col0 + 1 + static_cast<int>(enemy.x) / 2,
            row0 + 1 + static_cast<int>(enemy.y) / 2, 'E', COLOR_ENEMY);
    }
    put(col0 + 1 + static_cast<int>(m_px) / 2,
        row0 + 1 + static_cast<int>(m_py) / 2, '@', COLOR_TITLE);
}

void Game::drawHud() {
    std::ostringstream line;
    const int seconds = static_cast<int>(m_elapsed);
    line << " HP " << m_hp << "/100"
         << "   AMMO " << m_ammo << "/" << kMaxAmmo
         << "   KILLS " << m_kills << "/" << m_enemies.size()
         << "   TIME " << (seconds / 60) << ':'
         << std::setw(2) << std::setfill('0') << (seconds % 60);
    if (m_reloadTimer > 0.0) line << "   [RELOADING]";
    drawText(kHeight - 2, 1, line.str(), COLOR_HUD);
    drawText(kHeight - 1, 1,
             "WASD move   <- -> turn   SPACE shoot   R reload   P pause   ESC quit",
             COLOR_TEXT);

    if (m_messageTimer > 0.0) {
        drawText(kViewHeight - 1, kWidth / 2, m_message, COLOR_TITLE, true);
    }
    if (m_hitFlash > 0.0) {
        drawText(kViewHeight / 2 - 1, kWidth / 2, "* HIT *", COLOR_HIT, true);
    }
}

void Game::drawOverlay() {
    if (m_state == State::Paused) {
        drawBox(8, 25, 14, 54, COLOR_BOX);
        drawText(10, 40, "PAUSED", COLOR_TITLE, true);
        drawText(12, 40, "Press P to resume", COLOR_TEXT, true);
        return;
    }
    if (m_state == State::Won || m_state == State::Lost) {
        const bool won = (m_state == State::Won);
        drawBox(7, 20, 15, 59, COLOR_BOX);
        drawText(9, 40, won ? "YOU WIN!" : "GAME OVER", COLOR_TITLE, true);
        drawText(11, 40,
                 won ? "All enemies eliminated." : "You ran out of health.",
                 COLOR_TEXT, true);
        drawText(13, 40, "Press R to play again", COLOR_TEXT, true);
    }
}

void Game::drawText(int row, int col, const std::string& text, int color, bool center) {
    if (center) col = (kWidth - static_cast<int>(text.size())) / 2;
    for (size_t i = 0; i < text.size(); ++i) {
        put(col + static_cast<int>(i), row, text[i], color);
    }
}

void Game::drawBox(int row0, int col0, int row1, int col1, int color) {
    for (int row = row0; row <= row1; ++row) {
        for (int col = col0; col <= col1; ++col) {
            put(col, row, ' ', COLOR_DEFAULT);
        }
    }
    for (int col = col0 + 1; col < col1; ++col) {
        put(col, row0, '-', color);
        put(col, row1, '-', color);
    }
    for (int row = row0 + 1; row < row1; ++row) {
        put(col0, row, '|', color);
        put(col1, row, '|', color);
    }
    put(col0, row0, '+', color);
    put(col1, row0, '+', color);
    put(col0, row1, '+', color);
    put(col1, row1, '+', color);
}

const char* Game::ansi(int color) {
    switch (color) {
        case COLOR_WALL_X:    return "\x1b[36m";
        case COLOR_WALL_Y:    return "\x1b[34m";
        case COLOR_WALL_HI:   return "\x1b[96m";
        case COLOR_STONE:     return "\x1b[37m";
        case COLOR_STONE_HI:  return "\x1b[97m";
        case COLOR_STONE_DARK:return "\x1b[90m";
        case COLOR_METAL:     return "\x1b[36m";
        case COLOR_METAL_HI:  return "\x1b[97m";
        case COLOR_DOOR:      return "\x1b[33m";
        case COLOR_DOOR_HI:   return "\x1b[93m";
        case COLOR_FLOOR:     return "\x1b[90m";
        case COLOR_FLOOR_DARK:return "\x1b[2;90m";
        case COLOR_CEIL:      return "\x1b[2;37m";
        case COLOR_ENEMY:     return "\x1b[92m";
        case COLOR_HIT:       return "\x1b[91m";
        case COLOR_CROSSHAIR: return "\x1b[97m";
        case COLOR_HUD:       return "\x1b[93m";
        case COLOR_TEXT:      return "\x1b[37m";
        case COLOR_TITLE:     return "\x1b[1;97m";
        case COLOR_BOX:       return "\x1b[95m";
        default:              return "\x1b[0m";
    }
}

void Game::present() const {
    std::string output;
    output.reserve(kWidth * kHeight * 10);
    output += "\x1b[H";

    int currentColor = -1;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const Cell& cell = m_frame[static_cast<size_t>(y) * kWidth + static_cast<size_t>(x)];
            if (cell.color != currentColor) {
                output += ansi(cell.color);
                currentColor = cell.color;
            }
            output += cell.ch;
        }
        output += "\x1b[K";
        if (y + 1 < kHeight) output += '\n';
    }
    output += "\x1b[0m";

    std::fwrite(output.data(), 1, output.size(), stdout);
    std::fflush(stdout);
}

double Game::clamp(double value, double low, double high) {
    return std::min(high, std::max(low, value));
}

}  // namespace cfps
