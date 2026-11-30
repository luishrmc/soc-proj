# Arquitetura e Implementação VHDL do Acelerador Criptográfico AES-128-CTR

**Projeto:** Compressão e Criptografia em SoC Heterogêneo Zynq-7010 (Digilent Cora Z7-10)  
**Módulo de Hardware:** [`aes_accel.vhdl`](../cora7z/app/hw/src/crypto/aes_accel.vhdl)  
**Padrão HDL:** VHDL-2008 (IEEE 1076-2008)  
**Dispositivo Alvo:** AMD Xilinx Zynq `XC7Z010-1CLG400C`  
**Padrões Criptográficos:** NIST FIPS-197 e NIST SP 800-38A  

O núcleo `aes_accel` implementa o algoritmo AES-128 no modo contador (CTR, Counter Mode) em lógica programável (PL) a `100 MHz`, executando expansão de chaves sob demanda e gerando um bloco de keystream de 128 bits a cada 11 ciclos de clock.

---

## 1. Fundamentos Teóricos do AES (FIPS-197)

O padrão **AES (Advanced Encryption Standard)** é uma cifra de bloco simétrica que opera sobre blocos de **128 bits** com chave simétrica de **128 bits**, executando **10 rodadas iterativas ($N_r = 10$)** sobre uma matriz de estado de $4 \times 4$ bytes.

### 1.1 Representação da Matriz de Estado

O bloco de 128 bits (16 bytes) é mapeado em uma matriz bidimensional em ordem por coluna (*column-major*):

$$\text{State} = \begin{bmatrix} s_{0,0} & s_{0,1} & s_{0,2} & s_{0,3} \\ s_{1,0} & s_{1,1} & s_{1,2} & s_{1,3} \\ s_{2,0} & s_{2,1} & s_{2,2} & s_{2,3} \\ s_{3,0} & s_{3,1} & s_{3,2} & s_{3,3} \end{bmatrix} = \begin{bmatrix} b_0 & b_4 & b_8 & b_{12} \\ b_1 & b_5 & b_9 & b_{13} \\ b_2 & b_6 & b_{10} & b_{14} \\ b_3 & b_7 & b_{11} & b_{15} \end{bmatrix}$$

### 1.2 Transformações de Rodada

Cada rodada aplica quatro operações determinísticas em lógica combinacional e registradores:

1. **`SubBytes` (Substituição Não Linear de Bytes):** cada byte $s_{r,c}$ da matriz de estado passa por uma tabela de substituição de 256 bytes (**S-Box**), que calcula a inversa multiplicativa no campo de Galois $GF(2^8)$ com polinômio irredutível $m(x) = x^8 + x^4 + x^3 + x + 1$ (`0x11B`), seguida de uma transformação afim sobre $GF(2)$. Em hardware, 16 unidades combinacionais de consulta S-Box operam em paralelo para transformar todo o estado de 128 bits em um único ciclo de clock.
2. **`ShiftRows` (Permutação Cíclica de Linhas):** a linha 0 permanece fixa, enquanto as linhas 1, 2 e 3 sofrem deslocamento circular à esquerda de 1, 2 e 3 bytes, respectivamente ($s_{r,c} \leftarrow s_{r,(c+r)\bmod 4}$). Em FPGA (Field-Programmable Gate Array), essa etapa consome zero células lógicas, pois reduz-se a roteamento direto de fios entre registradores.
3. **`MixColumns` (Difusão Linear por Coluna):** cada coluna de 4 bytes é multiplicada por uma matriz circulante MDS (Maximum Distance Separable) fixa sobre $GF(2^8)$:
   $$\begin{bmatrix} s'_{0,c} \\ s'_{1,c} \\ s'_{2,c} \\ s'_{3,c} \end{bmatrix} = \begin{bmatrix} 02 & 03 & 01 & 01 \\ 01 & 02 & 03 & 01 \\ 01 & 01 & 02 & 03 \\ 03 & 01 & 01 & 02 \end{bmatrix} \begin{bmatrix} s_{0,c} \\ s_{1,c} \\ s_{2,c} \\ s_{3,c} \end{bmatrix}$$
   A multiplicação por `02` é implementada com $xtime(b) = (b \ll 1) \oplus (0\text{x}1B \text{ se } b_7 = 1 \text{ senão } 0\text{x}00)$, e a multiplicação por `03` resulta de $xtime(b) \oplus b$. Na Rodada 10, `MixColumns` é omitida conforme a norma FIPS-197.
4. **`AddRoundKey` (Injeção da Subchave de Rodada):** aplica XOR bit a bit entre o estado de 128 bits e a subchave de rodada $K_r$:
   $$\text{State}' = \text{State} \oplus K_r$$

### 1.3 Expansão de Chaves (*Key Schedule*)

A chave de 128 bits ($K$) é expandida em 44 palavras de 32 bits ($W_0, W_1, \dots, W_{43}$), formando 11 subchaves de 128 bits (chave inicial mais 10 rodadas):
- $W_0, W_1, W_2, W_3$ correspondem à chave original da cifra.
- Para $i = 4$ até $43$:
  $$W_i = \begin{cases} W_{i-4} \oplus \text{SubWord}(\text{RotWord}(W_{i-1})) \oplus \text{Rcon}[i/4], & \text{se } i \equiv 0 \pmod 4 \\ W_{i-4} \oplus W_{i-1}, & \text{caso contrário} \end{cases}$$
Onde $\text{Rcon}[j]$ é a constante de rodada $x^{j-1}$ em $GF(2^8)$.

---

## 2. Operação em Modo Contador (AES-CTR, NIST SP 800-38A)

O **Modo Contador (CTR)** converte a cifra de bloco em uma cifra de fluxo ao cifrar blocos sequenciais de contador ($T_j$) para gerar um fluxo de chave (*keystream* $O_j$):

```mermaid
flowchart TD
    subgraph KeystreamGen ["Geração de Keystream (AES-128 Direto)"]
        IV["Nonce / IV (96 bits)\nreg_iv_0..2"] --> Concat["Bloco de Contador (128 bits)\nT_j = IV || Counter_j"]
        CTR["Contador (32 bits)\nreg_counter_r"] --> Concat
        Concat --> AES["Núcleo AES-128\nE_K(T_j) [10 Rodadas]"]
        Key["Chave de 128 bits\nreg_key_0..3"] --> AES
        AES --> KS["Keystream O_j\n(128 bits / 4 palavras de 32 bits)"]
    end

    subgraph Datapath ["Processamento do Fluxo de Dados"]
        Plain["Texto Plano (BRAM Entrada)"] --> XOR{"XOR"}
        KS --> XOR
        XOR --> Cipher["Texto Cifrado (BRAM Saída)"]
    end
```

### 2.1 Propriedades do Modo CTR

1. **Execução Simétrica:** cifragem e decifragem executam exatamente a mesma função direta da cifra:
   $$C_j = P_j \oplus E_K(T_j) \iff P_j = C_j \oplus E_K(T_j)$$
   Como a cifra inversa ($D_K$) nunca é avaliada, **S-Boxes inversas e `MixColumns` inverso não são sintetizados**, reduzindo a área combinacional na FPGA em mais de 50%.
2. **Isolamento de Erros:** um erro de 1 bit no texto cifrado afeta apenas o bit correspondente no texto plano, impedindo propagação de erros entre blocos adjacentes.
3. **Previsibilidade de Latência:** a geração do bloco de keystream ocorre em tempo fixo independente do conteúdo do texto plano.

---

## 3. Arquitetura de Hardware e Desacoplamento por BRAM (ADR-012)

Seguindo o invariante arquitetural ADR-012, o núcleo RTL não instancia FIFOs profundas internas nem depende de canais AXI DMA sujeitos a travamentos. A movimentação de dados utiliza BRAMs (Block RAMs) True Dual-Port dedicadas:

- **Controle e Configuração:** interface escrava AXI4-Lite mapeada em memória no endereço base `0x43C10000` (50 MHz via `M_AXI_GP0`).
- **Armazenamento de Dados:**
  - **BRAM de Entrada (`bmg_aes_in`):** 8 KB True Dual-Port (`0x40010000`, Porta A no PS e Porta B no acelerador).
  - **BRAM de Saída (`bmg_aes_out`):** 8 KB True Dual-Port (`0x40012000`, Porta A no PS e Porta B no acelerador).
- **Desempenho em Silício:** cada bloco de 16 bytes é cifrado em **11 ciclos de clock** a `100 MHz` (1 ciclo de carregamento mais 10 rodadas), somados a 3 ciclos por palavra de 32 bits para leitura/escrita na BRAM.

---

## 4. Máquina de Estados Finitos (FSM)

A FSM (Finite State Machine) do módulo `aes_accel` executa a sequência abaixo:

1. **`ST_IDLE`:** aguarda a ativação do bit 0 (`START`) no registrador de controle.
2. **`ST_EXPAND_KEYS`:** expande a chave de 128 bits nas 11 subchaves armazenadas em registradores internos.
3. **`ST_LOAD_CTR`:** monta o bloco de contador $T_j = [\text{IV\_0}, \text{IV\_1}, \text{IV\_2}, \text{cur\_counter\_r}]$ e aplica o `AddRoundKey` da Rodada 0.
4. **`ST_ROUND_OP`:** itera pelas Rodadas 1 a 10 (1 rodada por ciclo de clock) e registra o keystream de 128 bits ao final da Rodada 10.
5. **`ST_STREAM_XOR`:** lê palavras de 32 bits da BRAM de entrada, aplica XOR com o keystream e grava o resultado na BRAM de saída com controle de byte-enable (`bram_out_we`) para preservar caudas não alinhadas.
6. **`ST_NEXT_BLOCK`:** incrementa o contador de 32 bits ($\text{cur\_counter\_r} \leftarrow \text{cur\_counter\_r} + 1$) e retorna a `ST_LOAD_CTR` até concluir todo o comprimento da carga útil.
7. **`ST_DONE`:** ativa o bit 1 (`DONE`) no registrador `STATUS`, trava a contagem de ciclos em `CYCLE_COUNT` e gera pulso de interrupção se habilitado.

---

## 5. Verificação com Vetores Oficiais NIST SP 800-38A

O testbench autoverificável em VUnit ([`tb_aes_accel.vhdl`](../cora7z/app/hw/test/tb_aes_accel.vhdl)) valida o núcleo contra os vetores oficiais da Seção F.5.1 do NIST SP 800-38A e contra cargas ADR-020 de `1024 B` e `1154 B`:

- **Chave ($K$):** `2b7e1516 28aed2a6 abf71588 09cf4f3c`
- **Vetor de Inicialização / Nonce ($IV$):** `f0f1f2f3 f4f5f6f7 f8f9fa` (com contador inicial `0x00000001` nos testes de quadro)
- **Texto Plano ($P_1$):** `6bc1bee2 2e409f96 e93d7e11 7393172a`
- **Texto Cifrado Esperado ($C_1$):** `874d6191 b620e326 1bef6864 990db6ce`

A suíte completa `make -C cora7z/app/hw test` aprova os 5 casos de teste de `tb_aes_accel` em GHDL (`5/5 PASS`), cobrindo acesso CSR, vetor NIST, cargas de `1024 B` em 64 blocos, cauda desalinhada de `1154 B` com `bram_out_we = "0011"` e reset síncrono por software.

---

## 6. Referências

1. National Institute of Standards and Technology (NIST), *FIPS PUB 197: Advanced Encryption Standard (AES)*, 2001.
2. National Institute of Standards and Technology (NIST), *SP 800-38A: Recommendation for Block Cipher Modes of Operation: Methods and Techniques*, 2001.
3. Daemen, J., Rijmen, V., *The Design of Rijndael: AES - The Advanced Encryption Standard*, Springer-Verlag, 2002.
4. IEEE Standard VHDL Language Reference Manual, *IEEE Std 1076-2008*, 2009.
