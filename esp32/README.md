# Injetor Sintetico de Telemetria SPI (ESP32)

O modulo `esp32/` implementa o firmware ESP-IDF v6.1 para ESP32-WROOM (240 MHz) e o gerador Python em tempo de compilacao que alimentam a placa Digilent Cora Z7-10 (Zynq-7010) via barramento SPI (Serial Peripheral Interface) em Mode 0. O sistema atua como mestre SPI deterministico no controlador VSPI (Virtual SPI, `SPI3_HOST`), transmitindo rajadas de quadros de 1035 bytes com payload fixo de 1024 bytes conforme definido na [ADR-020](../docs/adr/0020-fixed-1024b-benchmark-payload.md) e no [GLOSSARY.md](../GLOSSARY.md).

Sem botoes ou LEDs externos, o ESP32 conecta-se diretamente ao header J7 e ao pino PMOD JA1 da Cora Z7 por fios ponto a ponto. Quando o Zynq-7010 emite um pulso ativo baixo de 30 ms em PMOD JA1 (`Y18`), a interrupcao de borda de descida no GPIO 32 (General-Purpose Input/Output) libera uma rajada completa do dataset armazenado em memoria flash `.rodata`.

## Inventario de Subdiretorios e Configuracao

| Caminho | Responsabilidade | Ponto de Integracao |
| :--- | :--- | :--- |
| [`main/`](main/README.md) | Firmware C11 do mestre VSPI Mode 0, controle de DMA e disparo por GPIO 32 | Consome `telemetry_dataset.h/.c` e transmite para o header J7 da Cora Z7 |
| [`scripts/`](scripts/README.md) | Geracao deterministica dos perfis `Quiescent`, `Dynamic` e `Chaotic` em Python | Executado pelo CMake durante `idf.py build` antes da compilacao C |
| [`CMakeLists.txt`](CMakeLists.txt) | Definicao do projeto ESP-IDF e registro do componente `main` | Invoca `idf.py build` para gerar e ligar o binario final |
| [`sdkconfig.defaults`](sdkconfig.defaults) | Parametros padrao de clock SPI, intervalos de rajada e seed do dataset | Carregado na configuracao inicial do alvo `esp32` |

## Arquitetura de Comunicacao e Disparo

A comunicacao fisica utiliza o controlador `SPI3_HOST` (VSPI) em Mode 0 (`CPOL=0`, `CPHA=0`, bit mais significativo primeiro) a 2 MHz por padrao (`CONFIG_ESP32_SPI_CLOCK_HZ`, configuravel ate 25 MHz via `Kconfig`). Cada quadro carrega `pkt_type = 0x02` (`SPI_PKT_TYPE_TELEMETRY`) e 64 registros empacotados de 16 bytes, totalizando 1024 bytes de carga util e 1035 bytes no fio.

Apos cada transmissao de 1035 bytes via DMA (Direct Memory Access), o firmware aguarda 1000 us para o Processing System (PS) da Cora Z7 drenar a FIFO, verificar o CRC-16-CCITT (Cyclic Redundancy Check de 16 bits, polinomio `0x1021`) e posicionar a resposta no registrador de transmissao. Em seguida, o mestre executa uma leitura sincrona de 20 bytes para capturar e validar o quadro de confirmacao ACK (`0x81`) com o mesmo `seq_id` e delimitador final `0x5A`.

O disparo das rajadas ocorre por borda de descida (`GPIO_INTR_NEGEDGE`) no GPIO 32 com pull-up interno e janela de bloqueio (`lockout`) de 50 ms contra repique eletrico. Para depuracao em bancada, o console UART (Universal Asynchronous Receiver-Transmitter) aceita os comandos nao bloqueantes `t` (disparo manual de rajada) e `s` (impressao de contadores).

## Contrato Binario do Quadro SPI (1035 Bytes)

Todo quadro transmitido no barramento segue o layout empacotado de [`main/spi_frame.h`](main/spi_frame.h):

```text
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
| Preambulo 0xA5| Tipo Pkt 0x02 |       Sequence ID (15:0)      | [0..3]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|   Payload Length (0x0400)     |   Padding Alinhamento (0x0000)| [4..7]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|       64 x Registros de Telemetria de 16 B (1024 B)           | [8..1031]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|       CRC-16-CCITT (15:0)     | Delim EOF 0x5A|                 [1032..1034]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
```

Os 8 bytes de cabecalho somam-se aos 1024 bytes de payload alinhados em 32 bits e aos 3 bytes de trailer (2 bytes de CRC-16 em Big-Endian e 1 byte de fim de quadro `0x5A`), fechando exatamente 1035 bytes por quadro.

## Mapeamento Fisico de Pinos

| Sinal | GPIO ESP32 | Pino Cora Z7 | Padrao Eletrico | Funcao |
| :--- | :---: | :---: | :---: | :--- |
| **SPI SCLK** | **GPIO 18** | **Header J7 Pino 3 (`H15`)** | LVCMOS33 | Clock do mestre SPI (2 MHz padrao, ate 25 MHz) |
| **SPI MOSI** | **GPIO 23** | **Header J7 Pino 4 (`T12`)** | LVCMOS33 | Fluxo de quadros de telemetria (Master-Out Slave-In) |
| **SPI MISO** | **GPIO 19** | **Header J7 Pino 1 (`W15`)** | LVCMOS33 | Resposta ACK `0x81` do slave (Master-In Slave-Out) |
| **SPI SS_N** | **GPIO 5** | **Header J7 Pino 5 (`F16`)** | LVCMOS33 | Selecao de slave ativa em nivel baixo |
| **TRIGGER** | **GPIO 32** | **PMOD JA Pino 1 (`Y18`)** | LVCMOS33 | Disparo por borda de descida enviado pelo PS EMIO |
| **GROUND** | **GND** | **Header J7 Pino 6 (`GND`)** | Referencia | Referencia comum de terra |

## Fluxo de Teste, Compilacao e Gravacao

Execute os testes unitarios do gerador Python no host antes de compilar o firmware:

```bash
python3 -m unittest discover -s esp32/scripts -v
```

Compile o firmware no ambiente ESP-IDF (o comando `idf.py build` gera `telemetry_dataset.h` e `telemetry_dataset.c` automaticamente via CMake):

```bash
cd esp32
idf.py set-target esp32
idf.py build
```

Grave a imagem na placa pela porta serial `/dev/ttyACM0` e acompanhe a inicializacao no monitor:

```bash
idf.py -p /dev/ttyACM0 flash monitor
```

Durante o boot, o monitor serial imprime o resumo do barramento VSPI, o total de 30 quadros em flash (10 por perfil com `seed=42`), o intervalo entre quadros de 30 ms e o nivel logico em repouso (`level=1`) do GPIO 32 armado para o disparo.
