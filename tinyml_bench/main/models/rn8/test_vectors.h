#pragma once
// Gerado pelo notebook de treino. Nao editar a mao.
// Entradas: pixels uint8 em ordem HWC (NHWC sem o lote).
// No firmware: x = pixel / RN8_INPUT_DIVISOR ; q = lroundf(x * (1/scale)) + zero_point (saturado)
#include <stdint.h>

#define RN8_NUM_TEST_CASES 20
#define RN8_INPUT_H 32
#define RN8_INPUT_W 32
#define RN8_INPUT_C 3
#define RN8_INPUT_SIZE 3072
#define RN8_NUM_CLASSES 10
#define RN8_INPUT_DIVISOR 1.0f

// Parametros de quantizacao do modelo PTQ (o firmware le do tensor; aqui so para conferencia)
#define RN8_PTQ_IN_SCALE 1.000000000e+00f
#define RN8_PTQ_IN_ZP -128
#define RN8_PTQ_OUT_SCALE 3.906250000e-03f
#define RN8_PTQ_OUT_ZP -128
// Parametros de quantizacao do modelo QAT (o firmware le do tensor; aqui so para conferencia)
#define RN8_QAT_IN_SCALE 1.000000000e+00f
#define RN8_QAT_IN_ZP -128
#define RN8_QAT_OUT_SCALE 3.906250000e-03f
#define RN8_QAT_OUT_ZP -128

extern const char* const kRn8Labels[RN8_NUM_CLASSES];
extern const uint8_t kRn8TestInputs[RN8_NUM_TEST_CASES][RN8_INPUT_SIZE];
extern const int kRn8TestLabels[RN8_NUM_TEST_CASES];
extern const char* const kRn8TestNames[RN8_NUM_TEST_CASES];
extern const int8_t kRn8Expected_ptq[RN8_NUM_TEST_CASES][RN8_NUM_CLASSES];
extern const int8_t kRn8Expected_qat[RN8_NUM_TEST_CASES][RN8_NUM_CLASSES];
