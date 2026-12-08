#include "power_monitor.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ina.h"
#include "sdkconfig.h"

#if CONFIG_BENCH_POWER_ENABLE

static const char* TAG = "power";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_active = false;
static bool s_ok = false;
static int64_t s_t0;
// acumuladores da janela atual (em double para nao perder precisao em janelas longas)
static double s_sum_v, s_sum_a, s_sum_w, s_sum_w2, s_min_w, s_max_w;
static uint32_t s_n, s_err;

static void sampler_task(void*) {
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last, 1);  // 1 tick = 1 ms (CONFIG_FREERTOS_HZ=1000)
    float v, a;
    const esp_err_t err = ina_read(&v, &a);
    portENTER_CRITICAL(&s_lock);
    if (s_active) {
      if (err != ESP_OK) {
        s_err++;
      } else {
        const double w = (double)v * (double)a;
        s_sum_v += v;
        s_sum_a += a;
        s_sum_w += w;
        s_sum_w2 += w * w;
        if (s_n == 0 || w < s_min_w) s_min_w = w;
        if (s_n == 0 || w > s_max_w) s_max_w = w;
        s_n++;
      }
    }
    portEXIT_CRITICAL(&s_lock);
  }
}

bool pm_init(void) {
  ina_config_t cfg = {};
#if CONFIG_BENCH_INA226
  cfg.chip = INA_226;
#else
  cfg.chip = INA_219;
#endif
  cfg.sda_gpio = CONFIG_BENCH_INA_SDA_GPIO;
  cfg.scl_gpio = CONFIG_BENCH_INA_SCL_GPIO;
  cfg.i2c_hz = CONFIG_BENCH_INA_I2C_HZ;
  cfg.address = (uint8_t)CONFIG_BENCH_INA_ADDR;
  cfg.shunt_ohms = CONFIG_BENCH_INA_SHUNT_MOHM / 1000.0f;
  if (ina_init(&cfg) != ESP_OK) {
    ESP_LOGE(TAG, "INA nao encontrado: o benchmark segue sem medicao de energia");
    return false;
  }
  for (int i = 0; i < 3; i++) {
    vTaskDelay(pdMS_TO_TICKS(20));
    uint16_t rc = 0, rs = 0, rb = 0;
    float v = 0, a = 0;
    ina_read_raw(&rc, &rs, &rb);
    ina_read(&v, &a);
    printf("INA_DIAG %d: config=0x%04x shunt_raw=%d bus_raw=0x%04x bus_v=%.3f current_ma=%.2f\n",
           i, rc, (int16_t)rs, rb, v, a * 1e3f);
  }
#if CONFIG_BENCH_MARKER_GPIO >= 0
  gpio_reset_pin((gpio_num_t)CONFIG_BENCH_MARKER_GPIO);
  gpio_set_direction((gpio_num_t)CONFIG_BENCH_MARKER_GPIO, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)CONFIG_BENCH_MARKER_GPIO, 0);
#endif
  // Nucleo 0, prioridade acima das tarefas comuns. A inferencia fica sozinha no nucleo 1.
  xTaskCreatePinnedToCore(sampler_task, "ina", 3072, nullptr, 10, nullptr, 0);
  s_ok = true;
  return true;
}

bool pm_available(void) { return s_ok; }

void pm_window_begin(void) {
  if (!s_ok) return;
  portENTER_CRITICAL(&s_lock);
  s_sum_v = s_sum_a = s_sum_w = s_sum_w2 = s_min_w = s_max_w = 0;
  s_n = s_err = 0;
  s_t0 = esp_timer_get_time();
  s_active = true;
  portEXIT_CRITICAL(&s_lock);
#if CONFIG_BENCH_MARKER_GPIO >= 0
  gpio_set_level((gpio_num_t)CONFIG_BENCH_MARKER_GPIO, 1);
#endif
}

void pm_window_end(pm_result_t* out) {
  memset(out, 0, sizeof(*out));
  if (!s_ok) return;
#if CONFIG_BENCH_MARKER_GPIO >= 0
  gpio_set_level((gpio_num_t)CONFIG_BENCH_MARKER_GPIO, 0);
#endif
  portENTER_CRITICAL(&s_lock);
  s_active = false;
  const int64_t t1 = esp_timer_get_time();
  const uint32_t n = s_n;
  const double sv = s_sum_v, sa = s_sum_a, sw = s_sum_w, sw2 = s_sum_w2, mn = s_min_w, mx = s_max_w;
  const uint32_t errs = s_err;
  const int64_t t0 = s_t0;
  portEXIT_CRITICAL(&s_lock);

  out->duration_us = (uint32_t)(t1 - t0);
  out->samples = n;
  out->read_errors = errs;
  if (n > 0) {
    const double mean_w = sw / n;
    out->mean_v = (float)(sv / n);
    out->mean_ma = (float)(sa / n * 1e3);
    out->mean_mw = (float)(mean_w * 1e3);
    const double var = n > 1 ? (sw2 - n * mean_w * mean_w) / (n - 1) : 0.0;
    out->std_mw = (float)(sqrt(var > 0 ? var : 0) * 1e3);
    out->min_mw = (float)(mn * 1e3);
    out->max_mw = (float)(mx * 1e3);
  }
}

void pm_report(const pm_result_t* r, const char* phase, int rep, uint32_t n_inferences,
               float idle_mw) {
  if (!s_ok) return;
  const double secs = r->duration_us / 1e6;
  const double energy_mj = r->mean_mw * secs;  // mW * s = mJ
  printf("#M,PWR,phase=%s,rep=%d,duration_ms=%.1f,samples=%lu,read_errors=%lu,v=%.4f,"
         "i_ma=%.3f,p_mw=%.3f,p_std_mw=%.3f,p_min_mw=%.3f,p_max_mw=%.3f,energy_mj=%.4f",
         phase, rep, r->duration_us / 1e3, (unsigned long)r->samples,
         (unsigned long)r->read_errors, r->mean_v, r->mean_ma, r->mean_mw, r->std_mw, r->min_mw,
         r->max_mw, energy_mj);
  if (n_inferences > 0) {
    // Energia total por inferencia e energia liquida (descontando o consumo em repouso)
    const double e_uj = energy_mj * 1e3 / n_inferences;
    const double e_net_uj = idle_mw > 0 ? (r->mean_mw - idle_mw) * secs * 1e3 / n_inferences : -1;
    printf(",inferences=%lu,inf_per_s=%.3f,energy_per_inf_uj=%.3f,net_energy_per_inf_uj=%.3f",
           (unsigned long)n_inferences, n_inferences / secs, e_uj, e_net_uj);
  }
  printf("\n");
}

#else  // medicao de energia desligada no menuconfig

bool pm_init(void) { return false; }
bool pm_available(void) { return false; }
void pm_window_begin(void) {}
void pm_window_end(pm_result_t* out) { memset(out, 0, sizeof(*out)); }
void pm_report(const pm_result_t*, const char*, int, uint32_t, float) {}

#endif
