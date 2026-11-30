################################################################################
# Projeto: Aceleracao PS/PL de Alto Desempenho no Zynq-7010 (Digilent Cora Z7)
# Arquivo: configure_block_design.tcl
# Autor:   Antigravity AI / Luis H. R. M. C.
#
# Descricao:
#   Script Tcl modular do Vivado para instanciacao, interconexao e mapeamento
#   de enderecos do sistema heterogeneo baseado em BRAMs Dual-Port:
#     - Processing System 7 (ARM Cortex-A9 Core 0 a 667 MHz, FCLK0=50M, FCLK1=100M)
#     - AXI Quad SPI 0 (Escravo Modo 0, FIFO de 256 palavras em 0x41E00000, Header J7)
#     - EMIO GPIO de 1 bit para disparo em PMOD JA1 (Y18)
#     - lzss_accel (compressor por dicionario em janela deslizante em 0x43C00000)
#     - aes_accel (motor criptografico AES-128-CTR em 0x43C10000)
#     - 4x Block RAMs True Dual-Port (blk_mem_gen) + Controladores AXI BRAM:
#         * BRAM de entrada LZSS: 0x40000000 [8 KB]
#         * BRAM de saida LZSS:   0x40002000 [8 KB]
#         * BRAM de entrada AES:  0x40010000 [8 KB]
#         * BRAM de saida AES:    0x40012000 [8 KB]
################################################################################

puts "================================================================================"
puts "=== (configure_block_design.tcl) Starting Block Design Configuration ==="
puts "================================================================================"

set cur_design [current_bd_design -quiet]
if {$cur_design eq ""} {
    create_bd_design "soc_final_bd_1"
}

set repo_root [file normalize "[file dirname [info script]]/../../../.."]

# ------------------------------------------------------------------------------
# 1. Adiciona fontes RTL dos aceleradores ao projeto e atualiza ordem de compilacao
# ------------------------------------------------------------------------------
puts "--- Adding Accelerator RTL Sources (compression/lzss_accel.vhdl, crypto/aes_accel.vhdl) ---"
set rtl_files [list \
    "$repo_root/cora7z/app/hw/src/compression/lzss_accel.vhdl" \
    "$repo_root/cora7z/app/hw/src/crypto/aes_accel.vhdl" \
]
add_files -norecurse $rtl_files
set_property file_type {VHDL 2008} [get_files [list lzss_accel.vhdl aes_accel.vhdl]]
update_compile_order -fileset sources_1

# ------------------------------------------------------------------------------
# 2. Instancia e configura o Processing System 7 (Cortex-A9 e clocks FCLK)
# ------------------------------------------------------------------------------
puts "--- Instantiating and Configuring Processing System 7 ---"
set ps7 [create_bd_cell -type ip -vlnv xilinx.com:ip:processing_system7:5.5 processing_system7_0]
apply_bd_automation -rule xilinx.com:bd_rule:processing_system7 \
    -config {make_external "FIXED_IO, DDR" apply_board_preset "1" Master "Disable" Slave "Disable"} $ps7

set_property -dict [list \
    CONFIG.PCW_UIPARAM_DDR_DQS_TO_CLK_DELAY_2 {0.0} \
    CONFIG.PCW_UIPARAM_DDR_DQS_TO_CLK_DELAY_3 {0.0} \
    CONFIG.PCW_EN_CLK1_PORT {1} \
    CONFIG.PCW_FPGA1_PERIPHERAL_FREQMHZ {100} \
    CONFIG.PCW_USE_M_AXI_GP0 {1} \
    CONFIG.PCW_EN_EMIO_GPIO {1} \
    CONFIG.PCW_GPIO_EMIO_GPIO_IO {1} \
] $ps7

# ------------------------------------------------------------------------------
# 3. Instancia o controlador AXI Quad SPI (Escravo Modo 0, FIFO 256 @ 0x41E00000)
# ------------------------------------------------------------------------------
puts "--- Instantiating AXI Quad SPI Core in Slave Mode 0 ---"
set spi [create_bd_cell -type ip -vlnv xilinx.com:ip:axi_quad_spi:3.2 axi_quad_spi_0]
set_property -dict [list \
    CONFIG.USE_BOARD_FLOW {false} \
    CONFIG.QSPI_BOARD_INTERFACE {Custom} \
    CONFIG.Master_mode {0} \
    CONFIG.C_FIFO_DEPTH {256} \
] $spi

apply_bd_automation -rule xilinx.com:bd_rule:axi4 \
    -config {Master "/processing_system7_0/M_AXI_GP0" Clk "Auto"} [get_bd_intf_pins axi_quad_spi_0/AXI_LITE]

connect_bd_net [get_bd_pins processing_system7_0/FCLK_CLK1] [get_bd_pins axi_quad_spi_0/ext_spi_clk]

# Roteia os pinos externos do barramento SPI no Header J7
create_bd_port -dir I spi_sck_i
create_bd_port -dir I spi_mosi_i
create_bd_port -dir O spi_miso_o
create_bd_port -dir I spi_ss_i

connect_bd_net [get_bd_ports spi_sck_i]  [get_bd_pins axi_quad_spi_0/sck_i]
connect_bd_net [get_bd_ports spi_mosi_i] [get_bd_pins axi_quad_spi_0/io0_i]
connect_bd_net [get_bd_pins axi_quad_spi_0/io1_o] [get_bd_ports spi_miso_o]
connect_bd_net [get_bd_ports spi_ss_i]   [get_bd_pins axi_quad_spi_0/ss_i] [get_bd_pins axi_quad_spi_0/spisel]

# Fatia de 1 bit do EMIO GPIO para disparo do ESP32 no pino PMOD JA1
set trigger_slice [create_bd_cell -type ip -vlnv xilinx.com:ip:xlslice:1.0 trigger_slice]
set_property -dict [list \
    CONFIG.DIN_WIDTH {64} \
    CONFIG.DIN_FROM {0} \
    CONFIG.DIN_TO {0} \
    CONFIG.DOUT_WIDTH {1} \
] $trigger_slice

create_bd_port -dir O esp32_trigger_o
connect_bd_net [get_bd_pins processing_system7_0/GPIO_O] [get_bd_pins trigger_slice/Din]
connect_bd_net [get_bd_pins trigger_slice/Dout] [get_bd_ports esp32_trigger_o]

# ------------------------------------------------------------------------------
# 4. Instancia referencias de modulos RTL dos aceleradores
# ------------------------------------------------------------------------------
puts "--- Instantiating Accelerator RTL Cores (lzss_accel_0, aes_accel_0) ---"
set lzss_cell [create_bd_cell -type module -reference lzss_accel lzss_accel_0]
set aes_cell  [create_bd_cell -type module -reference aes_accel aes_accel_0]

apply_bd_automation -rule xilinx.com:bd_rule:axi4 \
    -config {Master "/processing_system7_0/M_AXI_GP0" Clk "/processing_system7_0/FCLK_CLK1 (100 MHz)"} [get_bd_intf_pins lzss_accel_0/s_axi]

apply_bd_automation -rule xilinx.com:bd_rule:axi4 \
    -config {Master "/processing_system7_0/M_AXI_GP0" Clk "/processing_system7_0/FCLK_CLK1 (100 MHz)"} [get_bd_intf_pins aes_accel_0/s_axi]

# Realoca os CSRs dos aceleradores fora da faixa de 0x40000000 reservada as BRAMs
set_property offset 0x43C00000 [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *lzss_accel_0*}]
set_property range  64K        [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *lzss_accel_0*}]

set_property offset 0x43C10000 [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *aes_accel_0*}]
set_property range  64K        [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *aes_accel_0*}]

# ------------------------------------------------------------------------------
# 5. Instancia 4 subsistemas de Block RAM True Dual-Port (ADR-012, ADR-017)
# ------------------------------------------------------------------------------
puts "--- Creating 4x True Dual-Port Block RAM Subsystems ---"

proc create_bram_subsystem {name accel_cell port_prefix} {
    # 1. Controlador AXI BRAM (32 bits, porta simples ligada a Porta A da BRAM)
    set ctrl [create_bd_cell -type ip -vlnv xilinx.com:ip:axi_bram_ctrl:4.1 "axi_bram_ctrl_${name}"]
    set_property -dict [list CONFIG.SINGLE_PORT_BRAM {1} CONFIG.DATA_WIDTH {32}] $ctrl
    apply_bd_automation -rule xilinx.com:bd_rule:axi4 \
        -config {Master "/processing_system7_0/M_AXI_GP0" Clk "/processing_system7_0/FCLK_CLK1 (100 MHz)"} [get_bd_intf_pins $ctrl/S_AXI]

    # 2. Block Memory Generator (memoria RAM True Dual-Port)
    set bmg [create_bd_cell -type ip -vlnv xilinx.com:ip:blk_mem_gen:8.4 "bmg_${name}"]
    set_property -dict [list \
        CONFIG.Memory_Type {True_Dual_Port_RAM} \
        CONFIG.Enable_B {Use_ENB_Pin} \
        CONFIG.use_bram_block {BRAM_Controller} \
    ] $bmg

    # Conecta a interface de Porta A entre o controlador AXI e o BMG
    connect_bd_intf_net [get_bd_intf_pins $ctrl/BRAM_PORTA] [get_bd_intf_pins $bmg/BRAM_PORTA]

    # Conecta os sinais discretos de Porta B diretamente ao nucleo RTL acelerador
    connect_bd_net [get_bd_pins ${accel_cell}/${port_prefix}_addr] [get_bd_pins $bmg/addrb]
    connect_bd_net [get_bd_pins ${accel_cell}/${port_prefix}_en]   [get_bd_pins $bmg/enb]
    connect_bd_net [get_bd_pins ${accel_cell}/${port_prefix}_we]   [get_bd_pins $bmg/web]
    connect_bd_net [get_bd_pins ${accel_cell}/${port_prefix}_din]  [get_bd_pins $bmg/dinb]
    connect_bd_net [get_bd_pins $bmg/doutb] [get_bd_pins ${accel_cell}/${port_prefix}_dout]
    connect_bd_net [get_bd_pins processing_system7_0/FCLK_CLK1]    [get_bd_pins $bmg/clkb]
    connect_bd_net [get_bd_pins rst_ps7_0_100M/peripheral_reset]  [get_bd_pins $bmg/rstb]
}

create_bram_subsystem "lzss_in"  "lzss_accel_0" "bram_in"
create_bram_subsystem "lzss_out" "lzss_accel_0" "bram_out"
create_bram_subsystem "aes_in"   "aes_accel_0"  "bram_in"
create_bram_subsystem "aes_out"  "aes_accel_0"  "bram_out"

# ------------------------------------------------------------------------------
# 6. Aplica os offsets e faixas de enderecamento AXI das BRAMs (8 KB cada)
# ------------------------------------------------------------------------------
puts "--- Assigning Standard AXI Memory Address Map ---"

set_property offset 0x40000000 [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_lzss_in*}]
set_property range  8K         [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_lzss_in*}]

set_property offset 0x40002000 [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_lzss_out*}]
set_property range  8K         [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_lzss_out*}]

set_property offset 0x40010000 [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_aes_in*}]
set_property range  8K         [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_aes_in*}]

set_property offset 0x40012000 [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_aes_out*}]
set_property range  8K         [get_bd_addr_segs -of_objects [get_bd_addr_spaces /processing_system7_0/Data] -filter {NAME =~ *axi_bram_ctrl_aes_out*}]

# ------------------------------------------------------------------------------
# 7. Valida e salva o Block Design
# ------------------------------------------------------------------------------
puts "--- Validating Block Design ---"
validate_bd_design
save_bd_design
puts "=== (configure_block_design.tcl) Completed Successfully ==="
