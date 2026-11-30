# Restricoes Fisicas (XDC) e Pinagem da Cora Z7-10

Este diretorio armazena as restricoes fisicas de E/S (XDC, Xilinx Design Constraints) e o mapa de referencia de pinos da placa Digilent Cora Z7-10 (`xc7z010clg400-1`). Todos os sinais externos operam em `LVCMOS33` (3,3 V) nos Bancos 34 e 35, em conformidade com o esquematico oficial da placa e com a arquitetura de barramento SPI unificado (ADR-012).

## Inventario de arquivos

| Arquivo | Funcao |
|---|---|
| [cora_z7_io.xdc](cora_z7_io.xdc) | Restricoes `PACKAGE_PIN` e `IOSTANDARD` consumidas pelo conjunto `constrs_1` no Vivado |
| [cora_z7_pins.json](cora_z7_pins.json) | Referencia estruturada dos pinos da placa (clock de 125 MHz, botoes, LEDs RGB, PMOD JA/JB e Header J7) |

## Mapeamento de pinos externos ativos

Os quatro sinais do barramento SPI escravo conectado ao ESP32 utilizam o Header J7 dedicado e alimentam diretamente o IP `axi_quad_spi_0`, enquanto o sinal de disparo autonomo sai do EMIO GPIO do PS pelo conector PMOD JA:

| Porta no Block Design | Pino FPGA | Conector fisico | Banco / Padrao | Direcao e papel |
|---|---|---|---|---|
| `spi_sck_i` | `H15` | Header J7 Pino 3 (`CK_SCK`) | Bank 35 / `LVCMOS33` | Entrada de clock SPI (ate 25 MHz) vindo do ESP32 |
| `spi_mosi_i` | `T12` | Header J7 Pino 4 (`CK_MOSI`) | Bank 34 / `LVCMOS33` | Entrada de dados mestre-escravo do ESP32 para a FIFO SPI |
| `spi_miso_o` | `W15` | Header J7 Pino 1 (`CK_MISO`) | Bank 34 / `LVCMOS33` | Saida de dados escravo-mestre para o ESP32 |
| `spi_ss_i` | `F16` | Header J7 Pino 5 (`CK_SS`) | Bank 35 / `LVCMOS33` | Selecao de escravo SPI ativa em nivel baixo (`PULLUP true`) |
| `esp32_trigger_o[0]` | `Y18` | PMOD JA Pino 1 (`JA1_P`) | Bank 34 / `LVCMOS33` | Saida de disparo do Cortex-A9 para o GPIO 32 do ESP32 |
