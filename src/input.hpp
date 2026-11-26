#ifndef CONSOLE_FPS_INPUT_HPP
#define CONSOLE_FPS_INPUT_HPP

#include <chrono>

namespace cfps {

// 游戏里用到的所有按键。
enum class Key {
    Forward,
    Back,
    StrafeLeft,
    StrafeRight,
    TurnLeft,
    TurnRight,
    Shoot,
    Reload,
    Restart,
    Quit,
    Pause,
    Count
};

constexpr int kKeyCount = static_cast<int>(Key::Count);

// 跨平台的非阻塞键盘输入：
//   Windows 使用 GetAsyncKeyState，Linux/macOS 使用 termios 原始模式。
class Input {
public:
    Input();
    ~Input();

    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    // 每帧开头调用，刷新按键状态。
    void poll();

    // 按键是否处于按下状态。
    bool down(Key key) const;

    // 按键是否在本帧刚刚按下（下降沿）。
    bool pressed(Key key) const;

    // 让 Windows 终端支持 ANSI 转义序列（彩色输出）。
    static void enableVirtualTerminal();

private:
    bool m_down[kKeyCount] = {};
    bool m_prev[kKeyCount] = {};
    bool m_pressed[kKeyCount] = {};

#ifdef _WIN32
    bool nativeDown(Key key) const;
#else
    // 非 Windows 下没有按键抬起事件，记录最近一次按下的时间，
    // 在短时间内认为按键仍处于按下状态。
    std::chrono::steady_clock::time_point m_holdUntil[kKeyCount]{};
#endif
};

}  // namespace cfps

#endif  // CONSOLE_FPS_INPUT_HPP
