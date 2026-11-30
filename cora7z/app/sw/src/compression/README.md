# Modulo de Compressao LZSS em Software (`src/compression/`)

Este modulo implementa o algoritmo de compressao e descompressao LZSS (Lempel-Ziv-Storer-Szymanski) por janela deslizante como linha de base em software no ARM Cortex-A9. Os parametros espelham exatamente o nucleo acelerador em VHDL na PL (`lzss_accel.vhdl`), permitindo comparacao justa de desempenho e verificacao de reconstrucao sem perdas em loopback.

## Arquivos do Modulo

| Arquivo | Funcao no Sistema |
|---|---|
| [lzss_sw.h](lzss_sw.h) | Define os codigos de retorno, constantes da janela (`LZSS_WINDOW_SIZE = 256`, `LZSS_MIN_MATCH = 3`, `LZSS_MAX_MATCH = 258`), a estrutura alinhada em 32 bits `lzss_workspace_t` e os prototipos da API. |
| [lzss_sw.c](lzss_sw.c) | Implementa `lzss_compress()` e `lzss_decompress()` sem alocacao dinamica de memoria (`malloc`-free) e com verificacao estrita de limites de buffer. |

## Formato do Fluxo Comprimido

O compressor grava um cabecalho Big-Endian de 16 bits contendo o comprimento original nao comprimido, seguido por blocos de ate 8 tokens precedidos por 1 byte de mascara de flags:

- **Bit de flag igual a `0`**: token literal de 1 byte copiado diretamente da entrada.
- **Bit de flag igual a `1`**: token de correspondencia de 2 bytes codificado como `(distancia - 1, comprimento - 3)` dentro da janela historica de 256 bytes.

Na descompressao, `lzss_decompress()` valida que a distancia nao aponta antes do inicio do fluxo reconstruido e copia byte a byte para resolver sobreposicoes do tipo RLE (Run-Length Encoding). Para cargas uteis incompressiveis de alta entropia (perfil Chaotic de 1024 B), a insercao de 1 byte de flag a cada 8 literais limita a expansao maxima a 1154 bytes, valor inferior a capacidade de 2048 bytes das BRAMs na PL.
