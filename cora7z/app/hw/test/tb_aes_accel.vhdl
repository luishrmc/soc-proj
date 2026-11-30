--------------------------------------------------------------------------------
-- Projeto: Aceleracao PS/PL de Alto Desempenho no Zynq-7010
-- Arquivo: tb_aes_accel.vhdl
-- Entidade: tb_aes_accel
-- Autor:   Antigravity AI / Luis H. R. M. C.
-- Padrao:  VHDL-2008 (IEEE 1076-2008)
--
-- Descricao:
--   Testbench autoverificavel em VUnit para aes_accel.vhdl (interface BRAM
--   Dual-Port). Valida:
--     1. Leitura e escrita nos registradores CSR via AXI4-Lite.
--     2. Vetor dourado oficial NIST SP 800-38A (F.5.1) e vetores ADR-020.
--     3. Contador de ciclos de hardware e sinalizacao DONE.
--     4. Incremento automatico do contador CTR em quadros multi-bloco e
--        mascaramento de bytes em cauda desalinhada (1154 B).
--     5. Reset sincrono por software via registrador CONTROL.
--------------------------------------------------------------------------------

library vunit_lib;
context vunit_lib.vunit_context;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library work;
use work.tb_adr020_vectors_pkg.all;

entity tb_aes_accel is
  generic (runner_cfg : string);
end entity tb_aes_accel;

architecture tb of tb_aes_accel is

  constant c_clk_period : time := 10 ns; -- Clock de 100 MHz

  -- Clock e reset globais
  signal aclk    : std_logic := '0';
  signal aresetn : std_logic := '0';
  signal irq_s   : std_logic;
  signal busy_s  : std_logic;

  -- Sinais do barramento AXI4-Lite
  signal s_axi_awaddr  : std_logic_vector(11 downto 0) := (others => '0');
  signal s_axi_awvalid : std_logic := '0';
  signal s_axi_awready : std_logic;
  signal s_axi_wdata   : std_logic_vector(31 downto 0) := (others => '0');
  signal s_axi_wstrb   : std_logic_vector(3 downto 0)  := (others => '1');
  signal s_axi_wvalid  : std_logic := '0';
  signal s_axi_wready  : std_logic;
  signal s_axi_bresp   : std_logic_vector(1 downto 0);
  signal s_axi_bvalid  : std_logic;
  signal s_axi_bready  : std_logic := '0';
  signal s_axi_araddr  : std_logic_vector(11 downto 0) := (others => '0');
  signal s_axi_arvalid : std_logic := '0';
  signal s_axi_arready : std_logic;
  signal s_axi_rdata   : std_logic_vector(31 downto 0);
  signal s_axi_rresp   : std_logic_vector(1 downto 0);
  signal s_axi_rvalid  : std_logic;
  signal s_axi_rready  : std_logic := '0';

  -- BRAM Ingress Model
  signal bram_in_en    : std_logic;
  signal bram_in_we    : std_logic_vector(3 downto 0);
  signal bram_in_addr  : std_logic_vector(31 downto 0);
  signal bram_in_din   : std_logic_vector(31 downto 0);
  signal bram_in_dout  : std_logic_vector(31 downto 0) := (others => '0');

  -- BRAM Egress Model
  signal bram_out_en   : std_logic;
  signal bram_out_we   : std_logic_vector(3 downto 0);
  signal bram_out_addr : std_logic_vector(31 downto 0);
  signal bram_out_din  : std_logic_vector(31 downto 0);
  signal bram_out_dout : std_logic_vector(31 downto 0) := (others => '0');

  -- Modelos comportamentais das BRAMs (2 KB = 512 palavras de 32 bits)
  -- No reset, ram_out_mem recebe 0xA5A5A5A5 para detectar escritas parciais indevidas
  type ram_t is array (0 to 511) of std_logic_vector(31 downto 0);
  signal ram_in_mem  : ram_t := (others => (others => '0'));
  signal ram_out_mem : ram_t := (others => (others => '0'));

begin

  -- Gerador de clock de 100 MHz
  p_clk : process
  begin
    while true loop
      aclk <= '0';
      wait for c_clk_period / 2;
      aclk <= '1';
      wait for c_clk_period / 2;
    end loop;
  end process p_clk;

  -- Modelos comportamentais de BRAM True Dual-Port com latencia sincrona de 1 ciclo
  p_bram_models : process(aclk)
    variable v_idx_in  : integer;
    variable v_idx_out : integer;
  begin
    if rising_edge(aclk) then
      if aresetn = '0' then
        ram_out_mem <= (others => x"A5A5A5A5");
      else
        -- BRAM IN Port B
        if bram_in_en = '1' then
          v_idx_in := to_integer(unsigned(bram_in_addr(10 downto 2)));
          if v_idx_in < 512 then
            bram_in_dout <= ram_in_mem(v_idx_in);
          end if;
        end if;

        -- BRAM OUT Port B
        if bram_out_en = '1' then
          v_idx_out := to_integer(unsigned(bram_out_addr(10 downto 2)));
          if v_idx_out < 512 then
            bram_out_dout <= ram_out_mem(v_idx_out);
            if bram_out_we(0) = '1' then
              ram_out_mem(v_idx_out)(7 downto 0) <= bram_out_din(7 downto 0);
            end if;
            if bram_out_we(1) = '1' then
              ram_out_mem(v_idx_out)(15 downto 8) <= bram_out_din(15 downto 8);
            end if;
            if bram_out_we(2) = '1' then
              ram_out_mem(v_idx_out)(23 downto 16) <= bram_out_din(23 downto 16);
            end if;
            if bram_out_we(3) = '1' then
              ram_out_mem(v_idx_out)(31 downto 24) <= bram_out_din(31 downto 24);
            end if;
          end if;
        end if;
      end if;
    end if;
  end process p_bram_models;

  -- Unit Under Test (UUT)
  uut : entity work.aes_accel
    generic map (
      c_s_axi_addr_width => 12,
      c_s_axi_data_width => 32
    )
    port map (
      aclk          => aclk,
      aresetn       => aresetn,
      irq_o         => irq_s,
      busy_o        => busy_s,
      s_axi_awaddr  => s_axi_awaddr,
      s_axi_awvalid => s_axi_awvalid,
      s_axi_awready => s_axi_awready,
      s_axi_wdata   => s_axi_wdata,
      s_axi_wstrb   => s_axi_wstrb,
      s_axi_wvalid  => s_axi_wvalid,
      s_axi_wready  => s_axi_wready,
      s_axi_bresp   => s_axi_bresp,
      s_axi_bvalid  => s_axi_bvalid,
      s_axi_bready  => s_axi_bready,
      s_axi_araddr  => s_axi_araddr,
      s_axi_arvalid => s_axi_arvalid,
      s_axi_arready => s_axi_arready,
      s_axi_rdata   => s_axi_rdata,
      s_axi_rresp   => s_axi_rresp,
      s_axi_rvalid  => s_axi_rvalid,
      s_axi_rready  => s_axi_rready,
      bram_in_en    => bram_in_en,
      bram_in_we    => bram_in_we,
      bram_in_addr  => bram_in_addr,
      bram_in_din   => bram_in_din,
      bram_in_dout  => bram_in_dout,
      bram_out_en   => bram_out_en,
      bram_out_we   => bram_out_we,
      bram_out_addr => bram_out_addr,
      bram_out_din  => bram_out_din,
      bram_out_dout => bram_out_dout
    );

  -- Main Test Sequence
  p_test : process

    procedure axi_write(addr : in integer; data : in std_logic_vector(31 downto 0)) is
    begin
      wait until rising_edge(aclk);
      s_axi_awaddr  <= std_logic_vector(to_unsigned(addr, 12));
      s_axi_awvalid <= '1';
      s_axi_wdata   <= data;
      s_axi_wstrb   <= "1111";
      s_axi_wvalid  <= '1';
      s_axi_bready  <= '1';
      loop
        wait until rising_edge(aclk);
        if s_axi_awready = '1' then
          s_axi_awvalid <= '0';
        end if;
        if s_axi_wready = '1' then
          s_axi_wvalid <= '0';
        end if;
        if s_axi_bvalid = '1' then
          s_axi_bready <= '0';
          exit;
        end if;
      end loop;
    end procedure axi_write;

    procedure axi_read(addr : in integer; data : out std_logic_vector(31 downto 0)) is
    begin
      wait until rising_edge(aclk);
      s_axi_araddr  <= std_logic_vector(to_unsigned(addr, 12));
      s_axi_arvalid <= '1';
      s_axi_rready  <= '1';
      loop
        wait until rising_edge(aclk);
        if s_axi_arready = '1' then
          s_axi_arvalid <= '0';
        end if;
        if s_axi_rvalid = '1' then
          data := s_axi_rdata;
          s_axi_rready <= '0';
          exit;
        end if;
      end loop;
    end procedure axi_read;

    variable v_data   : std_logic_vector(31 downto 0);
    variable v_status : std_logic_vector(31 downto 0);

    procedure run_aes_vector_check(
      constant label_str : in string;
      constant pt_vec    : in byte_vec_t;
      constant ct_vec    : in byte_vec_t
    ) is
      variable v_word      : std_logic_vector(31 downto 0);
      variable v_num_words : integer;
      variable v_byte_idx  : integer;
      variable v_got_byte  : std_logic_vector(7 downto 0);
      variable v_widx      : integer;
      variable v_lane      : integer;
    begin
      info("Running ADR-020 AES-128-CTR vector check [" & label_str & ", len=" &
           integer'image(pt_vec'length) & " B]...");

      for w in 0 to 511 loop
        ram_in_mem(w) <= (others => '0');
      end loop;

      v_num_words := (pt_vec'length + 3) / 4;
      for w in 0 to v_num_words - 1 loop
        v_word := (others => '0');
        for lane in 0 to 3 loop
          v_byte_idx := w * 4 + lane;
          if v_byte_idx < pt_vec'length then
            v_word(lane * 8 + 7 downto lane * 8) := pt_vec(v_byte_idx);
          end if;
        end loop;
        ram_in_mem(w) <= v_word;
      end loop;
      wait until rising_edge(aclk);

      -- NIST key: 2b7e1516 28aed2a6 abf71588 09cf4f3c
      axi_write(16#14#, x"2B7E1516");
      axi_write(16#18#, x"28AED2A6");
      axi_write(16#1C#, x"ABF71588");
      axi_write(16#20#, x"09CF4F3C");

      -- pipeline_mgr seq_id=1 IV: f0f1f2f3 f4f5f6f7 f8f90001 | ctr=00000001
      axi_write(16#24#, x"F0F1F2F3");
      axi_write(16#28#, x"F4F5F6F7");
      axi_write(16#2C#, x"F8F90001");
      axi_write(16#30#, x"00000001");

      axi_write(16#08#, std_logic_vector(to_unsigned(pt_vec'length, 32)));
      axi_write(16#00#, x"00000001");

      loop
        axi_read(16#04#, v_status);
        exit when v_status(1) = '1';
        wait for 10 ns;
      end loop;

      axi_read(16#10#, v_data);
      check(unsigned(v_data) > 0, label_str & ": hardware cycle counter must be > 0");
      info(label_str & ": completed in " & integer'image(to_integer(unsigned(v_data))) & " cycles.");

      for i in 0 to pt_vec'length - 1 loop
        v_widx := i / 4;
        v_lane := i mod 4;
        v_got_byte := ram_out_mem(v_widx)(v_lane * 8 + 7 downto v_lane * 8);
        check_equal(v_got_byte, ct_vec(i),
                    label_str & ": ciphertext byte mismatch at index " & integer'image(i));
      end loop;

      -- Check partial trailing word byte-masking (e.g. 1154 B leaves upper 2 bytes untouched)
      if (pt_vec'length mod 4) = 2 then
        check_equal(ram_out_mem(pt_vec'length / 4)(31 downto 16),
                    std_logic_vector'(x"A5A5"),
                    label_str & ": trailing BRAM byte-enable clobbered upper halfword");
      end if;
    end procedure run_aes_vector_check;

  begin
    test_runner_setup(runner, runner_cfg);

    while test_suite loop

      -- Reset Sequence
      aresetn <= '0';
      wait for 50 ns;
      aresetn <= '1';
      wait for 20 ns;

      if run("test_csr_access") then
        info("Testing AXI4-Lite CSR register write and readback...");
        axi_write(16#14#, x"AABBCCDD");
        axi_read(16#14#, v_data);
        check_equal(v_data, std_logic_vector'(x"AABBCCDD"), "KEY_0 readback mismatch");

        axi_write(16#24#, x"11223344");
        axi_read(16#24#, v_data);
        check_equal(v_data, std_logic_vector'(x"11223344"), "IV_0 readback mismatch");

        axi_write(16#08#, x"00000040"); -- 64 bytes
        axi_read(16#08#, v_data);
        check_equal(v_data, std_logic_vector'(x"00000040"), "SRC_LEN readback mismatch");

      elsif run("test_nist_sp800_38a_vector") then
        info("Testing NIST SP 800-38A F.5.1 CTR-AES128 Block 1 over BRAM...");
        -- Key: 2b7e1516 28aed2a6 abf71588 09cf4f3c
        axi_write(16#14#, x"2B7E1516");
        axi_write(16#18#, x"28AED2A6");
        axi_write(16#1C#, x"ABF71588");
        axi_write(16#20#, x"09CF4F3C");

        -- IV: f0f1f2f3 f4f5f6f7 f8f9fafb
        axi_write(16#24#, x"F0F1F2F3");
        axi_write(16#28#, x"F4F5F6F7");
        axi_write(16#2C#, x"F8F9FAFB");
        -- Counter: fcfdfeff
        axi_write(16#30#, x"FCFDFEFF");

        -- Pre-load Plaintext into BRAM In: 6bc1bee2 2e409f96 e93d7e11 7393172a
        -- In Cortex-A9 Little-Endian byte ordering:
        ram_in_mem(0) <= x"E2BEC16B";
        ram_in_mem(1) <= x"969F402E";
        ram_in_mem(2) <= x"117E3DE9";
        ram_in_mem(3) <= x"2A179373";

        -- Length: 16 bytes
        axi_write(16#08#, x"00000010");

        -- Assert START
        axi_write(16#00#, x"00000001");

        -- Poll STATUS until DONE (bit 1 = 1)
        loop
          axi_read(16#04#, v_status);
          exit when v_status(1) = '1';
          wait for 10 ns;
        end loop;

        -- Verify Cycle Count > 0
        axi_read(16#10#, v_data);
        check(unsigned(v_data) > 0, "Hardware cycle counter should be > 0");
        info("Encryption completed in " & integer'image(to_integer(unsigned(v_data))) & " cycles.");

        -- Check Golden Ciphertext: 874d6191 b620e326 1bef6864 990db6ce
        -- Little-Endian word representation:
        check_equal(ram_out_mem(0), std_logic_vector'(x"91614D87"), "Ciphertext word 0 mismatch");
        check_equal(ram_out_mem(1), std_logic_vector'(x"26E320B6"), "Ciphertext word 1 mismatch");
        check_equal(ram_out_mem(2), std_logic_vector'(x"6468EF1B"), "Ciphertext word 2 mismatch");
        check_equal(ram_out_mem(3), std_logic_vector'(x"CEB60D99"), "Ciphertext word 3 mismatch");

      elsif run("test_adr020_1024b_blocks") then
        run_aes_vector_check("AES-1024B-Dynamic", c_aes_1024b_pt, c_aes_1024b_ct);

      elsif run("test_adr020_1154b_unaligned_tail") then
        run_aes_vector_check("AES-1154B-ChaoticTail", c_aes_unaligned_pt, c_aes_unaligned_ct);

      elsif run("test_soft_reset") then
        info("Testing synchronous soft reset...");
        axi_write(16#00#, x"00000002"); -- RESET_CORE bit 1
        wait for 30 ns;
        axi_read(16#04#, v_status);
        check_equal(v_status(0), '0', "BUSY should be 0 after reset");
        check_equal(v_status(1), '0', "DONE should be 0 after reset");

      end if;

    end loop;

    test_runner_cleanup(runner);
  end process p_test;

end architecture tb;
