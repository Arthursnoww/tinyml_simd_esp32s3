#include "op_profiler.h"

#include <stdio.h>

#include "esp_cpu.h"

uint32_t OpProfiler::BeginEvent(const char* tag) {
  if (next_ >= kMaxOps) {
    overflow_ = true;
    return kMaxOps;
  }
  const int h = next_++;
  tags_[h] = tag;
  if (h + 1 > num_ops_) num_ops_ = h + 1;
  start_[h] = (uint32_t)esp_cpu_get_cycle_count();
  return (uint32_t)h;
}

void OpProfiler::EndEvent(uint32_t handle) {
  const uint32_t now = (uint32_t)esp_cpu_get_cycle_count();
  if (handle >= (uint32_t)kMaxOps) return;
  total_cycles_[handle] += (uint32_t)(now - start_[handle]);  // aritmetica modular trata o estouro
  calls_[handle]++;
}

void OpProfiler::Report(int cpu_mhz) const {
  uint64_t all = 0;
  for (int i = 0; i < num_ops_; i++) all += calls_[i] ? total_cycles_[i] / calls_[i] : 0;
  for (int i = 0; i < num_ops_; i++) {
    const uint64_t avg = calls_[i] ? total_cycles_[i] / calls_[i] : 0;
    printf("#M,OP,idx=%d,op=%s,calls=%lu,avg_cycles=%llu,avg_us=%.1f,share_pct=%.2f\n", i,
           tags_[i] ? tags_[i] : "?", (unsigned long)calls_[i], (unsigned long long)avg,
           (double)avg / cpu_mhz, all ? 100.0 * (double)avg / (double)all : 0.0);
  }
  printf("#M,OP_TOTAL,ops=%d,avg_cycles=%llu,avg_us=%.1f,overflow=%d\n", num_ops_,
         (unsigned long long)all, (double)all / cpu_mhz, overflow_ ? 1 : 0);
}
