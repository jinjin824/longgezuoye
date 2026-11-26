# 图形版 FPS（C++ + Win32 GDI）

这是控制台版的图形化升级版：**仍然是纯 C++**，但没有使用 SFML、SDL 等第三方库，而是直接用 Windows 自带的 GDI 接口创建窗口、绘制像素，因此不需要安装任何开发库。

![渲染预览](preview.bmp)

## 画面内容

- 真正的窗口（960×640），内部以 480×320 像素缓冲渲染后放大，呈现复古像素风
- 程序化生成的 **PNG 级别彩色贴图**：砖墙、石墙、金属板、木门、棋盘地板、天花板
- 带透视的地板与天花板、距离雾效、墙面明暗面
- 绿色怪物精灵（带红色眼睛和头顶血条）、第一人称枪械视图与枪口火焰
- 右上角实时小地图、底部 HUD、受伤红框

## 操作

| 按键 | 功能 |
| --- | --- |
| `W` / `S` | 前进 / 后退 |
| `A` / `D` | 左右平移 |
| `←` / `→` | 转向 |
| `Space` | 射击 |
| `R` | 换弹 / 胜负后重新开始 |
| `P` | 暂停 |
| `Esc` | 退出 |

## 编译与运行

Windows + MinGW-w64 / g++：

```bash
cd graphics
g++ -std=c++17 -O2 -Wall -Wextra main.cpp -lgdi32 -o fps_graphic.exe
./fps_graphic.exe
```

也可以双击 `build.bat`，或用 CMake：

```bash
cmake -S graphics -B graphics/build
cmake --build graphics/build
```

运行时需要 Windows 系统（使用了 Win32 API）。代码本身没有外部依赖。

## 验证渲染

不打开窗口、只生成一张 `frame.bmp` 来检查渲染效果：

```bash
fps_graphic.exe --screenshot
```

## 原理

- `BITMAPINFO` + `StretchDIBits` 把内存中的 32 位像素缓冲直接贴到窗口
- DDA 光线投射求每列墙面距离，`wallX` 采样 64×64 程序化纹理
- 逐行反投影计算地板/天花板世界坐标并采样对应纹理
- 精灵使用 32×32 RGBA 缓冲，按相机空间深度缩放，用 z-buffer 处理遮挡
- 输入用 `GetAsyncKeyState`，主循环基于 `std::chrono` 计算帧间隔
