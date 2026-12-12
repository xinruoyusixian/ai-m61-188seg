# 188 数码管驱动核心（5 脚查理复用）

充电宝拆机「188」三位数码管的**平台无关驱动算法**：5 个 IO 靠三态查理复用（Charlieplexing）
驱动 3 位数字（百位仅两段）+ 右侧 3 个图标，共 19 个段。支持 **数值 / 图标 / 亮度** 控制。

核心只有两个文件：`core/seg188.c` + `core/seg188.h`，不依赖任何 SDK。任何 MCU 只要实现
**3 个 GPIO 三态回调**即可移植。

```
电流路径: 阳极脚拉高 → 段LED → 阴极脚拉低；不参与的脚全部高阻。
扫描: 5 个状态轮播，每状态约 1ms → 200Hz，人眼视觉暂留看成完整数字。
调光: sigma-delta 帧级占空比，无可见闪烁。
```

## 1. 硬件

5 根线按物理顺序接数码管 PIN1..PIN5。实测映射（本工程所用板子）：

```
PIN1=IO13   PIN2=IO10   PIN3=IO19   PIN4=IO18   PIN5=IO17
```

> 若你的数码管脚序不同，只需在移植层调整 `port.pin[]` 顺序，或改 `seg188.c` 顶部的
> `SEG[]` 映射表（表内数字是 PIN 索引 0..4，不是 MCU 引脚号）。

### 段表（行=拉低作阴极，列=拉高作阳极）

| 阴极\阳极 | PIN1 | PIN2 | PIN3 | PIN4 | PIN5 |
|-----------|------|------|------|------|------|
| **PIN1**  |  -   | B3   | D3   | F3   | G3   |
| **PIN2**  |  A3  |  -   | B2   | D2   | E2   |
| **PIN3**  |  C3  | A2   |  -   | C2   | F2   |
| **PIN4**  |  E3  | C1   | B1   |  -   | G2   |
| **PIN5**  |  -   | 图标下 | 图标中 | 图标上 |  -   |

- 百位只有 **B1/C1 两段**（显示"1"），十位/个位各完整 7 段。
- 三个图标对应的物理对（探测编号）：
  - 下 = `#17` = PIN5低 → PIN2高
  - 中 = `#18` = PIN5低 → PIN3高
  - 上 = `#19` = PIN5低 → PIN4高

## 2. 移植

只需 3 步（完整例子见 `example_bl616/port_bl616.c`）：

```c
#include "seg188.h"

// 1) 实现三态回调
static void pin_input(seg188_pin_t p){ /* 设 p 为高阻输入 */ }
static void pin_low  (seg188_pin_t p){ /* 设 p 为输出低(阴极) */ }
static void pin_high (seg188_pin_t p){ /* 设 p 为输出高(阳极) */ }

// 2) 绑定引脚（顺序 = 数码管 PIN1..PIN5）
seg188_port_t port = {
    .pin = {(void*)PIN1,(void*)PIN2,(void*)PIN3,(void*)PIN4,(void*)PIN5},
    .set_input = pin_input, .set_low = pin_low, .set_high = pin_high,
};
seg188_init(&port);

// 3) 1ms 周期调用扫描（定时器中断 或 RTOS 任务）
while (1) { seg188_scan_step(); delay_ms(1); }
```

**关键**：不驱动的脚必须设为**高阻输入**，不能输出低/高，否则会形成短路、显示错乱。

## 3. API

```c
void seg188_init(const seg188_port_t *port);   // 初始化，默认显示100/亮度100%/开
void seg188_set_number(int num);               // 0..999，前导零消隐，百位仅1
void seg188_set_icons(uint8_t mask);           // bit0=下 bit1=中 bit2=上
void seg188_set_brightness(int percent);       // 0..100（0灭 100最亮）
void seg188_set_on(int on);                    // 整屏开/关（不清数据）

int      seg188_get_number(void);
uint8_t  seg188_get_icons(void);
int      seg188_get_brightness(void);
int      seg188_is_on(void);
void     seg188_scan_step(void);               // 每次调用驱动一个扫描状态
```

示例：

```c
seg188_set_number(100);
seg188_set_icons(0b111);      // 三个图标全亮
seg188_set_brightness(60);    // 60% 亮度
seg188_set_on(1);             // 点亮
```

## 4. 算法自检（无硬件）

`core/test_seg188.c` 用 printf 模拟三态变化，可在有 gcc 的机器上编译：

```bash
gcc -std=c99 -I core core/seg188.c core/test_seg188.c -o test_seg188 && ./test_seg188
```

验证结果（段分布）：`100` 亮 14 段、`75` 亮 8 段、三图标全开时段 16/17/18 点亮、
熄灭时全部高阻。5 个扫描状态各驱动 4/4/4/4/3 段，无冲突。

## 5. 踩坑记录

1. **这是查理复用，不是 GPIO 直驱，也不是带驱动芯片的模块**。5 脚最多 20 种引脚对，
   靠二极管单向导电 + 三态实现。静态锁存一帧永远只能看到碎片段，必须高速扫描。
2. **不驱动的脚必须高阻**。设为输出低会灌电流导致其他段误亮甚至短路。
3. **百位只有两段**（B1/C1），不是完整七段——这是充电宝电量屏的省段设计。
4. **图标脚位曾误判**：探测时把用户笔误的 `#7` 当成真实编号，实际是 `#17/#18/#19`，
   对应原始的 `{PIN5低,PIN2/3/4高}`。定位图标可靠办法是做「引脚探测模式」，
   逐对静态驱动，观察哪个图标亮。
5. **亮度用 sigma-delta 而非忙等延时**：忙等会占住 CPU 饿死其他任务；
   帧级占空比在 200Hz 下无可见闪烁且不影响系统。
6. **烧录大固件注意超时**：约 849KB 固件在 230400 波特率下擦写校验需 ~45 秒，
   超时务必 ≥120 秒，否则烧到一半被掐断导致板子变砖不在线。烧完需按 EN 复位。

## 6. 许可

MIT，见 LICENSE。
