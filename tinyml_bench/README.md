# Benchmark TinyML no ESP32-S3

Um único projeto ESP-IDF para os quatro modelos do TCC: **Magic Wand**, **Micro Speech**,
**ResNet-8** e **VWW**. Para cada um, o firmware mede latência, perfil por operador, memória,
carga de CPU e energia (com INA219 ou INA226). As combinações são escolhidas na compilação:

| Eixo | Opções | Onde |
|---|---|---|
| Modelo | `mw`, `ms`, `rn8`, `vww` | menuconfig → *TinyML benchmark → Modelo* |
| Quantização | `ptq`, `qat` | menuconfig → *TinyML benchmark → Quantização* |
| Backend | `simd` (esp-nn otimizado), `ansi` (esp-nn em C puro) e, opcional, `ref` (kernels do TFLite Micro, sem esp-nn) | `sdkconfig.defaults.simd` / `.ansi` / `.ref` |

**Nenhum sensor de entrada é usado.** As entradas são os vetores de teste gravados no firmware
(`test_vectors.cc`), os mesmos que os notebooks usaram. O único sensor é o INA, para energia.

## 1. Colocar os modelos

Para cada modelo, copie os 4 arquivos do `.zip` gerado pelo notebook:

```
main/models/mw/   ← mw_esp32.zip   (model_data.h, model_data.cc, test_vectors.h, test_vectors.cc)
main/models/ms/   ← ms_esp32.zip
main/models/rn8/  ← rn8_esp32.zip
main/models/vww/  ← vww_esp32.zip
```

Se faltar algum arquivo, a compilação para com uma mensagem dizendo qual.

## 2. Ligar o INA

```
 Fonte 5 V (+) ──► VIN+ [INA] VIN- ──► pino 5V da placa
 Fonte 5 V (−) ──────────────────────► GND da placa
 INA VCC ◄── 3V3 da placa      INA GND ◄── GND
 INA SDA ◄── GPIO 8            INA SCL ◄── GPIO 9
 (opcional) GPIO 4 = marcador: nível alto durante cada janela de medição
```

- **A placa tem que ser alimentada só pelo INA.** Se o cabo USB também levar 5 V, parte da
  corrente passa por fora do shunt e a medição fica errada. Duas saídas:
  - um adaptador USB-serial ligado só em **TX, RX e GND** (sem o fio de 5 V) para o log; ou
  - um cabo USB com o fio de 5 V cortado, ou um "USB power blocker".
- A medição inclui a placa inteira (regulador, LEDs, conversor USB-serial). Por isso o firmware
  mede também o **repouso** e calcula a **energia líquida** por inferência (descontando o
  repouso). Para comparar SIMD com ANSI, use a energia líquida.
- O próprio ESP32 lê o INA, pelo núcleo 0, a 1 kHz. Esse custo existe igual em todas as fases,
  inclusive no repouso, e se cancela na energia líquida. Vale citar na Metodologia.

Pinos, modelo do INA e shunt: copie `sdkconfig.defaults.local.exemplo` para
`sdkconfig.defaults.local` e ajuste. Esse arquivo entra em todos os builds.
Sem INA: coloque `# CONFIG_BENCH_POWER_ENABLE is not set` nele (o resto continua funcionando).

## 3. Rodar tudo

Com o ambiente do ESP-IDF (≥ 5.2) carregado, na raiz do projeto:

```bash
tools/run_all.sh                       # só compila as 16 combinações (confere se está tudo certo)
tools/run_all.sh -p /dev/ttyUSB0       # compila, grava e captura o log de cada combinação
tools/run_all.sh -p /dev/ttyUSB0 -m "rn8 vww" -b simd    # só um subconjunto
```

Cada combinação tem a sua pasta de build (`build/<modelo>_<quant>_<backend>`) e o seu `sdkconfig`,
e o script confere se o modelo, a quantização e o backend certos foram aplicados. Os logs vão
para `logs/` e, no fim, `tools/summarize.py` gera as tabelas em `results/`:

| Arquivo | Conteúdo |
|---|---|
| `resumo.csv` | uma linha por combinação: latência, energia por inferência, CPU, memória, auto-teste |
| `latencia.csv` | média, desvio, mínimo, p50, p95, p99, máximo e ciclos |
| `energia.csv` | cada janela de energia (repouso, contínua, periódica) e cada repetição |
| `operadores.csv` | tempo de cada camada do modelo |
| `memoria.csv` | heap e arena em cada etapa |
| `selftest.csv` | resultado de cada vetor de teste |

Durante a varredura, o terminal mostra cada fase como tabela (`tools/monitor.py`).

Uma combinação avulsa, à mão:

```bash
idf.py menuconfig            # TinyML benchmark → modelo e quantização; ESP-NN → backend
idf.py build flash
python tools/monitor.py /dev/ttyUSB0 -o logs/teste.log     # tabelas ao vivo + log salvo
```

### Monitor com tabelas

`tools/monitor.py` lê a serial e mostra, conforme cada fase termina: cabeçalho do build, perfil
por operador (com barras), auto-teste, latência (média, desvio, p50/p95/p99), energia por janela e
média das repetições, carga de CPU, memória e um resumo final.

```bash
python tools/monitor.py /dev/ttyUSB0                  # ao vivo (Ctrl+C para sair)
python tools/monitor.py /dev/ttyUSB0 -o logs/x.log    # ao vivo, salvando o log
python tools/monitor.py logs/rn8_ptq_simd.log         # rever um log já gravado
```

No Windows a porta é `COM5` etc. Use `--no-color` se o terminal mostrar códigos estranhos.
O `tools/capture.py` continua disponível para captura sem tabelas.

## 4. O que o firmware faz, em ordem

1. **INFO**: modelo, quantização, backend, versão do IDF, clock, tamanho do modelo.
2. **OP**: perfil por operador (interpretador separado, com profiler; depois é descartado).
3. **SELFTEST**: roda os vetores de teste e compara a saída int8 com a do notebook
   (tolerância de 1 LSB). **Confira `all_pass=1` antes de usar os números.**
4. **LAT**: `invoke` (só o `Invoke()`) e `quant+invoke+dequant` (inferência completa).
   O laço não tem pausas: o núcleo 1 fica só com a inferência.
5. **PWR / CPU**, repetidos 3 vezes, cada janela com 10 s:
   - `idle`: a tarefa dorme (consumo de repouso);
   - `continuous`: inferências uma atrás da outra → energia por inferência;
   - `periodic`: inferências na taxa da aplicação (Magic Wand 25 Hz, Micro Speech 50 Hz,
     imagens 1 Hz) → potência média e carga de CPU em uso real.
6. **MEM**: heap interno livre, mínimo, maior bloco e arena usada.
7. **DONE**.

Configurações fixas em `sdkconfig.defaults`: CPU a 240 MHz sem DFS, `-O2`, tick de 1 ms,
partição de 3 MB e watchdog sem vigiar a tarefa idle do núcleo 1.

## 5. Observações

- O modelo fica na flash por padrão. A opção *Copiar o modelo para a SRAM* testa se o cache da
  flash afeta a latência. O VWW pode não caber; nesse caso o log avisa e ele continua na flash.
- A versão nova do esp-nn consegue dividir camadas entre os dois núcleos, mas só se o programa
  chamar `esp_nn_dual_core_enable()`. Este firmware **não** chama: tudo roda em um núcleo só.
- O backend `ref` só funciona com esp-tflite-micro ≥ 1.4. Ele mede o TFLite Micro puro, sem esp-nn.
- O `main.cc` substitui o do projeto antigo do Magic Wand. O formato das linhas `#M` mudou;
  use o `tools/summarize.py` para ler os logs novos.
