/*
 * port_bl616.c — BL616/BL618 (BouffaloSDK) 移植示例
 *
 * 展示如何把核心库 seg188.c 接到具体 MCU：只需实现 3 个三态回调，
 * 然后在 1ms 定时中断或 FreeRTOS 任务里调用 seg188_scan_step()。
 *
 * 本文件仅作示例，非完整可编译工程。
 */
#include "seg188.h"
#include "bflb_gpio.h"

static struct bflb_device_s *seg_gpio;

/* 物理引脚顺序：PIN1..PIN5 = IO13 / IO10 / IO19 / IO18 / IO17 */
static const uint16_t seg_pin[5] = {
    GPIO_PIN_13, GPIO_PIN_10, GPIO_PIN_19, GPIO_PIN_18, GPIO_PIN_17,
};

/* —— 三态回调实现 —— */
static void pin_input(seg188_pin_t pin)
{
    bflb_gpio_init(seg_gpio, (uint8_t)(uintptr_t)pin, GPIO_INPUT);
}
static void pin_low(seg188_pin_t pin)
{
    bflb_gpio_init(seg_gpio, (uint8_t)(uintptr_t)pin, GPIO_OUTPUT | GPIO_DRV_3);
    bflb_gpio_reset(seg_gpio, (uint8_t)(uintptr_t)pin);
}
static void pin_high(seg188_pin_t pin)
{
    bflb_gpio_init(seg_gpio, (uint8_t)(uintptr_t)pin, GPIO_OUTPUT | GPIO_DRV_3);
    bflb_gpio_set(seg_gpio, (uint8_t)(uintptr_t)pin);
}

void seg188_bl616_init(void)
{
    seg_gpio = bflb_device_get_by_name("gpio");

    static seg188_port_t port;
    for (int i = 0; i < 5; i++)
        port.pin[i] = (seg188_pin_t)(uintptr_t)seg_pin[i];
    port.set_input = pin_input;
    port.set_low   = pin_low;
    port.set_high  = pin_high;

    seg188_init(&port);
}

/* 在 1ms 周期的任务/定时器里调用：
 *   void scan_task(void *) {
 *       while (1) { seg188_scan_step(); vTaskDelay(1); }
 *   }
 *
 * 控制示例：
 *   seg188_set_number(100);          // 显示 100
 *   seg188_set_icons(0b111);         // 三个图标全亮
 *   seg188_set_brightness(60);       // 亮度 60%
 */
