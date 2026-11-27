# Changelog

All notable changes to this project are documented in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2026-11-28

First public release. The public API is stable from this version on.

### Added

- Platform-independent I2C bus: read, write and microsecond-delay callbacks injected by the caller
- Both 7-bit addresses, `0x76` and `0x77`, so two parts can share one bus
- Calibration coefficient parsing from the 18 bytes at `0x10`, with 12/20/16-bit sign extension
- 24-bit signed raw pressure and temperature reads
- Per-channel rate (1 Hz to 128 Hz) and oversampling (1x to 128x) configuration
- Automatic `P_SHIFT` / `T_SHIFT` handling above 8x oversampling, as the datasheet requires
- Temperature-compensated pressure in Pa, temperature in °C and standard-atmosphere altitude
- Continuous, one-shot and idle modes
- STM32 HAL I2C adapter in `port/`
- STM32F103 two-sensor example in `examples/`
- Mock-bus unit tests covering coefficient parsing, compensation, sign handling, mode validation and parameter guards
- GitHub Actions workflow building and testing on Ubuntu

### Fixed

- Altitude used the reciprocal form `44330 * ((P0/P)^0.190295 - 1)`, which overestimated by about 23 m at 90 kPa and 90 m at 80 kPa. It now uses the standard `44330 * (1 - (P/P0)^0.190295)`.
- The default configuration was 16 Hz with 64x oversampling. One 64x conversion takes 104.4 ms, so a 62.5 ms period could never be met. The default is now 16 Hz with 16x (27.6 ms per channel).
- Register `0x09` was named `INT_FIFO_CFG`; it is `CFG_REG`. `INT_STS` is `0x0A`.
- `spl06001_set_mode()` accepted the meaningless code `0x04` (continuous mode with no channel selected); it is rejected now. `0x03` (single-shot pressure and temperature) is valid and is exposed as `SPL06001_MODE_SINGLE_BOTH`.

### Notes

- The temperature channel uses the external MEMS sensor (`TMP_CFG` bit7), as the datasheet requires; clearing it makes the temperature read wrong.
- The driver is not thread-safe; guard a shared `spl06001_t` instance if several tasks use it.
