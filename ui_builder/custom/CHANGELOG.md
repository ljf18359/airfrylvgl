## [2.7.0] - 2026-05-24
### Added
- **全局错误监控**：300ms LVGL 定时器轮询串口更新后的 `g_pot_status` / `g_ntc_status`
  - NTC 异常 (`g_ntc_status=0`) → 自动跳 Err1 页面
  - 无锅 (`g_pot_status=0` 且 NTC 正常) → 自动跳 wuguo 页面
  - 两者恢复 → 自动跳回原页面
  - 所有页面生效（main / Smart2 / working / setmode / power）
- **working 暂停/恢复**：错误跳转时 `working_custom_pause()` 暂停计时并保存剩余时间，恢复时继续倒计时
- `screen_id_t` 枚举 + `g_current_screen_id` 全局页面追踪
- `wuguo_custom_load_start` / `Err1_custom_load_start` 弱符号覆盖

## [2.6.2] - 2026-05-24
### Changed
- `tx_info_t` 新增 `length` 字段（值=3），CRC 计算纳入 length，帧格式统一为 `[0xCA][len][data][CRC][0xCB]`
- `serial_msg_cb` default 分支：未知命令不再回传，改为忽略
### Removed
- `SmartRecipe_niupai_custom_clicked` 中硬编码测试帧发送代码

## [2.6.1] - 2026-05-24
### Added
- **翻锅提醒**：剩余时间到达 1/3 时 `tishi` 标签由"正在烹饪"切换为"请翻锅"
- 翻锅蜂鸣序列：500ms 响 / 2500ms 停，重复 10 声（约 30 秒）
- 10 声结束后 `tishi` 恢复为"正在烹饪"
- 倒计时归零时 `tishi` 切换为"工作结束"
- `g_flip_beep_timer` / `g_flip_beep_count` / `g_flip_active` / `g_flip_done` 翻锅状态变量
- `working_custom_reset()` 清理翻锅定时器和状态
### Changed
- 倒计时定时器内嵌 1/3 阈值检测和 0 阈值检测

# Changelog

> **规则：每次修改代码必须同步更新本文件和 README.md。**
> - 新增功能 → `### Added`
> - 修改行为 → `### Changed`
> - 修复 bug → `### Fixed`
> - 删除功能 → `### Removed`
> - 版本号遵循语义化版本：`[主版本.次版本.修订号]`

## [1.0.0] - 2026-05-20
### Added
- 初始版本：7张食物卡片横向线性滑动
- 手势拖拽、松手动画、点击判定
- 弱符号覆盖 Smart2 事件函数
- 边界橡皮筋效果 (OVERSCROLL_MAX_PX=50)
- 从 LVGL 读取卡片初始位置

---

## [1.0.1] - 2026-05-21
### Changed
- `ANIM_DEADZONE_PX` 从 2 改为 0，动画运行到精确目标位置
- DONE 帧保留 `current` 偏移，不再强制设 `target`
### Added
- `update_card_positions(bool verify)` — verify=true 时读回验证坐标
- `carousel_press()` 开头验证所有卡片坐标一致性
- 屏幕重建时重置 `pixel_offset` 为 0
- `carousel_release()` 检测动画中断并自动重新吸附
- `carousel_move()` 延迟杀动画定时器（真正拖拽时才杀，避免虚假触控中断）

---

## [2.0.0] - 2026-05-21
### Changed
- **循环滑动**：卡片首尾相连，无边界限制，任意方向无限滑动
- **精确 4 卡对齐**：松手吸附到最近整卡位置，每次恰好显示 4 张完整卡片（无半张）
- `pixel_offset` 归一化到 `[0, cycle_width)`，循环取模运算
- `snap_to_nearest()` 使用循环距离选择最近吸附目标（7 个位置）
- `start_anim_to()` 自动选择最短循环路径做动画
- `update_card_positions()` 使用 wrap-around 算法摆放卡片
### Removed
- `min_offset` / `max_offset` 线性边界
- `OVERSCROLL_MAX_PX` 橡皮筋效果（循环模式不需要）
- 线性 OVERSHOOT/OVERRIDE 逻辑
- 宏 `OVERSCROLL_MAX_PX`

---

## [2.0.1] - 2026-05-21
### Fixed
- 长按不松手后释放时卡片可能半显示：`carousel_release()` 增加兜底检测，无论 `dragging` 状态如何，只要当前位置不在对齐点（距离 > 0），强制 snap

---

## [2.1.0] - 2026-05-21
### Added
- **queren 确认弹窗**：点击食物卡片弹出温度/时间调节面板，居中显示在 huadong 区域
- **mode 标签切换**：根据所选食物显示对应模式名称（牛排模式/薯条模式/...）
- **温度滑块**：范围 90~230℃，更新百位(Wbai)/十位(Wshi)/个位(Wge) 数字标签
- **时间滑块**：范围 1~60 分钟，更新十位(Tbai)/个位(Tge) 数字标签
- 7 种食物默认温度和时间配置
### Removed
- `navigate_to_setting()` — 食物卡片点击不再直接跳转 Setting，改为弹出 queren

---

## [2.1.1] - 2026-05-21
### Fixed
- `hide_queren()` / `queren_is_visible()` 前向声明缺失导致编译错误
### Added
- queren 关闭后再点击食物卡片可重新进入（`g_swiped` 在 click 链中即时消费）
- README.md 更新至 v2.1.1，补充 queren 弹窗、循环滑动、食物配置表文档

---

## [2.2.0] - 2026-05-23
### Added
- **蜂鸣器模块 `mybeep.c` / `mybeep.h`**：IO 模拟 PWM 驱动，2770Hz 120ms 短提示音，与 Tea 工程一致
- Smart2 10 张食物卡片点击蜂鸣（`DEFINE_CLICK_HANDLER` 宏内 `beep_pwm_short()`）
- Smart2 queren 弹窗关闭时蜂鸣（`Smart2_querenscreeen_custom_clicked`）
- SmartRecipe 牛排点击蜂鸣（`SmartRecipe_niupai_custom_clicked`）
- 重入防护：`beep_pwm_start` 内置 `g_beep_active` 标志，同时只允许一个蜂鸣输出
- `#ifdef __RTTHREAD__` 条件编译：真机走 IO 模拟 PWM，模拟器走空桩
### Changed
- `custom.h` 新增 `#include "mybeep.h"`
- `custom_init()` 新增 `beep_pwm_init()`

## [2.2.1] - 2026-05-23
### Removed
- **全局屏幕监控定时器**：撤销 `beep_screen_monitor_cb` 100ms 定时器及 `beep_add_to_clickable` 递归遍历，不再使用监听模式自动挂载蜂鸣器
- `beep_on_click` 回调函数（`mybeep.h` / `mybeep.c`），仅保留 `beep_pwm_short` 供弱函数显式调用
### Changed
- 蜂鸣器调用方式改为**纯弱函数覆盖**：每个需要蜂鸣的点击必须在 UI 软件（AiUIBuilder）中添加 `_custom_clicked` 弱函数钩子，再由 custom 代码实现覆盖并调用 `beep_pwm_short()`
- 当前已覆盖：Smart2 10 张食物卡片 + queren（`smart2_carousel.c`）+ SmartRecipe 牛排（`custom.c`）
- 待 UI 软件添加弱函数后覆盖：main(3) + MunualMode(6) + Setting(1) + working(1) + setmode(1) + power(1) + SmartRecipe 剩余(4) + Smart2 gotowork/out(2) = 共 19 个

## [2.3.0] - 2026-05-23
### Added
- **working 页面进度弧模块 `working_custom.c` / `working_custom.h`**：倒计时 + 绿色进度弧动画
  - `WORKING_TEST_SPEED` 宏：1=正常速度，N=每 tick 扣 N 秒（测试时调大），用户手动修改
  - `g_cook_total_sec` / `g_cook_remain_sec` 全局烹饪状态变量
  - 1 秒 LVGL 定时器：每秒扣减 `WORKING_TEST_SPEED` 秒，更新 MM:SS 数码管和进度弧
  - 倒计时归零自动停止定时器
### Changed
- `custom.h` 新增 `#include "working_custom.h"`

## [2.3.1] - 2026-05-23
### Changed
- **重写进度弧实现**：不再使用 UI builder 生成的 jindutiao / beijinghuang 控件
  - 蓝色背景环：用 `lv_obj` + `border` 在 `zidingiyi` 容器内绘制 400×400 圆形环（30px 蓝色边框）
  - 绿色进度弧：用 `lv_arc_create` 新建 arc 控件，同尺寸叠在蓝色环之上
  - 进度更新：`lv_arc_set_angles(g_progress_circle, 270, 270 + angle)` 直接控指示器起止角
  - 端点：`arc_rounded = true`（圆角）
  - arc 自带背景弧通过 `LV_PART_MAIN` 透明度隐藏
- `WORKING_TEST_SPEED` 默认值 1（正常速率），测试时手动改大

## [2.4.0] - 2026-05-23
### Added
- **Smart2 → working 数据传递**：`Smart2_gotowork_custom_clicked` 读取 queren 滑块值，写入 `g_cook_temp` / `g_cook_total_sec` / `g_cook_mode` 全局变量
- `g_cook_temp` / `g_cook_mode` 全局变量（`working_custom.h`），存储烹饪温度和模式语言 key
- `update_temp_labels()` 函数：两位数温度不显示前导零（90 显示 "90" 不显示 "090"）
- `working_custom_reset()` 函数：页面退出时清零时间/温度/模式，销毁定时器
### Changed
- `working_custom_load_start()`：使用 `g_cook_temp` 更新温度标签，使用 `g_cook_mode` 更新模式标签
- `working_button_6_custom_clicked`：退出时调用 `working_custom_reset()` 清理状态
- `smart2_carousel.c` 新增 `#include "working_custom.h"`

## [2.5.0] - 2026-05-23
### Added
- **main 页面实时时钟**：`custom.c` 全局时钟 `g_clock_h/m/s`，从 12:00:00 起步，每秒自增（24 小时制），跨页面保持计时
  - `lv_timer_create(clock_timer_cb, 1000, NULL)` 在 `custom_init()` 中启动
  - 仅在 main 页面可见时刷新数码管显示，离开后继续后台计时
- **main 容器点击蜂鸣**：`main_container_2/3/4_custom_clicked` 三个弱函数覆盖，调用 `beep_pwm_short()`
### Changed
- **working 进度环升级为 Plan C 4 层立体环**：
  - 第1层：深蓝内阴影环（34px border, `0x005580`），外侧 2px 被蓝环盖住，内侧露出暗边
  - 第2层：蓝色主环（30px border, `0x00aaff`）
  - 第3层：绿色进度弧（20px indicator, `0x00ff7b`），嵌在蓝环中，随倒计时从 12 点方向顺时针增长
  - 第4层：白色高光线（4px indicator, `0xccffdd`），外边缘描边，与绿色弧同步转动
  - `update_progress_arc()` 同时更新绿色弧和高光弧角度
  - 端点改为平角（`arc_rounded = false`），与环边对齐
- `custom_init()` 调用链新增 `lv_timer_create(clock_timer_cb, ...)` 启动时钟
- `custom.c` 新增 `#include "aic_lang.h"`

## [2.5.1] - 2026-05-23
### Changed
- **working 进度环简化为 2 层 + 尾灯设计**（替换 Plan C 4 层环）：
  - 蓝色轨道环：15px border，`0x00aaff`
  - 绿色进度弧：15px indicator，`0x00ff7b`，圆角端点，与蓝环同宽可覆盖
  - 尾端指示灯：12px 白色圆点，跟随进度弧末端移动，起始时隐藏
  - 移除：深蓝内阴影环（34px）、白色高光弧（4px）
- `g_highlight_arc` 替换为 `g_light_dot`

## [2.6.0] - 2026-05-23
### Added
- **working ↔ MCU 串口通信层**：
  - TX（每 200ms）：working 页面定时上报温度、剩余时间、工作模式到主控 MCU
    - 帧格式：`[0xCA] [len=5] [cmd=0x10] [temp] [time_hi] [time_lo] [mode] [CRC] [0xCB]`
    - `working_tx_timer` 200ms LVGL 定时器，`working_tx_t` packed 结构体
  - RX（中断接收）：`serial_msg_cb` 解析 MCU 返回的锅检测 + NTC 状态
    - 帧格式：`[0xCA] [len=2] [cmd=0x11] [status] [fault] [CRC] [0xCB]`
    - 结果写入 `g_pot_status` / `g_ntc_status` 全局变量
- `working_custom.h`：协议命令码 `WORKING_TX_CMD`(0x10) / `WORKING_RX_CMD`(0x11)、状态位掩码 `STATUS_POT_OK` / `STATUS_NTC_OK`
### Changed
- `serial_msg_cb` 改为 switch 路由，按 cmd 字节分发，未知命令保持原有回传逻辑
- `working_custom_reset` 额外销毁 TX 定时器
- `working_custom.h` 新增 `#include <stdint.h>`
