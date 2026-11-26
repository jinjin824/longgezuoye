#ifndef CONSOLE_FPS_GAME_HPP
#define CONSOLE_FPS_GAME_HPP

#include <chrono>
#include <string>
#include <vector>

#include "input.hpp"

namespace cfps {

enum ColorId {
    COLOR_DEFAULT = 0,
    COLOR_WALL_X,
    COLOR_WALL_Y,
    COLOR_WALL_HI,
    COLOR_STONE,
    COLOR_STONE_HI,
    COLOR_STONE_DARK,
    COLOR_METAL,
    COLOR_METAL_HI,
    COLOR_DOOR,
    COLOR_DOOR_HI,
    COLOR_FLOOR,
    COLOR_FLOOR_DARK,
    COLOR_CEIL,
    COLOR_ENEMY,
    COLOR_HIT,
    COLOR_CROSSHAIR,
    COLOR_HUD,
    COLOR_TEXT,
    COLOR_TITLE,
    COLOR_BOX
};

struct Cell {
    char ch = ' ';
    int color = COLOR_DEFAULT;
};

class Game {
public:
    Game();
    void run();

private:
    enum class State { Playing, Paused, Won, Lost };

    struct Enemy {
        double x = 0.0;
        double y = 0.0;
        int hp = 3;
        double flash = 0.0;
    };

    struct RayHit {
        double dist = 0.0;
        int side = 0;
        int mapX = 0;
        int mapY = 0;
    };

    static constexpr int kWidth = 80;
    static constexpr int kHeight = 24;
    static constexpr int kViewHeight = 22;
    static constexpr int kMaxAmmo = 12;
    static constexpr int kEnemyHp = 3;

    std::vector<std::string> m_map;
    std::vector<Cell> m_frame;
    std::vector<double> m_zBuffer;
    std::vector<Enemy> m_enemies;
    Input m_input;

    State m_state = State::Playing;
    double m_px = 0.0;
    double m_py = 0.0;
    double m_yaw = 0.0;
    int m_hp = 100;
    int m_ammo = kMaxAmmo;
    int m_kills = 0;
    double m_shootCd = 0.0;
    double m_reloadTimer = 0.0;
    double m_hurtFlash = 0.0;
    double m_hitFlash = 0.0;
    double m_recoil = 0.0;
    double m_enemyAttackCd = 0.0;
    double m_elapsed = 0.0;
    std::string m_message;
    double m_messageTimer = 0.0;
    bool m_quit = false;

    void reset();
    void update(double dt);
    void render();
    void present() const;

    void drawFloorCeiling();
    void drawRaycasting();
    void drawSprites();
    void drawWeapon();
    void drawMinimap();
    void drawHud();
    void drawOverlay();
    void put(int x, int y, char ch, int color);
    void drawText(int row, int col, const std::string& text, int color, bool center = false);
    void drawBox(int row0, int col0, int row1, int col1, int color);

    bool isWall(double x, double y) const;
    bool canStand(double x, double y) const;
    bool hasLineOfSight(const Enemy& enemy, double dist) const;
    RayHit castRay(double ox, double oy, double dx, double dy) const;
    void shoot();
    void setMessage(const std::string& text, double seconds);

    static double clamp(double value, double low, double high);
    static const char* ansi(int color);
    static char sampleTexture(char wallType, int tx, int ty);
    static int wallColor(char wallType, char ch, int side);
};

}  // namespace cfps

#endif  // CONSOLE_FPS_GAME_HPP
