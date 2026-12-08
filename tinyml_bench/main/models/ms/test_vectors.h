#pragma once
// Gerado pelo notebook de treino. Nao editar a mao.
// Entradas: features do micro frontend (float), 49 janelas x 40 canais achatadas.
// No firmware: x = entrada / MS_INPUT_DIVISOR ; q = lroundf(x * (1/scale)) + zero_point (saturado)
#include <stdint.h>

#define MS_NUM_TEST_CASES 12
#define MS_INPUT_SIZE 1960
#define MS_NUM_CLASSES 6
#define MS_INPUT_DIVISOR 1.0f

// Parametros de quantizacao do modelo PTQ (o firmware le do tensor; aqui so para conferencia)
#define MS_PTQ_IN_SCALE 1.024816185e-01f
#define MS_PTQ_IN_ZP -128
#define MS_PTQ_OUT_SCALE 3.906250000e-03f
#define MS_PTQ_OUT_ZP -128
// Parametros de quantizacao do modelo QAT (o firmware le do tensor; aqui so para conferencia)
#define MS_QAT_IN_SCALE 1.026348025e-01f
#define MS_QAT_IN_ZP -128
#define MS_QAT_OUT_SCALE 3.906250000e-03f
#define MS_QAT_OUT_ZP -128

extern const char* const kMsLabels[MS_NUM_CLASSES];
extern const float kMsTestInputs[MS_NUM_TEST_CASES][MS_INPUT_SIZE];
extern const int kMsTestLabels[MS_NUM_TEST_CASES];
extern const char* const kMsTestNames[MS_NUM_TEST_CASES];
extern const int8_t kMsExpected_ptq[MS_NUM_TEST_CASES][MS_NUM_CLASSES];
extern const int8_t kMsExpected_qat[MS_NUM_TEST_CASES][MS_NUM_CLASSES];
