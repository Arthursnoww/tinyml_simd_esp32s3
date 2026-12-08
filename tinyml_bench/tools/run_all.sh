#!/usr/bin/env bash
# Compila (e opcionalmente grava e mede) todas as combinacoes modelo x quantizacao x backend.
#
# Uso (na raiz do projeto, com o ambiente do ESP-IDF carregado):
#   tools/run_all.sh                         # so compila as 16 combinacoes
#   tools/run_all.sh -p /dev/ttyACM0         # compila, grava e captura o log de cada uma
#   tools/run_all.sh -p /dev/ttyACM0 -m "rn8 vww" -b "simd"   # so um subconjunto
#
# Cada combinacao tem a sua pasta de build (build/<modelo>_<quant>_<backend>) e o seu sdkconfig,
# entao uma nao contamina a outra. Ajustes seus (pinos do INA, modelo do INA etc.) vao em
# sdkconfig.defaults.local, que entra em todos os builds.
set -euo pipefail
cd "$(dirname "$0")/.."

MODELS="mw ms rn8 vww"
QUANTS="ptq qat"
BACKENDS="simd ansi"
PORT=""
while getopts "p:m:q:b:" opt; do
  case $opt in
    p) PORT="$OPTARG" ;;
    m) MODELS="$OPTARG" ;;
    q) QUANTS="$OPTARG" ;;
    b) BACKENDS="$OPTARG" ;;
    *) echo "opcoes: -p porta  -m \"mw ms rn8 vww\"  -q \"ptq qat\"  -b \"simd ansi ref\""; exit 1 ;;
  esac
done

mkdir -p build logs
declare -A MODEL_SYM=([mw]=MW [ms]=MS [rn8]=RN8 [vww]=VWW)
declare -A QUANT_SYM=([ptq]=PTQ [qat]=QAT)

for m in $MODELS; do
  for q in $QUANTS; do
    for b in $BACKENDS; do
      name="${m}_${q}_${b}"
      dir="build/${name}"
      mkdir -p "$dir"
      sel="$dir/sdkconfig.defaults.selection"
      printf 'CONFIG_BENCH_MODEL_%s=y\nCONFIG_BENCH_QUANT_%s=y\n' "${MODEL_SYM[$m]}" "${QUANT_SYM[$q]}" > "$sel"
      defaults="sdkconfig.defaults;sdkconfig.defaults.${b}"
      [ -f sdkconfig.defaults.local ] && defaults="${defaults};sdkconfig.defaults.local"
      defaults="${defaults};${sel}"
      rm -f "$dir/sdkconfig"   # o IDF so aplica os defaults quando o sdkconfig nao existe

      echo "==================== ${name}"
      idf.py -B "$dir" -D SDKCONFIG="$dir/sdkconfig" -D SDKCONFIG_DEFAULTS="$defaults" build

      # confere se a combinacao certa foi mesmo aplicada
      grep -q "^CONFIG_BENCH_MODEL_${MODEL_SYM[$m]}=y" "$dir/sdkconfig"
      grep -q "^CONFIG_BENCH_QUANT_${QUANT_SYM[$q]}=y" "$dir/sdkconfig"
      case $b in
        simd) grep -q "^CONFIG_NN_OPTIMIZED=y" "$dir/sdkconfig" ;;
        ansi) grep -q "^CONFIG_NN_ANSI_C=y" "$dir/sdkconfig" ;;
      esac

      if [ -n "$PORT" ]; then
        idf.py -B "$dir" -D SDKCONFIG="$dir/sdkconfig" -p "$PORT" flash
        python tools/monitor.py "$PORT" -o "logs/${name}.log" --exit-on-done
      fi
    done
  done
done

if [ -n "$PORT" ]; then
  python tools/summarize.py logs results
fi
