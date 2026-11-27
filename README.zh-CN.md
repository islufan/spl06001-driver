# SPL06-001 驱动

[![ci](https://github.com/islufan/spl06001-driver/actions/workflows/ci.yml/badge.svg)](https://github.com/islufan/spl06001-driver/actions/workflows/ci.yml)

[English](README.md) | **简体中文**

面向嵌入式 C99 的 SPL06-001 气压与温度传感器驱动。驱动本体只依赖 C99 标准库，总线和延时通过回调提供，因此可以移植到 STM32、ESP32 或其他微控制器。工程包含 STM32 HAL I2C 适配层、STM32F103 双器件示例和不需要硬件的 mock 测试。

## 特性

- 支持 SPL06-001 的 7 位 I2C 地址 `0x76` 与 `0x77`，同一总线可挂两片
- 自动读取 18 字节校准系数并完成 12/20/16 位符号扩展
- 压力、温度 24 位原始数据读取
- 过采样 1~128 倍、测量速率 1~128 Hz 可独立配置
- 温度补偿压力、摄氏温度和标准气压高度换算
- 连续 / 单次 / 空闲模式
- STM32 HAL I2C 适配层
- 无硬件 mock 单元测试

## 项目结构

```text
src/       平台无关驱动
port/      STM32 HAL I2C 适配层
examples/  STM32F103 双器件示例
tests/     mock 单元测试
```

原始 STM32 工程还包含 ICM42688、业务层气压滤波、串口和 LED 等内容。本工程只保留 SPL06-001 驱动需要的代码，避免移植时引入无关外设依赖。原工程使用的标准外设库位操作 I2C 可以通过回调直接接入，无需修改 `src/`。

## 快速开始

先实现三个回调。读写回调中的 `reg` 是 8 位寄存器地址，返回 `0` 表示成功，非 `0` 表示失败。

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
        /* data.pressure_pa、data.temperature_c、data.altitude_m */
    }
}
```

初始化会向复位寄存器写入 `0x09`，等待 40 ms，校验芯片 ID（`0x10`），读取校准系数，把压力和温度都设为 16 Hz、16 倍过采样，然后进入连续测量模式。

```c
/* 需要更高精度时改为 8 Hz + 64 倍过采样 */
spl06001_set_rate(&sensor, SPL06001_SENSOR_PRESSURE,
                  SPL06001_RATE_8HZ, SPL06001_OVERSAMPLE_64);
spl06001_set_rate(&sensor, SPL06001_SENSOR_TEMPERATURE,
                  SPL06001_RATE_8HZ, SPL06001_OVERSAMPLE_64);
spl06001_set_mode(&sensor, SPL06001_MODE_CONTINUOUS_BOTH);
```

同一条 I2C 总线上的两个地址使用两个设备实例。SDO 接地时为 `0x76`，SDO 拉高或悬空时为 `0x77`，具体电平以模块原理图为准。

## STM32 HAL

将 `port/` 加入 STM32Cube 工程，并确保 `main.h` 能提供 `I2C_HandleTypeDef`。两个器件可以共享 `hi2c1`，各自绑定不同地址。

```c
spl06001_hal_i2c_t bus;
spl06001_hal_i2c_bind(&bus, &hi2c1, SPL06001_I2C_ADDR_76, 100);
spl06001_init(&sensor, SPL06001_I2C_ADDR_76,
              spl06001_hal_i2c_read, spl06001_hal_i2c_write,
              spl06001_hal_delay_us, &bus);
```

完整示例见 `examples/stm32f103_basic.c`。HAL 延时接口按毫秒向上取整，满足驱动的复位等待要求。

## API

| 函数 | 作用 |
| :--- | :--- |
| `spl06001_init()` | 复位、校验 ID、读取校准系数并启动连续模式 |
| `spl06001_soft_reset()` | 执行软复位，之后需重新初始化 |
| `spl06001_set_rate()` | 设置压力或温度的测量速率和过采样 |
| `spl06001_set_mode()` | 设置空闲、单次或连续模式 |
| `spl06001_read_raw()` | 读取两个 24 位有符号原始值 |
| `spl06001_read_data()` | 读取并换算压力、温度和海拔 |
| `spl06001_read_pressure()` | 读取补偿压力，单位 Pa |
| `spl06001_read_temperature()` | 读取补偿温度，单位 ℃ |
| `spl06001_pressure_to_altitude()` | 按给定海平面压力换算海拔 |
| `spl06001_get_calibration()` | 读取已解析的校准系数 |
| `spl06001_read_reg()` / `spl06001_write_reg()` | 直接访问寄存器 |

状态码包括 `SPL06001_OK`、`SPL06001_ERR_PARAM`、`SPL06001_ERR_BUS`、`SPL06001_ERR_ID` 和 `SPL06001_ERR_STATE`。

## 配置

过采样决定单次测量时间与噪声（手册 Table 11）：

| 枚举 | 倍数 | 测量时间 | kP / kT |
| :--- | :--- | :--- | :--- |
| `SPL06001_OVERSAMPLE_1` | 1x | 3.6 ms | 524288 |
| `SPL06001_OVERSAMPLE_2` | 2x | 5.2 ms | 1572864 |
| `SPL06001_OVERSAMPLE_4` | 4x | 8.3 ms | 3670016 |
| `SPL06001_OVERSAMPLE_8` | 8x | 14.8 ms | 7864320 |
| `SPL06001_OVERSAMPLE_16` | 16x | 27.6 ms | 253952 |
| `SPL06001_OVERSAMPLE_32` | 32x | 51.2 ms | 516096 |
| `SPL06001_OVERSAMPLE_64` | 64x | 104.4 ms | 1040384 |
| `SPL06001_OVERSAMPLE_128` | 128x | 206.8 ms | 2088960 |

**速率必须和过采样匹配**：连续模式下压力和温度轮流测量，所以「2 × 测量时间」必须小于 1/速率。

| 速率 | 周期 | 可用最大过采样 |
| :--- | :--- | :--- |
| 1 Hz | 1000 ms | 128x |
| 8 Hz | 125 ms | 32x（51.2 ms × 2） |
| 16 Hz | 62.5 ms | 16x（27.6 ms × 2） |
| 32 Hz | 31.25 ms | 8x（14.8 ms × 2） |

过采样大于 8 倍时，驱动会自动置 `CFG_REG` 的 `P_SHIFT` / `T_SHIFT` 位（手册要求），硬件会把结果右移，因此换算系数要用上表对应的 kP / kT。

## 数据换算

```text
Traw_sc = Traw / kT          Praw_sc = Praw / kP

Tcomp   = c0 / 2 + c1 * Traw_sc
Pcomp   = c00 + Praw_sc * (c10 + Praw_sc * (c20 + Praw_sc * c30))
                + Traw_sc * c01
                + Traw_sc * Praw_sc * (c11 + Praw_sc * c21)
海拔     = 44330 * (1 - (Pcomp / sea_level) ^ 0.190295)
```

`c0`、`c1` 为 12 位，`c00`、`c10` 为 20 位，其余系数为 16 位，均从 `0x10` 起的 18 字节读取并做符号扩展。

`spl06001_read_data()` 的 `sea_level_pa` 应使用当地天气或应用设置的海平面气压；标准大气压可用 `SPL06001_DEFAULT_SEA_LEVEL_PA`。

## 构建和测试

```bash
cmake -S . -B build -DSPL06001_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

作为子目录集成时，测试默认关闭。

```cmake
add_subdirectory(spl06001-driver)
target_link_libraries(my_app PRIVATE spl06001)
```

## 常见问题

- 芯片 ID 寄存器 `0x0D` 应读到 `0x10`。读不到时检查地址、上拉电阻与供电。
- 复位后需要 40 ms 才能访问寄存器。
- 温度通道必须使用外部 MEMS 传感器：驱动会把 `TMP_CFG` 的 bit7（`TMP_EXT`）置 1。手册要求如此，置 0 温度会读错。
- 过采样大于 8 倍必须置 `P_SHIFT` / `T_SHIFT`，驱动已自动处理；手工写寄存器时不要漏掉。
- 速率配得太高会丢样本（见上面的速率表），表现为读数长时间不变。

## 许可

MIT
