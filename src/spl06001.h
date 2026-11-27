/**
 * @file    spl06001.h
 * @brief   SPL06-001 气压/温度传感器驱动公共接口
 * @author  LuFan
 * @date    2026-11-27
 * @license MIT
 *
 * 面向嵌入式 C99。I2C 读写和延时通过回调注入，驱动本体不依赖
 * STM32、RTOS 或其他平台 SDK。一个实例对应一个 SPL06-001 器件，
 * 因此可以在同一条 I2C 总线上同时使用 0x76 和 0x77 两个地址。
 */
#ifndef SPL06001_H
#define SPL06001_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* I2C 地址与器件标识 */
#define SPL06001_I2C_ADDR_76       0x76u
#define SPL06001_I2C_ADDR_77       0x77u
#define SPL06001_CHIP_ID           0x10u
#define SPL06001_SOFT_RESET_VALUE  0x09u
#define SPL06001_DEFAULT_SEA_LEVEL_PA 101325.0f

/* 寄存器地址 */
#define SPL06001_REG_PRESSURE_MSB      0x00u
#define SPL06001_REG_TEMPERATURE_MSB   0x03u
#define SPL06001_REG_PRESSURE_CFG      0x06u
#define SPL06001_REG_TEMPERATURE_CFG   0x07u
#define SPL06001_REG_MODE_CFG          0x08u
#define SPL06001_REG_CFG              0x09u
#define SPL06001_REG_INT_STATUS        0x0Au
#define SPL06001_REG_FIFO_STATUS       0x0Bu
#define SPL06001_REG_RESET             0x0Cu
#define SPL06001_REG_CHIP_ID           0x0Du
#define SPL06001_REG_CALIBRATION       0x10u

#define SPL06001_CALIBRATION_LENGTH    18u
#define SPL06001_RAW_FRAME_LENGTH      6u

/* MODE_CFG[2:0] */
#define SPL06001_MODE_IDLE                 0x00u
#define SPL06001_MODE_PRESSURE             0x01u
#define SPL06001_MODE_TEMPERATURE          0x02u
#define SPL06001_MODE_SINGLE_BOTH          0x03u
#define SPL06001_MODE_CONTINUOUS_PRESSURE  0x05u
#define SPL06001_MODE_CONTINUOUS_TEMPERATURE 0x06u
#define SPL06001_MODE_CONTINUOUS_BOTH      0x07u

typedef enum {
    SPL06001_OK = 0,
    SPL06001_ERR_PARAM,
    SPL06001_ERR_BUS,
    SPL06001_ERR_ID,
    SPL06001_ERR_STATE
} spl06001_status_t;

typedef int (*spl06001_bus_read_fn)(void *ctx, uint8_t reg, uint8_t *buf, uint16_t len);
typedef int (*spl06001_bus_write_fn)(void *ctx, uint8_t reg, const uint8_t *buf, uint16_t len);
typedef void (*spl06001_delay_us_fn)(void *ctx, uint32_t us);

typedef enum {
    SPL06001_SENSOR_PRESSURE = 0,
    SPL06001_SENSOR_TEMPERATURE = 1
} spl06001_sensor_t;

/** 测量速率编码，枚举值就是配置寄存器的 bit[6:4] 编码。 */
typedef enum {
    SPL06001_RATE_1HZ = 0,
    SPL06001_RATE_2HZ,
    SPL06001_RATE_4HZ,
    SPL06001_RATE_8HZ,
    SPL06001_RATE_16HZ,
    SPL06001_RATE_32HZ,
    SPL06001_RATE_64HZ,
    SPL06001_RATE_128HZ
} spl06001_rate_t;

/** 过采样编码，枚举值就是配置寄存器的 bit[2:0] 编码。 */
typedef enum {
    SPL06001_OVERSAMPLE_1 = 0,
    SPL06001_OVERSAMPLE_2,
    SPL06001_OVERSAMPLE_4,
    SPL06001_OVERSAMPLE_8,
    SPL06001_OVERSAMPLE_16,
    SPL06001_OVERSAMPLE_32,
    SPL06001_OVERSAMPLE_64,
    SPL06001_OVERSAMPLE_128
} spl06001_oversample_t;

typedef struct {
    int16_t c0;
    int16_t c1;
    int32_t c00;
    int32_t c10;
    int16_t c01;
    int16_t c11;
    int16_t c20;
    int16_t c21;
    int16_t c30;
} spl06001_calibration_t;

typedef struct {
    int32_t pressure;
    int32_t temperature;
} spl06001_raw_t;

typedef struct {
    int32_t pressure_raw;
    int32_t temperature_raw;
    float pressure_pa;
    float temperature_c;
    float altitude_m;
} spl06001_data_t;

typedef struct {
    spl06001_bus_read_fn  read;
    spl06001_bus_write_fn write;
    spl06001_delay_us_fn  delay_us;
    void *ctx;
    uint8_t address;
    spl06001_calibration_t calibration;
    uint32_t pressure_scale;
    uint32_t temperature_scale;
    bool ready;
} spl06001_t;

/** 初始化：复位、读取芯片 ID 和校准系数、配置 16 Hz/64 倍过采样并进入连续模式。 */
spl06001_status_t spl06001_init(spl06001_t *dev, uint8_t address,
                                spl06001_bus_read_fn read,
                                spl06001_bus_write_fn write,
                                spl06001_delay_us_fn delay_us, void *ctx);

/** 执行软复位。复位后设备需重新初始化。 */
spl06001_status_t spl06001_soft_reset(spl06001_t *dev);

/** 设置压力或温度通道的测量速率和过采样倍数。 */
spl06001_status_t spl06001_set_rate(spl06001_t *dev, spl06001_sensor_t sensor,
                                    spl06001_rate_t rate,
                                    spl06001_oversample_t oversample);

/** 设置工作模式，取值见 SPL06001_MODE_*。 */
spl06001_status_t spl06001_set_mode(spl06001_t *dev, uint8_t mode);

/** 读取压力和温度的 24 位有符号原始值。 */
spl06001_status_t spl06001_read_raw(spl06001_t *dev, spl06001_raw_t *out);

/** 读取原始值并完成温度、压力和海拔换算。sea_level_pa 用于海拔基准。 */
spl06001_status_t spl06001_read_data(spl06001_t *dev, float sea_level_pa,
                                     spl06001_data_t *out);

/** 读取并换算温度，单位为摄氏度。 */
spl06001_status_t spl06001_read_temperature(spl06001_t *dev, float *temperature_c);

/** 读取并换算压力，单位为 Pa。 */
spl06001_status_t spl06001_read_pressure(spl06001_t *dev, float *pressure_pa);

/** 将压力（Pa）按给定海平面压力（Pa）换算为海拔（m）。 */
float spl06001_pressure_to_altitude(float pressure_pa, float sea_level_pa);

/** 读取校准系数。初始化后也可用于诊断。 */
const spl06001_calibration_t *spl06001_get_calibration(const spl06001_t *dev);

/** 直接访问寄存器。 */
spl06001_status_t spl06001_read_reg(spl06001_t *dev, uint8_t reg, uint8_t *value);
spl06001_status_t spl06001_write_reg(spl06001_t *dev, uint8_t reg, uint8_t value);

#ifdef __cplusplus
}
#endif

#endif /* SPL06001_H */
