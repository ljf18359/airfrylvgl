# 空气炸锅 UI 项目介绍

## 1. 项目概述

本项目是一个**空气炸锅智能 UI 系统**，基于 **LVGL (Light and Versatile Graphics Library)** 图形库开发，运行在 **RT-Thread** 实时操作系统上。UI 由 **AiUIBuilder** (ArtInChip Technology 的 GUI 构建工具，v2.0.2) 生成界面框架，并通过自定义代码实现业务逻辑。

- **目标硬件**：ArtInChip 系列 MCU，800×480 分辨率显示屏
- **开发工具**：AiUIBuilder v2.0.2 (代码生成) + C 语言 (自定义逻辑)
- **运行时**：RT-Thread RTOS + LVGL v8
- **通信链路**：UART2 (19200-8-1-N) 与主控板双向通信
- **字体渲染**：FreeType + 阿里巴巴普惠体 (Alibaba-PuHuiTi-Heavy.ttf)

---

## 2. 系统架构

```
┌──────────────────────────────────────────────────────────────┐
│                        AiUIBuilder                           │
│  拖拽式 GUI 设计 → 自动生成 .c/.h 文件 (含弱符号事件钩子)      │
└──────────────────────┬───────────────────────────────────────┘
                       │ 生成代码
        ┌──────────────┼──────────────┐
        ▼              ▼              ▼
   ui_objects.h   main.c/Smart2.c   aic_lang.c/h
   (页面结构体)   working.c/...     (多语言系统)
        │              │              │
        └──────────────┼──────────────┘
                       │ #include
                       ▼
              ┌─────────────────┐
              │  custom/ 目录    │  ← 唯一可修改区域
              │  (自定义代码)    │
              └────────┬────────┘
                       │
      ┌────────────────┼────────────────┐
      ▼                ▼                ▼
  carousel 模块    working 模块      UART 模块
  (轮播+弹窗)     (倒计时+进度)     (串口通信)
      │                │                │
      └────────────────┼────────────────┘
                       ▼
                  RT-Thread
              (RTOS 内核 + 驱动)
```

### 2.1 代码分层

| 层级 | 目录/文件 | 说明 | 可修改 |
|------|-----------|------|--------|
| 生成层 | 根目录 `*.c` / `*.h` | AiUIBuilder 自动生成的屏幕文件和公共模块 | 否 |
| 自定义层 | `custom/*.c` / `custom/*.h` | 手势处理、业务逻辑、驱动封装 | 是 |
| 配置层 | `lv_conf_custom.h` | LVGL 配置覆盖 (色深/FreeType/监控开关) | 是 |
| 资源层 | `assets/font/`, `assets/image/` | 字体文件 + 图片资源 | 是 |

### 2.2 弱符号覆盖机制

AiUIBuilder 生成的代码中，所有自定义事件函数声明为 `__attribute__((weak))`：

```c
// Smart2.c (生成代码，不可修改)
void __attribute__((weak)) Smart2_huadong_custom_pressed(void) {}
```

在 `custom/` 目录中定义同名强符号即可覆盖，链接时自动替换：

```c
// smart2_carousel.c (自定义代码)
void Smart2_huadong_custom_pressed(void) {
    carousel_press();  // 手势处理逻辑
}
```

---

## 3. 页面结构与导航

### 3.1 页面树

```
power (开机LOGO)
  │ (点击)
  ▼
main (主页)
  ├── [智能食谱] ──► Smart2 (食物轮播页)
  │                   │ 点击卡片 → queren 弹窗 (温度/时间调节)
  │                   │ 点击"开始烹饪" → working
  │                   │ 点击"返回" → main
  │                   │
  ├── [手动模式] ──► (预留 MunualMode)
  │                   │
  └── [设置] ────► setmode (系统设置)
                    │ 亮度 / 音量 / 语言 / 单位 / 待机 / 恢复出厂
                    │ 点击"返回" → main
                    │
                    ▼
                 working (烹饪进行中)
                   │ 进度弧 + 倒计时 + 翻锅提醒
                   │ 点击"返回" → main (烹饪终止)
                   │
                   ◄── 异常跳转 ──► wuguo (无锅提示)
                   ◄── 异常跳转 ──► Err1 (NTC异常)
```

### 3.2 页面详细说明

#### power (开机画面)
- **文件**: `power.c`
- **功能**: 显示 EUPA 品牌 LOGO，点击进入主页
- **UI 元素**: 全屏图片 (EUPA.jpg)

#### main (主页)
- **文件**: `main.c`
- **功能**: 功能入口选择 + 实时时钟显示
- **UI 元素**:
  - 3 个图片按钮：智能食谱 (food1)、手动模式 (shou1)、设置 (set1)
  - 全局实时时钟: HH:MM:SS 数码管 (24h 制，12:00:00 起步，每秒自增)
  - 背景图片: beijingA.jpg

#### Smart2 (智能食谱轮播页)
- **文件**: `Smart2.c` + `custom/smart2_carousel.c`
- **功能**: 10 张食物卡片横向有界滑动轮播，选择后弹出温度/时间调节面板
- **UI 元素**:
  - 滑动容器 (huadong, 700×400)，含 10 张食物卡片 (ctr1~ctr10)
  - 每张卡片: 150×300 按钮 + 底部半透明标签 (显示食物名称)
  - 4 个 LED 位置指示器 (显示当前可见范围)
  - queren 确认弹窗: 温度滑块 (90~230℃) + 时间滑块 (1~60min)
  - "开始烹饪"按钮 (gotowork) + "返回"按钮 (out)
  - 背景图片: beijingB.jpg
- **10 种食物预设**:

| 卡片 | 食物 | 默认温度 | 默认时间 | 模式标签 |
|------|------|----------|----------|----------|
| ctr1 | 牛排 | 200℃ | 10 min | 牛排模式 |
| ctr2 | 薯条 | 200℃ | 15 min | 薯条模式 |
| ctr3 | 鸡翅 | 200℃ | 18 min | 鸡翅模式 |
| ctr4 | 土豆 | 200℃ | 25 min | 土豆模式 |
| ctr5 | 蔬菜 | 180℃ | 10 min | 蔬菜模式 |
| ctr6 | 披萨 | 190℃ | 8 min | 披萨模式 |
| ctr7 | 蛋糕 | 160℃ | 30 min | 蛋糕模式 |
| ctr8 | 烤鸡 | 200℃ | 30 min | 烤鸡模式 |
| ctr9 | 解冻 | 60℃ | 10 min | 解冻模式 |
| ctr10 | 鱼 | 180℃ | 12 min | 烤鱼模式 |

#### working (烹饪进行中)
- **文件**: `working.c` + `custom/working_custom.c`
- **功能**: 倒计时 + 进度弧 + 翻锅提醒 + 串口上报
- **UI 元素**:
  - "返回"按钮 (out)
  - 环形进度指示器: 蓝色轨道环 (15px) + 红色进度弧 (15px)
  - 尾端 LED 指示灯 (18×18, 跟随进度末端)
  - 数码管: MM:SS (分钟十位/个位 + 秒十位/个位)
  - 温度显示: TBai/TShi/TG + ℃
  - 模式标签 (50px 大字)
  - 状态提示 (tishi): "正在烹饪" → "请翻锅" → "工作结束"
  - 背景图片: beijingC.jpg
- **核心逻辑**:
  - 100ms 倒计时定时器 (十分之一秒精度)
  - 200ms TX 串口上报 (温度/时间/模式)
  - 翻锅提醒: 剩余时间 ≤ 1/3 时触发，3s 间隔蜂鸣 × 10 声
  - 工作结束: 倒计时归零，停止所有定时器

#### setmode (系统设置)
- **文件**: `setmode.c`
- **功能**: 6 项系统参数设置
- **UI 元素**:
  - 亮度: 开关 + 下拉 (高/中/低)
  - 音量: 开关 + 下拉 (大/中/小)
  - 语言: 开关 + 下拉 (中文/English)
  - 单位: 开关 + 下拉 (一片/两片/三片)
  - 待机时间: 开关 + 下拉 (10分钟/30分钟/60分钟)
  - 恢复出厂设置: 开关
  - "返回"按钮

#### wuguo (无锅提示)
- **文件**: `wuguo.c`
- **功能**: 全屏提示"请放锅"——当主控板检测到无锅时自动跳转
- **UI 元素**: 全屏图片 (wuguo.jpg)

#### Err1 (NTC 异常)
- **文件**: `Err1.c`
- **功能**: 全屏红色警示——当主控板检测到 NTC 传感器异常时自动跳转
- **UI 元素**: 全屏图片 (NTCerr.jpg)

---

## 4. 自定义模块详解

### 4.1 轮播模块 (smart2_carousel.c/h)

**版本**: v2.1.0

**核心功能**:
- 10 张食物卡片横向**有界滑动**（非循环），吸附点 7 个
- 手势支持: 拖拽所有卡片跟随 / 松手吸附最近整卡 / 点击弹出确认弹窗
- 滑动/点击判定: 位移 > 30px 视为滑动，≤ 30px 视为点击
- 吸附动画: 16ms 帧周期，缓出动画 (每帧走剩余距离 1/4)
- 选中边框: 按下即亮，同一时间只有一张卡片亮边框
- 4 个 LED 位置指示器: 反映当前可见范围

**手势事件流**:
```
PRESS → (位移>30px) → 拖拽模式 → RELEASE → 吸附动画 → 更新LED
                      → (位移≤30px) → CLICK → 弹出 queren 确认弹窗
```

**queren 确认弹窗**:
- 食物卡片点击后弹出，居中在滑动容器正中间
- 温度滑块: 90~230℃，5 度一格，四舍五入
- 时间滑块: 1~60 分钟
- 遮罩层铺满全屏，点击即关闭
- 切换到另一张卡片自动更新弹窗内容

### 4.2 烹饪模块 (working_custom.c/h)

**版本**: v3.4.0

**核心功能**:
- **倒计时**: 100ms 定时器 (十分之一秒内部精度)，支持测试加速
- **进度弧**: 2 层环 (蓝色轨道 + 红色进度)，LED 尾灯浮点坐标跟随
- **翻锅提醒**: 剩余时间到达 1/3 时弹出，500ms 蜂鸣 + 2500ms 停 × 10 声
- **暂存恢复**: 错误跳转时自动暂停计时，恢复后继续
- **TX 上报**: 200ms 周期向主控 MCU 上报温度/时间/模式

**进度环配置**:

| 层 | 控件 | 尺寸 | 宽度 | 颜色 | 说明 |
|----|------|------|------|------|------|
| 轨道环 | lv_obj + border | 400×400 | 15px | #00aaff, opa=100 | 蓝色轨道圆环 |
| 进度弧 | lv_arc | 400×400 | 15px | #FF3333, opa=240 | 红色进度，圆角端点 |
| 尾灯 | lv_led | 18×18 | - | 白色 | 跟随进度弧末端 |

### 4.3 蜂鸣器模块 (mybeep.c/h)

**功能**: IO 模拟 PWM 驱动无源蜂鸣器

| 函数 | 说明 |
|------|------|
| `beep_pwm_init()` | 初始化 GPIO PE.13 为输出 |
| `beep_pwm_start(freq, ms)` | 指定频率和时长，阻塞式输出 (带重入防护) |
| `beep_pwm_short()` | 快捷提示音: 2770Hz / 120ms |

### 4.4 串口通信 (uart_device / uart_msg_parse / uart_msg_queue)

**通信协议**: 帧头 `0xCA` + 长度 + 数据 + CRC + 帧尾 `0xCB`

**两条数据通道**:

| 方向 | 命令码 | 周期 | 内容 |
|------|--------|------|------|
| UI → MCU | 0x10 | 200ms | 温度(1B) + 剩余秒数(2B) + 食物模式(1B) |
| MCU → UI | 0x11 | 中断 | 锅检测(bit0) + NTC状态(bit0) |

**接收链路**: 中断回调 → RT-Thread 消息队列 → 接收线程 → 帧解析状态机 → `serial_msg_cb` 回调

### 4.5 错误监控模块 (custom.c)

**机制**: 300ms LVGL 定时器轮询 `g_pot_status` / `g_ntc_status` (由串口 RX 更新)

| 条件 | 动作 |
|------|------|
| NTC 异常 | 跳转 Err1 页面 (暂存当前页面) |
| 无锅 (NTC 正常) | 跳转 wuguo 页面 (暂存当前页面) |
| NTC 恢复 + 有锅 | 自动跳回原页面 |
| working 页被中断 | 暂停计时，保留剩余时间，恢复后继续 |

---

## 5. 多语言系统

**文件**: `aic_lang.c` / `aic_lang.h`

- 当前语言: `AIC_LANG_QIN` (简体中文)
- 67 个翻译条目 (key_id_t 枚举)，涵盖数字、模式名、提示文字等
- 字体: 阿里巴巴普惠体 (Alibaba-PuHuiTi-Heavy.ttf)，基于 FreeType 渲染
- 字体缓存: `font_list.c` 链表缓存，按 font_id + font_size 查找，避免重复初始化

---

## 6. LVGL 配置

**文件**: `lv_conf_custom.h`

| 配置项 | 值 | 说明 |
|--------|-----|------|
| LV_COLOR_DEPTH | 32 | 32 位色深 |
| LV_USE_FREETYPE | 1 | 启用 FreeType 字体渲染 |
| LV_USE_PERF_MONITOR | 0 | 关闭性能监视器 |
| LV_USE_MEM_MONITOR | 0 | 关闭内存监视器 |

---

## 7. 启动流程

```
系统上电
  │
  ▼
ui_init()
  ├── aic_font_list_init()          # 初始化字体缓存链表
  ├── ui_manager_init(&ui_manager)  # 清零 UI 管理器，设置 auto_del=true
  ├── power_create()                 # 创建开机画面
  ├── lv_scr_load(power)            # 显示开机画面
  └── custom_init()                 # 自定义初始化
        ├── uart_device_create()    # UART2 设备初始化 (RT-Thread)
        ├── uart_device_start_receive_thread()  # 启动 RX 线程
        ├── carousel_init()         # 初始化轮播模块
        ├── beep_pwm_init()         # 初始化蜂鸣器 GPIO
        ├── lv_timer_create(clock_timer, 1000)  # 启动全局时钟
        └── lv_timer_create(error_monitor, 300) # 启动错误监控
```

---

## 8. 目录结构

```
ui_builder/
├── main.c                     # 主页 (AiUIBuilder 生成)
├── Smart2.c                   # 智能食谱轮播页 (AiUIBuilder 生成)
├── working.c                  # 烹饪进行中页 (AiUIBuilder 生成)
├── power.c                    # 开机 LOGO 页 (AiUIBuilder 生成)
├── setmode.c                  # 系统设置页 (AiUIBuilder 生成)
├── Err1.c                     # NTC 异常页 (AiUIBuilder 生成)
├── wuguo.c                    # 无锅提示页 (AiUIBuilder 生成)
├── ui_objects.h               # 页面结构体定义 (AiUIBuilder 生成)
├── ui_init.c / ui_init.h      # UI 初始化入口 (AiUIBuilder 生成)
├── ui_util.c / ui_util.h      # 工具函数 (AiUIBuilder 生成)
├── aic_lang.c / aic_lang.h    # 多语言系统 (AiUIBuilder 生成)
├── font_list.c / font_list.h  # 字体缓存链表 (AiUIBuilder 生成)
├── lv_conf_custom.h           # LVGL 配置覆盖
├── assets/
│   ├── font/
│   │   └── Alibaba-PuHuiTi-Heavy.ttf   # 阿里巴巴普惠体
│   └── image/                  # 图片资源 (33 个)
│       ├── beijingA/B/C.jpg   # 3 个页面背景
│       ├── food1/2_237x237.png # 主页按钮图标
│       ├── shou1/2_237x237.png
│       ├── set1/2_237x237.png
│       ├── niupai/jichi/shutiao/... # 10 张食物图片
│       ├── liangdu/yinliang/... # 设置页图标
│       ├── NTCerr.jpg          # NTC 异常背景
│       ├── wuguo.jpg           # 无锅提示背景
│       └── EUPA.jpg            # 开机 LOGO
└── custom/                     # 自定义代码 (唯一可修改区域)
    ├── custom.c / custom.h         # 主入口 + 全局状态 + 错误监控 + 时钟
    ├── smart2_carousel.c/h         # 轮播模块 v2.1.0
    ├── working_custom.c/h          # 烹饪模块 v3.4.0
    ├── mybeep.c/h                  # 蜂鸣器驱动
    ├── uart_device.c/h             # UART 设备抽象层
    ├── uart_msg_parse.c/h          # 帧解析状态机
    ├── uart_msg_queue.c/h          # 消息队列封装
    ├── CHANGELOG.md                # 变更日志
    └── README.md                   # 详细开发文档
```

---

## 9. 关键技术特性

| 特性 | 实现方式 |
|------|----------|
| UI 架构 | AiUIBuilder 生成 + 弱符号覆盖扩展 |
| 图形库 | LVGL v8 + FreeType 字体渲染 |
| 操作系统 | RT-Thread (UART 驱动 / 消息队列 / 中断) |
| 触摸交互 | 拖拽 (pressing) / 滑动吸附 / 点击判定 (30px 阈值) |
| 动画系统 | LVGL 定时器 16ms 帧周期 + 缓出公式 (64/256) |
| 串口协议 | 帧头尾定界 (0xCA/0xCB) + 长度 + CRC 累加和校验 |
| 蜂鸣器 | GPIO 翻转 + 微秒延时模拟 PWM (2770Hz/120ms) |
| 多语言 | 枚举 key + 二维数组翻译表 + FreeType 字体切换 |
| 异常处理 | 定时器轮询 + 页面追踪 + 暂停/恢复机制 |

---

## 10. 版本历史

| 版本 | 日期 | 里程碑 |
|------|------|--------|
| 1.0.0 | 2026-05-20 | 初始版本: 7 张食物卡片横向线性滑动 |
| 2.0.0 | 2026-05-21 | 循环滑动 + queren 确认弹窗 |
| 2.5.0 | 2026-05-23 | 全局时钟 + 进度环升级 + working 通信 |
| 2.6.0 | 2026-05-23 | working ↔ MCU 串口通信 (TX/RX) |
| 2.6.2 | 2026-05-24 | 协议帧格式统一 + 翻锅提醒 |
| 2.7.0 | 2026-05-24 | 全局错误监控 (锅/NTC) + working 暂停恢复 |
| 当前 | 2026-06-01 | 10 张食物卡片 + 进度弧尾灯 + 完善错误处理 |

---

## 11. 开发规范

1. **仅修改 `custom/` 目录** —— AiUIBuilder 生成的根目录文件修改会被覆盖
2. **同步更新文档** —— 每次代码变更后必须更新 `custom/CHANGELOG.md` 和 `custom/README.md`
3. **弱符号优先** —— UI 事件通过弱函数钩子注入，不使用全局监听器
4. **条件编译** —— 硬件相关代码用 `#ifdef __RTTHREAD__` 包裹，模拟器提供空桩
5. **调试日志** —— 使用 `app_log()` / `app_logd()` 宏，由 `APP_LOG_DEBUG` 控制
