# Modulo de Comunicacao SPI (`src/comms/`)

Este modulo implementa o contrato binario de quadros e o driver receptor escravo para o controlador Xilinx AXI Quad SPI v3.2 na logica programavel (`0x41E00000`). Ele garante a ingestao integra de quadros de telemetria enviados pelo mestre ESP32-WROOM a 2 MHz (SPI Mode 0) e o carregamento imediato das respostas de confirmacao (ACK).

## Arquivos do Modulo

| Arquivo | Funcao no Sistema |
|---|---|
| [spi_frame.h](spi_frame.h) | Define as estruturas empacotadas `TelemetryFrame` (ate 1035 B) e `TelemetryFrameBringup` (75 B), delimitadores (`0xA5` e `0x5A`) e o calculo inline de CRC-16-CCITT (polinomio `0x1021`, valor inicial `0xFFFF`). |
| [axi_spi_receiver.h](axi_spi_receiver.h) | Declara os deslocamentos de registradores do IP AXI Quad SPI (Xilinx PG153), mascaras de controle e status (`SPICR`, `SPISR`), contadores de erro e prototipos do driver. |
| [axi_spi_receiver.c](axi_spi_receiver.c) | Implementa inicializacao em modo escravo, leitura de quadro com timeout entre bytes (`axi_spi_read_frame`), carregamento de ACK de 15 bytes (`axi_spi_stage_ack`) e funcoes legadas de drenagem por tabela. |

## Contrato de Quadro e Invariantes do Enlace

Cada quadro de telemetria ocupa 1035 bytes no fio: 1 byte de preambulo (`0xA5`), 1 byte de tipo (`0x02`), 2 bytes de `seq_id` (Big-Endian), 2 bytes de `payload_len` (Big-Endian), 2 bytes de alinhamento (`0x0000`), ate 1024 bytes de carga util, 2 bytes de CRC-16-CCITT (calculados sobre cabecalho e carga util) e 1 byte delimitador EOF (`0x5A`). Quando `payload_len` excede `SPI_MAX_PAYLOAD_LEN` (1024 B), `axi_spi_read_frame()` interrompe a leitura imediatamente com codigo `-4` antes de gravar alem do buffer.

Apos validar um quadro, o firmware chama `axi_spi_stage_ack()` para reiniciar a FIFO de transmissao (`SPICR[5]`) e gravar o pacote ACK de 15 bytes (`0x81`) com o `seq_id` espelhado. Essa operacao ocorre antes da transacao SPI seguinte para que o ESP32 receba a confirmacao no ciclo subsequente sem bloqueio do barramento.
