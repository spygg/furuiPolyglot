# 福瑞外语 (FuruiPolyglot)

一款基于 Qt 6 / QML 的多语种学习工具，界面风格参考 CGTN，支持 Windows 桌面与 Android。

可选学习语言：**法语 · 英语 · 西班牙语 · 阿拉伯语 · 俄语**（与 CGTN 官网语种一致）。
切换语言后，内置分级短文、本地词库、朗读发音与新闻源会一起切换，生词本也按语种分开保存。

## 功能

- **多语种切换**：设置里一键切换学习语言，报头字标、词库、发音人、新闻源同步跟随
- **每日阅读**：法语走 franceinfo 头条实时新闻（列表里是标题 + 导语，打开后按需抓全文，逐段翻译/朗读）；其它语种是分级短文（A1–B2）双语对照，重点词汇逐条列出声标与释义，阅读进度自动保存
- **名著阅读**：内置 8 本公版名著（法语：《小王子》《八十天环游地球》《老实人》《磨坊书简》；英语：《爱丽丝梦游仙境》《福尔摩斯探案集》《傲慢与偏见》《金银岛》），按章节分段落阅读，段落滑入视口时才按需补译文，可逐段朗读
- **在线书库**：随包 Gutenberg 目录（法语全量 + 英语小说，约 2.9 万条）离线即时搜索，一键下载正文进本地书库；也支持导入自己的 txt / md
- **新闻阅读**：CGTN / France 24 等对应语种实时新闻，图片 + 热榜（Les plus lus）
- **自定义 RSS**：设置里可增删阅读源（默认 france24 全站 / 文化 / 法国国内），加一条立刻进阅读页
- **点词翻译**：正文点词查义（本地词库优先、在线词典与机器翻译兜底）、逐句翻译
- **生词本**：按间隔重复（Leitner）安排复习，支持闪卡背诵与四选一测验，按语种独立保存
- **电视 / 广播 / 播客**：CGTN 直播、RFI Monde / BFM Radio / Europe 1 / RMC 法语电台与法语短播客（France Inter 日常专栏），支持后台播放、锁屏控制、多线路回退
- **发音**：调用系统语音合成，优先匹配当前学习语言的发音人，离线毫秒级响应
- **全面屏适配**：Android 边到边显示，系统栏深浅色跟随主题
- **前台常亮**：应用在前台阅读 / 听音频时屏幕保持常亮，切到后台自动恢复系统设置
- **自动更新**：GitHub Releases 检查新版本，多镜像回退，Android 端支持应用内下载安装 APK；下载期间挂 dataSync 前台服务 + WakeLock，切后台/锁屏也不断线，分块失败按断点原地重试（换镜像同样续传）

## 下载

前往 [Releases](https://github.com/spygg/FuruiPolyglot/releases) 页面：

- Windows：`FuruiFrench-windows-x64.zip`（解压即用）
- Android：`FuruiFrench-android-arm64-v8a.apk`（需允许安装未知来源应用）

> 产物文件名仍沿用 `FuruiFrench`，Android 包名现为 `com.polyglot`。
> 旧版 `cn.furui.french` 会作为独立应用保留，数据不会自动迁移。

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

## 多语种数据

| 内容 | 位置 |
|---|---|
| 语种列表与显示名 | `src/core/appsettings.cpp` |
| 各语种短文 / 离线新闻 / RSS 源 | `src/core/data/content_<code>.json` |
| 本地词典（法/英/西/阿/俄 → 中文） | `src/core/data/{fr,en,es,ar,ru}zh.json` |
| 法语初始内容（频道、视频、离线新闻） | `src/core/data/content.json` |
| 在线源（新闻 RSS / 每日阅读源） | `src/core/data/sources.json` |

新增语种需要：在 `AppSettings::supportedLanguages()` 注册、补一份
`content_<code>.json`（分级短文 / 离线新闻 / RSS 源）与对应词典，并在 `core.qrc` 里登记资源。

## 项目结构

```
src/
  core/       业务核心（HttpClient / UpdateChecker / AppSettings / Translator / Speech ...）
  ui/qml/     QML 界面（手机端适配）
  platform/   平台层（android-qt6: Manifest / Activity / UpdateInstaller）
  scripts/    构建脚本
  version.json  客户端版本清单（自动更新用）
.github/workflows/  tag 推送时自动打包 Windows / Android 发布产物
```

## License

[MIT](LICENSE)
