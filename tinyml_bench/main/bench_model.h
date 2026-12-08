// Seleciona, em tempo de compilacao, qual dos quatro modelos entra no firmware.
// Cada modelo fica em main/models/<nome>/ com os arquivos gerados pelo notebook
// (model_data.h/.cc e test_vectors.h/.cc). Aqui so traduzimos os nomes de cada
// um para nomes genericos (BM_*), usados pelo main.cc.
#pragma once
#include <stdint.h>

#include "sdkconfig.h"

#if CONFIG_BENCH_MODEL_MW
#include "models/mw/model_data.h"
#include "models/mw/test_vectors.h"
#define BM_TAG "magic_wand"
#define BM_PREFIX_U MW
#define BM_INPUT_T float
#define BM_INPUTS kMwTestInputs
#define BM_TEST_LABELS kMwTestLabels
#define BM_TEST_NAMES kMwTestNames
#define BM_CLASS_LABELS kMwLabels
#define BM_EXPECTED_PTQ kMwExpected_ptq
#define BM_EXPECTED_QAT kMwExpected_qat
#define BM_MODEL_PTQ g_mw_ptq_int8
#define BM_MODEL_QAT g_mw_qat_int8

#elif CONFIG_BENCH_MODEL_MS
#include "models/ms/model_data.h"
#include "models/ms/test_vectors.h"
#define BM_TAG "micro_speech"
#define BM_PREFIX_U MS
#define BM_INPUT_T float
#define BM_INPUTS kMsTestInputs
#define BM_TEST_LABELS kMsTestLabels
#define BM_TEST_NAMES kMsTestNames
#define BM_CLASS_LABELS kMsLabels
#define BM_EXPECTED_PTQ kMsExpected_ptq
#define BM_EXPECTED_QAT kMsExpected_qat
#define BM_MODEL_PTQ g_ms_ptq_int8
#define BM_MODEL_QAT g_ms_qat_int8

#elif CONFIG_BENCH_MODEL_RN8
#include "models/rn8/model_data.h"
#include "models/rn8/test_vectors.h"
#define BM_TAG "resnet8"
#define BM_PREFIX_U RN8
#define BM_INPUT_T uint8_t
#define BM_INPUTS kRn8TestInputs
#define BM_TEST_LABELS kRn8TestLabels
#define BM_TEST_NAMES kRn8TestNames
#define BM_CLASS_LABELS kRn8Labels
#define BM_EXPECTED_PTQ kRn8Expected_ptq
#define BM_EXPECTED_QAT kRn8Expected_qat
#define BM_MODEL_PTQ g_rn8_ptq_int8
#define BM_MODEL_QAT g_rn8_qat_int8

#elif CONFIG_BENCH_MODEL_VWW
#include "models/vww/model_data.h"
#include "models/vww/test_vectors.h"
#define BM_TAG "vww"
#define BM_PREFIX_U VWW
#define BM_INPUT_T uint8_t
#define BM_INPUTS kVwwTestInputs
#define BM_TEST_LABELS kVwwTestLabels
#define BM_TEST_NAMES kVwwTestNames
#define BM_CLASS_LABELS kVwwLabels
#define BM_EXPECTED_PTQ kVwwExpected_ptq
#define BM_EXPECTED_QAT kVwwExpected_qat
#define BM_MODEL_PTQ g_vww_ptq_int8
#define BM_MODEL_QAT g_vww_qat_int8
#else
#error "Escolha um modelo em menuconfig: TinyML benchmark -> Modelo"
#endif

// Constantes do test_vectors.h, com o prefixo do modelo (MW_, MS_, RN8_, VWW_)
#define BM_CAT_(a, b) a##b
#define BM_CAT(a, b) BM_CAT_(a, b)
#define BM_NUM_TEST_CASES BM_CAT(BM_PREFIX_U, _NUM_TEST_CASES)
#define BM_INPUT_SIZE BM_CAT(BM_PREFIX_U, _INPUT_SIZE)
#define BM_NUM_CLASSES BM_CAT(BM_PREFIX_U, _NUM_CLASSES)
#define BM_INPUT_DIVISOR BM_CAT(BM_PREFIX_U, _INPUT_DIVISOR)

#if CONFIG_BENCH_QUANT_QAT
#define BM_QUANT "QAT_INT8"
#define BM_MODEL_DATA BM_MODEL_QAT
#define BM_MODEL_LEN BM_CAT(BM_MODEL_QAT, _len)
#define BM_EXPECTED BM_EXPECTED_QAT
#else
#define BM_QUANT "PTQ_INT8"
#define BM_MODEL_DATA BM_MODEL_PTQ
#define BM_MODEL_LEN BM_CAT(BM_MODEL_PTQ, _len)
#define BM_EXPECTED BM_EXPECTED_PTQ
#endif

// Backend de kernels (o que o TCC chama de "com SIMD" e "sem SIMD")
// BM_TFLM_REF_KERNELS vem do main/CMakeLists.txt quando o esp-nn foi desligado no
// componente esp-tflite-micro (opcao "Use ESP-NN optimized kernels" = n).
#if defined(BM_TFLM_REF_KERNELS)
#define BM_BACKEND "tflm_ref"     // kernels de referencia do TFLite Micro, sem esp-nn
#elif CONFIG_NN_OPTIMIZED
#define BM_BACKEND "esp_nn_simd"  // esp-nn com assembly vetorial do ESP32-S3
#elif CONFIG_NN_ANSI_C
#define BM_BACKEND "esp_nn_ansi"  // esp-nn em C puro
#else
#define BM_BACKEND "desconhecido"
#endif
