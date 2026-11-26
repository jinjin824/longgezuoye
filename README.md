# Console FPS — 纯控制台第一人称射击小游戏

一个**不依赖任何第三方图形库**的 C++17 小游戏：用光线投射（Raycasting）算法渲染伪 3D 第一人称视角，类似早期《德军总部 3D》的效果。适合作为 C++ 课程作业、算法演示项目或 GitHub 练手项目。

项目包含两个版本：

- 根目录：控制台字符版，跨平台，纯标准库
- `graphics/`：Windows 图形窗口版，真正彩色像素贴图，使用 Win32 GDI（仍是 C++，无第三方库）

## 功能特性

- 伪 3D 第一人称视角：DDA 光线投射 + **程序化 ASCII 贴图墙面**
- 4 种墙面材质：砖墙、石墙、金属板、木门，各有独立纹理与明暗面
- 带透视的地板/天花板纹理，不再是单调的纯色地面
- 5 个会追击玩家的敌人：9×9 行走动画精灵、头顶血条、受击反馈与近距离攻击
- 第一人称武器视图：开火后坐力与枪口火焰
- 右上角实时小地图，显示墙体、敌人与玩家位置
- 移动 / 平移 / 转向 / 射击 / 换弹 / 暂停 / 胜负判定 / 重新开始
- 碰撞检测与视线遮挡判断（子弹不能穿墙）
- 纯标准库实现，Windows / Linux / macOS 均可编译运行
- ANSI 彩色输出，Windows 10+ 与主流终端原生支持

## 操作说明

| 按键 | 功能 |
| --- | --- |
| `W` / `↑` | 前进 |
| `S` / `↓` | 后退 |
| `A` / `D` | 左右平移 |
| `←` / `→` | 左右转向 |
| `Space` | 射击（长按连发） |
| `R` | 换弹 / 失败或胜利后重新开始 |
| `P` | 暂停 / 继续 |
| `Esc` | 退出游戏 |

目标：消灭地图上的全部 5 个敌人。敌人每个需要命中 3 次；弹匣 12 发，打空后按 `R` 换弹。被敌人贴身攻击会扣血，血量归零则失败。

> Windows 下如果颜色显示异常，先执行 `chcp 65001` 再运行程序；建议使用 Windows Terminal 或较新的 PowerShell。

## 编译与运行

### 方式一：一条命令（需要 g++ / MinGW-w64）

```bash
g++ -std=c++17 -O2 -Wall -Wextra src/main.cpp src/game.cpp src/input.cpp -o console_fps
./console_fps
```

Windows 上可以直接双击 `build.bat`，生成的 `console_fps.exe` 同目录运行。

### 方式二：CMake

```bash
cmake -S . -B build
cmake --build build
./build/console_fps
```

### 方式三：Makefile（Linux / macOS / MinGW）

```bash
make
./console_fps
```

## 项目结构

```
console-fps/
├── src/
│   ├── main.cpp     # 程序入口
│   ├── game.hpp     # Game 类声明：地图、玩家、敌人、渲染缓冲
│   ├── game.cpp     # 游戏逻辑、光线投射渲染、精灵绘制、HUD
│   ├── input.hpp    # 跨平台输入接口
│   └── input.cpp    # Windows GetAsyncKeyState / POSIX termios 实现
├── graphics/        # Windows 图形版（Win32 GDI，彩色贴图）
│   ├── main.cpp
│   ├── README.md
│   ├── preview.bmp
│   ├── CMakeLists.txt
│   └── build.bat
├── CMakeLists.txt
├── Makefile
├── build.bat
├── .gitignore
└── README.md
```

## 设计要点（写作业可以写进报告）

1. **DDA 光线投射**：对屏幕每一列发射一条射线，用数字微分分析器（Digital Differential Analyzer）逐步跨过网格，直到撞墙；用射线与相机的夹角修正鱼眼 distortion，得到墙面高度并逐列绘制。
2. **程序化贴图**：在墙上计算命中点横向坐标 `wallX`，把它映射成 16×16 纹理坐标；`sampleTexture()` 按砖缝、石块噪声、金属铆钉、木板条纹生成不同字符，`wallColor()` 按字符密度与墙面朝向选择 ANSI 颜色，实现"贴图"效果而无需任何图片文件。
3. **地板/天花板反投影**：对每一行用 `rowDistance = (0.5 * viewHeight) / p` 反推世界坐标，逐像素采样棋盘地板纹理与稀疏天花板纹理，得到近大远小的透视地面。
4. **深度缓冲**：每列记录最近墙面的距离 `zBuffer`；绘制敌人精灵时逐像素比较深度，实现"墙挡住敌人"的正确遮挡关系。
5. **精灵投影与动画**：把敌人相对玩家的坐标变换到相机空间，按深度缩放两帧 9×9 ASCII 人形图案，并用时间取模产生行走动画。
6. **跨平台输入**：Windows 用 `GetAsyncKeyState` 轮询；Linux/macOS 用 `termios` 原始模式非阻塞读取按键，并模拟按住状态。
7. **终端渲染**：维护一个 80×24 的字符缓冲区，只在颜色变化时输出 ANSI 色码，用 `\x1b[H` 回退光标重绘整帧，避免闪烁。
8. **游戏循环**：基于 `std::chrono` 计算帧间隔 `dt`，移动速度与时间挂钩，保证不同帧率下手感一致；主循环约 30 FPS。

## 提交到 GitHub

在项目目录下执行：

```bash
git init
git add .
git commit -m "Add console FPS game"
git branch -M main
git remote add origin https://github.com/<你的用户名>/<仓库名>.git
git push -u origin main
```

提交前请确认 `.gitignore` 已排除 `*.exe` 和 `build/` 等编译产物。

## 许可

本项目可自由用于课程学习与个人练习。
