/**
 * @file    spl06001_hal.h
 * @brief   SPL06-001 与 STM32 HAL I2C 的适配层
 * @license MIT
 *
 * 纯 C 或其他平台使用时无需编译本目录。适配层使用 HAL 的内存读写
 * 接口，地址参数保持为 7 位地址，底层会自动左移一位。
 */
#ifndef SPL06001_HAL_H
#define SPL06001_HAL_H

#include "spl06001.h"
#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint16_t address_7bit;
    uint32_t timeout_ms;
} spl06001_hal_i2c_t;

void spl06001_hal_i2c_bind(spl06001_hal_i2c_t *bus,
                           I2C_HandleTypeDef *hi2c,
                           uint8_t address_7bit,
                           uint32_t timeout_ms);

int spl06001_hal_i2c_read(void *ctx, uint8_t reg, uint8_t *buf, uint16_t len);
int spl06001_hal_i2c_write(void *ctx, uint8_t reg, const uint8_t *buf, uint16_t len);
void spl06001_hal_delay_us(void *ctx, uint32_t us);

#ifdef __cplusplus
}
#endif

#endif /* SPL06001_HAL_H */
