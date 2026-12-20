# 基于工业相机的图像矫正调节系统

基于 **Qt 6 + OpenCV 4.6 + 海康 MVS SDK（C++17）** 开发的工业相机上位机软件，支持 GigE / USB 工业相机与无硬件虚拟相机的实时采集、在线参数调节、棋盘格相机标定、实时镜头畸变矫正、软件侧图像增强以及多类配置文件持久化管理。

---

## 一、核心功能一览

软件采用统一接口的分层架构，对应 **相机控制、图像显示、参数调节、图像矫正与调节、配置管理** 五大功能模块：

### 1. 相机控制模块（`ControlWidget` + `CameraInterface` + `CameraFactory`）
- **多协议枚举与接入**：支持海康 GigE 网口与 USB 工业相机枚举（兼容 `Hikrobot` / `Hikvision` 厂商标识），同时内置 `VirtualCamera` 虚拟相机便于无硬件调试。
- **生命周期管理**：一键枚举、连接/断连、多相机切换、拉流异常保护（拔线超时告警、停流失败仍可安全断连释放句柄）。
- **可扩展相机框架**：通过 `CameraInterface`（17 个纯虚接口）+ `CameraFactory` 工厂注册表 + `CameraContext` 序列号路由解耦上层界面与具体厂商 SDK。

### 2. 实时图像显示模块（`ViewWidget` + `AcquireImageProcess` + `GraphicsView`）
- **跨线程图像链路**：SDK 回调线程写入线程安全双队列（`CameraImageQueue`，满帧丢最旧不阻塞回调）→ 工作线程 `AcquireImageProcess` 取帧并执行图像处理管线 → 信号槽推送至 UI 显示。
- **交互式视觉窗口**：支持滚轮缩放、拖拽平移、双击自适应居中（连续拉流时保持用户缩放比例，仅在图像分辨率变化时重新自适应）、棋盘格背景以及鼠标悬停实时读取像素坐标与 RGB 值。
- **对比显示**：支持「仅显示处理结果」与「原图与矫正并排对比（`Original | Corrected`）」实时切换。

### 3. 相机参数在线调节模块（`ParamWidget`）
- **数据驱动参数树**：基于 Qt Model / View / Delegate（`CameraParamModel` / `CameraParamDelegate`）按 5 个分组展示 37 项工业相机参数（`DeviceControl`、`ImageFormatControl`、`AcquisitionControl`、`AnalogControl`、`UserSetControl`），覆盖 `Int`、`Double`、`Enum`、`Bool`、`Cmd`、`String` 六种自定义编辑控件。
- **拉流态在线调参**：拉流过程中参数树保持可用，实时查询 SDK 节点访问模式——流结构类参数（如 `Width`、`Height`、`PixelFormat`、`AcquisitionStop` 等）自动切换为**只读灰显**，曝光（`ExposureTime`）、增益（`Gain`）、黑电平（`BlackLevel`）等参数支持**边看画面边在线调节**，修改立即下发。
- **联动刷新与参数注释**：修改 `Bool`/`Enum`/`Cmd` 类参数后自动刷新依赖节点的读写权限与取值；底部只读注释栏实时显示当前选中参数的中文说明；刷新按钮可随时从相机重读最新参数。

### 4. 图像矫正与软件调节模块（`ImageProcess` + `CorrectionWidget`）
纯 C++17 + OpenCV 实现的独立算法后端（无 Qt 界面依赖），兼容 8 位单通道灰度（`Mono8` / `CV_8UC1`）与彩色图像（`CV_8UC3` / `CV_8UC4`）：
- **棋盘格相机标定（`CameraCalibrator`）**：
  - 可配置棋盘格内角点行列数（默认 `9×6`）及单格物理边长（默认 `20.0 mm`）；
  - 支持从实时画面「采集当前帧」或「批量导入本地标定图」（支持中文路径），自动完成角点检测、`cornerSubPix` 亚像素细化并在画面预览角点标注；
  - 基于张正友标定法（`cv::calibrateCamera`）求解内参矩阵与畸变系数，显式计算全局及单视图 RMS 重投影误差并提示是否满足 `≤ 0.5 px` 指标。
- **实时镜头畸变矫正（`DistortionCorrector`）**：
  - 标定完成或加载标定文件后，使用 `cv::getOptimalNewCameraMatrix` + `cv::initUndistortRectifyMap(CV_16SC2)` 预计算查找映射表，拉流时每帧仅执行 `cv::remap`；
  - 支持调节裁剪系数 `Alpha`（`0.00` 裁剪黑边 ~ `1.00` 保留全视野）以及分辨率变更自适应重算映射表。
- **软件侧图像调节（`ImageAdjuster`）**：
  - 支持亮度（`-100 ~ +100`）、对比度（`0.20 ~ 3.00`）、Gamma（`0.20 ~ 3.00`）联合 256 级查找表（`cv::LUT`）单次高速映射；
  - 支持 CLAHE 局部自适应直方图均衡（彩色图在 YCrCb 亮度通道处理防偏色）；
  - 拖动滑块或勾选 CLAHE 自动启用调节并实时预览，支持一键复位与单帧处理耗时显示。

### 5. 配置管理模块
- **相机硬件配置**：支持导出与导入海康 `.mfs` 相机配置文件（虚拟相机支持 JSON 配置）；导入后自动触发 `CAMERA_CONFIG_LOADED` 通知并刷新参数树。
- **标定参数持久化**：支持以 OpenCV `FileStorage`（`.yml` / `.xml`）格式保存与加载相机内参、畸变系数、标定分辨率与重投影误差，供下次开机直接加载矫正。
- **软件调节参数持久化**：支持将亮度、对比度、Gamma、CLAHE 开关保存为 `.yml` / `.xml` 配置文件并一键恢复。

---

## 二、系统架构与目录结构

```text
MainWindow（主窗口 + 状态栏）
 ├── ControlWidget     ── 枚举 / 连接 / 切换 / .mfs 配置管理 ──┐
 ├── ViewWidget        ── GraphicsView + AcquireImageProcess ──┼── ListenerManger（观察者事件总线）
 ├── ParamWidget       ── 37 项参数树（MVD + 在线权限刷新） ────┤
 └── CorrectionWidget  ── 棋盘格标定 / 畸变矫正 / 软件调节 ────┘
          │                                 │
          ▼                                 ▼
   CameraContext（单例路由）        ImagePipeline（线程安全管线）
     ├── HikCamera（MVS SDK）         ├── CameraCalibrator（张正友标定）
     └── VirtualCamera（模拟相机）     ├── DistortionCorrector（映射表 remap）
                                      └── ImageAdjuster（256 级 LUT + CLAHE）
```

```text
src/
├─ ChongMingGUI/
│  ├─ ChongMingGUI.pro         # qmake 工程文件（C++17 / Qt6 / OpenCV 4.6 / MVS SDK）
│  ├─ main.cpp / mainwindow.*  # 程序入口与主界面组装
│  ├─ Listener.*               # 位掩码观察者事件总管
│  ├─ CameraInterface/         # 相机抽象接口、图像双队列、上下文、参数与错误码定义
│  ├─ CameraFactory/           # 品牌工厂、HikCamera（海康 MVS）、VirtualCamera
│  ├─ ParseUiJson/             # 虚拟相机 JSON 参数表解析
│  ├─ ImageProcess/            # 纯 C++/OpenCV 算法后端（标定 / 去畸变 / 图像调节 / 管线）
│  ├─ ControlWidget/           # 左侧控制条与相机列表界面
│  ├─ ParamWidget/             # 右侧「相机参数」页签（Model/Item/Delegate + 6 种编辑器）
│  ├─ CorrectionWidget/        # 右侧「图像矫正与调节」页签界面
│  ├─ ViewWidget/              # 中间视觉视图与取图工作线程
│  ├─ LoadingDialog/           # 枚举加载动画框
│  ├─ Utils/                   # cv::Mat 与 QImage 互转工具
│  ├─ AppStyle/ / Icon/ / Resource/ # QSS 样式表与资源文件
└─ bin/                        # 编译产物（ChongMingGUI.exe）与运行时 DLL
```

---

## 三、操作使用流程

1. **连接与拉流**：点击左上角「枚举」图标 → 在相机列表选中目标相机（如 `Hikvision(00D19734089)` 或 `VirtualCamera(Vir123456)`）→ 点击「连接」→ 点击中间画面左下角蓝色播放按钮（▶）开始实时拉流。
2. **在线调参**：在右侧「相机参数」页签中直接编辑未灰显参数（如 `ExposureTime`、`Gain`），画面实时响应；调好后可用左上角导出/导入图标保存与加载 `.mfs` 配置。
3. **相机标定与畸变矫正**：切换到右侧「图像矫正与调节」页签 → 设置棋盘格内角点行列数与格长 → 从不同角度多次点击「采集当前帧」（或点击「导入标定图...」）→ 点击「开始标定」查看重投影误差 → 勾选「启用实时畸变矫正」，可切换「原图与矫正并排对比」直观查看效果，并点击「保存标定...」存档。
4. **软件图像调节**：拖动亮度、对比度、Gamma 滑块或勾选 CLAHE，画面即时更新，支持「保存调节... / 加载调节... / 复位」。

---

## 四、开发环境与编译

| 组件 | 当前工程配置 |
|------|-------------|
| 语言标准 | C++17 |
| Qt | Qt 6.11.2（MSVC2022 64-bit Kit，不可用 MinGW） |
| OpenCV | OpenCV 4.6.0（`D:/QT6/opencv-4.6.0/opencv/build`） |
| 相机 SDK | 海康 MVS SDK（`D:/Program Files/MVS/Development`） |

使用 Qt Creator 打开 [src/ChongMingGUI/ChongMingGUI.pro](src/ChongMingGUI/ChongMingGUI.pro)，选择 `Desktop Qt 6.11.2 MSVC2022 64bit` Kit 构建，生成的可执行文件位于 `src/bin/ChongMingGUI.exe`。

---

## 五、实测与自动化验证结果

- **离线自动化自测**（虚拟相机 + 假海康 SDK 故障注入 + 真实 SDK 链接）：
  - 假 SDK 构建：**19/19 用例、159/159 断言通过**（含 100 轮连接-拉流-重枚举压测、停流失败断连、拉流在线调参、配置导入刷新）；
  - 真实 SDK 构建：**13/13 用例、123/123 断言通过**；
  - 12 姿态合成桶形畸变棋盘格标定 RMS 重投影误差：**`0.1437 px`**（满足 `≤ 0.5 px`）。
- **海康真机实测**（`MV-CA060-11GM`，`3072×2048 Mono8`，序列号 `00D19734089`）：
  - 全链路联调 **26/26 项检查通过**，零报错；
  - 拉流在线调曝光参数写入耗时 **`29 ms`**，端到端 2 帧画面更新耗时 **`138 ms`**（满足 `≤ 0.5 s`）；
  - `3072×2048` 实拍帧同时开启 `remap` 畸变矫正 + LUT 亮度/对比度/Gamma 平均耗时 **`61.9 ms/帧`**（Debug 未优化版本，直通原图约 `~2 ms/帧`）。
