#pragma once
// Gerado pelo notebook de treino. Nao editar a mao.
// Entradas: aceleracao em m/s^2, 128 amostras x 3 eixos (x, y, z intercalados).
// No firmware: x = entrada / MW_INPUT_DIVISOR ; q = lroundf(x * (1/scale)) + zero_point (saturado)
#include <stdint.h>

#define MW_NUM_TEST_CASES 8
#define MW_INPUT_H 128
#define MW_INPUT_W 3
#define MW_INPUT_C 1
#define MW_INPUT_SIZE 384
#define MW_NUM_CLASSES 4
#define MW_INPUT_DIVISOR 1.0f

// Parametros de quantizacao do modelo PTQ (o firmware le do tensor; aqui so para conferencia)
#define MW_PTQ_IN_SCALE 8.449791074e-01f
#define MW_PTQ_IN_ZP -5
#define MW_PTQ_OUT_SCALE 3.906250000e-03f
#define MW_PTQ_OUT_ZP -128
// Parametros de quantizacao do modelo QAT (o firmware le do tensor; aqui so para conferencia)
#define MW_QAT_IN_SCALE 1.107529402e+00f
#define MW_QAT_IN_ZP -1
#define MW_QAT_OUT_SCALE 3.906250000e-03f
#define MW_QAT_OUT_ZP -128

extern const char* const kMwLabels[MW_NUM_CLASSES];
extern const float kMwTestInputs[MW_NUM_TEST_CASES][MW_INPUT_SIZE];
extern const int kMwTestLabels[MW_NUM_TEST_CASES];
extern const char* const kMwTestNames[MW_NUM_TEST_CASES];
extern const int8_t kMwExpected_ptq[MW_NUM_TEST_CASES][MW_NUM_CLASSES];
extern const int8_t kMwExpected_qat[MW_NUM_TEST_CASES][MW_NUM_CLASSES];
