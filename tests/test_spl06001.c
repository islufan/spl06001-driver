/**
 * @file    test_spl06001.c
 * @brief   SPL06-001 mock 总线测试，不需要真实硬件
 * @license MIT
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "spl06001.h"

static uint8_t regs[256];
static int bus_failed;
static uint32_t delay_total_us;
static int failures;

#define CHECK(condition, name) do { \
    if (condition) { printf("  ok   : %s\n", name); } \
    else { printf("  FAIL : %s\n", name); failures++; } \
} while (0)

static void reset_mock(void)
{
    memset(regs, 0, sizeof(regs));
    regs[SPL06001_REG_CHIP_ID] = SPL06001_CHIP_ID;
    bus_failed = 0;
    delay_total_us = 0u;
}

static int mock_read(void *ctx, uint8_t reg, uint8_t *buf, uint16_t len)
{
    (void)ctx;
    if (bus_failed || buf == NULL) {
        return -1;
    }
    for (uint16_t i = 0; i < len; i++) {
        buf[i] = regs[(uint8_t)(reg + i)];
    }
    return 0;
}

static int mock_write(void *ctx, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    (void)ctx;
    if (bus_failed || buf == NULL) {
        return -1;
    }
    for (uint16_t i = 0; i < len; i++) {
        regs[(uint8_t)(reg + i)] = buf[i];
    }
    return 0;
}

static void mock_delay(void *ctx, uint32_t us)
{
    (void)ctx;
    delay_total_us += us;
}

static spl06001_t make_device(void)
{
    spl06001_t dev;
    memset(&dev, 0, sizeof(dev));
    (void)spl06001_init(&dev, SPL06001_I2C_ADDR_76,
                        mock_read, mock_write, mock_delay, NULL);
    return dev;
}

static void set_raw24(uint8_t reg, int32_t value)
{
    uint32_t encoded = (uint32_t)value & 0x00FFFFFFu;
    regs[reg] = (uint8_t)(encoded >> 16);
    regs[(uint8_t)(reg + 1u)] = (uint8_t)(encoded >> 8);
    regs[(uint8_t)(reg + 2u)] = (uint8_t)encoded;
}

static void test_init(void)
{
    printf("[test] init, reset, id and defaults\n");
    reset_mock();
    spl06001_t dev;
    memset(&dev, 0, sizeof(dev));
    CHECK(spl06001_init(&dev, SPL06001_I2C_ADDR_76,
                        mock_read, mock_write, mock_delay, NULL) == SPL06001_OK,
          "init returns SPL06001_OK");
    CHECK(dev.ready, "device is ready");
    CHECK(delay_total_us >= 40000u, "reset waits at least 40 ms");
    CHECK(regs[SPL06001_REG_PRESSURE_CFG] == 0x44u,
          "pressure defaults to 16 Hz / 64x");
    CHECK(regs[SPL06001_REG_TEMPERATURE_CFG] == 0xC4u,
          "temperature defaults to internal sensor / 16 Hz / 64x");
    CHECK(regs[SPL06001_REG_CFG] == 0x0Cu,
          "result shift enabled for both channels");
    CHECK(regs[SPL06001_REG_MODE_CFG] == SPL06001_MODE_CONTINUOUS_BOTH,
          "continuous pressure and temperature mode");
}

static void test_id_and_bus_errors(void)
{
    printf("[test] id, address and bus errors\n");
    reset_mock();
    regs[SPL06001_REG_CHIP_ID] = 0x00u;
    spl06001_t dev;
    memset(&dev, 0, sizeof(dev));
    CHECK(spl06001_init(&dev, SPL06001_I2C_ADDR_76,
                        mock_read, mock_write, mock_delay, NULL) == SPL06001_ERR_ID,
          "wrong chip id rejected");

    reset_mock();
    bus_failed = 1;
    CHECK(spl06001_init(&dev, SPL06001_I2C_ADDR_76,
                        mock_read, mock_write, mock_delay, NULL) == SPL06001_ERR_BUS,
          "bus failure propagated");
    CHECK(spl06001_init(&dev, 0x75u, mock_read, mock_write,
                        mock_delay, NULL) == SPL06001_ERR_PARAM,
          "invalid address rejected");
}

static void test_raw_and_compensation(void)
{
    printf("[test] raw sign extension and compensation\n");
    reset_mock();
    /* c0 = 20, c1 = 2, c00 = 100000; remaining coefficients are zero. */
    regs[0x10] = 0x01u;
    regs[0x11] = 0x40u;
    regs[0x12] = 0x02u;
    regs[0x13] = 0x18u;
    regs[0x14] = 0x6Au;
    spl06001_t dev = make_device();
    set_raw24(SPL06001_REG_PRESSURE_MSB, 0);
    set_raw24(SPL06001_REG_TEMPERATURE_MSB, 0);

    spl06001_raw_t raw;
    CHECK(spl06001_read_raw(&dev, &raw) == SPL06001_OK, "read_raw succeeds");
    CHECK(raw.pressure == 0 && raw.temperature == 0, "zero raw values preserved");

    spl06001_data_t data;
    CHECK(spl06001_read_data(&dev, 101325.0f, &data) == SPL06001_OK,
          "read_data succeeds");
    CHECK(fabsf(data.temperature_c - 10.0f) < 0.001f,
          "temperature compensation uses calibration");
    CHECK(fabsf(data.pressure_pa - 100000.0f) < 0.1f,
          "pressure compensation uses calibration");
    CHECK(fabsf(data.altitude_m - 110.9f) < 0.8f,
          "altitude conversion uses sea-level pressure");

    set_raw24(SPL06001_REG_PRESSURE_MSB, -1);
    set_raw24(SPL06001_REG_TEMPERATURE_MSB, -2);
    CHECK(spl06001_read_raw(&dev, &raw) == SPL06001_OK, "read negative raw values");
    CHECK(raw.pressure == -1 && raw.temperature == -2,
          "24-bit values sign-extend correctly");
}

static void test_configuration(void)
{
    printf("[test] rate, oversampling and mode configuration\n");
    reset_mock();
    spl06001_t dev = make_device();
    CHECK(spl06001_set_rate(&dev, SPL06001_SENSOR_PRESSURE,
                            SPL06001_RATE_4HZ, SPL06001_OVERSAMPLE_8) == SPL06001_OK,
          "set pressure rate succeeds");
    CHECK(regs[SPL06001_REG_PRESSURE_CFG] == 0x23u,
          "pressure rate and oversampling encoded");
    CHECK((regs[SPL06001_REG_CFG] & 0x04u) == 0u,
          "pressure result shift cleared below 16x");
    CHECK(spl06001_set_mode(&dev, SPL06001_MODE_IDLE) == SPL06001_OK,
          "set idle mode succeeds");
    CHECK(spl06001_set_mode(&dev, SPL06001_MODE_SINGLE_BOTH) == SPL06001_OK,
          "single-shot pressure and temperature mode accepted");
    CHECK(regs[SPL06001_REG_MODE_CFG] == SPL06001_MODE_SINGLE_BOTH,
          "single-shot both written to MEAS_CFG");
    CHECK(spl06001_set_mode(&dev, 0x04u) == SPL06001_ERR_PARAM,
          "continuous mode without a channel rejected");
    CHECK(spl06001_set_mode(&dev, 0x08u) == SPL06001_ERR_PARAM,
          "out-of-range mode rejected");
    CHECK(spl06001_set_rate(&dev, (spl06001_sensor_t)2,
                            SPL06001_RATE_1HZ, SPL06001_OVERSAMPLE_1) == SPL06001_ERR_PARAM,
          "invalid sensor rejected");
}

static void test_parameter_guards(void)
{
    printf("[test] parameter guards\n");
    reset_mock();
    spl06001_t dev = make_device();
    CHECK(spl06001_init(NULL, SPL06001_I2C_ADDR_76,
                        mock_read, mock_write, mock_delay, NULL) == SPL06001_ERR_PARAM,
          "init(NULL) rejected");
    CHECK(spl06001_read_data(&dev, 0.0f, NULL) == SPL06001_ERR_PARAM,
          "invalid read_data arguments rejected");
    CHECK(spl06001_read_raw(&dev, NULL) == SPL06001_ERR_PARAM,
          "read_raw(NULL) rejected");
    CHECK(spl06001_pressure_to_altitude(0.0f, 101325.0f) == 0.0f,
          "invalid pressure returns zero altitude");
    /* regression: the reciprocal form used to overestimate by ~23 m at 90000 Pa */
    CHECK(fabsf(spl06001_pressure_to_altitude(90000.0f, 101325.0f) - 988.6f) < 1.0f,
          "altitude matches the standard barometric formula");
}

int main(void)
{
    printf("=== spl06001 unit tests ===\n");
    test_init();
    test_id_and_bus_errors();
    test_raw_and_compensation();
    test_configuration();
    test_parameter_guards();
    printf("=== %s (%d failure%s) ===\n", failures == 0 ? "PASS" : "FAIL",
           failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
