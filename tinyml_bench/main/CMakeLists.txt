# Compila so os arquivos do modelo escolhido no menuconfig.
if(CONFIG_BENCH_MODEL_MS)
    set(model_dir "models/ms")
elseif(CONFIG_BENCH_MODEL_RN8)
    set(model_dir "models/rn8")
elseif(CONFIG_BENCH_MODEL_VWW)
    set(model_dir "models/vww")
else()
    set(model_dir "models/mw")
endif()

foreach(f model_data.h model_data.cc test_vectors.h test_vectors.cc)
    # Na primeira passada do IDF (CMAKE_BUILD_EARLY_EXPANSION) o sdkconfig ainda nao foi lido
    if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${model_dir}/${f}")
        message(FATAL_ERROR
            "Falta main/${model_dir}/${f}. Copie para essa pasta os arquivos model_data e "
            "test_vectors (.h e .cc) do .zip gerado pelo notebook deste modelo.")
    endif()
endforeach()

# O driver de I2C virou o componente esp_driver_i2c no IDF 5.3
if(IDF_VERSION_MAJOR EQUAL 5 AND IDF_VERSION_MINOR LESS 3)
    set(drv_reqs driver)
else()
    set(drv_reqs esp_driver_i2c esp_driver_gpio)
endif()

idf_component_register(
    SRCS "main.cc" "op_profiler.cc" "bench_stats.cc" "power_monitor.cc" "ina.c"
         "${model_dir}/model_data.cc" "${model_dir}/test_vectors.cc"
    INCLUDE_DIRS "."
    PRIV_REQUIRES ${drv_reqs} esp_timer
)

# Backend "tflm_ref": o componente esp-tflite-micro (>= 1.4) permite desligar o esp-nn.
if(DEFINED CONFIG_ESP_TFLITE_MICRO_USE_ESP_NN AND NOT CONFIG_ESP_TFLITE_MICRO_USE_ESP_NN)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BM_TFLM_REF_KERNELS=1)
endif()

# Mesma aritmetica de ponto flutuante do notebook na quantizacao da entrada
set_source_files_properties("main.cc" PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
