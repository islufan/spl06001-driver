/**
 * @file    spl06001_hal.c
 * @brief   SPL06-001 STM32 HAL I2C 适配层实现
 * @license MIT
 */
#include "spl06001_hal.h"

#include <stddef.h>

void spl06001_hal_i2c_bind(spl06001_hal_i2c_t *bus,
                           I2C_HandleTypeDef *hi2c,
                           uint8_t address_7bit,
                           uint32_t timeout_ms)
{
    if (bus == NULL) {
        return;
    }
    bus->hi2c = hi2c;
    bus->address_7bit = address_7bit;
    bus->timeout_ms = timeout_ms == 0u ? 100u : timeout_ms;
}

int spl06001_hal_i2c_read(void *ctx, uint8_t reg, uint8_t *buf, uint16_t len)
{
    spl06001_hal_i2c_t *bus = (spl06001_hal_i2c_t *)ctx;
    if (bus == NULL || bus->hi2c == NULL || buf == NULL || len == 0u) {
        return -1;
    }
    if (HAL_I2C_Mem_Read(bus->hi2c, (uint16_t)(bus->address_7bit << 1),
                         reg, I2C_MEMADD_SIZE_8BIT, buf, len,
                         bus->timeout_ms) != HAL_OK) {
        return -1;
    }
    return 0;
}

int spl06001_hal_i2c_write(void *ctx, uint8_t reg,
                           const uint8_t *buf, uint16_t len)
{
    spl06001_hal_i2c_t *bus = (spl06001_hal_i2c_t *)ctx;
    if (bus == NULL || bus->hi2c == NULL || buf == NULL || len == 0u) {
        return -1;
    }
    if (HAL_I2C_Mem_Write(bus->hi2c, (uint16_t)(bus->address_7bit << 1),
                          reg, I2C_MEMADD_SIZE_8BIT, (uint8_t *)buf, len,
                          bus->timeout_ms) != HAL_OK) {
        return -1;
    }
    return 0;
}

void spl06001_hal_delay_us(void *ctx, uint32_t us)
{
    (void)ctx;
    HAL_Delay((us + 999u) / 1000u);
}
