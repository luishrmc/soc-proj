# Codigo-Fonte do Firmware Bare-Metal (`src/`)

Esta arvore organiza os modulos C11 do firmware bare-metal executado no ARM Cortex-A9 Core 0. O codigo opera sem alocacao dinamica de memoria (`malloc`-free) apos a inicializacao, utilizando apenas buffers estaticos alinhados em 32 bits e tipos inteiros de largura fixa.

## Organizacao dos Modulos

Cada subdiretorio isola um estagio ou camada de abstracao do pipeline Compress-then-Encrypt e da comunicacao com a PL:

| Diretorio | Responsabilidade | Documentacao |
|---|---|---|
| `comms/` | Contrato binario de quadros SPI (1035 B) e driver escravo AXI Quad SPI | [comms/README.md](comms/README.md) |
| `compression/` | Compressor e descompressor LZSS por janela deslizante de 256 B | [compression/README.md](compression/README.md) |
| `crypto/` | Motor criptografico AES-128-CTR (FIPS-197 e NIST SP 800-38A) | [crypto/README.md](crypto/README.md) |
| `pipeline/` | Ponto de entrada (`main.c`), drivers BRAM/MMIO e orquestracao dos 4 cenarios | [pipeline/README.md](pipeline/README.md) |
| `utils/` | Abstracao MMIO/cache, conjunto de dados embarcado (30 quadros) e suite de testes | [utils/README.md](utils/README.md) |

## Integracao com Vitis e Testes em Host

O script [build_sw.py](../scripts/build_sw.py) copia recursivamente todos os arquivos `.c` e `.h` desta arvore para o componente de aplicacao no Vitis e atualiza `UserConfig.cmake` automaticamente. Os mesmos arquivos-fonte compilam nativamente no host via `gcc -std=c11 -Wall -Wextra -Werror` usando os ganchos de simulacao definidos em [axi_io.h](utils/axi_io.h).
