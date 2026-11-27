# SPL06-001 Driver

[![ci](https://github.com/islufan/spl06001-driver/actions/workflows/ci.yml/badge.svg)](https://github.com/islufan/spl06001-driver/actions/workflows/ci.yml)

[**English**](README.md) | [简体中文](README.zh-CN.md)

A C99 driver for the SPL06-001 pressure and temperature sensor, written for bare-metal embedded targets. The driver only depends on the C99 standard library: the bus and the delay are injected as callbacks, so it ports to STM32, ESP32 or any other MCU. The repository includes an STM32 HAL I2C adapter, a two-sensor STM32F103 example and mock-bus unit tests that need no hardware.

## Features

- Both 7-bit I2C addresses, `0x76` and `0x77`, so two parts can share one bus
- Reads the 18 calibration bytes and sign-extends the 12/20/16-bit coefficients
- 24-bit raw pressure and temperature reads
- Oversampling from 1x to 128x and rates from 1 Hz to 128 Hz, per channel
- Temperature-compensated pressure, degrees Celsius and standard-atmosphere altitude
- Continuous, one-shot and idle modes
- STM32 HAL I2C adapter
- Mock-bus unit tests, no hardware required

## Layout

```text
src/       platform-independent driver
port/      STM32 HAL I2C adapter
examples/  STM32F103 two-sensor example
tests/     mock-bus unit tests
```

The original STM32 project also carried an ICM42688 driver, application-level pressure filtering, UART and LED code. This repository keeps only what the SPL06-001 driver needs, so porting does not drag unrelated peripheral dependencies along. The bit-banged I2C of the original project plugs in through the callbacks without touching `src/`.

## Quick Start

Implement three callbacks. `reg` is the 8-bit register address; return `0` on success and non-zero on failure.

```c
static int bus_read(void *ctx, uint8_t reg, uint8_t *buf, uint16_t len)
{
    return platform_i2c_read(*(uint8_t *)ctx, reg, buf, len);
}

static int bus_write(void *ctx, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    return platform_i2c_write(*(uint8_t *)ctx, reg, buf, len);
}

static void delay_us(void *ctx, uint32_t us)
{
    (void)ctx;
    platform_delay_us(us);
}

spl06001_t sensor;
uint8_t address = SPL06001_I2C_ADDR_76;
spl06001_status_t st = spl06001_init(
    &sensor, address, bus_read, bus_write, delay_us, &address);
if (st == SPL06001_OK) {
    spl06001_data_t data;
    if (spl06001_read_data(&sensor, SPL06001_DEFAULT_SEA_LEVEL_PA, &data) == SPL06001_OK) {
        /* data.pressure_pa, data.temperature_c, data.altitude_m */
    }
}
```

Initialization writes `0x09` to the reset register, waits 40 ms, verifies the chip ID (`0x10`), reads the calibration coefficients, sets both channels to 16 Hz with 16x oversampling and enters continuous mode.

```c
/* Switch to 8 Hz with 64x oversampling when higher resolution matters */
spl06001_set_rate(&sensor, SPL06001_SENSOR_PRESSURE,
                  SPL06001_RATE_8HZ, SPL06001_OVERSAMPLE_64);
spl06001_set_rate(&sensor, SPL06001_SENSOR_TEMPERATURE,
                  SPL06001_RATE_8HZ, SPL06001_OVERSAMPLE_64);
spl06001_set_mode(&sensor, SPL06001_MODE_CONTINUOUS_BOTH);
```

Two addresses on one bus mean two device instances. SDO tied low gives `0x76`; SDO high or floating gives `0x77`. Check the module schematic for the actual strapping.

## STM32 HAL

Add `port/` to the STM32Cube project and make sure `main.h` provides `I2C_HandleTypeDef`. Two parts can share `hi2c1`, each bound to its own address.

```c
spl06001_hal_i2c_t bus;
spl06001_hal_i2c_bind(&bus, &hi2c1, SPL06001_I2C_ADDR_76, 100);
spl06001_init(&sensor, SPL06001_I2C_ADDR_76,
              spl06001_hal_i2c_read, spl06001_hal_i2c_write,
              spl06001_hal_delay_us, &bus);
```

See `examples/stm32f103_basic.c` for the complete two-sensor example. The HAL delay rounds up to milliseconds, which covers the reset wait the driver requires.

## API

| Function | Purpose |
| :--- | :--- |
| `spl06001_init()` | Reset, verify the ID, read the coefficients, start continuous mode |
| `spl06001_soft_reset()` | Soft reset; re-initialization is required afterwards |
| `spl06001_set_rate()` | Set rate and oversampling of the pressure or temperature channel |
| `spl06001_set_mode()` | Idle, one-shot or continuous mode |
| `spl06001_read_raw()` | Read both 24-bit signed raw values |
| `spl06001_read_data()` | Read and convert pressure, temperature and altitude |
| `spl06001_read_pressure()` | Read the compensated pressure in Pa |
| `spl06001_read_temperature()` | Read the compensated temperature in °C |
| `spl06001_pressure_to_altitude()` | Convert pressure to altitude for a given sea-level pressure |
| `spl06001_get_calibration()` | Inspect the parsed calibration coefficients |
| `spl06001_read_reg()` / `spl06001_write_reg()` | Direct register access |

Status codes: `SPL06001_OK`, `SPL06001_ERR_PARAM`, `SPL06001_ERR_BUS`, `SPL06001_ERR_ID`, `SPL06001_ERR_STATE`.

## Configuration

Oversampling sets both the conversion time and the noise floor (datasheet Table 11):

| Enum | Factor | Conversion time | kP / kT |
| :--- | :--- | :--- | :--- |
| `SPL06001_OVERSAMPLE_1` | 1x | 3.6 ms | 524288 |
| `SPL06001_OVERSAMPLE_2` | 2x | 5.2 ms | 1572864 |
| `SPL06001_OVERSAMPLE_4` | 4x | 8.3 ms | 3670016 |
| `SPL06001_OVERSAMPLE_8` | 8x | 14.8 ms | 7864320 |
| `SPL06001_OVERSAMPLE_16` | 16x | 27.6 ms | 253952 |
| `SPL06001_OVERSAMPLE_32` | 32x | 51.2 ms | 516096 |
| `SPL06001_OVERSAMPLE_64` | 64x | 104.4 ms | 1040384 |
| `SPL06001_OVERSAMPLE_128` | 128x | 206.8 ms | 2088960 |

**The rate has to fit the oversampling.** In continuous mode pressure and temperature conversions alternate, so twice the conversion time must stay below one rate period.

| Rate | Period | Highest usable oversampling |
| :--- | :--- | :--- |
| 1 Hz | 1000 ms | 128x |
| 8 Hz | 125 ms | 32x (51.2 ms × 2) |
| 16 Hz | 62.5 ms | 16x (27.6 ms × 2) |
| 32 Hz | 31.25 ms | 8x (14.8 ms × 2) |

Above 8x the driver automatically sets `P_SHIFT` / `T_SHIFT` in `CFG_REG`, as the datasheet requires. The hardware right-shifts the result, which is why the scaling factors in the table are smaller for high oversampling.

## Data Conversion

```text
Traw_sc = Traw / kT          Praw_sc = Praw / kP

Tcomp   = c0 / 2 + c1 * Traw_sc
Pcomp   = c00 + Praw_sc * (c10 + Praw_sc * (c20 + Praw_sc * c30))
                + Traw_sc * c01
                + Traw_sc * Praw_sc * (c11 + Praw_sc * c21)
altitude = 44330 * (1 - (Pcomp / sea_level) ^ 0.190295)
```

`c0` and `c1` are 12-bit, `c00` and `c10` are 20-bit, the rest are 16-bit. All of them are read from the 18 bytes starting at `0x10` and sign-extended by the driver.

Pass the local sea-level pressure as `sea_level_pa`; `SPL06001_DEFAULT_SEA_LEVEL_PA` is standard atmosphere.

## Build and Test

```bash
cmake -S . -B build -DSPL06001_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

When the library is added as a subdirectory, tests are off by default.

```cmake
add_subdirectory(spl06001-driver)
target_link_libraries(my_app PRIVATE spl06001)
```

## Troubleshooting

- The chip ID register `0x0D` should read `0x10`. If it does not, check the address, the pull-ups and the supply.
- The registers are only accessible 40 ms after a reset.
- The temperature channel must use the external MEMS sensor: the driver sets bit7 (`TMP_EXT`) of `TMP_CFG`. The datasheet requires this; clearing it makes the temperature read wrong.
- Oversampling above 8x requires `P_SHIFT` / `T_SHIFT`. The driver handles that automatically, so do not drop those bits when writing the registers by hand.
- A rate that is too high for the chosen oversampling silently drops samples, which shows up as a reading that stops updating.

## License

MIT
