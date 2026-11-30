# Hardware Programavel (PL) na Digilent Cora Z7-10

Este diretorio reune os nucleos RTL (Register-Transfer Level) em VHDL-2008, os testbenches em VUnit, as restricoes fisicas XDC (Xilinx Design Constraints) e os scripts Tcl do Vivado para a logica programavel (PL, Programmable Logic) do Zynq-7010 (`xc7z010clg400-1`). O subsistema opera a 100 MHz a partir do clock `FCLK_CLK1` gerado pelo sistema de processamento (PS, Processing System) ARM Cortex-A9 e expoe aceleradores de compressao e criptografia acoplados a memorias BRAM (Block RAM) True Dual-Port.

A comunicacao entre o PS e os aceleradores separa o plano de controle do plano de dados. O processador configura registradores de controle e status (CSRs) via barramento AXI4-Lite (Advanced eXtensible Interface 4-Lite) de 32 bits, enquanto os blocos de dados transitam pelas portas A de quatro BRAMs de 8 KB mapeadas em memoria, evitando gargalos de copia por registrador e mantendo os buffers visiveis no Block Design.

## Inventario de diretorios e arquivos

| Caminho | Responsabilidade |
|---|---|
| [src/](src/README.md) | Nucleos RTL sintetizaveis em VHDL-2008 (`lzss_accel` e `aes_accel`) |
| [test/](test/README.md) | Testbenches autoverificaveis em VUnit e vetores dourados ADR-020 |
| [scripts/](scripts/README.md) | Fluxo automatizado de Block Design, sintese, bitstream e geracao de vetores |
| [utils/](utils/README.md) | Pinagem fisica da placa Cora Z7-10 (`cora_z7_io.xdc` e mapa JSON) |
| [vivado/](vivado/README.md) | Projeto Vivado gerado e plataforma exportada `cora7z_top.xsa` |
| [Makefile](Makefile) | Alvos de simulacao (`test`, `list`, `view`, `clean`) via VUnit e GHDL |
| [run.py](run.py) | Script Python que registra fontes VHDL-2008 e executa a suite VUnit |

## Mapa de integracao com o PS

O barramento `M_AXI_GP0` do Cortex-A9 endereca o controlador SPI (Serial Peripheral Interface) escravo de entrada, os CSRs dos aceleradores e as quatro janelas de BRAM de 8 KB (2048 palavras de 32 bits cada):

| Periferico | Endereco base | Faixa | Funcao |
|---|---|---|---|
| `axi_quad_spi_0` | `0x41E00000` | 64 KB | Recepcao SPI do ESP32 em Modo 0 (Header J7, FIFO de 256 palavras) |
| `lzss_accel_0` | `0x43C00000` | 64 KB | CSRs de controle, status, comprimentos e ciclos do compressor LZSS |
| `aes_accel_0` | `0x43C10000` | 64 KB | CSRs de controle, chave, nonce, contador e ciclos do motor AES-CTR |
| `axi_bram_ctrl_lzss_in` | `0x40000000` | 8 KB | Buffer de entrada do acelerador LZSS (Porta A para o PS, Porta B para PL) |
| `axi_bram_ctrl_lzss_out` | `0x40002000` | 8 KB | Buffer de saida comprimida do acelerador LZSS |
| `axi_bram_ctrl_aes_in` | `0x40010000` | 8 KB | Buffer de entrada do acelerador AES-128-CTR |
| `axi_bram_ctrl_aes_out` | `0x40012000` | 8 KB | Buffer de saida cifrada do acelerador AES-128-CTR |

## Fluxo de verificacao

A simulacao RTL roda em GHDL gerenciado pelo VUnit antes da sintese no Vivado. A partir da raiz do repositorio, carregue o ambiente com `source .agents/env.sh` e execute `make -C cora7z/app/hw test` para validar todos os testbenches, ou `make -C cora7z/app/hw test TB=aes` para filtrar por modulo. Para reconstruir o projeto Vivado, gerar o bitstream e atualizar o arquivo `cora7z_top.xsa`, utilize [scripts/run_vivado.sh](scripts/run_vivado.sh) com [scripts/build_bitstream.tcl](scripts/build_bitstream.tcl).
