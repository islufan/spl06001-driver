/**
 * @file    spl06001.c
 * @brief   SPL06-001 驱动实现
 * @license MIT
 */
#include "spl06001.h"

#include <math.h>
#include <stddef.h>

static const uint32_t scale_factors[8] = {
    524288u, 1572864u, 3670016u, 7864320u,
    253952u, 516096u, 1040384u, 2088960u
};

static spl06001_status_t bus_read(spl06001_t *dev, uint8_t reg,
                                  uint8_t *buf, uint16_t len)
{
    if (dev == NULL || dev->read == NULL || buf == NULL || len == 0u) {
        return SPL06001_ERR_PARAM;
    }
    return dev->read(dev->ctx, reg, buf, len) == 0
               ? SPL06001_OK : SPL06001_ERR_BUS;
}

static spl06001_status_t bus_write(spl06001_t *dev, uint8_t reg,
                                   const uint8_t *buf, uint16_t len)
{
    if (dev == NULL || dev->write == NULL || buf == NULL || len == 0u) {
        return SPL06001_ERR_PARAM;
    }
    return dev->write(dev->ctx, reg, buf, len) == 0
               ? SPL06001_OK : SPL06001_ERR_BUS;
}

static int32_t sign_extend(uint32_t value, unsigned bits)
{
    const uint32_t sign = 1u << (bits - 1u);
    const uint32_t mask = (1u << bits) - 1u;
    value &= mask;
    if ((value & sign) != 0u) {
        value |= ~mask;
    }
    return (int32_t)value;
}

static spl06001_status_t read_calibration(spl06001_t *dev)
{
    uint8_t b[SPL06001_CALIBRATION_LENGTH] = {0};
    spl06001_status_t st = bus_read(dev, SPL06001_REG_CALIBRATION,
                                    b, (uint16_t)sizeof(b));
    if (st != SPL06001_OK) {
        return st;
    }

    dev->calibration.c0 = (int16_t)sign_extend(
        ((uint32_t)b[0] << 4) | ((uint32_t)b[1] >> 4), 12u);
    dev->calibration.c1 = (int16_t)sign_extend(
        ((uint32_t)(b[1] & 0x0Fu) << 8) | b[2], 12u);
    dev->calibration.c00 = sign_extend(
        ((uint32_t)b[3] << 12) | ((uint32_t)b[4] << 4) | ((uint32_t)b[5] >> 4), 20u);
    dev->calibration.c10 = sign_extend(
        ((uint32_t)(b[5] & 0x0Fu) << 16) | ((uint32_t)b[6] << 8) | b[7], 20u);
    dev->calibration.c01 = (int16_t)((uint16_t)b[8] << 8 | b[9]);
    dev->calibration.c11 = (int16_t)((uint16_t)b[10] << 8 | b[11]);
    dev->calibration.c20 = (int16_t)((uint16_t)b[12] << 8 | b[13]);
    dev->calibration.c21 = (int16_t)((uint16_t)b[14] << 8 | b[15]);
    dev->calibration.c30 = (int16_t)((uint16_t)b[16] << 8 | b[17]);
    return SPL06001_OK;
}

static float compensate_temperature(const spl06001_t *dev, int32_t raw)
{
    const float t_scaled = (float)raw / (float)dev->temperature_scale;
    return (float)dev->calibration.c0 * 0.5f
         + (float)dev->calibration.c1 * t_scaled;
}

static float compensate_pressure(const spl06001_t *dev, int32_t pressure_raw,
                                 int32_t temperature_raw)
{
    const float t_scaled = (float)temperature_raw / (float)dev->temperature_scale;
    const float p_scaled = (float)pressure_raw / (float)dev->pressure_scale;
    const float qua2 = (float)dev->calibration.c10
                     + p_scaled * ((float)dev->calibration.c20
                     + p_scaled * (float)dev->calibration.c30);
    const float qua3 = t_scaled * p_scaled
                     * ((float)dev->calibration.c11
                     + p_scaled * (float)dev->calibration.c21);
    return (float)dev->calibration.c00 + p_scaled * qua2
         + t_scaled * (float)dev->calibration.c01 + qua3;
}

static bool address_valid(uint8_t address)
{
    return address == SPL06001_I2C_ADDR_76 || address == SPL06001_I2C_ADDR_77;
}

spl06001_status_t spl06001_read_reg(spl06001_t *dev, uint8_t reg, uint8_t *value)
{
    return bus_read(dev, reg, value, 1u);
}

spl06001_status_t spl06001_write_reg(spl06001_t *dev, uint8_t reg, uint8_t value)
{
    return bus_write(dev, reg, &value, 1u);
}

spl06001_status_t spl06001_soft_reset(spl06001_t *dev)
{
    if (dev == NULL || dev->delay_us == NULL) {
        return SPL06001_ERR_PARAM;
    }

    spl06001_status_t st = spl06001_write_reg(dev, SPL06001_REG_RESET,
                                               SPL06001_SOFT_RESET_VALUE);
    if (st != SPL06001_OK) {
        return st;
    }
    dev->delay_us(dev->ctx, 40000u);
    dev->ready = false;
    dev->pressure_scale = scale_factors[SPL06001_OVERSAMPLE_1];
    dev->temperature_scale = scale_factors[SPL06001_OVERSAMPLE_1];
    return SPL06001_OK;
}

spl06001_status_t spl06001_set_rate(spl06001_t *dev, spl06001_sensor_t sensor,
                                    spl06001_rate_t rate,
                                    spl06001_oversample_t oversample)
{
    if (dev == NULL || dev->read == NULL || dev->write == NULL) {
        return SPL06001_ERR_PARAM;
    }
    if (sensor != SPL06001_SENSOR_PRESSURE &&
        sensor != SPL06001_SENSOR_TEMPERATURE) {
        return SPL06001_ERR_PARAM;
    }
    if ((unsigned)rate > (unsigned)SPL06001_RATE_128HZ ||
        (unsigned)oversample > (unsigned)SPL06001_OVERSAMPLE_128) {
        return SPL06001_ERR_PARAM;
    }

    const uint8_t shift_bit = sensor == SPL06001_SENSOR_PRESSURE ? 0x04u : 0x08u;
    const uint8_t reg = sensor == SPL06001_SENSOR_PRESSURE
                            ? SPL06001_REG_PRESSURE_CFG
                            : SPL06001_REG_TEMPERATURE_CFG;
    const uint8_t value = (uint8_t)(((uint8_t)rate << 4)
                              | (uint8_t)oversample
                              | (sensor == SPL06001_SENSOR_TEMPERATURE ? 0x80u : 0u));

    spl06001_status_t st = spl06001_write_reg(dev, reg, value);
    if (st != SPL06001_OK) {
        return st;
    }

    uint8_t int_fifo = 0;
    st = spl06001_read_reg(dev, SPL06001_REG_CFG, &int_fifo);
    if (st != SPL06001_OK) {
        return st;
    }
    if ((unsigned)oversample > (unsigned)SPL06001_OVERSAMPLE_8) {
        int_fifo = (uint8_t)(int_fifo | shift_bit);
    } else {
        int_fifo = (uint8_t)(int_fifo & (uint8_t)~shift_bit);
    }
    st = spl06001_write_reg(dev, SPL06001_REG_CFG, int_fifo);
    if (st == SPL06001_OK) {
        if (sensor == SPL06001_SENSOR_PRESSURE) {
            dev->pressure_scale = scale_factors[oversample];
        } else {
            dev->temperature_scale = scale_factors[oversample];
        }
    }
    return st;
}

spl06001_status_t spl06001_set_mode(spl06001_t *dev, uint8_t mode)
{
    if (dev == NULL) {
        return SPL06001_ERR_PARAM;
    }
    /* 手册只定义 0~2（单次）与 5~7（连续），3 和 4 为保留值 */
    if (mode > SPL06001_MODE_CONTINUOUS_BOTH ||
        (mode > SPL06001_MODE_TEMPERATURE && mode < SPL06001_MODE_CONTINUOUS_PRESSURE)) {
        return SPL06001_ERR_PARAM;
    }
    return spl06001_write_reg(dev, SPL06001_REG_MODE_CFG, mode);
}

spl06001_status_t spl06001_read_raw(spl06001_t *dev, spl06001_raw_t *out)
{
    if (dev == NULL || out == NULL) {
        return SPL06001_ERR_PARAM;
    }
    if (!dev->ready || dev->pressure_scale == 0u || dev->temperature_scale == 0u) {
        return SPL06001_ERR_STATE;
    }

    uint8_t b[SPL06001_RAW_FRAME_LENGTH] = {0};
    spl06001_status_t st = bus_read(dev, SPL06001_REG_PRESSURE_MSB,
                                    b, (uint16_t)sizeof(b));
    if (st != SPL06001_OK) {
        return st;
    }
    out->pressure = sign_extend(((uint32_t)b[0] << 16)
                               | ((uint32_t)b[1] << 8) | b[2], 24u);
    out->temperature = sign_extend(((uint32_t)b[3] << 16)
                                 | ((uint32_t)b[4] << 8) | b[5], 24u);
    return SPL06001_OK;
}

float spl06001_pressure_to_altitude(float pressure_pa, float sea_level_pa)
{
    if (pressure_pa <= 0.0f || sea_level_pa <= 0.0f) {
        return 0.0f;
    }
    /* 标准气压高度公式：h = 44330 * (1 - (P / P0) ^ 0.190295) */
    return 44330.0f * (1.0f - powf(pressure_pa / sea_level_pa, 0.19029495f));
}

spl06001_status_t spl06001_read_data(spl06001_t *dev, float sea_level_pa,
                                     spl06001_data_t *out)
{
    if (dev == NULL || out == NULL || sea_level_pa <= 0.0f) {
        return SPL06001_ERR_PARAM;
    }

    spl06001_raw_t raw;
    spl06001_status_t st = spl06001_read_raw(dev, &raw);
    if (st != SPL06001_OK) {
        return st;
    }
    out->pressure_raw = raw.pressure;
    out->temperature_raw = raw.temperature;
    out->temperature_c = compensate_temperature(dev, raw.temperature);
    out->pressure_pa = compensate_pressure(dev, raw.pressure, raw.temperature);
    out->altitude_m = spl06001_pressure_to_altitude(out->pressure_pa, sea_level_pa);
    return SPL06001_OK;
}

spl06001_status_t spl06001_read_temperature(spl06001_t *dev, float *temperature_c)
{
    if (dev == NULL || temperature_c == NULL) {
        return SPL06001_ERR_PARAM;
    }
    spl06001_raw_t raw;
    spl06001_status_t st = spl06001_read_raw(dev, &raw);
    if (st == SPL06001_OK) {
        *temperature_c = compensate_temperature(dev, raw.temperature);
    }
    return st;
}

spl06001_status_t spl06001_read_pressure(spl06001_t *dev, float *pressure_pa)
{
    if (dev == NULL || pressure_pa == NULL) {
        return SPL06001_ERR_PARAM;
    }
    spl06001_raw_t raw;
    spl06001_status_t st = spl06001_read_raw(dev, &raw);
    if (st == SPL06001_OK) {
        *pressure_pa = compensate_pressure(dev, raw.pressure, raw.temperature);
    }
    return st;
}

const spl06001_calibration_t *spl06001_get_calibration(const spl06001_t *dev)
{
    return dev == NULL ? NULL : &dev->calibration;
}

spl06001_status_t spl06001_init(spl06001_t *dev, uint8_t address,
                                spl06001_bus_read_fn read,
                                spl06001_bus_write_fn write,
                                spl06001_delay_us_fn delay_us, void *ctx)
{
    if (dev == NULL || read == NULL || write == NULL || delay_us == NULL ||
        !address_valid(address)) {
        return SPL06001_ERR_PARAM;
    }

    dev->read = read;
    dev->write = write;
    dev->delay_us = delay_us;
    dev->ctx = ctx;
    dev->address = address;
    dev->ready = false;
    dev->pressure_scale = 0u;
    dev->temperature_scale = 0u;

    spl06001_status_t st = spl06001_soft_reset(dev);
    if (st != SPL06001_OK) {
        return st;
    }

    uint8_t chip_id = 0;
    st = spl06001_read_reg(dev, SPL06001_REG_CHIP_ID, &chip_id);
    if (st != SPL06001_OK) {
        return st;
    }
    if (chip_id != SPL06001_CHIP_ID) {
        return SPL06001_ERR_ID;
    }

    st = read_calibration(dev);
    if (st != SPL06001_OK) {
        return st;
    }
    st = spl06001_set_rate(dev, SPL06001_SENSOR_PRESSURE,
                           SPL06001_RATE_16HZ, SPL06001_OVERSAMPLE_16);
    if (st != SPL06001_OK) {
        return st;
    }
    st = spl06001_set_rate(dev, SPL06001_SENSOR_TEMPERATURE,
                           SPL06001_RATE_16HZ, SPL06001_OVERSAMPLE_16);
    if (st != SPL06001_OK) {
        return st;
    }
    st = spl06001_set_mode(dev, SPL06001_MODE_CONTINUOUS_BOTH);
    if (st == SPL06001_OK) {
        dev->ready = true;
    }
    return st;
}
