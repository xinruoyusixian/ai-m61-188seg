/*
 * seg188.h — 充电宝「188」三位数码管驱动核心（平台无关）
 *
 * 5 脚查理复用(Charlieplexing) + 三态扫描，驱动 3 位数字(百位仅两段)
 * + 右侧 3 个图标，共 19 个段。支持数值 / 图标 / 亮度控制。
 *
 * 本文件只依赖 3 个 GPIO 三态回调，任何 MCU 实现即可移植。
 * 硬件原理、段表来源、踩坑记录见 README.md。
 */
#ifndef SEG188_H
#define SEG188_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 一个物理引脚的句柄（可以是 GPIO 号、结构体指针等，由移植层解释） */
typedef void *seg188_pin_t;

/* 平台需实现这 3 个「三态」操作：
 *   set_input(pin) : 设为高阻输入（查理复用的关键，不驱动的脚必须高阻）
 *   set_low(pin)   : 设为输出并拉低（阴极）
 *   set_high(pin)  : 设为输出并拉高（阳极）
 */
typedef struct {
    seg188_pin_t pin[5];        /* 按物理顺序 PIN1..PIN5 */
    void (*set_input)(seg188_pin_t pin);
    void (*set_low)(seg188_pin_t pin);
    void (*set_high)(seg188_pin_t pin);
} seg188_port_t;

/* 初始化：绑定引脚与三态回调，默认显示 100、亮度 100%、开启 */
void seg188_init(const seg188_port_t *port);

/* 设置数值 0..999（内部会钳位；前导零消隐，百位仅显示 1） */
void seg188_set_number(int num);

/* 设置图标：bit0=下, bit1=中, bit2=上（1=亮） */
void seg188_set_icons(uint8_t mask);

/* 设置亮度 0..100（sigma-delta 帧级调光，0=全灭，100=最亮） */
void seg188_set_brightness(int percent);

/* 显示开 / 关（关时整屏消隐，但不清除已设定的数值/图标/亮度） */
void seg188_set_on(int on);

/* 当前状态查询（便于做 UI 回显） */
int seg188_get_number(void);
uint8_t seg188_get_icons(void);
int seg188_get_brightness(void);
int seg188_is_on(void);

/* 由移植层周期性调用（建议 1ms 一次 = 200Hz 扫描，无可见闪烁）。
 * 每次调用驱动 5 个状态之一。 */
void seg188_scan_step(void);

#ifdef __cplusplus
}
#endif
#endif /* SEG188_H */
