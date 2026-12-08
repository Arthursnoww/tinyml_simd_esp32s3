// Perfil por operador: tempo (ciclos de CPU) gasto em cada camada do modelo.
// O TFLite Micro chama BeginEvent/EndEvent em volta de cada operador durante o Invoke().
#pragma once
#include <stdint.h>

#include "tensorflow/lite/micro/micro_profiler_interface.h"

class OpProfiler : public tflite::MicroProfilerInterface {
 public:
  static constexpr int kMaxOps = 96;

  // Chamar antes de cada Invoke(): os eventos sao numerados na ordem dos operadores.
  void StartInvoke() { next_ = 0; }
  uint32_t BeginEvent(const char* tag) override;
  void EndEvent(uint32_t handle) override;
  // Imprime uma linha #M,OP por operador com a media de ciclos e de microssegundos.
  void Report(int cpu_mhz) const;

 private:
  const char* tags_[kMaxOps] = {};
  uint64_t total_cycles_[kMaxOps] = {};
  uint32_t calls_[kMaxOps] = {};
  uint32_t start_[kMaxOps] = {};
  int next_ = 0;
  int num_ops_ = 0;
  bool overflow_ = false;
};
