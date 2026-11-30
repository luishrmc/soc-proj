# Modulo de Utilitarios, Conjunto de Dados e Testes Embarcados (`src/utils/`)

Este modulo fornece a camada de abstracao de E/S mapeada em memoria (MMIO) e coerencia de cache, o conjunto de dados embarcado (Embedded Dataset) utilizado tanto no ESP32 quanto no Cora Z7-10, e a suite de testes de verificacao executada na inicializacao do firmware.

## Arquivos do Modulo

| Arquivo | Funcao no Sistema |
|---|---|
| [axi_io.h](axi_io.h) | Mapeia `AXI_IO_READ32`, `AXI_IO_WRITE32`, `AXI_DCACHE_FLUSH` e `AXI_DCACHE_INVAL` para `Xil_In32`/`Xil_Out32` e `Xil_DCache*` em ARM, ou para `host_mock_read32`/`host_mock_write32` em compilacoes x86/host. |
| [telemetry_dataset.h](telemetry_dataset.h) | Declara as dimensoes canonicas do conjunto embarcado (`TELEMETRY_DATASET_FRAME_COUNT = 30`, `TELEMETRY_PAYLOAD_SIZE = 1024`, `TELEMETRY_RECORD_SIZE = 16`, `TELEMETRY_RECORDS_PER_FRAME = 64`) e o enum `telemetry_entropy_profile_t`. |
| [telemetry_dataset.c](telemetry_dataset.c) | Armazena em memoria estatica os 30 quadros de 1024 B (10 Quiescent, 10 Dynamic, 10 Chaotic, semente 42) gerados por `esp32/scripts/generate_telemetry.py` e a funcao `telemetry_profile_name()`. |
| [test_sw_pipeline.h](test_sw_pipeline.h) | Declara `test_sw_pipeline_run_all()` e `test_sw_pipeline_benchmark_sweep()`. |
| [test_sw_pipeline.c](test_sw_pipeline.c) | Implementa os 5 testes unitarios de inicializacao (vetores NIST, ida e volta LZSS, estresse de fronteiras de 0 B a 1024 B, loopback de 1024 B e paridade PS/PL) e a varredura de 12 combinacoes (3 perfis x 4 cenarios). |

## Papel na Verificacao Cruzada

O arquivo `telemetry_dataset.c` permite que o Cora Z7-10 identifique automaticamente o perfil de entropia (`Quiescent`, `Dynamic` ou `Chaotic`) de cada quadro recebido via SPI em `main.c` sem alterar o cabecalho binario de 8 bytes no fio. A reutilizacao de `axi_io.h` permite compilar exatamente o mesmo codigo de driver e testes no host sem dependencias da biblioteca BSP da Xilinx.
