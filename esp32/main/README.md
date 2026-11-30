# Firmware C do Mestre SPI (`esp32/main/`)

O diretorio `esp32/main/` contem o codigo C11 do firmware executor no ESP32-WROOM sob FreeRTOS e ESP-IDF v6.1. Sua responsabilidade e inicializar o barramento VSPI (Virtual SPI, `SPI3_HOST`) em Mode 0, armar a interrupcao de borda de descida no GPIO 32 (General-Purpose Input/Output) e transmitir rajadas cadenciadas do dataset em memoria flash com verificacao de ACK (`0x81`).

Todo o codigo opera sem alocacao dinamica de memoria apos a inicializacao (`app_main`), usando buffers estaticos alinhados para DMA (Direct Memory Access) e variaveis de largura fixa (`uint8_t`, `uint16_t`, `uint32_t`).

## Inventario de Arquivos

| Arquivo | Funcao |
| :--- | :--- |
| [`main.c`](main.c) | Inicializa VSPI e GPIO 32, cria `spi_master_task` no nucleo 1, coordena rajadas de 30 quadros com intervalo padrao de 30 ms e processa comandos UART (`t` e `s`) |
| [`spi_frame.h`](spi_frame.h) | Define o contrato binario de 1035 bytes (`TelemetryFrame`), o quadro de bring-up de 75 bytes, macros de endianness e `compute_crc16_ccitt` (polinomio `0x1021`, inicial `0xFFFF`) |
| [`spi_injector_master.h`](spi_injector_master.h) | Declara os pinos padrao de VSPI (`SCLK=18`, `MOSI=23`, `MISO=19`, `CS=5`), frequencias de barramento e a API publica do driver mestre |
| [`spi_injector_master.c`](spi_injector_master.c) | Configura `SPI3_HOST` em Mode 0 com DMA, monta quadros com CRC-16-CCITT e executa a janela de 1000 us seguida de leitura de 20 bytes para validar o ACK `0x81` |
| [`trigger_gpio.h`](trigger_gpio.h) | Declara o pino `TRIGGER_GPIO_PIN` (`GPIO 32`) e as funcoes de controle da interrupcao de disparo |
| [`trigger_gpio.c`](trigger_gpio.c) | Implementa a ISR (Interrupt Service Routine) em IRAM com pull-up interno, filtro temporal de lockout (50 ms padrao) e `xTaskNotifyFromISR()` |
| [`Kconfig.projbuild`](Kconfig.projbuild) | Expoe no `menuconfig` o clock SPI, intervalo entre quadros, lockout do GPIO 32, seed, quadros por perfil, depuracao UART e auto-trigger opcional |
| [`CMakeLists.txt`](CMakeLists.txt) | Registra o componente `main` e configura `add_custom_command` para gerar `telemetry_dataset.h/.c` via [`../scripts/generate_telemetry.py`](../scripts/generate_telemetry.py) |

## Fluxo de Execucao e Integracao

Na partida, `app_main` chama `spi_injector_init` para configurar os pinos do header J7 (`SCLK=18`, `MOSI=23`, `MISO=19`, `CS=5`) e fixa `spi_master_task` no nucleo 1. Essa tarefa chama `trigger_gpio_init` passando seu proprio `TaskHandle_t` e entra em espera bloqueante por notificacao.

Quando a Cora Z7 gera o pulso ativo baixo em PMOD JA1 (`Y18`), a ISR no GPIO 32 verifica se o tempo decorrido desde o ultimo disparo aceito atinge `CONFIG_ESP32_TRIGGER_LOCKOUT_MS` (50 ms por padrao). Ao aceitar a borda, a ISR incrementa o contador e acorda `spi_master_task`, que percorre os 30 quadros de `g_telemetry_dataset` com `seq_id` monotonico, pausa de `CONFIG_ESP32_INTER_FRAME_GAP_MS` (30 ms) entre quadros e registra no log serial a latencia de cada ACK validado.
