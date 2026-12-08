/*
 * Benchmark TinyML no ESP32-S3: latencia, perfil por operador, memoria, carga de CPU e energia.
 *
 * Um unico firmware para os quatro modelos do TCC (Magic Wand, Micro Speech, ResNet-8 e VWW).
 * Modelo, quantizacao (PTQ/QAT) e backend (esp-nn SIMD / esp-nn ANSI C) sao escolhidos em
 * tempo de compilacao (menuconfig ou tools/run_all.sh).
 *
 * Nenhum sensor de entrada e usado: as entradas sao os vetores de teste gravados no firmware
 * (test_vectors.cc), os mesmos do notebook. O unico sensor e o INA219/INA226 para energia.
 *
 * Fases (todas as linhas de resultado comecam com "#M,"):
 *   INFO      configuracao do build
 *   OP        perfil por operador (interpretador separado, com profiler)
 *   SELFTEST  saida int8 igual a do notebook (tolerancia de 1 LSB)
 *   LAT       latencia: so Invoke() e inferencia completa (quantiza + Invoke + desquantiza)
 *   PWR       energia: repouso, inferencia continua e inferencia periodica (se houver INA)
 *   CPU       carga de CPU na taxa de inferencia periodica
 *   MEM       memoria em cada etapa
 *   DONE      fim
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bench_model.h"
#include "bench_stats.h"
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "op_profiler.h"
#include "power_monitor.h"
#include "sdkconfig.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"

static const char* TAG = "bench";

constexpr int kCpuMhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
constexpr size_t kArenaSize = (size_t)CONFIG_BENCH_ARENA_KB * 1024;

// ----------------------------------------------------------------------------- operadores
// Uniao dos operadores dos quatro modelos. Registrar um operador que o modelo nao usa
// so ocupa alguns bytes de flash; nao muda o tempo de inferencia.
using OpResolver = tflite::MicroMutableOpResolver<13>;

static TfLiteStatus RegisterOps(OpResolver& r) {
  TF_LITE_ENSURE_STATUS(r.AddConv2D());           // todos         (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddDepthwiseConv2D());  // VWW           (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddFullyConnected());   // todos         (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddMaxPool2D());        // Magic Wand    (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddAveragePool2D());    // ResNet-8, VWW (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddAdd());              // ResNet-8      (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddSoftmax());          // todos         (esp-nn)
  TF_LITE_ENSURE_STATUS(r.AddReshape());          // todos
  TF_LITE_ENSURE_STATUS(r.AddQuantize());         // alguns modelos QAT (requantizacao da entrada)
  TF_LITE_ENSURE_STATUS(r.AddDequantize());
  TF_LITE_ENSURE_STATUS(r.AddShape());            // Magic Wand antigo (lote dinamico)
  TF_LITE_ENSURE_STATUS(r.AddStridedSlice());     // Magic Wand antigo
  TF_LITE_ENSURE_STATUS(r.AddPack());             // Magic Wand antigo
  return kTfLiteOk;
}

// ----------------------------------------------------------------------------- quantizacao
// Mesma conta da funcao quantize_like_firmware() dos notebooks:
//   x = entrada / divisor ; q = lroundf(x * (1/scale)) + zero_point, saturado em int8.
template <typename T>
static void QuantizeInput(const T* x, TfLiteTensor* in) {
  const float inv_s = 1.0f / in->params.scale;
  const int zp = in->params.zero_point;
  const float div = BM_INPUT_DIVISOR;
  int8_t* q = in->data.int8;
  for (int i = 0; i < BM_INPUT_SIZE; i++) {
    const float xf = (float)x[i] / div;
    const int v = (int)lroundf(xf * inv_s) + zp;
    q[i] = (int8_t)(v < -128 ? -128 : (v > 127 ? 127 : v));
  }
}

static int DequantizeOutput(const TfLiteTensor* out, float* probs) {
  int best = 0;
  for (int i = 0; i < BM_NUM_CLASSES; i++) {
    probs[i] = (out->data.int8[i] - out->params.zero_point) * out->params.scale;
    if (probs[i] > probs[best]) best = i;
  }
  return best;
}

// Uma inferencia completa sobre o vetor de teste c (o que uma aplicacao real faria).
static void RunOnce(tflite::MicroInterpreter* interp, int c, float* probs) {
  QuantizeInput(BM_INPUTS[c], interp->input(0));
  interp->Invoke();
  DequantizeOutput(interp->output(0), probs);
}

// ----------------------------------------------------------------------------- relatorios
static void PrintMemory(const char* stage, size_t arena_used) {
  printf("#M,MEM,stage=%s,heap_internal_free=%u,heap_internal_min_free=%u,"
         "heap_internal_largest_block=%u,heap_internal_total=%u,psram_free=%u,arena_bytes=%u,"
         "arena_used=%u,stack_min_free_bytes=%u\n",
         stage, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         (unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)kArenaSize,
         (unsigned)arena_used, (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}

[[noreturn]] static void Fail(const char* msg) {
  ESP_LOGE(TAG, "%s", msg);
  printf("#M,ERROR,msg=%s\n", msg);
  printf("#M,DONE,ok=0\n");
  vTaskDelete(nullptr);
  for (;;) vTaskDelay(portMAX_DELAY);  // nao chega aqui
}

// ----------------------------------------------------------------------------- fases de energia
// Roda inferencias seguidas por `duration_ms` e devolve quantas foram feitas.
static uint32_t RunContinuous(tflite::MicroInterpreter* interp, uint32_t duration_ms) {
  float probs[BM_NUM_CLASSES];
  uint32_t n = 0;
  const int64_t end = esp_timer_get_time() + (int64_t)duration_ms * 1000;
  while (esp_timer_get_time() < end) {
    RunOnce(interp, n % BM_NUM_TEST_CASES, probs);
    n++;
  }
  return n;
}

// Uma inferencia a cada 1/hz segundo, por `duration_ms`. Mede o tempo ocupado (carga de CPU).
static uint32_t RunPeriodic(tflite::MicroInterpreter* interp, uint32_t duration_ms, int hz,
                            uint64_t* busy_us, uint32_t* overruns) {
  float probs[BM_NUM_CLASSES];
  const TickType_t period = pdMS_TO_TICKS(1000 / hz) > 0 ? pdMS_TO_TICKS(1000 / hz) : 1;
  uint32_t n = 0;
  *busy_us = 0;
  *overruns = 0;
  const int64_t start = esp_timer_get_time();
  const int64_t end = start + (int64_t)duration_ms * 1000;
  TickType_t last = xTaskGetTickCount();
  while (esp_timer_get_time() < end) {
    const int64_t t0 = esp_timer_get_time();
    RunOnce(interp, n % BM_NUM_TEST_CASES, probs);
    const int64_t t1 = esp_timer_get_time();
    *busy_us += (uint64_t)(t1 - t0);
    n++;
    if ((t1 - t0) > (int64_t)period * portTICK_PERIOD_MS * 1000) (*overruns)++;
    vTaskDelayUntil(&last, period);  // a CPU fica livre (tarefa idle) ate o proximo periodo
  }
  return n;
}

// ----------------------------------------------------------------------------- tarefa principal
static void BenchTask(void*) {
  const int iterations = CONFIG_BENCH_ITERATIONS;
  printf("#M,WAIT,ms=%d\n", CONFIG_BENCH_START_DELAY_MS);
  vTaskDelay(pdMS_TO_TICKS(CONFIG_BENCH_START_DELAY_MS));
  printf("#M,INFO,model=%s,quant=%s,backend=%s,idf=%s,cpu_mhz=%d,model_bytes=%u,arena_kb=%d,"
         "input_type=%s,input_size=%d,classes=%d,test_cases=%d,iterations=%d,warmup=%d,"
         "power=%s,periodic_hz=%d\n",
         BM_TAG, BM_QUANT, BM_BACKEND, esp_get_idf_version(), kCpuMhz, (unsigned)BM_MODEL_LEN,
         CONFIG_BENCH_ARENA_KB, sizeof(BM_INPUTS[0][0]) == 1 ? "uint8" : "float", BM_INPUT_SIZE,
         BM_NUM_CLASSES, BM_NUM_TEST_CASES, iterations, CONFIG_BENCH_WARMUP_ITERATIONS,
#if CONFIG_BENCH_POWER_ENABLE
#if CONFIG_BENCH_INA226
         "ina226",
#else
         "ina219",
#endif
#else
         "off",
#endif
         CONFIG_BENCH_PERIODIC_HZ);

  pm_init();  // antes das medicoes de memoria, para elas ja incluirem a tarefa do INA
  vTaskDelay(pdMS_TO_TICKS(200));
  PrintMemory("boot", 0);

  // ---------------- modelo
  const unsigned char* model_bytes = BM_MODEL_DATA;
  const char* model_location = "flash";
#if CONFIG_BENCH_MODEL_IN_RAM
  unsigned char* ram_copy = (unsigned char*)heap_caps_aligned_alloc(
      16, BM_MODEL_LEN, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (ram_copy) {
    memcpy(ram_copy, BM_MODEL_DATA, BM_MODEL_LEN);
    model_bytes = ram_copy;
    model_location = "sram";
  } else {
    ESP_LOGW(TAG, "Sem SRAM interna para copiar o modelo (%u bytes): fica na flash",
             (unsigned)BM_MODEL_LEN);
  }
#endif
  printf("#M,INFO,model_location=%s\n", model_location);

  const tflite::Model* model = tflite::GetModel(model_bytes);
  if (model->version() != TFLITE_SCHEMA_VERSION) Fail("versao_do_schema_incompativel");

  static OpResolver resolver;
  if (RegisterOps(resolver) != kTfLiteOk) Fail("registro_de_operadores");

  uint8_t* arena = (uint8_t*)heap_caps_aligned_alloc(16, kArenaSize,
                                                     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!arena) Fail("sem_memoria_para_a_arena_reduza_BENCH_ARENA_KB");

  // ---------------- 1) perfil por operador (interpretador temporario com profiler)
  {
    static OpProfiler prof;
    tflite::MicroInterpreter interp(model, resolver, arena, kArenaSize, nullptr, &prof);
    if (interp.AllocateTensors() != kTfLiteOk) Fail("AllocateTensors_falhou_aumente_BENCH_ARENA_KB");
    QuantizeInput(BM_INPUTS[0], interp.input(0));
    for (int i = 0; i < CONFIG_BENCH_PROFILE_ITERATIONS; i++) {
      prof.StartInvoke();
      interp.Invoke();
    }
    prof.Report(kCpuMhz);
  }

  // ---------------- interpretador principal (sem profiler)
  static tflite::MicroInterpreter* interp =
      new tflite::MicroInterpreter(model, resolver, arena, kArenaSize);
  if (interp->AllocateTensors() != kTfLiteOk) Fail("AllocateTensors_falhou");
  TfLiteTensor* input = interp->input(0);
  TfLiteTensor* output = interp->output(0);
  if (input->type != kTfLiteInt8 || output->type != kTfLiteInt8) Fail("modelo_nao_e_int8");
  if (input->bytes != (size_t)BM_INPUT_SIZE) Fail("tamanho_da_entrada_diferente_dos_vetores");
  if (output->bytes != (size_t)BM_NUM_CLASSES) Fail("tamanho_da_saida_diferente_dos_vetores");
  printf("#M,QPARAMS,in_scale=%.9g,in_zp=%ld,out_scale=%.9g,out_zp=%ld\n", input->params.scale,
         (long)input->params.zero_point, output->params.scale, (long)output->params.zero_point);
  PrintMemory("after_alloc", interp->arena_used_bytes());

  // ---------------- 2) auto-teste: mesma saida int8 que o TFLite do PC
  int all_ok = 1, correct = 0;
  float probs[BM_NUM_CLASSES];
  for (int c = 0; c < BM_NUM_TEST_CASES; c++) {
    QuantizeInput(BM_INPUTS[c], input);
    interp->Invoke();
    int max_diff = 0;
    for (int i = 0; i < BM_NUM_CLASSES; i++) {
      const int d = abs(output->data.int8[i] - BM_EXPECTED[c][i]);
      if (d > max_diff) max_diff = d;
    }
    const int pred = DequantizeOutput(output, probs);
    const int pass = max_diff <= 1;
    all_ok &= pass;
    correct += pred == BM_TEST_LABELS[c];
    printf("#M,SELFTEST,case=%s,expected=%s,pred=%s,p_pred=%.3f,max_diff_lsb=%d,pass=%d\n",
           BM_TEST_NAMES[c], BM_CLASS_LABELS[BM_TEST_LABELS[c]], BM_CLASS_LABELS[pred],
           probs[pred], max_diff, pass);
  }
  printf("#M,SELFTEST_SUMMARY,cases=%d,all_pass=%d,correct=%d\n", BM_NUM_TEST_CASES, all_ok,
         correct);

  // ---------------- 3) latencia
  bench_samples_t s_inv, s_e2e;
  if (!bench_samples_init(&s_inv, iterations) || !bench_samples_init(&s_e2e, iterations))
    Fail("sem_memoria_para_as_amostras");
  for (int i = 0; i < CONFIG_BENCH_WARMUP_ITERATIONS; i++) interp->Invoke();
  // Sem vTaskDelay dentro do laco: o nucleo 1 fica so com esta tarefa (o watchdog da tarefa
  // idle do nucleo 1 esta desligado no sdkconfig.defaults).
  for (int i = 0; i < iterations; i++) {
    const int c = i % BM_NUM_TEST_CASES;
    const int64_t t0 = esp_timer_get_time();
    const uint32_t c0 = esp_cpu_get_cycle_count();
    QuantizeInput(BM_INPUTS[c], input);
    const int64_t t1 = esp_timer_get_time();
    const uint32_t c1 = esp_cpu_get_cycle_count();
    interp->Invoke();
    const uint32_t c2 = esp_cpu_get_cycle_count();
    const int64_t t2 = esp_timer_get_time();
    DequantizeOutput(output, probs);
    const uint32_t c3 = esp_cpu_get_cycle_count();
    const int64_t t3 = esp_timer_get_time();
    bench_samples_add(&s_inv, (uint32_t)(t2 - t1), c2 - c1);
    bench_samples_add(&s_e2e, (uint32_t)(t3 - t0), c3 - c0);
  }
  bench_samples_report(&s_inv, "invoke", "bench");
  bench_samples_report(&s_e2e, "quant+invoke+dequant", "bench");
  bench_samples_free(&s_inv);
  bench_samples_free(&s_e2e);
  PrintMemory("after_bench", interp->arena_used_bytes());

  // ---------------- 4) energia e carga de CPU
  const uint32_t window_ms = CONFIG_BENCH_POWER_WINDOW_MS;
  const int reps = pm_available() ? CONFIG_BENCH_POWER_REPEATS : 1;
  for (int rep = 1; rep <= reps; rep++) {
    pm_result_t r_idle = {}, r_cont = {}, r_per = {};
    if (pm_available()) {
      // repouso: a tarefa dorme e o nucleo 1 fica na tarefa idle
      pm_window_begin();
      vTaskDelay(pdMS_TO_TICKS(window_ms));
      pm_window_end(&r_idle);
      pm_report(&r_idle, "idle", rep, 0, 0);

      // inferencia continua: uma atras da outra
      pm_window_begin();
      const uint32_t n_cont = RunContinuous(interp, window_ms);
      pm_window_end(&r_cont);
      pm_report(&r_cont, "continuous", rep, n_cont, r_idle.mean_mw);
    }
    // inferencia periodica na taxa da aplicacao
    uint64_t busy_us;
    uint32_t overruns;
    pm_window_begin();
    const int64_t t0 = esp_timer_get_time();
    const uint32_t n_per = RunPeriodic(interp, window_ms, CONFIG_BENCH_PERIODIC_HZ, &busy_us,
                                       &overruns);
    const int64_t elapsed = esp_timer_get_time() - t0;
    pm_window_end(&r_per);
    pm_report(&r_per, "periodic", rep, n_per, r_idle.mean_mw);
    printf("#M,CPU,rep=%d,target_hz=%d,achieved_hz=%.3f,cpu_load_pct=%.2f,overruns=%lu\n", rep,
           CONFIG_BENCH_PERIODIC_HZ, n_per / (elapsed / 1e6), 100.0 * busy_us / (double)elapsed,
           (unsigned long)overruns);
  }

  PrintMemory("end", interp->arena_used_bytes());
  printf("#M,DONE,ok=%d\n", all_ok);
  vTaskDelete(nullptr);
}

extern "C" void app_main(void) {
  // Inferencia isolada no nucleo 1; o nucleo 0 fica com o sistema e com a leitura do INA.
  xTaskCreatePinnedToCore(BenchTask, "bench", 8192, nullptr, 5, nullptr, 1);
}
