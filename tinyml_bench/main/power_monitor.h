// Medicao de energia com INA219/INA226.
//
// Uma tarefa no nucleo 0 le o INA a cada 1 ms. A inferencia roda no nucleo 1 e marca
// "janelas" de medicao (pm_window_begin / pm_window_end). Dentro de uma janela, a tarefa
// acumula tensao, corrente e potencia; no fim, sai a media e a energia da janela.
// Um GPIO opcional fica em nivel alto durante cada janela, para conferir com osciloscopio
// ou com um medidor externo (PPK2 etc.).
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint32_t duration_us;
  uint32_t samples;
  uint32_t read_errors;
  float mean_v;
  float mean_ma;
  float mean_mw;
  float std_mw;
  float min_mw;
  float max_mw;
} pm_result_t;

bool pm_init(void);           // false se o INA nao responder (o resto do benchmark continua)
bool pm_available(void);
void pm_window_begin(void);
void pm_window_end(pm_result_t* out);
// #M,PWR,phase=<phase>,rep=<rep>,... (energia por inferencia quando n_inferences > 0)
void pm_report(const pm_result_t* r, const char* phase, int rep, uint32_t n_inferences,
               float idle_mw);
