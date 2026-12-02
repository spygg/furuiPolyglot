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

依赖：Qt 6.11+（含 Multimedia / SVG）、CMake、Ninja。

### Windows 桌面

```bat
qt-cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -G Ninja
cmake --build build-release
build-release\src\FuruiFrench.exe
```

### Android (arm64-v8a)

```bat
src\scripts\build_android.bat
rem 产物: bin-android\FuruiFrench-android-arm64-v8a.apk
```

需要 Android SDK（platform-tools / build-tools）、NDK 27.x、JDK 17+。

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
