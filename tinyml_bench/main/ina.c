#include "ina.h"

#include "driver/i2c_master.h"
#include "esp_log.h"

static const char* TAG = "ina";

#define REG_CONFIG 0x00
#define REG_SHUNT 0x01
#define REG_BUS 0x02
#define REG_MANUF_ID 0xFE  // so no INA226

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;
static ina_config_t s_cfg;

static esp_err_t write_reg(uint8_t reg, uint16_t value) {
  const uint8_t buf[3] = {reg, (uint8_t)(value >> 8), (uint8_t)(value & 0xFF)};
  return i2c_master_transmit(s_dev, buf, sizeof(buf), 50);
}

static esp_err_t read_reg(uint8_t reg, uint16_t* value) {
  uint8_t rx[2];
  esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, rx, 2, 50);
  if (err == ESP_OK) *value = (uint16_t)((rx[0] << 8) | rx[1]);
  return err;
}

esp_err_t ina_init(const ina_config_t* cfg) {
  s_cfg = *cfg;
  i2c_master_bus_config_t bus_cfg = {0};
  bus_cfg.i2c_port = -1;
  bus_cfg.sda_io_num = (gpio_num_t)cfg->sda_gpio;
  bus_cfg.scl_io_num = (gpio_num_t)cfg->scl_gpio;
  bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_cfg.glitch_ignore_cnt = 7;
  bus_cfg.flags.enable_internal_pullup = 1;  // os modulos ja tem pull-up de 10k; o interno nao atrapalha
  esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
  if (err != ESP_OK) return err;

  err = i2c_master_probe(s_bus, cfg->address, 100);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Nenhum dispositivo no endereco 0x%02x (SDA=%d, SCL=%d)", cfg->address,
             cfg->sda_gpio, cfg->scl_gpio);
    return err;
  }

  i2c_device_config_t dev_cfg = {0};
  dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dev_cfg.device_address = cfg->address;
  dev_cfg.scl_speed_hz = cfg->i2c_hz;
  err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
  if (err != ESP_OK) return err;

  if (cfg->chip == INA_226) {
    uint16_t id = 0;
    err = read_reg(REG_MANUF_ID, &id);
    if (err != ESP_OK || id != 0x5449) {
      ESP_LOGE(TAG, "ID de fabricante 0x%04x (esperado 0x5449). O modulo e mesmo um INA226?", id);
      return ESP_ERR_NOT_FOUND;
    }
    // Media de 4 conversoes, 204 us para Vbus e para Vshunt, modo continuo:
    // uma medicao nova a cada ~1,6 ms, ja filtrada pelo proprio INA226.
    const uint16_t config = 0x4000 | (1u << 9) | (1u << 6) | (1u << 3) | 0x7;
    err = write_reg(REG_CONFIG, config);
  } else {
    // INA219: faixa de 16 V, ganho /2 (+-80 mV no shunt = +-800 mA com 0,1 ohm),
    // ADC de 12 bits (532 us) para Vbus e Vshunt, modo continuo.
    const uint16_t config = (0u << 13) | (1u << 11) | (3u << 7) | (3u << 3) | 0x7;
    err = write_reg(REG_CONFIG, config);
  }
  if (err != ESP_OK) return err;
  ESP_LOGI(TAG, "INA%d pronto em 0x%02x, shunt de %.3f ohm", (int)cfg->chip, cfg->address,
           cfg->shunt_ohms);
  return ESP_OK;
}

esp_err_t ina_read(float* bus_v, float* current_a) {
  uint16_t raw_shunt, raw_bus;
  esp_err_t err = read_reg(REG_SHUNT, &raw_shunt);
  if (err == ESP_OK) err = read_reg(REG_BUS, &raw_bus);
  if (err != ESP_OK) return err;
  float shunt_v;
  if (s_cfg.chip == INA_226) {
    shunt_v = (int16_t)raw_shunt * 2.5e-6f;   // LSB 2,5 uV
    *bus_v = raw_bus * 1.25e-3f;               // LSB 1,25 mV
  } else {
    shunt_v = (int16_t)raw_shunt * 10e-6f;     // LSB 10 uV
    *bus_v = (raw_bus >> 3) * 4e-3f;           // bits 15..3, LSB 4 mV
  }
  *current_a = shunt_v / s_cfg.shunt_ohms;
  return ESP_OK;
}
esp_err_t ina_read_raw(uint16_t* config, uint16_t* shunt, uint16_t* bus) {
  esp_err_t err = read_reg(REG_CONFIG, config);
  if (err == ESP_OK) err = read_reg(REG_SHUNT, shunt);
  if (err == ESP_OK) err = read_reg(REG_BUS, bus);
  return err;
}

uint32_t ina_conversion_period_us(void) {
  return s_cfg.chip == INA_226 ? 4 * (204 + 204) : (532 + 532);
}
