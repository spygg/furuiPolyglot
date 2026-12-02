# 福瑞法语 (furuiFrench)

一款基于 Qt 6 / QML 的法语学习工具，界面风格参考 CGTN FRANÇAIS，支持 Windows 桌面与 Android。

## 功能

- **新闻阅读**：CGTN / France 24 法语频道实时新闻，图片 + 热榜（Les plus lus）
- **点词翻译**：新闻正文点击查词、逐句翻译，边读新闻边学法语
- **电视 / 广播**：法语 TV 直播与 Radio 电台，支持后台播放
- **自动更新**：GitHub Releases 检查新版本，多镜像回退（raw.githubusercontent / jsdelivr / gh-proxy 等），Android 端支持应用内下载安装 APK

## 下载

前往 [Releases](https://github.com/spygg/furuifrench/releases) 页面：

- Windows：`FuruiFrench-windows-x64.zip`（解压即用）
- Android：`FuruiFrench-android-arm64-v8a.apk`（需允许安装未知来源应用）

## 从源码构建

依赖：Qt 6.11.1（含 Multimedia / SVG / TextToSpeech）、CMake ≥ 3.25、Ninja、编译器
（Windows 用 Qt 自带的 MinGW 13.1）。

脚本会自动在常见位置找 Qt（`%QTDIR%`、`D:\software\Qt`、`C:\Qt`、`~/Qt`），找不到时用
`--qt <dir>` 指定。所有产物统一输出到 `bin_<平台>` 目录。

### 一键构建

```bat
rem Windows：桌面 + Android
src\scripts\build_all.bat
```

```bash
# Linux / macOS：自动按平台分发
bash src/scripts/build_all.sh
```

### Windows 桌面

```bat
src\scripts\build_windows.bat
```

产物：`bin_windows\`（exe + 完整 Qt 运行时，可直接运行）与
`bin_windows\FuruiFrench-windows-x64.zip`（发布包）。

参数：`--qt <dir>`、`--mingw <dir>`、`--debug`、`--clean`、`--no-deploy`（只编译）、
`--no-zip`。

### Android (arm64-v8a)

```bat
src\scripts\build_android.bat
```

产物：
- `bin_android\FuruiFrench-android-arm64-v8a-unsigned.apk`（androiddeployqt 原始产出）
- `bin_android\FuruiFrench-android-arm64-v8a.apk`（zipalign + apksigner 签名）

需要 Android SDK（platform-tools / build-tools）、NDK 27.x、JDK 17+。
参数：`--qt <dir>`、`--sdk <dir>`、`--ndk <dir>`、`--no-sign`、`--clean`。

### Linux

```bash
bash src/scripts/build_linux.sh
```

产物：`bin_linux/FuruiFrench-linux-x86_64.AppImage`（自包含，解压即用）。
需要 Qt 6 运行依赖（`libpulse-dev`、`libxcb-*` 等，见 `release.yml`）。
参数：`--qt <dir>`、`--clean`、`--no-appimage`（只产裸二进制）。

### macOS

```bash
bash src/scripts/build_macos.sh
```

产物：`bin_macos/FuruiFrench.app` 与 `bin_macos/FuruiFrench-macos-x86_64.zip`。
参数：`--qt <dir>`、`--clean`、`--no-zip`、`--no-deploy`。

## 项目结构

```
src/
  core/       业务核心（HttpClient / UpdateChecker / AppSettings / Logger ...）
  ui/qml/     QML 界面（手机端适配）
  platform/   平台层（android-qt6: Manifest / Activity / UpdateInstaller）
  scripts/    构建脚本
  version.json  客户端版本清单（自动更新用）
.github/workflows/  tag 推送时自动打包 Windows / Android 发布产物
```

## License

[MIT](LICENSE)
