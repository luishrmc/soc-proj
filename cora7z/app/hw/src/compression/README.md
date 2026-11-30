# Acelerador de Compressao LZSS

Este diretorio implementa o coprocessador de compressao por dicionario em janela deslizante LZSS (Lempel-Ziv-Storer-Szymanski) compativel com o formato Heatshrink. O nucleo reduz o volume de quadros de telemetria antes da criptografia ou transmissao, operando diretamente sobre palavras de 32 bits em BRAM True Dual-Port a 100 MHz.

## Inventario de arquivos

| Arquivo | Entidade | Descricao |
|---|---|---|
| [lzss_accel.vhdl](lzss_accel.vhdl) | `lzss_accel` | Compressor LZSS com escravo AXI4-Lite e portas nativas de BRAM |

## Mecanismo de funcionamento e integracao

A entidade `lzss_accel` mantem um buffer lookahead de 16 bytes (`c_max_lookahead = 16`) em registradores flip-flop (FF) e realiza a busca exaustiva na janela de historico de ate 256 bytes (`c_window_size = 256`) lendo a BRAM de entrada (`bram_in`) byte a byte por meio de enderecos alinhados em 32 bits (`and x"FFFC"`). Como a `blk_mem_gen` possui latencia sincrona de 1 ciclo, o sinal `bram_wait_r` sincroniza a leitura antes da comparacao no datapath.

Na BRAM de saida (`bram_out`), a FSM grava primeiro um cabecalho Big-Endian de 16 bits com o tamanho original (`SRC_LEN`) e, em seguida, agrupa os tokens em blocos de 8. Cada bloco comeca com 1 byte reservado para a mascara de flags (bit `0` para literal de 1 byte, bit `1` para match de 2 bytes codificado como `dist - 1` e `len - 3`), preenchido ao final do bloco no estado `ST_FLUSH_FLAG` usando escrita seletiva por byte-lane (`bram_out_we`).

No sistema integrado ([../../scripts/configure_block_design.tcl](../../scripts/configure_block_design.tcl)), o PS escreve o quadro em `0x40000000` (`bmg_lzss_in`), configura `SRC_LEN` e `CONTROL` em `0x43C00000` e le o fluxo comprimido de tamanho `DST_LEN` em `0x40002000` (`bmg_lzss_out`). A verificacao bit a bit contra o modelo de referencia Python ocorre em [../../test/tb_lzss_accel.vhdl](../../test/tb_lzss_accel.vhdl).
