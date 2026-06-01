# custom 目录说明文档

> **重要：只有 `custom/` 目录下的文件可以修改，其他目录的文件由 AiUIBuilder 生成，修改会被覆盖。**

---

## 1. 文件结构

```
custom/
├── custom.c                  # 主入口：UART 初始化、蜂鸣器初始化、轮播模块初始化
├── custom.h                  # 主头文件：数据结构、全局变量声明、调试宏
├── mybeep.c                  # 蜂鸣器驱动（IO 模拟 PWM）
├── mybeep.h                  # 蜂鸣器模块头文件
├── working_custom.c          # working 页面进度弧 + 倒计时
├── working_custom.h          # working 页面自定义头文件
├── smart2_carousel.c         # Smart2 循环滑动轮播实现
├── smart2_carousel.h         # Smart2 轮播模块头文件
├── uart_device.c             # UART 设备抽象层（RT-Thread）
├── uart_device.h
├── uart_msg_parse.c          # 串口帧解析状态机
├── uart_msg_parse.h
├── uart_msg_queue.c          # 消息队列封装
├── uart_msg_queue.h
└── README.md                 # 本文件
```

---

## 2. 文件功能说明

### 2.1 custom.c / custom.h — 主入口

| 内容 | 说明 |
|------|------|
| `custom_init()` | 系统初始化入口，创建 UART 设备、启动接收线程、初始化轮播模块、启动时钟定时器 |
| `serial_msg_cb()` | 串口收到完整帧后的回调，switch 按 cmd 字节路由：`WORKING_RX_CMD` → 解析锅/NTC 状态，其他 → 忽略 |
| `tx_info_t` | 发送帧结构体（7字节，packed）：header + length + screen_index + keyValue[2] + crc + eof |
| `rx_info_t` | 接收帧结构体：状态更新标志 + 屏幕索引 + 显示数据 |
| `app_log` / `app_logd` | 调试打印宏，`APP_LOG_DEBUG=1` 时输出 |
| 全局时钟 | `g_clock_h/m/s` 从 12:00:00 起步，每秒自增（24h），后台计时，main 页面可见时刷新 |
| 错误监控 | 300ms LVGL 定时器轮询 `g_pot_status` / `g_ntc_status`（串口 0x11 帧更新），无锅→wuguo，NTC异常→Err1，恢复→跳回 |
| 页面追踪 | `g_current_screen_id` 全局变量，每个 `_custom_load_start` 更新，供错误监控判断当前页面和返回目标 |
| main 容器点击 | `main_container_2/3/4_custom_clicked` 覆盖弱函数，调用 `beep_pwm_short()` |

**调用链：**
```
系统启动
  └── custom_init()
        ├── uart_device_create("uart2", 19200, 8, 1, 0)
        ├── uart_device_start_receive_thread()
        ├── carousel_init()        ← 初始化 Smart2 轮播
        ├── beep_pwm_init()        ← 初始化蜂鸣器 GPIO
        └── lv_timer_create(clock_timer_cb, 1000) ← 启动全局 1 秒时钟
```

**蜂鸣器调用规则：**
- 所有蜂鸣器调用必须通过弱函数钩子：用户先在 UI 软件（AiUIBuilder）给按钮添加 `_custom_clicked` 弱函数，再由 custom 代码覆盖实现并调用 `beep_pwm_short()`
- 禁止使用全局监听/定时器/递归遍历等取巧方式绕过弱函数机制

### 2.2 mybeep.c / mybeep.h — 蜂鸣器驱动（IO 模拟 PWM）

**版本：** v1.0.0

**功能：**
1. 使用单个 GPIO 输出 IO 模拟 PWM 驱动无源蜂鸣器
2. 内置重入防护：同时只允许一个蜂鸣输出，连续触发自动跳过
3. 通过弱函数覆盖机制在 `_custom_clicked` 中显式调用 `beep_pwm_short()`

**API：**

| 函数 | 说明 |
|------|------|
| `beep_pwm_init()` | 初始化 GPIO 为输出模式，拉低关蜂鸣器 |
| `beep_pwm_start(freq, ms)` | 指定频率和时长，阻塞式输出方波（带重入防护） |
| `beep_pwm_short()` | 快捷短音：2770Hz / 120ms（与 Tea 工程一致） |

**硬件配置：**

| 项 | 值 |
|----|-----|
| GPIO 引脚 | `PE.13` (`hal_gpio_name2pin("PE.13")`) |
| 关闭电平 | `PIN_LOW` |
| 默认频率 | 2770 Hz |
| 默认时长 | 120 ms |

**核心原理：**
```
频率 → 半周期微秒 = 1000000 / freq / 2
总时长微秒 = ms × 1000

while (已用时 < 总时长):
    GPIO 拉高 → rt_hw_us_delay(半周期)
    GPIO 拉低 → rt_hw_us_delay(半周期)
最后 GPIO 拉低关断
```
使用 CPU 忙等 + 微秒延时，无硬件定时器依赖。120ms 短音对系统影响可忽略。

**依赖：** `<rtthread.h>`, `<rtdevice.h>`, `<rthw.h>`（RT-Thread 标准 API）

### 2.3 working_custom.c / working_custom.h — working 页面进度弧 + 倒计时 + 串口通信

**版本：** v3.4.0

**功能：**
1. 覆盖 `working_custom_load_start()` 弱符号，在 `zidingiyi` 容器内自建进度环，使用 UI builder 的 LED 组件
2. 蓝色轨道环（lv_obj + 15px border）+ 红色进度弧（lv_arc + 15px indicator），同宽可覆盖
3. `scr->LED` 组件（lv_led，18×18）跟随进度弧末端，浮点坐标丝滑移动
4. 进度弧圆角端点，6 点钟位置起步顺时针增长
5. 100ms LVGL 定时器倒计时（十分之一秒内部精度），更新 MM:SS 数码管和进度角度
6. **翻锅提醒**：剩余时间到达 1/3 时，`tishi` → "请翻锅"，蜂鸣 500ms 响 / 2500ms 停 ×10 声，结束后 → "正在烹饪"
7. **工作结束**：倒计时归零时 `tishi` → "工作结束"，停止所有蜂鸣和定时器
8. 200ms TX 定时器上报温度、剩余时间、模式到主控 MCU
9. 接收 MCU 返回的锅检测 + NTC 状态，写入 `g_pot_status` / `g_ntc_status`

**API / 全局变量：**

| 符号 | 说明 |
|------|------|
| `WORKING_TEST_SPEED` | 宏，1=正常速度，N=每 tick 扣 N×0.1 秒（测试时调大） |
| `g_cook_total_sec` | 全局变量，总烹饪时间（秒），Smart2 传入 |
| `g_cook_remain_sec` | 全局变量，剩余烹饪时间（秒） |
| `g_cook_temp` | 全局变量，烹饪温度（℃），Smart2 传入 |
| `g_cook_mode` | 全局变量，模式语言 key（如 `niupaimode`），Smart2 传入 |
| `g_pot_status` | RX 状态：0=无锅, 1=有锅（默认 1） |
| `g_ntc_status` | RX 状态：0=NTC异常, 1=正常（默认 1） |
| `g_progress_circle` | 进度弧控件指针 |
| `working_custom_load_start()` | 弱符号覆盖，初始化环 + 灯 + 数据 + 倒计时定时器(100ms) + TX 定时器(200ms) |
| `working_custom_reset()` | 页面退出时销毁所有定时器 + 清零烹饪状态 |
| `working_custom_pause()` | 错误跳转时暂停计时（保留 `g_remain_tenths`），恢复后继续 |
| `g_working_was_paused` | 暂停标志，`load_start` 检测到此标志时跳过时间重置 |
| `update_temp_labels()` | 温度标签更新，两位数时不显示前导零 |

**进度环配置：**

| 层 | 控件 | 尺寸 | 宽度 | 颜色 | 说明 |
|----|------|------|------|------|------|
| 轨道环 | `lv_obj` + border | 400×400 | 15px | `0x00aaff`, opa=100 | 蓝色轨道，`LV_RADIUS_CIRCLE` |
| 进度弧 | `lv_arc` | 400×400 | 15px | `0xFF3333`, opa=240 | 红色进度，圆角端点 |
| 尾灯 | `scr->LED` (lv_led) | 18×18 | - | 白色, 亮度255 | UI builder 组件，浮点坐标跟随 |

**进度弧配置（lv_arc）：**

| 属性 | 值 | 说明 |
|------|-----|------|
| mode | `LV_ARC_MODE_NORMAL` | 单向顺时针 |
| range | 0 ~ 360 | |
| bg_angles | 90, 450 | 360° 隐形轨道，6 点钟起步 |
| PART_MAIN opa | TRANSP | 隐藏自带背景弧 |
| PART_INDICATOR | width=15, color=0xFF3333, opa=240 | 红色进度，圆角端点 |
| 更新方式 | `lv_arc_set_angles(90, 90+angle)` | 6 点方向顺时针增长 |

**内部计时：**
```
load_start: g_total_tenths = g_cook_total_sec * 10
            g_remain_tenths = g_cook_remain_sec * 10
            启动 100ms 倒计时 + 200ms TX 定时器

100ms timer: g_remain_tenths -= WORKING_TEST_SPEED
             update_time_display(remain_tenths / 10)
             update_progress_arc(): angle = used * 360 / total_tenths (整数度)
                                    LED 坐标 = float 运算 (丝滑)
             检测 1/3 阈值 → 触发翻锅提醒
             remain <= 0 → 停止, tishi → "工作结束"

翻锅提醒:   remain <= total/3 → tishi="请翻锅"
             第1声立即响 (beep_pwm_start, 2770Hz/500ms)
             3s 定时器: 500ms 响 + 2500ms 停, 重复 10 声
             10 声后 → tishi="正在烹饪"

200ms TX:   组装 working_tx_t 帧 → uart_device_send()
            帧: [0xCA][len=5][cmd=0x10][temp][time_hi][time_lo][mode][CRC][0xCB]
```

**串口通信协议：**

| 方向 | 命令码 | 周期 | 数据字段 |
|------|--------|------|----------|
| UI → MCU | `WORKING_TX_CMD` (0x10) | 200ms | temp(1B), time(2B), mode(1B) |
| MCU → UI | `WORKING_RX_CMD` (0x11) | 中断 | status(1B):bit0=锅, fault(1B):bit0=NTC |

**依赖：** `working_custom.h`, `custom.h`, `aic_lang.h`, `uart_device.h`

### 2.4 smart2_carousel.c / smart2_carousel.h — 循环滑动轮播 + queren 确认弹窗

**版本：** v2.2.0

**功能：**
1. Smart2 页面 10 张食物卡片横向**有界**滑动
2. 松手吸附到最近整卡位置（每次恰好显示 4 张完整卡片）
3. 点击卡片弹出 **queren 确认弹窗**，可调节温度（90~230℃）和时间（1~60min）
4. 点击 queren 以外任意位置自动隐藏
5. 10 张卡片 + queren 均覆盖自定义点击回调并触发蜂鸣器（`beep_pwm_short()`）

**核心机制：**

| 机制 | 说明 |
|------|------|
| 手势检测 | 弱符号覆盖 `Smart2_xxx_custom_pressed/pressing/released`（huadong + 7 张卡片） |
| 循环位置 | `pixel_offset` 取模 `cycle_width`（7 × 卡片步长），无边界 |
| 卡片摆放 | wrap-around 算法：raw > cw/2 时减去 cw，保证视野内位置正确 |
| 松手吸附 | 循环距离到 7 个 base_x 目标，选最近者；动画自动走最短循环路径 |
| 点击判定 | 位移 < SWIPE_THRESHOLD_PX(30) 视为点击 → 弹出 queren |
| 动画 | `lv_timer_create()` 16ms 周期，ease_shift=64 指数衰减 |
| queren 隐藏 | queren 外任意位置（huadong、食物卡片、tishi、屏幕空白）点击/拖拽即隐藏 |

**事件流程：**
```
手指按下 (pressed)
  → 记录起始坐标，验证卡片位置一致性
  ↓
手指移动 (pressing)
  → 累计位移超过 30px → 进入拖拽模式 + 隐藏 queren
  → 实时更新所有卡片 X 坐标（取模循环）
  ↓
手指抬起 (released)
  → 拖拽模式：吸附到最近整卡位置（循环距离）
  → 非拖拽且不在对齐位置：兜底吸附
  → 非拖拽且 queren 可见：隐藏 queren（点击卡片关闭 queren）
  → 非拖拽且 queren 不可见：触发 CLICKED → show_queren(idx)
```

**弱符号覆盖列表（共 59 个）：**

| 类别 | 函数 | 数量 |
|------|------|------|
| 页面加载 | `Smart2_custom_load_start`, `main_custom_load_start`, `working_custom_load_start` | 3 |
| huadong 手势 | `Smart2_huadong_custom_{pressed,pressing,released}` | 3 |
| 食物卡片手势 | `Smart2_{name}_custom_{pressed,pressing,released}` (×10卡) | 30 |
| 食物卡片点击 | `Smart2_{name}_custom_clicked` (×10卡) | 10 |
| queren 弹窗 | `Smart2_querenscreeen_custom_clicked` | 1 |
| 温度滑块 | `Smart2_wendujdt_custom_value_changed` | 1 |
| 时间滑块 | `Smart2_shijiianjdt_custom_value_changed` | 1 |
| SmartRecipe | `SmartRecipe_niupai_custom_clicked` | 1 |
| gotowork 按钮 | `Smart2_gotowork_custom_clicked` | 1 |
| Smart2 out 按钮 | `Smart2_out_custom_clicked` | 1 |
| main 容器点击 | `main_container_2/3/4_custom_clicked` | 3 |
| main 6/7/8 按钮 | `main_imgbtn_2/7/8_custom_clicked` | 3 |
| MunualMode | `MunualMode_button_1_custom_clicked` | 1 |
| working 按钮 | `working_button_6_custom_clicked` | 1 |
| power 图标 | `power_custom_clicked` | 1 |

**蜂鸣器覆盖状态：**
- 已覆盖：10 食物卡片 click + queren click + SmartRecipe 牛排 click + main 容器 3 click = **15 个**
- 待 UI 软件加弱钩子：其余页面共 **16 个**点击

**食物默认配置：**

| 卡片 | mode 标签 | 默认温度 | 默认时间 |
|------|-----------|----------|----------|
| 牛排 (ctr1) | niupaimode | 200℃ | 10min |
| 薯条 (ctr2) | shutiaomode | 200℃ | 15min |
| 鸡翅 (ctr3) | jichimode | 200℃ | 18min |
| 土豆 (ctr4) | tuodoumode | 200℃ | 25min |
| 蔬菜 (ctr5) | shucaimode | 180℃ | 10min |
| 披萨 (ctr6) | pisamode | 190℃ | 8min |
| 蛋糕 (ctr7) | dangaomode | 160℃ | 30min |
| 烤鸡 (ctr8) | kaoji | 200℃ | 30min |
| 解冻 (ctr9) | jiedong | 60℃ | 10min |
| 鱼 (ctr10) | fish | 180℃ | 12min |

### 2.5 uart_device.c/h — UART 设备层

RT-Thread UART 设备封装，提供：
- `uart_device_create()` — 创建并打开 UART 设备，配置中断接收
- `uart_device_send()` — 发送数据
- `uart_device_start_receive_thread()` — 启动接收线程（4KB 栈）

接收路径：中断回调 → 消息队列 → 接收线程 → 帧解析器

### 2.6 uart_msg_parse.c/h — 帧解析器

字节级状态机解析串口帧：

```
帧格式：[0xCA] [长度] [数据...] [CRC] [0xCB]

状态机：
  HEAD → LENGTH → DATA → CRC → END
  (等待头) (读长度) (读数据) (校验) (等待尾)
```

CRC 为累加和校验：header + length + 所有数据字节之和。

### 2.7 uart_msg_queue.c/h — 消息队列

RT-Thread 消息队列封装，用于中断回调与接收线程之间的数据传递。

---

## 3. 开发规则

> **强制规则：每次修改代码必须同步更新本文件（README.md）和 CHANGELOG.md。**
> CHANGELOG.md 记录版本变更（Added/Changed/Fixed/Removed），README.md 保持功能描述和弱符号列表与实际代码一致。

### 3.1 文件归属

- **可修改**：`custom/` 目录下所有文件
- **不可修改**：项目根目录的 `.c` / `.h` 文件（由 AiUIBuilder 生成，修改会被覆盖）

### 3.2 添加新功能的步骤

1. 在 `custom/` 下创建新的 `.c` / `.h` 文件（如 `my_feature.c`）
2. 在 `.h` 中声明公开接口
3. 在 `.c` 中实现功能
4. 在 `custom.c` 的 `custom_init()` 中调用初始化函数
5. 如需覆盖生成代码的事件，使用弱符号覆盖（函数名必须与生成代码中的一致）

### 3.3 弱符号覆盖机制

生成代码（如 `Smart2.c`）中的事件处理函数声明为 `__attribute__((weak))`：
```c
// Smart2.c（生成代码，不可修改）
void __attribute__((weak)) Smart2_huadong_custom_pressed(void) {
    // 空实现
}
```

在 `custom/` 中定义同名强符号即可覆盖：
```c
// smart2_carousel.c（自定义代码）
void Smart2_huadong_custom_pressed(void) {
    // 你的实现
}
```

链接时强符号自动替换弱符号，无需修改生成代码。

### 3.4 调试

使用 `custom.h` 中的调试宏：
```c
app_log("format", args...);   // APP_LOG_DEBUG=1 时输出
app_logd("format", args...);  // 同上
```

输出格式：`app_log: <函数名:行号>: 消息`

### 3.5 串口通信

发送帧结构（`tx_info_t`，7 字节 packed）：

| 字节 | 字段 | 说明 |
|------|------|------|
| 0 | header | 帧头 0xCA |
| 1 | length | 数据长度 = 3（screen_index + keyValue[2]） |
| 2 | screen_index | 当前屏幕索引 |
| 3 | keyValue[0] | 按键值高字节 |
| 4 | keyValue[1] | 按键值低字节 |
| 5 | crc | 校验和（header + length + screen_index + keyValue[0] + keyValue[1]） |
| 6 | eof | 帧尾 0xCB |

发送方式：
```c
#ifdef __RTTHREAD__
    g_tx_info.header = 0xCA;
    g_tx_info.length = 3;
    g_tx_info.screen_index = 0x02;
    g_tx_info.keyValue[0] = value;
    g_tx_info.keyValue[1] = ...;
    g_tx_info.crc = g_tx_info.header + g_tx_info.length
                  + g_tx_info.screen_index
                  + g_tx_info.keyValue[0]
                  + g_tx_info.keyValue[1];
    g_tx_info.eof = 0xCB;
    uart_device_send(g_uart_device, (unsigned char *)&g_tx_info, sizeof(tx_info_t));
#endif
```

**working 页面通信帧（`working_tx_t`，9 字节 packed）：**

| 字节 | 字段 | 说明 |
|------|------|------|
| 0 | header | 0xCA |
| 1 | length | 5 |
| 2 | cmd | 0x10 (`WORKING_TX_CMD`) |
| 3 | temp | 温度 90~230 |
| 4 | time_hi | 剩余秒数高字节 |
| 5 | time_lo | 剩余秒数低字节 |
| 6 | mode | 食物模式 0~9 |
| 7 | crc | header+length+cmd+temp+time_hi+time_lo+mode 累加和 |
| 8 | eof | 0xCB |

发送方式（200ms 定时器自动）：
```c
uart_device_send(g_uart_device, (unsigned char *)&tx, sizeof(working_tx_t));
```

**MCU 返回帧（`serial_msg_cb` 解析）：**

| 字节 | 字段 | 说明 |
|------|------|------|
| 0 | cmd | 0x11 (`WORKING_RX_CMD`) |
| 1 | status | bit0: 锅检测 (1=有锅) |
| 2 | fault | bit0: NTC (1=正常) |

---

## 4. 屏幕与页面索引

| 索引 | 页面 | 文件 | 说明 |
|------|------|------|------|
| - | main | main.c | 主页（智能食谱/手动模式/设置） |
| 0x02 | Smart2 | Smart2.c | 智能食谱轮播页 |
| - | MunualMode | MunualMode.c | 手动模式 |
| - | Setting | Setting.c | 烹饪确认页 |
| - | working | working.c | 烹饪进行中 |
| - | setmode | setmode.c | 系统设置 |

---

## 5. 依赖关系

```
smart2_carousel.c
  ├── smart2_carousel.h     （本模块头文件）
  ├── custom.h              （全局变量、调试宏、数据结构）
  └── ui_objects.h          （Smart2_t 结构体、ui_manager）

custom.c
  ├── custom.h
  ├── smart2_carousel.h     （轮播模块接口）
  ├── mybeep.h              （蜂鸣器接口）
  ├── uart_device.h         （UART 设备）
  └── uart_msg_parse.h      （帧解析）

mybeep.c
  ├── mybeep.h
  ├── <rtthread.h>          （RT-Thread 标准库）
  ├── <rtdevice.h>
  └── <rthw.h>

working_custom.c
  ├── working_custom.h
  ├── custom.h
  └── aic_lang.h

uart_device.c
  ├── uart_device.h
  └── uart_msg_queue.h      （消息队列）

uart_msg_parse.c
  └── uart_msg_parse.h

uart_msg_queue.c
  └── uart_msg_queue.h
```
