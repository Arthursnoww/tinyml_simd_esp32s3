#include "bench_stats.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"

bool bench_samples_init(bench_samples_t* s, size_t capacity) {
  memset(s, 0, sizeof(*s));
  s->us = (uint32_t*)heap_caps_malloc(capacity * sizeof(uint32_t), MALLOC_CAP_8BIT);
  s->cycles = (uint32_t*)heap_caps_malloc(capacity * sizeof(uint32_t), MALLOC_CAP_8BIT);
  if (!s->us || !s->cycles) {
    bench_samples_free(s);
    return false;
  }
  s->capacity = capacity;
  return true;
}

void bench_samples_free(bench_samples_t* s) {
  heap_caps_free(s->us);
  heap_caps_free(s->cycles);
  memset(s, 0, sizeof(*s));
}

void bench_samples_add(bench_samples_t* s, uint32_t us, uint32_t cycles) {
  if (s->count < s->capacity) {
    s->us[s->count] = us;
    s->cycles[s->count] = cycles;
    s->count++;
  }
}

static int cmp_u32(const void* a, const void* b) {
  const uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
  return (x > y) - (x < y);
}

// Percentil pelo metodo do posto mais proximo
static uint32_t percentile(const uint32_t* sorted, size_t n, double p) {
  size_t k = (size_t)ceil(p / 100.0 * (double)n);
  if (k < 1) k = 1;
  if (k > n) k = n;
  return sorted[k - 1];
}

void bench_samples_report(const bench_samples_t* s, const char* what, const char* phase) {
  const size_t n = s->count;
  if (n == 0) {
    printf("#M,LAT,what=%s,phase=%s,n=0\n", what, phase);
    return;
  }
  double sum = 0, sum_c = 0;
  for (size_t i = 0; i < n; i++) {
    sum += s->us[i];
    sum_c += s->cycles[i];
  }
  const double mean = sum / n;
  double var = 0;
  for (size_t i = 0; i < n; i++) var += (s->us[i] - mean) * (s->us[i] - mean);
  const double sd = n > 1 ? sqrt(var / (double)(n - 1)) : 0.0;

  uint32_t* sorted = (uint32_t*)malloc(n * sizeof(uint32_t));
  if (!sorted) return;
  memcpy(sorted, s->us, n * sizeof(uint32_t));
  qsort(sorted, n, sizeof(uint32_t), cmp_u32);
  printf("#M,LAT,what=%s,phase=%s,n=%u,mean_us=%.2f,std_us=%.2f,min_us=%lu,p50_us=%lu,"
         "p95_us=%lu,p99_us=%lu,max_us=%lu,mean_cycles=%.0f\n",
         what, phase, (unsigned)n, mean, sd, (unsigned long)sorted[0],
         (unsigned long)percentile(sorted, n, 50), (unsigned long)percentile(sorted, n, 95),
         (unsigned long)percentile(sorted, n, 99), (unsigned long)sorted[n - 1], sum_c / n);
  free(sorted);
}
