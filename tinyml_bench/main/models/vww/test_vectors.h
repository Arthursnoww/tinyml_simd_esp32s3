#pragma once
// Gerado pelo notebook de treino. Nao editar a mao.
// Entradas: pixels uint8 em ordem HWC (NHWC sem o lote).
// No firmware: x = pixel / VWW_INPUT_DIVISOR ; q = lroundf(x * (1/scale)) + zero_point (saturado)
#include <stdint.h>

#define VWW_NUM_TEST_CASES 6
#define VWW_INPUT_H 96
#define VWW_INPUT_W 96
#define VWW_INPUT_C 3
#define VWW_INPUT_SIZE 27648
#define VWW_NUM_CLASSES 2
#define VWW_INPUT_DIVISOR 255.0f

// Parametros de quantizacao do modelo PTQ (o firmware le do tensor; aqui so para conferencia)
#define VWW_PTQ_IN_SCALE 3.921568859e-03f
#define VWW_PTQ_IN_ZP -128
#define VWW_PTQ_OUT_SCALE 3.906250000e-03f
#define VWW_PTQ_OUT_ZP -128
// Parametros de quantizacao do modelo QAT (o firmware le do tensor; aqui so para conferencia)
#define VWW_QAT_IN_SCALE 3.921568859e-03f
#define VWW_QAT_IN_ZP -128
#define VWW_QAT_OUT_SCALE 3.906250000e-03f
#define VWW_QAT_OUT_ZP -128

extern const char* const kVwwLabels[VWW_NUM_CLASSES];
extern const uint8_t kVwwTestInputs[VWW_NUM_TEST_CASES][VWW_INPUT_SIZE];
extern const int kVwwTestLabels[VWW_NUM_TEST_CASES];
extern const char* const kVwwTestNames[VWW_NUM_TEST_CASES];
extern const int8_t kVwwExpected_ptq[VWW_NUM_TEST_CASES][VWW_NUM_CLASSES];
extern const int8_t kVwwExpected_qat[VWW_NUM_TEST_CASES][VWW_NUM_CLASSES];
