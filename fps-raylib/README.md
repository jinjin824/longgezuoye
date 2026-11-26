# 靶场突击 · C / raylib 版

一个用 **C 语言 + raylib** 实现的 3D 第一人称射击小游戏，与仓库中已有的 C++ 控制台版项目相互独立。

本目录为**新增内容**，仓库中原有文件（`src/`、`graphics/`、`README.md`、`CMakeLists.txt`、`Makefile`、根目录 `build.bat` 等）均未改动。

## 玩法

第一人称靶场：60 秒内射击随机出现的红靶（10 分）与金靶（30 分），连击有分数加成，打空需换弹。支持 WASD 移动、鼠标视角、左键射击、R 换弹、滚轮/Q/数字键切换武器、Esc 暂停。

## 编译

需要 MinGW-w64（gcc）与 raylib 5.x。

```bash
gcc fps-game.c -o fps-game.exe -I<raylib>/include -L<raylib>/lib -static -lraylib -lopengl32 -lgdi32 -lwinmm -lm
```

Windows 下也可直接双击本目录的 `build.bat`（自动探测 `C:\raylib` 或脚本旁的 `raylib` 目录）。

运行：`fps-game.exe`；可选传入模型文件作为第三把武器：`fps-game.exe gun.glb`。
