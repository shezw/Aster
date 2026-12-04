/* Aster | Generated from tools/device_catalog.py.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

#ifndef ASTER_DEVICE_METHODS_H
#define ASTER_DEVICE_METHODS_H
#include "aster.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterDevice AsterDevice;
typedef struct AsterDeviceResult AsterDeviceResult;
typedef void (*AsterDeviceCompletion)(Aster *, const AsterDeviceResult *, void *);
typedef enum {
    ASTER_DEVICE_GPIO = 1,
    ASTER_DEVICE_UART = 2,
    ASTER_DEVICE_BLE = 3,
    ASTER_DEVICE_WLAN = 4,
    ASTER_DEVICE_I2C = 5,
    ASTER_DEVICE_SPI = 6,
    ASTER_DEVICE_PWM = 7,
    ASTER_DEVICE_ADC = 8,
    ASTER_DEVICE_DAC = 9,
    ASTER_DEVICE_CAN = 10,
    ASTER_DEVICE_BLOCK = 11,
    ASTER_DEVICE_KV = 12,
    ASTER_DEVICE_SENSOR = 13,
    ASTER_DEVICE_POWER = 14,
    ASTER_DEVICE_CUSTOM = 0x10000
} AsterDeviceKind;
typedef enum {
    ASTER_GPIO_READ = 0x001,
    ASTER_GPIO_WRITE = 0x002,
    ASTER_GPIO_CONFIGURE = 0x003,
    ASTER_UART_WRITE = 0x101,
    ASTER_UART_CONFIGURE = 0x102,
    ASTER_UART_READ = 0x103,
    ASTER_UART_DRAIN = 0x104,
    ASTER_UART_FLUSH = 0x105,
    ASTER_UART_SET_SIGNALS = 0x106,
    ASTER_BLE_SCAN = 0x201,
    ASTER_BLE_CONNECT = 0x202,
    ASTER_BLE_DISCONNECT = 0x203,
    ASTER_BLE_GATT_READ = 0x204,
    ASTER_BLE_GATT_WRITE = 0x205,
    ASTER_BLE_DISCOVER_SERVICES = 0x206,
    ASTER_BLE_DISCOVER_CHARACTERISTICS = 0x207,
    ASTER_BLE_SET_NOTIFY = 0x208,
    ASTER_BLE_PAIR = 0x209,
    ASTER_WLAN_CONNECT = 0x301,
    ASTER_WLAN_DISCONNECT = 0x302,
    ASTER_WLAN_SCAN = 0x303,
    ASTER_WLAN_SET_CREDENTIALS = 0x304,
    ASTER_WLAN_START_AP = 0x305,
    ASTER_WLAN_STOP_AP = 0x306,
    ASTER_I2C_CONFIGURE = 0x401,
    ASTER_I2C_SCAN = 0x402,
    ASTER_I2C_READ = 0x403,
    ASTER_I2C_WRITE = 0x404,
    ASTER_I2C_TRANSFER = 0x405,
    ASTER_I2C_RECOVER = 0x406,
    ASTER_SPI_CONFIGURE = 0x501,
    ASTER_SPI_READ = 0x502,
    ASTER_SPI_WRITE = 0x503,
    ASTER_SPI_TRANSFER = 0x504,
    ASTER_PWM_CONFIGURE = 0x601,
    ASTER_PWM_SET_DUTY = 0x602,
    ASTER_PWM_SET_FREQUENCY = 0x603,
    ASTER_PWM_START = 0x604,
    ASTER_PWM_STOP = 0x605,
    ASTER_ADC_CONFIGURE = 0x701,
    ASTER_ADC_READ = 0x702,
    ASTER_ADC_START_SAMPLING = 0x703,
    ASTER_ADC_STOP_SAMPLING = 0x704,
    ASTER_DAC_CONFIGURE = 0x801,
    ASTER_DAC_WRITE = 0x802,
    ASTER_CAN_CONFIGURE = 0x901,
    ASTER_CAN_WRITE = 0x902,
    ASTER_CAN_READ = 0x903,
    ASTER_CAN_START = 0x904,
    ASTER_CAN_STOP = 0x905,
    ASTER_CAN_RECOVER = 0x906,
    ASTER_BLOCK_READ_BLOCKS = 0xa01,
    ASTER_BLOCK_WRITE_BLOCKS = 0xa02,
    ASTER_BLOCK_ERASE = 0xa03,
    ASTER_BLOCK_SYNC = 0xa04,
    ASTER_KV_GET = 0xb01,
    ASTER_KV_SET = 0xb02,
    ASTER_KV_REMOVE = 0xb03,
    ASTER_KV_COMMIT = 0xb04,
    ASTER_SENSOR_CONFIGURE = 0xc01,
    ASTER_SENSOR_READ = 0xc02,
    ASTER_SENSOR_START_SAMPLING = 0xc03,
    ASTER_SENSOR_STOP_SAMPLING = 0xc04,
    ASTER_SENSOR_CALIBRATE = 0xc05,
    ASTER_POWER_READ = 0xd01,
    ASTER_POWER_SET_CHARGE_MODE = 0xd02,
    ASTER_POWER_SET_OUTPUT = 0xd03,
    ASTER_POWER_SLEEP = 0xd04,
    ASTER_DEVICE_EXTENSION = 0x10000
} AsterDeviceOperation;
typedef enum {
    ASTER_GPIO_CHANGED = 1, ASTER_UART_DATA = 2, ASTER_BLE_ADVERTISEMENT = 3,
    ASTER_BLE_NOTIFICATION = 4, ASTER_BLE_DISCONNECTED = 5, ASTER_DEVICE_STATE_CHANGED = 6,
    ASTER_UART_ERROR = 7,
    ASTER_WLAN_NETWORK = 8,
    ASTER_ADC_SAMPLE = 9,
    ASTER_CAN_FRAME = 10,
    ASTER_CAN_ERROR = 11,
    ASTER_BLOCK_MEDIA = 12,
    ASTER_SENSOR_SAMPLE = 13,
    ASTER_SENSOR_ALARM = 14,
    ASTER_POWER_ALARM = 15,
} AsterDeviceEventType;
/* Capability bits are interpreted together with the device kind. */
typedef enum {
    ASTER_METHOD_GPIO_READ = 0,
    ASTER_METHOD_GPIO_WRITE = 1,
    ASTER_METHOD_GPIO_CONFIGURE = 10,
    ASTER_METHOD_UART_WRITE = 2,
    ASTER_METHOD_UART_CONFIGURE = 10,
    ASTER_METHOD_UART_READ = 11,
    ASTER_METHOD_UART_DRAIN = 12,
    ASTER_METHOD_UART_FLUSH = 13,
    ASTER_METHOD_UART_SET_SIGNALS = 14,
    ASTER_METHOD_BLE_SCAN = 3,
    ASTER_METHOD_BLE_CONNECT = 4,
    ASTER_METHOD_BLE_DISCONNECT = 5,
    ASTER_METHOD_BLE_READ_CHARACTERISTIC = 6,
    ASTER_METHOD_BLE_WRITE_CHARACTERISTIC = 7,
    ASTER_METHOD_BLE_DISCOVER_SERVICES = 10,
    ASTER_METHOD_BLE_DISCOVER_CHARACTERISTICS = 11,
    ASTER_METHOD_BLE_SET_NOTIFY = 12,
    ASTER_METHOD_BLE_PAIR = 13,
    ASTER_METHOD_WLAN_CONNECT = 8,
    ASTER_METHOD_WLAN_DISCONNECT = 9,
    ASTER_METHOD_WLAN_SCAN = 10,
    ASTER_METHOD_WLAN_SET_CREDENTIALS = 11,
    ASTER_METHOD_WLAN_START_AP = 12,
    ASTER_METHOD_WLAN_STOP_AP = 13,
    ASTER_METHOD_I2C_CONFIGURE = 10,
    ASTER_METHOD_I2C_SCAN = 11,
    ASTER_METHOD_I2C_READ = 12,
    ASTER_METHOD_I2C_WRITE = 13,
    ASTER_METHOD_I2C_TRANSFER = 14,
    ASTER_METHOD_I2C_RECOVER = 15,
    ASTER_METHOD_SPI_CONFIGURE = 10,
    ASTER_METHOD_SPI_READ = 11,
    ASTER_METHOD_SPI_WRITE = 12,
    ASTER_METHOD_SPI_TRANSFER = 13,
    ASTER_METHOD_PWM_CONFIGURE = 10,
    ASTER_METHOD_PWM_SET_DUTY = 11,
    ASTER_METHOD_PWM_SET_FREQUENCY = 12,
    ASTER_METHOD_PWM_START = 13,
    ASTER_METHOD_PWM_STOP = 14,
    ASTER_METHOD_ADC_CONFIGURE = 10,
    ASTER_METHOD_ADC_READ = 11,
    ASTER_METHOD_ADC_START_SAMPLING = 12,
    ASTER_METHOD_ADC_STOP_SAMPLING = 13,
    ASTER_METHOD_DAC_CONFIGURE = 10,
    ASTER_METHOD_DAC_WRITE = 11,
    ASTER_METHOD_CAN_CONFIGURE = 10,
    ASTER_METHOD_CAN_WRITE = 11,
    ASTER_METHOD_CAN_READ = 12,
    ASTER_METHOD_CAN_START = 13,
    ASTER_METHOD_CAN_STOP = 14,
    ASTER_METHOD_CAN_RECOVER = 15,
    ASTER_METHOD_BLOCK_READ_BLOCKS = 10,
    ASTER_METHOD_BLOCK_WRITE_BLOCKS = 11,
    ASTER_METHOD_BLOCK_ERASE = 12,
    ASTER_METHOD_BLOCK_SYNC = 13,
    ASTER_METHOD_KV_GET = 10,
    ASTER_METHOD_KV_SET = 11,
    ASTER_METHOD_KV_REMOVE = 12,
    ASTER_METHOD_KV_COMMIT = 13,
    ASTER_METHOD_SENSOR_CONFIGURE = 10,
    ASTER_METHOD_SENSOR_READ = 11,
    ASTER_METHOD_SENSOR_START_SAMPLING = 12,
    ASTER_METHOD_SENSOR_STOP_SAMPLING = 13,
    ASTER_METHOD_SENSOR_CALIBRATE = 14,
    ASTER_METHOD_POWER_READ = 10,
    ASTER_METHOD_POWER_SET_CHARGE_MODE = 11,
    ASTER_METHOD_POWER_SET_OUTPUT = 12,
    ASTER_METHOD_POWER_SLEEP = 13,
    ASTER_METHOD_COUNT = 16
} AsterDeviceMethod;
#define ASTER_DEVICE_ABI_MAJOR 3u
typedef struct {
    uint32_t abi_major, struct_size;
    AsterStatus (*open)(void *context, Aster *, void **handle);
    void (*cancel)(void *, void *handle, uint64_t request_id);
    AsterStatus (*watch)(void *, void *handle, AsterDeviceEventType, uint64_t subscription_id);
    void (*unwatch)(void *, void *handle, uint64_t subscription_id);
    void (*close)(void *, void *handle);
    void (*destroy)(void *);
    AsterStatus (*gpio_read)(void *context, void *handle, uint64_t request_id, uint32_t pin, uint64_t timeout_ns);
    AsterStatus (*gpio_read_sync)(void *context, void *handle, uint32_t pin, uint64_t timeout_ns, uint32_t *value);
    AsterStatus (*gpio_write)(void *context, void *handle, uint64_t request_id, uint32_t pin, uint32_t level, uint64_t timeout_ns);
    AsterStatus (*gpio_write_sync)(void *context, void *handle, uint32_t pin, uint32_t level, uint64_t timeout_ns);
    AsterStatus (*uart_write)(void *context, void *handle, uint64_t request_id, const void *bytes, size_t length, uint64_t timeout_ns);
    AsterStatus (*uart_write_sync)(void *context, void *handle, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
    AsterStatus (*ble_scan)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
    AsterStatus (*ble_scan_sync)(void *context, void *handle, uint64_t timeout_ns, uint32_t *value);
    AsterStatus (*ble_connect)(void *context, void *handle, uint64_t request_id, const void *address, size_t length, uint32_t addressType, uint64_t timeout_ns);
    AsterStatus (*ble_connect_sync)(void *context, void *handle, const void *address, size_t length, uint32_t addressType, uint64_t timeout_ns);
    AsterStatus (*ble_disconnect)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
    AsterStatus (*ble_disconnect_sync)(void *context, void *handle, uint64_t timeout_ns);
    AsterStatus (*ble_read_characteristic)(void *context, void *handle, uint64_t request_id, uint32_t characteristic, size_t capacity, uint64_t timeout_ns);
    AsterStatus (*ble_read_characteristic_sync)(void *context, void *handle, uint32_t characteristic, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
    AsterStatus (*ble_write_characteristic)(void *context, void *handle, uint64_t request_id, uint32_t characteristic, const void *bytes, size_t length, uint64_t timeout_ns);
    AsterStatus (*ble_write_characteristic_sync)(void *context, void *handle, uint32_t characteristic, const void *bytes, size_t length, uint64_t timeout_ns);
    AsterStatus (*wlan_connect)(void *context, void *handle, uint64_t request_id, const void *ssid, size_t length, uint64_t timeout_ns);
    AsterStatus (*wlan_connect_sync)(void *context, void *handle, const void *ssid, size_t length, uint64_t timeout_ns);
    AsterStatus (*wlan_disconnect)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
    AsterStatus (*wlan_disconnect_sync)(void *context, void *handle, uint64_t timeout_ns);
    /* Only the registered kind is active. The prefix above is the original v3 ABI. */
    union {
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t pin, uint32_t flags, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t pin, uint32_t flags, uint64_t timeout_ns);
        } gpio;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t baudRate, uint32_t format, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t baudRate, uint32_t format, uint64_t timeout_ns);
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*drain)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*drain_sync)(void *context, void *handle, uint64_t timeout_ns);
            AsterStatus (*flush)(void *context, void *handle, uint64_t request_id, uint32_t directions, uint64_t timeout_ns);
            AsterStatus (*flush_sync)(void *context, void *handle, uint32_t directions, uint64_t timeout_ns);
            AsterStatus (*set_signals)(void *context, void *handle, uint64_t request_id, uint32_t mask, uint32_t levels, uint64_t timeout_ns);
            AsterStatus (*set_signals_sync)(void *context, void *handle, uint32_t mask, uint32_t levels, uint64_t timeout_ns);
        } uart;
        struct {
            AsterStatus (*discover_services)(void *context, void *handle, uint64_t request_id, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*discover_services_sync)(void *context, void *handle, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*discover_characteristics)(void *context, void *handle, uint64_t request_id, uint32_t service, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*discover_characteristics_sync)(void *context, void *handle, uint32_t service, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*set_notify)(void *context, void *handle, uint64_t request_id, uint32_t characteristic, uint32_t enabled, uint64_t timeout_ns);
            AsterStatus (*set_notify_sync)(void *context, void *handle, uint32_t characteristic, uint32_t enabled, uint64_t timeout_ns);
            AsterStatus (*pair)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*pair_sync)(void *context, void *handle, uint64_t timeout_ns);
        } ble;
        struct {
            AsterStatus (*scan)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*scan_sync)(void *context, void *handle, uint64_t timeout_ns, uint32_t *value);
            AsterStatus (*set_credentials)(void *context, void *handle, uint64_t request_id, const void *credential, size_t length, uint64_t timeout_ns);
            AsterStatus (*set_credentials_sync)(void *context, void *handle, const void *credential, size_t length, uint64_t timeout_ns);
            AsterStatus (*start_ap)(void *context, void *handle, uint64_t request_id, const void *ssid, size_t length, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*start_ap_sync)(void *context, void *handle, const void *ssid, size_t length, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*stop_ap)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*stop_ap_sync)(void *context, void *handle, uint64_t timeout_ns);
        } wlan;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t frequency, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t frequency, uint64_t timeout_ns);
            AsterStatus (*scan)(void *context, void *handle, uint64_t request_id, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*scan_sync)(void *context, void *handle, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, uint32_t address, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, uint32_t address, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*write)(void *context, void *handle, uint64_t request_id, uint32_t address, const void *bytes, size_t length, uint64_t timeout_ns);
            AsterStatus (*write_sync)(void *context, void *handle, uint32_t address, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
            AsterStatus (*transfer)(void *context, void *handle, uint64_t request_id, uint32_t address, const void *bytes, size_t length, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*transfer_sync)(void *context, void *handle, uint32_t address, const void *bytes, size_t length, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*recover)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*recover_sync)(void *context, void *handle, uint64_t timeout_ns);
        } i2c;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t frequency, uint32_t mode, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t frequency, uint32_t mode, uint64_t timeout_ns);
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, uint32_t chipSelect, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, uint32_t chipSelect, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*write)(void *context, void *handle, uint64_t request_id, uint32_t chipSelect, const void *bytes, size_t length, uint64_t timeout_ns);
            AsterStatus (*write_sync)(void *context, void *handle, uint32_t chipSelect, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
            AsterStatus (*transfer)(void *context, void *handle, uint64_t request_id, uint32_t chipSelect, const void *bytes, size_t length, uint64_t timeout_ns);
            AsterStatus (*transfer_sync)(void *context, void *handle, uint32_t chipSelect, const void *bytes, size_t length, void *output, uint64_t timeout_ns, size_t *count);
        } spi;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t frequency, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t channel, uint32_t frequency, uint64_t timeout_ns);
            AsterStatus (*set_duty)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t permille, uint64_t timeout_ns);
            AsterStatus (*set_duty_sync)(void *context, void *handle, uint32_t channel, uint32_t permille, uint64_t timeout_ns);
            AsterStatus (*set_frequency)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t frequency, uint64_t timeout_ns);
            AsterStatus (*set_frequency_sync)(void *context, void *handle, uint32_t channel, uint32_t frequency, uint64_t timeout_ns);
            AsterStatus (*start)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*start_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*stop)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*stop_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns);
        } pwm;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t bits, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t channel, uint32_t bits, uint64_t timeout_ns);
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns, uint32_t *value);
            AsterStatus (*start_sampling)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
            AsterStatus (*start_sampling_sync)(void *context, void *handle, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
            AsterStatus (*stop_sampling)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*stop_sampling_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns);
        } adc;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t bits, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t channel, uint32_t bits, uint64_t timeout_ns);
            AsterStatus (*write)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t code, uint64_t timeout_ns);
            AsterStatus (*write_sync)(void *context, void *handle, uint32_t channel, uint32_t code, uint64_t timeout_ns);
        } dac;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t nominalRate, uint32_t dataRate, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t nominalRate, uint32_t dataRate, uint64_t timeout_ns);
            AsterStatus (*write)(void *context, void *handle, uint64_t request_id, uint32_t identifier, uint32_t flags, const void *bytes, size_t length, uint64_t timeout_ns);
            AsterStatus (*write_sync)(void *context, void *handle, uint32_t identifier, uint32_t flags, const void *bytes, size_t length, uint64_t timeout_ns);
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*start)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*start_sync)(void *context, void *handle, uint64_t timeout_ns);
            AsterStatus (*stop)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*stop_sync)(void *context, void *handle, uint64_t timeout_ns);
            AsterStatus (*recover)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*recover_sync)(void *context, void *handle, uint64_t timeout_ns);
        } can;
        struct {
            AsterStatus (*read_blocks)(void *context, void *handle, uint64_t request_id, uint32_t firstBlock, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*read_blocks_sync)(void *context, void *handle, uint32_t firstBlock, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*write_blocks)(void *context, void *handle, uint64_t request_id, uint32_t firstBlock, const void *bytes, size_t length, uint64_t timeout_ns);
            AsterStatus (*write_blocks_sync)(void *context, void *handle, uint32_t firstBlock, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
            AsterStatus (*erase)(void *context, void *handle, uint64_t request_id, uint32_t firstBlock, uint32_t blockCount, uint64_t timeout_ns);
            AsterStatus (*erase_sync)(void *context, void *handle, uint32_t firstBlock, uint32_t blockCount, uint64_t timeout_ns);
            AsterStatus (*sync)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*sync_sync)(void *context, void *handle, uint64_t timeout_ns);
        } block;
        struct {
            AsterStatus (*get)(void *context, void *handle, uint64_t request_id, const void *key, size_t length, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*get_sync)(void *context, void *handle, const void *key, size_t length, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*set)(void *context, void *handle, uint64_t request_id, const void *key, size_t key_length, const void *value, size_t value_length, uint64_t timeout_ns);
            AsterStatus (*set_sync)(void *context, void *handle, const void *key, size_t key_length, const void *value, size_t value_length, uint64_t timeout_ns);
            AsterStatus (*remove)(void *context, void *handle, uint64_t request_id, const void *key, size_t length, uint64_t timeout_ns);
            AsterStatus (*remove_sync)(void *context, void *handle, const void *key, size_t length, uint64_t timeout_ns);
            AsterStatus (*commit)(void *context, void *handle, uint64_t request_id, uint64_t timeout_ns);
            AsterStatus (*commit_sync)(void *context, void *handle, uint64_t timeout_ns);
        } kv;
        struct {
            AsterStatus (*configure)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
            AsterStatus (*configure_sync)(void *context, void *handle, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, uint32_t channel, size_t capacity, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, uint32_t channel, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
            AsterStatus (*start_sampling)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
            AsterStatus (*start_sampling_sync)(void *context, void *handle, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
            AsterStatus (*stop_sampling)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*stop_sampling_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*calibrate)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*calibrate_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns);
        } sensor;
        struct {
            AsterStatus (*read)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint64_t timeout_ns);
            AsterStatus (*read_sync)(void *context, void *handle, uint32_t channel, uint64_t timeout_ns, uint32_t *value);
            AsterStatus (*set_charge_mode)(void *context, void *handle, uint64_t request_id, uint32_t mode, uint64_t timeout_ns);
            AsterStatus (*set_charge_mode_sync)(void *context, void *handle, uint32_t mode, uint64_t timeout_ns);
            AsterStatus (*set_output)(void *context, void *handle, uint64_t request_id, uint32_t channel, uint32_t enabled, uint64_t timeout_ns);
            AsterStatus (*set_output_sync)(void *context, void *handle, uint32_t channel, uint32_t enabled, uint64_t timeout_ns);
            AsterStatus (*sleep)(void *context, void *handle, uint64_t request_id, uint32_t milliseconds, uint64_t timeout_ns);
            AsterStatus (*sleep_sync)(void *context, void *handle, uint32_t milliseconds, uint64_t timeout_ns);
        } power;
    } extra;
} AsterDeviceOps;

AsterStatus aster_gpio_read(AsterDevice *device, uint32_t pin, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_gpio_read_sync(AsterDevice *device, uint32_t pin, uint64_t timeout_ns, uint32_t *value);
AsterStatus aster_gpio_write(AsterDevice *device, uint32_t pin, uint32_t level, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_gpio_write_sync(AsterDevice *device, uint32_t pin, uint32_t level, uint64_t timeout_ns);
AsterStatus aster_gpio_configure(AsterDevice *device, uint32_t pin, uint32_t flags, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_gpio_configure_sync(AsterDevice *device, uint32_t pin, uint32_t flags, uint64_t timeout_ns);
AsterStatus aster_uart_write(AsterDevice *device, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_uart_write_sync(AsterDevice *device, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
AsterStatus aster_uart_configure(AsterDevice *device, uint32_t baudRate, uint32_t format, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_uart_configure_sync(AsterDevice *device, uint32_t baudRate, uint32_t format, uint64_t timeout_ns);
AsterStatus aster_uart_read(AsterDevice *device, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_uart_read_sync(AsterDevice *device, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_uart_drain(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_uart_drain_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_uart_flush(AsterDevice *device, uint32_t directions, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_uart_flush_sync(AsterDevice *device, uint32_t directions, uint64_t timeout_ns);
AsterStatus aster_uart_set_signals(AsterDevice *device, uint32_t mask, uint32_t levels, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_uart_set_signals_sync(AsterDevice *device, uint32_t mask, uint32_t levels, uint64_t timeout_ns);
AsterStatus aster_ble_scan(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_scan_sync(AsterDevice *device, uint64_t timeout_ns, uint32_t *value);
AsterStatus aster_ble_connect(AsterDevice *device, const void *address, size_t length, uint32_t addressType, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_connect_sync(AsterDevice *device, const void *address, size_t length, uint32_t addressType, uint64_t timeout_ns);
AsterStatus aster_ble_disconnect(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_disconnect_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_ble_read_characteristic(AsterDevice *device, uint32_t characteristic, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_read_characteristic_sync(AsterDevice *device, uint32_t characteristic, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_ble_write_characteristic(AsterDevice *device, uint32_t characteristic, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_write_characteristic_sync(AsterDevice *device, uint32_t characteristic, const void *bytes, size_t length, uint64_t timeout_ns);
AsterStatus aster_ble_discover_services(AsterDevice *device, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_discover_services_sync(AsterDevice *device, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_ble_discover_characteristics(AsterDevice *device, uint32_t service, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_discover_characteristics_sync(AsterDevice *device, uint32_t service, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_ble_set_notify(AsterDevice *device, uint32_t characteristic, uint32_t enabled, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_set_notify_sync(AsterDevice *device, uint32_t characteristic, uint32_t enabled, uint64_t timeout_ns);
AsterStatus aster_ble_pair(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_ble_pair_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_wlan_connect(AsterDevice *device, const void *ssid, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_wlan_connect_sync(AsterDevice *device, const void *ssid, size_t length, uint64_t timeout_ns);
AsterStatus aster_wlan_disconnect(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_wlan_disconnect_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_wlan_scan(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_wlan_scan_sync(AsterDevice *device, uint64_t timeout_ns, uint32_t *value);
AsterStatus aster_wlan_set_credentials(AsterDevice *device, const void *credential, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_wlan_set_credentials_sync(AsterDevice *device, const void *credential, size_t length, uint64_t timeout_ns);
AsterStatus aster_wlan_start_ap(AsterDevice *device, const void *ssid, size_t length, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_wlan_start_ap_sync(AsterDevice *device, const void *ssid, size_t length, uint32_t channel, uint64_t timeout_ns);
AsterStatus aster_wlan_stop_ap(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_wlan_stop_ap_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_i2c_configure(AsterDevice *device, uint32_t frequency, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_i2c_configure_sync(AsterDevice *device, uint32_t frequency, uint64_t timeout_ns);
AsterStatus aster_i2c_scan(AsterDevice *device, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_i2c_scan_sync(AsterDevice *device, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_i2c_read(AsterDevice *device, uint32_t address, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_i2c_read_sync(AsterDevice *device, uint32_t address, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_i2c_write(AsterDevice *device, uint32_t address, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_i2c_write_sync(AsterDevice *device, uint32_t address, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
AsterStatus aster_i2c_transfer(AsterDevice *device, uint32_t address, const void *bytes, size_t length, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_i2c_transfer_sync(AsterDevice *device, uint32_t address, const void *bytes, size_t length, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_i2c_recover(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_i2c_recover_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_spi_configure(AsterDevice *device, uint32_t frequency, uint32_t mode, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_spi_configure_sync(AsterDevice *device, uint32_t frequency, uint32_t mode, uint64_t timeout_ns);
AsterStatus aster_spi_read(AsterDevice *device, uint32_t chipSelect, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_spi_read_sync(AsterDevice *device, uint32_t chipSelect, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_spi_write(AsterDevice *device, uint32_t chipSelect, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_spi_write_sync(AsterDevice *device, uint32_t chipSelect, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
AsterStatus aster_spi_transfer(AsterDevice *device, uint32_t chipSelect, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_spi_transfer_sync(AsterDevice *device, uint32_t chipSelect, const void *bytes, size_t length, void *output, uint64_t timeout_ns, size_t *count);
AsterStatus aster_pwm_configure(AsterDevice *device, uint32_t channel, uint32_t frequency, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_pwm_configure_sync(AsterDevice *device, uint32_t channel, uint32_t frequency, uint64_t timeout_ns);
AsterStatus aster_pwm_set_duty(AsterDevice *device, uint32_t channel, uint32_t permille, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_pwm_set_duty_sync(AsterDevice *device, uint32_t channel, uint32_t permille, uint64_t timeout_ns);
AsterStatus aster_pwm_set_frequency(AsterDevice *device, uint32_t channel, uint32_t frequency, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_pwm_set_frequency_sync(AsterDevice *device, uint32_t channel, uint32_t frequency, uint64_t timeout_ns);
AsterStatus aster_pwm_start(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_pwm_start_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns);
AsterStatus aster_pwm_stop(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_pwm_stop_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns);
AsterStatus aster_adc_configure(AsterDevice *device, uint32_t channel, uint32_t bits, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_adc_configure_sync(AsterDevice *device, uint32_t channel, uint32_t bits, uint64_t timeout_ns);
AsterStatus aster_adc_read(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_adc_read_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, uint32_t *value);
AsterStatus aster_adc_start_sampling(AsterDevice *device, uint32_t channel, uint32_t rate, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_adc_start_sampling_sync(AsterDevice *device, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
AsterStatus aster_adc_stop_sampling(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_adc_stop_sampling_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns);
AsterStatus aster_dac_configure(AsterDevice *device, uint32_t channel, uint32_t bits, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_dac_configure_sync(AsterDevice *device, uint32_t channel, uint32_t bits, uint64_t timeout_ns);
AsterStatus aster_dac_write(AsterDevice *device, uint32_t channel, uint32_t code, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_dac_write_sync(AsterDevice *device, uint32_t channel, uint32_t code, uint64_t timeout_ns);
AsterStatus aster_can_configure(AsterDevice *device, uint32_t nominalRate, uint32_t dataRate, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_can_configure_sync(AsterDevice *device, uint32_t nominalRate, uint32_t dataRate, uint64_t timeout_ns);
AsterStatus aster_can_write(AsterDevice *device, uint32_t identifier, uint32_t flags, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_can_write_sync(AsterDevice *device, uint32_t identifier, uint32_t flags, const void *bytes, size_t length, uint64_t timeout_ns);
AsterStatus aster_can_read(AsterDevice *device, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_can_read_sync(AsterDevice *device, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_can_start(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_can_start_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_can_stop(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_can_stop_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_can_recover(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_can_recover_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_block_read_blocks(AsterDevice *device, uint32_t firstBlock, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_block_read_blocks_sync(AsterDevice *device, uint32_t firstBlock, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_block_write_blocks(AsterDevice *device, uint32_t firstBlock, const void *bytes, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_block_write_blocks_sync(AsterDevice *device, uint32_t firstBlock, const void *bytes, size_t length, uint64_t timeout_ns, size_t *count);
AsterStatus aster_block_erase(AsterDevice *device, uint32_t firstBlock, uint32_t blockCount, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_block_erase_sync(AsterDevice *device, uint32_t firstBlock, uint32_t blockCount, uint64_t timeout_ns);
AsterStatus aster_block_sync(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_block_sync_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_kv_get(AsterDevice *device, const void *key, size_t length, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_kv_get_sync(AsterDevice *device, const void *key, size_t length, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_kv_set(AsterDevice *device, const void *key, size_t key_length, const void *value, size_t value_length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_kv_set_sync(AsterDevice *device, const void *key, size_t key_length, const void *value, size_t value_length, uint64_t timeout_ns);
AsterStatus aster_kv_remove(AsterDevice *device, const void *key, size_t length, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_kv_remove_sync(AsterDevice *device, const void *key, size_t length, uint64_t timeout_ns);
AsterStatus aster_kv_commit(AsterDevice *device, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_kv_commit_sync(AsterDevice *device, uint64_t timeout_ns);
AsterStatus aster_sensor_configure(AsterDevice *device, uint32_t channel, uint32_t rate, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_sensor_configure_sync(AsterDevice *device, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
AsterStatus aster_sensor_read(AsterDevice *device, uint32_t channel, size_t capacity, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_sensor_read_sync(AsterDevice *device, uint32_t channel, void *output, size_t capacity, uint64_t timeout_ns, size_t *count);
AsterStatus aster_sensor_start_sampling(AsterDevice *device, uint32_t channel, uint32_t rate, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_sensor_start_sampling_sync(AsterDevice *device, uint32_t channel, uint32_t rate, uint64_t timeout_ns);
AsterStatus aster_sensor_stop_sampling(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_sensor_stop_sampling_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns);
AsterStatus aster_sensor_calibrate(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_sensor_calibrate_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns);
AsterStatus aster_power_read(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_power_read_sync(AsterDevice *device, uint32_t channel, uint64_t timeout_ns, uint32_t *value);
AsterStatus aster_power_set_charge_mode(AsterDevice *device, uint32_t mode, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_power_set_charge_mode_sync(AsterDevice *device, uint32_t mode, uint64_t timeout_ns);
AsterStatus aster_power_set_output(AsterDevice *device, uint32_t channel, uint32_t enabled, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_power_set_output_sync(AsterDevice *device, uint32_t channel, uint32_t enabled, uint64_t timeout_ns);
AsterStatus aster_power_sleep(AsterDevice *device, uint32_t milliseconds, uint64_t timeout_ns, AsterDeviceCompletion completion, void *context, uint64_t *id);
AsterStatus aster_power_sleep_sync(AsterDevice *device, uint32_t milliseconds, uint64_t timeout_ns);
#ifdef __cplusplus
}
#endif
#endif
