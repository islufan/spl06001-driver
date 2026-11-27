/**
 * @file    stm32f103_basic.c
 * @brief   STM32F103 使用两个 SPL06-001 的示例
 * @license MIT
 *
 * 该示例假定工程使用 STM32Cube HAL，且已经生成 hi2c1 与 huart1。
 * 两个器件共享 I2C1，SDO 分别接地和悬空，对应 0x76 与 0x77。
 */
#include <stdio.h>

#include "spl06001.h"
#include "spl06001_hal.h"

extern I2C_HandleTypeDef hi2c1;
extern UART_HandleTypeDef huart1;

static spl06001_t g_sensor_76;
static spl06001_t g_sensor_77;
static spl06001_hal_i2c_t g_bus_76;
static spl06001_hal_i2c_t g_bus_77;

int fputc(int ch, FILE *stream)
{
    (void)stream;
    uint8_t byte = (uint8_t)ch;
    (void)HAL_UART_Transmit(&huart1, &byte, 1u, 100u);
    return ch;
}

void app_spl06001_start(void)
{
    spl06001_hal_i2c_bind(&g_bus_76, &hi2c1, SPL06001_I2C_ADDR_76, 100u);
    spl06001_hal_i2c_bind(&g_bus_77, &hi2c1, SPL06001_I2C_ADDR_77, 100u);

    spl06001_status_t st76 = spl06001_init(
        &g_sensor_76, SPL06001_I2C_ADDR_76,
        spl06001_hal_i2c_read, spl06001_hal_i2c_write,
        spl06001_hal_delay_us, &g_bus_76);
    spl06001_status_t st77 = spl06001_init(
        &g_sensor_77, SPL06001_I2C_ADDR_77,
        spl06001_hal_i2c_read, spl06001_hal_i2c_write,
        spl06001_hal_delay_us, &g_bus_77);

    printf("SPL06-001 0x76: %s (%d)\r\n", st76 == SPL06001_OK ? "ready" : "error", (int)st76);
    printf("SPL06-001 0x77: %s (%d)\r\n", st77 == SPL06001_OK ? "ready" : "error", (int)st77);
}

void app_spl06001_poll(void)
{
    spl06001_data_t data76;
    spl06001_data_t data77;
    if (spl06001_read_data(&g_sensor_76, SPL06001_DEFAULT_SEA_LEVEL_PA, &data76) == SPL06001_OK) {
        printf("0x76 P=%8.2f Pa T=%6.2f C Alt=%7.2f m\r\n",
               data76.pressure_pa, data76.temperature_c, data76.altitude_m);
    }
    if (spl06001_read_data(&g_sensor_77, SPL06001_DEFAULT_SEA_LEVEL_PA, &data77) == SPL06001_OK) {
        printf("0x77 P=%8.2f Pa T=%6.2f C Alt=%7.2f m\r\n",
               data77.pressure_pa, data77.temperature_c, data77.altitude_m);
    }
}

/* 在 main() 中调用：
 *
 *   app_spl06001_start();
 *   while (1) {
 *       app_spl06001_poll();
 *       HAL_Delay(100);
 *   }
 */
