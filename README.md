# 机器人拍照与图片上传（HarmonyOS 应用）

本分支提供一个运行在华为鸿蒙设备上的图片选择与上传应用，面向机器人携带手机或其他 HarmonyOS 终端完成现场拍照、选图，并把照片交给后端视觉、识别或存档服务的场景。

> 当前分支是带界面的图片上传端。`native-server` 分支则是通过 HTTP 远程触发设备拍照的原生服务；两者的接口不同，不能直接互相连接。详见[分支关系](#与-native-server-分支的关系)。

## 功能

- 使用系统 `PhotoPickerComponent` 浏览相册。
- 从照片选择器进入相机拍照。
- 每次最多选择并上传一张图片。
- 在应用内配置完整的 HTTP/HTTPS Endpoint。
- 使用 Preferences 保存 Endpoint，应用下次启动时自动恢复。
- 将图片文件读入内存，并通过 HTTP POST 发送原始图片字节。
- 上传期间显示加载遮罩，并暂时禁用上传和 Endpoint 设置按钮，避免重复操作。
- 通过 Toast 提示 Endpoint、图片读取和网络请求错误。

## 工作流程

```text
操作人员
  ├─ 设置图片接收服务的 Endpoint
  └─ 拍摄新照片或从相册选择一张图片
              │
              ▼
       HarmonyOS 图片上传应用
  读取所选 URI 对应的完整图片文件
              │
              ▼ HTTP POST（原始图片字节）
       独立部署的图片接收服务
  保存图片，并继续执行识别、分析或归档
```

实际操作顺序如下：

1. 启动应用，点击底部的“设定 Endpoint”。
2. 输入图片接收服务的完整 URL，例如 `http://192.168.1.100:8080/upload`，点击“确定”。
3. 在照片选择器中进入相机拍照，或从相册选择已有图片。
4. 确认只选中一张图片，然后点击“上传”。
5. 等待“上传中...”遮罩消失。出现错误 Toast 时，按[常见问题](#常见问题)排查。

## HTTP 交互约定

应用调用 `@kit.NetworkKit` 的 `http.request()` 上传图片，当前协议如下：

| 项目 | 当前行为 |
| --- | --- |
| URL | 用户配置的完整 Endpoint；仅检查是否以 `http://` 或 `https://` 开头 |
| 方法 | `POST` |
| 请求体 | 所选图片的完整原始字节，即 ArkTS `ArrayBuffer` |
| 图片数量 | 每次 1 张 |
| 表单编码 | 不使用 `multipart/form-data`，没有文件字段名和文件名 |
| 请求头 | 应用未显式设置 `Content-Type`、鉴权信息或业务元数据 |
| 响应处理 | 等待请求结束，但未解析响应正文，也未将 HTTP 业务状态展示给用户 |

接收端应直接读取整个 HTTP 请求体，并根据业务约定或文件内容识别图片格式。不要按普通文件上传表单查找 `file` 字段，否则会得到空值。

下面的请求仅用于说明请求体语义；`curl` 的默认请求头不一定与 HarmonyOS HTTP 栈完全相同：

```bash
curl --data-binary @test.jpg http://192.168.1.100:8080/upload
```

对应的简化报文形态为：

```http
POST /upload HTTP/1.1
Host: 192.168.1.100:8080
Content-Length: <图片字节数>

<图片原始字节>
```

## 开发环境与构建

### 环境要求

- DevEco Studio，以及能够提供本工程目标 API 的 HarmonyOS SDK。
- 工程当前的 `targetSdkVersion` 和 `compatibleSdkVersion` 均为 `6.0.2(22)`。
- HarmonyOS 手机设备；`module.json5` 中的 `deviceTypes` 当前只声明了 `phone`。
- 可用的开发者证书和签名配置。
- 设备能够通过网络访问图片接收服务。

### 构建和运行

1. 切换到应用分支：

   ```bash
   git switch main
   ```

2. 在 DevEco Studio 中打开仓库根目录，等待工程同步完成。
3. 确认 SDK 中已安装与 `6.0.2(22)` 匹配的 HarmonyOS SDK。
4. 在 DevEco Studio 的签名配置中选择或创建自己的证书、Profile 和密钥材料。
5. 选择 `entry` 模块以及 `default` 产品/目标，执行 Build 或直接 Run。
6. 选择已连接的 HarmonyOS 手机，将应用安装并启动。

仓库中的签名配置可能包含原开发环境的本机路径，不能直接用于其他开发机。请使用自己的签名配置，不要把个人证书、密钥或口令提交到公共仓库。

应用已在 `entry/src/main/module.json5` 中声明网络权限：

```text
ohos.permission.INTERNET
```

## Endpoint 配置建议

- Endpoint 必须包含协议、主机、端口和实际接收路径，例如 `https://photo.example.com/api/upload`。
- 使用局域网 IP 时，先确认 HarmonyOS 设备与服务器网络互通，且服务监听的不是仅本机可见的 `127.0.0.1`。
- 服务端应限制请求体大小，并校验收到的数据确实是允许的图片格式。
- 生产环境建议使用 HTTPS，并在应用和接收端扩展鉴权、设备标识、任务编号、时间戳及完整性校验。
- Endpoint 会通过 Preferences 持久化；修改后需要在对话框中点击“确定”才会保存。

## 与 `native-server` 分支的关系

两个分支都服务于机器人拍照场景，但提供的是不同能力：

| 分支 | 角色 | 接口方向 | HTTP 约定 |
| --- | --- | --- | --- |
| `main` | HarmonyOS 图片选择与上传应用 | 设备向图片接收服务发送照片 | 向用户配置的 URL 发送 POST 原始图片字节 |
| `native-server` | HarmonyOS/OpenHarmony 设备侧拍照触发服务 | 控制端向设备发送拍照命令 | 接收 `GET /trigger`，不接收图片内容 |

因此，不能直接把 `main` 的 Endpoint 配置成 `http://<设备IP>:8888/trigger`。如果需要形成“远程触发拍照后自动上传”的完整链路，还需要新增任务关联、照片发现和上传协议；当前仓库未实现这部分集成。

查看原生服务分支：

```bash
git switch native-server
```

## 已知限制与安全建议

- 一次只能选择一张图片。
- 图片会被完整读入内存；大图片可能增加内存占用或导致读取失败。
- 当前没有压缩、缩放、断点续传、失败重试、取消上传和百分比进度。
- 当前未显式设置上传超时、图片 MIME 类型、文件名和业务字段。
- 当前不会显示“上传成功”提示，也不会解析服务端业务响应；遮罩消失只表示请求流程已经结束。
- 应用没有内置身份认证。不要在不可信网络中使用无鉴权的 HTTP Endpoint。
- HTTPS 证书、服务端鉴权和数据留存策略应由实际部署环境统一配置。

## 常见问题

### 提示“Endpoint 格式不正确”

确认地址以 `http://` 或 `https://` 开头。当前实现只做此前缀检查，仍需自行保证主机、端口和路径有效。

### 提示“请选择一张图片”

确保照片选择器中恰好有一张图片处于选中状态。只打开图片预览并不等于选中图片。

### 提示图片读取失败

错误 Toast 会包含系统错误码。检查所选 URI 是否仍然有效、文件是否已被删除，以及应用是否能通过系统照片选择器读取该资源。

### 提示 HTTP 请求失败

按以下顺序检查：

1. HarmonyOS 设备能否访问 Endpoint 的主机和端口。
2. 接收服务是否已经启动并监听外部网卡。
3. 防火墙、代理、DNS 和 TLS 证书是否正常。
4. DevEco Studio 日志中 `HTTP request failed` 后的系统错误码。

### 接收端没有取得上传文件

本应用发送的是请求体原始字节，不是 `multipart/form-data`。接收端必须读取原始 Body，不能只读取名为 `file` 的表单字段。

### 遮罩消失，但后端没有产生业务结果

当前代码没有检查或展示 HTTP 响应码和响应正文。检查接收端访问日志和业务日志，确认请求是否到达、图片是否通过校验，以及后续处理是否成功。

## 目录结构

```text
.
├── AppScope/                                  # 应用级配置与资源
├── entry/
│   └── src/main/
│       ├── ets/
│       │   ├── entryability/EntryAbility.ets # 应用入口 Ability
│       │   └── pages/Index.ets               # 选图、Endpoint 配置和上传逻辑
│       ├── module.json5                       # 模块、设备类型和网络权限
│       └── resources/                         # 页面资源
├── build-profile.json5                        # 产品、SDK 和签名构建配置
└── oh-package.json5                           # 工程依赖配置
```
