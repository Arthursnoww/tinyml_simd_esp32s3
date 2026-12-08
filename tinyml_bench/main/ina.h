// Driver minimo dos monitores de corrente INA219 e INA226 (Texas Instruments), via I2C.
// A corrente e calculada direto da tensao no resistor shunt (I = Vshunt / Rshunt), sem usar o
// registrador de calibracao, e a potencia e Vbus * I.
#pragma once
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { INA_219 = 219, INA_226 = 226 } ina_chip_t;

typedef struct {
  ina_chip_t chip;
  int sda_gpio;
  int scl_gpio;
  uint32_t i2c_hz;
  uint8_t address;      // 0x40 nos modulos comuns
  float shunt_ohms;     // 0.1 ohm nos modulos comuns (R100)
} ina_config_t;

esp_err_t ina_init(const ina_config_t* cfg);
// Tensao do barramento (lado da carga) em volts e corrente em amperes.
esp_err_t ina_read(float* bus_v, float* current_a);
// Tempo aproximado entre medicoes novas do conversor do INA, em microssegundos.
esp_err_t ina_read_raw(uint16_t* config, uint16_t* shunt, uint16_t* bus);
uint32_t ina_conversion_period_us(void);

#ifdef __cplusplus
}
#endif
