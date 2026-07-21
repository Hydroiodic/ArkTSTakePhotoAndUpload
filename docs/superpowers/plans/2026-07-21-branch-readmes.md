# Branch README Documentation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为 `main` 和 `native-server` 分支分别创建一份可独立使用的中文实操 README。

**Architecture:** 每个分支只在仓库根目录创建 `README.md`，内容以该分支源码为唯一事实来源。`main` 文档面向 HarmonyOS 应用的构建、配置和图片上传，`native-server` 文档面向原生服务的交叉编译、部署、拍照触发接口及设备适配。

**Tech Stack:** Markdown、ArkTS/HarmonyOS SDK 6.0.2(22)、C11、CMake 3.16、OpenHarmony Native Toolchain、HTTP、HDC。

## Global Constraints

- 文档使用简体中文，命令、路径、源码标识符和 HTTP 报文保持原始形式。
- 只写源码和工程配置能够证实的行为，不推测具体设备型号、后台托管方案或图片接收端实现。
- 两份 README 均可在对应分支独立阅读。
- 明确指出 `main` 的 POST 图片上传与 `native-server` 的 GET 拍照触发当前不能直接对接。
- 不复制 `build-profile.json5` 中的本机签名路径或签名材料，引导使用者配置自己的签名。
- 对删除照片、固定触控坐标、运行权限、无认证监听等风险使用醒目标记。

---

### Task 1: `main` 分支 HarmonyOS 应用 README

**Files:**
- Create: `README.md`
- Verify against: `entry/src/main/ets/pages/Index.ets`
- Verify against: `entry/src/main/module.json5`
- Verify against: `build-profile.json5`

**Interfaces:**
- Consumes: `PhotoPickerComponent` 的单图选择、拍照入口、Preferences 中的 `upload_url` 和 `http.request()` 上传行为。
- Produces: 一份说明应用操作、HTTP 上传契约、DevEco Studio 构建安装、限制及排障的根目录文档。

- [x] **Step 1: 核对应用事实**

Run:

```bash
rg -n "maxSelectNumber|isPhotoTakingSupported|upload_url|RequestMethod.POST|extraData|INTERNET|targetSdkVersion|compatibleSdkVersion" entry build-profile.json5
```

Expected: 确认单图上限为 `1`、支持拍照、Endpoint 持久化键为 `upload_url`、上传方法为 POST、请求体为图片 `ArrayBuffer`、声明网络权限，目标和兼容 SDK 均为 `6.0.2(22)`。

- [x] **Step 2: 创建应用 README**

Create `README.md` with these exact sections and facts:

```markdown
# 机器人拍照与图片上传（HarmonyOS 应用）
## 项目背景
## 功能
## 工作流程
## HTTP 交互约定
## 开发环境与构建
## 使用方法
## 与 native-server 分支的关系
## 已知限制与安全建议
## 常见问题
## 目录结构
```

内容必须包含：系统相册与相机入口、最多一张图片、Preferences 保存 Endpoint、POST 原始图片字节而非 `multipart/form-data`、SDK `6.0.2(22)`、使用开发者自己的签名、DevEco Studio 构建安装步骤、Endpoint 示例、网络权限、当前实现边界以及排障方法。

- [x] **Step 3: 校验 README 内容和 Markdown**

Run:

```bash
rg -n "POST|ArrayBuffer|multipart/form-data|6\.0\.2\(22\)|native-server|GET /trigger|ohos.permission.INTERNET" README.md
git diff --check
```

Expected: 所有关键事实均能检索到，`git diff --check` 无输出且退出码为 `0`。

- [x] **Step 4: 提交 `main` 文档**

```bash
git add README.md docs/superpowers/plans/2026-07-21-branch-readmes.md
git commit -m "docs: add HarmonyOS app README"
```

Expected: 提交成功，工作区干净。

### Task 2: `native-server` 分支原生服务 README

**Files:**
- Create: `README.md`
- Verify against: `src/server.c`
- Verify against: `CMakeLists.txt`

**Interfaces:**
- Consumes: `GET /trigger`、端口 `8888`、`/bin/uinput` 拍照序列、文件锁和日志行为。
- Produces: 一份说明交叉编译、部署、HTTP 调用、固定设备参数、风险和排障的根目录文档。

- [x] **Step 1: 切换分支并核对服务事实**

Run:

```bash
git switch native-server
rg -n "LISTEN_PORT|LOCK_PATH|LOG_PATH|CAMERA_DIR|UINPUT_PATH|run_uinput|sleep\(|GET|/trigger|send_response" src/server.c
```

Expected: 确认端口 `8888`、固定路径、触控坐标、按键 `17`、等待时间、仅支持 GET `/trigger` 及 `200/400/404/405/500` 响应。

- [x] **Step 2: 创建原生服务 README**

Create `README.md` with these exact sections and facts:

```markdown
# 机器人拍照触发服务（OpenHarmony Native）
## 项目背景
## 功能
## 工作流程
## 当前设备参数
## 编译
## 部署与启动
## HTTP 接口
## 日志与状态
## 与 main 分支的关系
## 风险与适配
## 常见问题
## 目录结构
```

内容必须包含：端口 `8888`、GET `/trigger`、异步 worker、`flock` 防并发、相机目录清理、触控坐标和等待时间、CMake 交叉编译命令、HDC 部署示例、所有响应状态、固定文件路径、运行权限、删除警告、重新标定要求、无认证/TLS 风险和排障方法。

- [x] **Step 3: 校验 README 内容和 Markdown**

Run:

```bash
rg -n "8888|GET /trigger|/data/photo_server\.log|/data/take_photo\.lock|/bin/uinput|155.*400|1075.*2420|425.*2650|删除|无鉴权|POST" README.md
git diff --check
```

Expected: 所有关键事实和风险均能检索到，`git diff --check` 无输出且退出码为 `0`。

- [x] **Step 4: 提交 `native-server` 文档**

```bash
git add README.md
git commit -m "docs: add native photo server README"
```

Expected: 提交成功，工作区干净。

### Task 3: 跨分支最终核验

**Files:**
- Verify: `main:README.md`
- Verify: `native-server:README.md`

**Interfaces:**
- Consumes: 两个分支已提交的 README。
- Produces: 分支提交状态、文档存在性和交互协议一致性的最终证据。

- [x] **Step 1: 检查两个分支文档和提交**

Run:

```bash
git show main:README.md >/dev/null
git show native-server:README.md >/dev/null
git log -3 --oneline --decorate main
git log -2 --oneline --decorate native-server
git status --short --branch
```

Expected: 两个 `git show` 命令成功；两个分支各含对应文档提交；当前 `native-server` 工作区干净。

- [x] **Step 2: 交叉检查协议说明**

Run:

```bash
git show main:README.md | rg "POST|GET /trigger|不能直接"
git show native-server:README.md | rg "GET /trigger|POST|不能"
```

Expected: 两份文档都明确区分图片上传与拍照触发协议。
