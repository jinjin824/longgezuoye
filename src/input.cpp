#include "input.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace cfps {
namespace {

#ifndef _WIN32
bool g_rawModeEnabled = false;

// 以非阻塞方式读取一个字节。
bool readByte(unsigned char& out, int timeoutMs = 0) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    const int ready = ::select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv);
    if (ready <= 0) {
        return false;
    }
    return ::read(STDIN_FILENO, &out, 1) == 1;
}
#endif

}  // namespace

void Input::enableVirtualTerminal() {
#ifdef _WIN32
    HANDLE handle = ::GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (handle != INVALID_HANDLE_VALUE && ::GetConsoleMode(handle, &mode)) {
        ::SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
}

Input::Input() {
#ifndef _WIN32
    struct termios raw {};
    if (::tcgetattr(STDIN_FILENO, &raw) == 0) {
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
            g_rawModeEnabled = true;
        }
    }
#endif
}

Input::~Input() {
#ifndef _WIN32
    if (g_rawModeEnabled) {
        struct termios cooked {};
        if (::tcgetattr(STDIN_FILENO, &cooked) == 0) {
            cooked.c_lflag |= static_cast<tcflag_t>(ICANON | ECHO);
            ::tcsetattr(STDIN_FILENO, TCSANOW, &cooked);
        }
        g_rawModeEnabled = false;
    }
#endif
}

#ifdef _WIN32
bool Input::nativeDown(Key key) const {
    int vk = 0;
    switch (key) {
        case Key::Forward:     vk = 'W'; break;
        case Key::Back:        vk = 'S'; break;
        case Key::StrafeLeft:  vk = 'A'; break;
        case Key::StrafeRight: vk = 'D'; break;
        case Key::TurnLeft:    vk = VK_LEFT; break;
        case Key::TurnRight:   vk = VK_RIGHT; break;
        case Key::Shoot:       vk = VK_SPACE; break;
        case Key::Reload:      vk = 'R'; break;
        case Key::Restart:     vk = 'R'; break;
        case Key::Quit:        vk = VK_ESCAPE; break;
        case Key::Pause:       vk = 'P'; break;
        default: return false;
    }

    bool result = (::GetAsyncKeyState(vk) & 0x8000) != 0;
    if (key == Key::Forward) {
        result = result || (::GetAsyncKeyState(VK_UP) & 0x8000) != 0;
    } else if (key == Key::Back) {
        result = result || (::GetAsyncKeyState(VK_DOWN) & 0x8000) != 0;
    }
    return result;
}
#endif

void Input::poll() {
#ifdef _WIN32
    for (int i = 0; i < kKeyCount; ++i) {
        m_down[i] = nativeDown(static_cast<Key>(i));
    }
#else
    unsigned char c = 0;
    while (readByte(c)) {
        Key key = Key::Count;
        if (c == 27) {  // ESC 或方向键序列
            unsigned char second = 0;
            if (readByte(second, 10) && second == '[') {
                unsigned char third = 0;
                if (readByte(third, 10)) {
                    if (third == 'A') key = Key::Forward;
                    else if (third == 'B') key = Key::Back;
                    else if (third == 'C') key = Key::TurnRight;
                    else if (third == 'D') key = Key::TurnLeft;
                }
            } else {
                key = Key::Quit;
            }
        } else {
            switch (c) {
                case 'w': case 'W': key = Key::Forward; break;
                case 's': case 'S': key = Key::Back; break;
                case 'a': case 'A': key = Key::StrafeLeft; break;
                case 'd': case 'D': key = Key::StrafeRight; break;
                case ',': key = Key::TurnLeft; break;
                case '.': key = Key::TurnRight; break;
                case ' ': key = Key::Shoot; break;
                case 'r': case 'R': key = Key::Reload; break;
                case 'p': case 'P': key = Key::Pause; break;
                case 'q': case 'Q': key = Key::Quit; break;
                default: break;
            }
        }
        if (key != Key::Count) {
            m_holdUntil[static_cast<int>(key)] =
                std::chrono::steady_clock::now() + std::chrono::milliseconds(140);
        }
    }

    const auto now = std::chrono::steady_clock::now();
    for (int i = 0; i < kKeyCount; ++i) {
        m_down[i] = now < m_holdUntil[i];
    }
#endif

    for (int i = 0; i < kKeyCount; ++i) {
        m_pressed[i] = m_down[i] && !m_prev[i];
        m_prev[i] = m_down[i];
    }
}

bool Input::down(Key key) const {
    return m_down[static_cast<int>(key)];
}

bool Input::pressed(Key key) const {
    return m_pressed[static_cast<int>(key)];
}

}  // namespace cfps
