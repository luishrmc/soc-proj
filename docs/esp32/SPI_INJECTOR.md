# Injetor SPI de Telemetria e Pipeline de Dados (`spi_injector_master` / `trigger_gpio`)
## Firmware Autônomo para ESP32-WROOM (ESP-IDF v6.1 a 240 MHz)

Os módulos em [`esp32/main/`](../../esp32/main/) e [`esp32/scripts/`](../../esp32/scripts/) implementam a geração em tempo de compilação do `Embedded Dataset`, o detector de disparo por hardware em `GPIO 32` e o mestre VSPI (`SPI3_HOST`) direcionado à placa Digilent Cora Z7-10.

---

## 1. Visão Geral Operacional

- **`Embedded Dataset` em Tempo de Compilação ([`generate_telemetry.py`](../../esp32/scripts/generate_telemetry.py)):** o CMake (`main/CMakeLists.txt`) executa o gerador Python durante `idf.py build` para emitir `telemetry_dataset.{h,c}` na seção `.rodata` da memória flash. Cada entrada armazena uma carga útil fixa de `1024` bytes (`64` `Telemetry Record`s empacotados de `16` bytes) classificada pelo `Entropy Profile` (`Quiescent`, `Dynamic` ou `Chaotic`).
- **Enlace Mestre SPI ([`spi_injector_master.c`](../../esp32/main/spi_injector_master.c)):** utiliza `SPI3_HOST` (VSPI) em Modo 0 (`CPOL=0`, `CPHA=0`, MSB-First) com buffers DMA em `CONFIG_ESP32_SPI_CLOCK_HZ` (`2 MHz` por padrão, configurável até `25 MHz`).
- **Disparo por Hardware ([`trigger_gpio.c`](../../esp32/main/trigger_gpio.c)):** configura `GPIO 32` (`GPIO_INTR_NEGEDGE`, pull-up interno) com rotina de interrupção `IRAM_ATTR` e bloqueio temporal via `esp_timer_get_time()` (`CONFIG_ESP32_TRIGGER_LOCKOUT_MS`, padrão `50 ms`), usando `xTaskNotifyFromISR()` para iniciar uma rajada completa a cada pulso da Cora Z7 em `PMOD JA1` (`Y18`).
- **Laço de Rajada Cadenciada ([`main.c`](../../esp32/main/main.c)):** percorre `g_telemetry_dataset[0..TELEMETRY_DATASET_FRAME_COUNT-1]`, monta cada quadro via `spi_injector_build_frame()` com `SPI_PKT_TYPE_TELEMETRY` (`0x02`) e `seq_id` monotônico, valida o pacote ACK (`0x81`) com `spi_injector_validate_ack()` e aguarda `CONFIG_ESP32_INTER_FRAME_GAP_MS` (`30 ms` por padrão) entre quadros consecutivos.

---

## 2. Mapeamento Físico de Pinos para a Digilent Cora Z7-10

| Sinal | GPIO do ESP32 | Conector / Pino da Cora Z7 | Função |
| :--- | :---: | :---: | :--- |
| **SCLK** | **GPIO 18** | **Header J7.3 (Pino H15)** | Clock do barramento SPI (Modo 0) |
| **MOSI** | **GPIO 23** | **Header J7.4 (Pino T12)** | Fluxo de saída `Telemetry Frame` (Mestre -> Escravo) |
| **MISO** | **GPIO 19** | **Header J7.1 (Pino W15)** | Resposta ACK `0x81` de entrada (Escravo -> Mestre) |
| **SS_N** | **GPIO 5** | **Header J7.5 (Pino F16)** | Seleção de escravo por hardware ativa em nível baixo |
| **TRIGGER** | **GPIO 32** | **PMOD JA1 (Pino Y18)** | Disparo por borda de descida enviado pelo PS EMIO da Cora Z7 |
| **GND** | **GND** | **Header J7.6 (GND)** | Referência comum de terra |

---

## 3. Layout Canônico do `Telemetry Record` (16 Bytes)

Cada carga útil de `1024` bytes empacota `64` `Telemetry Record`s em formato little-endian (`<IhhhhHH`):

| Campo | Tipo | Largura | Descrição |
| :--- | :---: | :---: | :--- |
| `timestamp_ms` | `uint32_t` | 4 B | Carimbo de tempo monotônico da amostra (ms) |
| `temp_c_x100` | `int16_t` | 2 B | Temperatura em unidades de 0,01 °C |
| `vib_x` | `int16_t` | 2 B | Amostra de vibração no eixo X |
| `vib_y` | `int16_t` | 2 B | Amostra de vibração no eixo Y |
| `vib_z` | `int16_t` | 2 B | Amostra de vibração no eixo Z |
| `vcc_mv` | `uint16_t` | 2 B | Tensão de alimentação (mV) |
| `status_flags` | `uint16_t` | 2 B | Máscara de bits de estado e alarmes do sensor |

---

## 4. Construção Dinâmica do Quadro (`spi_injector_build_frame`)

```c
void spi_injector_build_frame(TelemetryFrame *frame, uint8_t pkt_type,
                              uint16_t seq_id, const uint8_t *payload, uint16_t len)
```

1. Preenche o cabeçalho de 8 bytes (`preamble = 0xA5`, `pkt_type = 0x02`, `seq_id` Big-Endian, `payload_len = 1024` e `reserved_align = 0`).
2. Copia os `1024` bytes imutáveis de `g_telemetry_dataset[i].payload` para `frame->payload`, mantendo alinhamento de 32 bits no deslocamento 8 do quadro.
3. Calcula o CRC-16 CCITT (`0x1021`, valor inicial `0xFFFF`) sobre os bytes `[0 .. 1031]` e anexa o `crc16` em Big-Endian seguido do delimitador `EOF = 0x5A`, totalizando `1035` bytes no barramento físico.
