// Guarda as amostras de latencia e calcula media, desvio padrao, minimo, maximo e percentis.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  uint32_t* us;
  uint32_t* cycles;
  size_t count;
  size_t capacity;
} bench_samples_t;

#ifdef __cplusplus
extern "C" {
#endif

bool bench_samples_init(bench_samples_t* s, size_t capacity);
void bench_samples_free(bench_samples_t* s);
void bench_samples_add(bench_samples_t* s, uint32_t us, uint32_t cycles);
// #M,LAT,what=<what>,phase=<phase>,n=..,mean_us=..,std_us=..,min_us=..,p50_us=..,p95_us=..,p99_us=..,max_us=..,mean_cycles=..
void bench_samples_report(const bench_samples_t* s, const char* what, const char* phase);

#ifdef __cplusplus
}
#endif
