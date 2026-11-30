# Módulo de Software: `axi_spi_receiver` (Driver de Recepção SPI)
## Ingestão de Quadros de Telemetria sobre AXI Quad SPI (Bare-Metal C11)

Os arquivos [`axi_spi_receiver.c`](../../cora7z/app/sw/src/comms/axi_spi_receiver.c) e [`axi_spi_receiver.h`](../../cora7z/app/sw/src/comms/axi_spi_receiver.h) implementam o driver responsável pela recepção, alinhamento de memória, preparação de resposta ACK e validação estrutural dos `Telemetry Frame`s enviados pelo ESP32 via barramento SPI (Serial Peripheral Interface).

---

## 1. Visão Geral e Responsabilidades

1. **Drenagem da FIFO de Hardware:** lê bytes da FIFO (First-In, First-Out) de 256 bytes do núcleo `axi_quad_spi_0` (`0x41E00000`) operando em modo escravo.
2. **Sincronização de Preâmbulo:** detecta o marcador inicial `0xA5` (`SPI_FRAME_PREAMBLE`) seguido do tipo de pacote (`0x01` loopback ou `0x02` telemetria).
3. **Validação de Integridade por CRC-16:** calcula o CRC-16 CCITT (`0x1021`, inicial `0xFFFF`) sobre o cabeçalho de 8 bytes e a carga útil de `1024 B`, comparando com o campo recebido.
4. **Verificação de Fim de Quadro e Alinhamento:** confirma o byte delimitador `0x5A` (`SPI_FRAME_EOF_DELIM`) e aproveita os 2 bytes de preenchimento `reserved_align` para manter `payload[0]` alinhado a palavras de 32 bits.
5. **Preparação Imediata de ACK (`0x81`):** carrega o pacote de confirmação de `15 B` na FIFO de transmissão antes da próxima transação para viabilizar rajadas de 30 quadros sem perdas (`0` erros de CRC ou enquadramento em `60/60` quadros HIL).

---

## 2. Assinatura das Funções Principais

```c
#include "axi_spi_receiver.h"

// Inicializa o periférico AXI Quad SPI na lógica programável em modo escravo
void axi_spi_receiver_init(void);

// Aguarda e realiza a leitura de um quadro completo de telemetria
int axi_spi_receiver_poll_frame(spi_telemetry_frame_t *frame_out, uint32_t timeout_cycles);

// Retorna as estatísticas acumuladas do enlace SPI
void axi_spi_receiver_get_stats(uint32_t *valid_cnt, uint32_t *crc_err_cnt, uint32_t *frame_err_cnt);
```

---

## 3. Reinício de Timeout por Byte em Quadros de 1035 Bytes

Em versões preliminares, o contador de timeout acumulava ciclos entre a leitura de múltiplos bytes, abortando prematuramente quadros completos de `1035 B`. A correção reinicia explicitamente o contador para zero (`cycles = 0`) a cada byte lido com sucesso da FIFO de recepção, garantindo estabilidade durante rajadas contínuas de `1024 B` de carga útil.
