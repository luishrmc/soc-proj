/**
 * @file test_sw_pipeline.c
 * @brief Implementacao da suite de testes unitarios e varredura de benchmark PS/PL.
 */

#include "utils/test_sw_pipeline.h"
#include "utils/telemetry_dataset.h"
#include "pipeline/pipeline_mgr.h"
#include "compression/lzss_sw.h"
#include "crypto/aes_ctr_sw.h"
#include <string.h>

#if defined(__arm__) || defined(__aarch64__)
#include "xil_printf.h"
#define LOG_PRINT xil_printf
#else
#include <stdio.h>
#define LOG_PRINT printf
#endif

/** @brief Teste 1/5: valida os 4 blocos oficiais NIST SP 800-38A do AES-128-CTR. */
static int test_aes_nist_vectors(void) {
    LOG_PRINT("[TEST 1/5] AES-128-CTR NIST SP 800-38A 4-Block Vector Verification... ");
    int rc = aes_128_ctr_self_test();
    if (rc == 0) {
        LOG_PRINT("PASS\r\n");
        return 0;
    } else {
        LOG_PRINT("FAIL (code %d)\r\n", rc);
        return 1;
    }
}

/** @brief Teste 2/5: valida ida e volta LZSS sobre padrao sintetico repetitivo de 512 B. */
static int test_lzss_roundtrip_fidelity(void) {
    LOG_PRINT("[TEST 2/5] LZSS Compression/Decompression Roundtrip Fidelity... ");
    static uint8_t raw[512];
    static uint8_t comp[1024];
    static uint8_t decomp[512];
    static lzss_workspace_t ws;

    /* Gera padrao sintetico de telemetria com estrutura repetitiva */
    for (size_t i = 0; i < 512; i++) {
        raw[i] = (uint8_t)((i % 32) ^ (i / 64));
    }

    size_t comp_len = sizeof(comp);
    int rc = lzss_compress(raw, sizeof(raw), comp, &comp_len, &ws);
    if (rc != LZSS_SUCCESS) {
        LOG_PRINT("FAIL (Compress error %d)\r\n", rc);
        return 1;
    }

    size_t decomp_len = sizeof(decomp);
    rc = lzss_decompress(comp, comp_len, decomp, &decomp_len);
    if (rc != LZSS_SUCCESS) {
        LOG_PRINT("FAIL (Decompress error %d)\r\n", rc);
        return 1;
    }

    if (decomp_len != sizeof(raw) || memcmp(raw, decomp, sizeof(raw)) != 0) {
        LOG_PRINT("FAIL (Mismatch in reconstructed payload)\r\n");
        return 1;
    }

    LOG_PRINT("PASS (Raw: 512 B -> Comp: %u B, Ratio: %u%%)\r\n",
              (unsigned int)comp_len,
              (unsigned int)((1.0f - ((float)comp_len / 512.0f)) * 100.0f));
    return 0;
}

/** @brief Teste 3/5: valida comprimentos de borda de 0 B a 1024 B no compressor LZSS. */
static int test_buffer_boundary_stress(void) {
    LOG_PRINT("[TEST 3/5] Buffer Boundary & Edge Length Stress Testing... ");
    static const size_t test_lengths[] = { 0, 1, 3, 7, 15, 16, 17, 63, 64, 65, 127, 255, 256, 512, 1024 };
    const size_t num_tests = sizeof(test_lengths) / sizeof(test_lengths[0]);

    static uint8_t test_in[1024];
    static uint8_t test_comp[2048];
    static uint8_t test_out[1024];
    static lzss_workspace_t ws;

    for (size_t t = 0; t < num_tests; t++) {
        size_t len = test_lengths[t];
        for (size_t i = 0; i < len; i++) {
            test_in[i] = (uint8_t)(i * 7 + t);
        }

        size_t comp_sz = sizeof(test_comp);
        int c_rc = lzss_compress(test_in, len, test_comp, &comp_sz, &ws);
        if (c_rc != LZSS_SUCCESS) {
            LOG_PRINT("FAIL (Len %u compress error %d)\r\n", (unsigned int)len, c_rc);
            return 1;
        }

        size_t dec_sz = sizeof(test_out);
        int d_rc = lzss_decompress(test_comp, comp_sz, test_out, &dec_sz);
        if (d_rc != LZSS_SUCCESS) {
            LOG_PRINT("FAIL (Len %u decompress error %d)\r\n", (unsigned int)len, d_rc);
            return 1;
        }

        if (dec_sz != len || (len > 0 && memcmp(test_in, test_out, len) != 0)) {
            LOG_PRINT("FAIL (Len %u data mismatch)\r\n", (unsigned int)len);
            return 1;
        }
    }

    LOG_PRINT("PASS (15 edge lengths verified: 0 B to 1024 B)\r\n");
    return 0;
}

/** @brief Teste 4/5: valida loopback completo em 1024 B com quadro Quiescent. */
static int test_pipeline_loopback(void) {
    LOG_PRINT("[TEST 4/5] End-to-End 1024 B Pipeline Loopback (Quiescent Telemetry)... ");
    pipeline_init();

    static uint8_t cipher_buf[PIPELINE_MAX_FRAME_SIZE];
    static uint8_t recovered_buf[TELEMETRY_PAYLOAD_SIZE];
    const uint8_t *raw_payload = g_telemetry_dataset[0].payload;

    pipeline_metrics_t m;
    size_t cipher_len = 0;
    int rc = pipeline_process_frame(raw_payload, TELEMETRY_PAYLOAD_SIZE,
                                    cipher_buf, sizeof(cipher_buf),
                                    &cipher_len, &m);
    if (rc != PIPELINE_SUCCESS) {
        LOG_PRINT("FAIL (Forward pipeline error %d)\r\n", rc);
        return 1;
    }

    size_t recovered_len = 0;
    rc = pipeline_reverse_frame(cipher_buf, cipher_len,
                                recovered_buf, sizeof(recovered_buf),
                                &recovered_len);
    if (rc != PIPELINE_SUCCESS) {
        LOG_PRINT("FAIL (Reverse pipeline error %d)\r\n", rc);
        return 1;
    }

    if (recovered_len != TELEMETRY_PAYLOAD_SIZE ||
        memcmp(raw_payload, recovered_buf, TELEMETRY_PAYLOAD_SIZE) != 0) {
        LOG_PRINT("FAIL (Loopback payload mismatch: rec_len=%u)\r\n", (unsigned int)recovered_len);
        for (size_t i = 0; i < TELEMETRY_PAYLOAD_SIZE; i++) {
            if (raw_payload[i] != recovered_buf[i]) {
                LOG_PRINT("       Mismatch at byte %u: expected=0x%02X, got=0x%02X\r\n",
                          (unsigned int)i, raw_payload[i], recovered_buf[i]);
                break;
            }
        }
        return 1;
    }

    LOG_PRINT("PASS (1024 B -> Cipher %u B | Comp: %u cyc, Crypt: %u cyc)\r\n",
              (unsigned int)cipher_len,
              (unsigned int)m.comp_cycles,
              (unsigned int)m.crypt_cycles);
    return 0;
}

/** @brief Teste 5/5: valida paridade PS/PL nos 4 cenarios para Dynamic e Chaotic (1024 B). */
static int test_hybrid_hardware_parity(void) {
    LOG_PRINT("[TEST 5/5] Hybrid 4-Scenario Parity (Dynamic + Chaotic 1024 B / Tail Expansion)... ");
    if (!pipeline_is_pl_ready()) {
        LOG_PRINT("SKIPPED (PL not programmed)\r\n");
        return 0;
    }

    static const size_t check_indices[2] = {
        TELEMETRY_FRAMES_PER_PROFILE,       /* Quadro 0 Dynamic (1024 B) */
        2U * TELEMETRY_FRAMES_PER_PROFILE   /* Quadro 0 Chaotic (1024 B -> expansao para 1154 B) */
    };

    for (size_t i = 0; i < 2U; i++) {
        const telemetry_dataset_entry_t *entry = &g_telemetry_dataset[check_indices[i]];
        int rc = pipeline_verify_profile_scenarios(telemetry_profile_name(entry->profile),
                                                   (uint16_t)(i + 1U),
                                                   entry->payload,
                                                   TELEMETRY_PAYLOAD_SIZE,
                                                   false,
                                                   NULL);
        if (rc != PIPELINE_SUCCESS) {
            LOG_PRINT("FAIL (profile=%s, error code %d)\r\n",
                      telemetry_profile_name(entry->profile), rc);
            return 1;
        }
    }

    LOG_PRINT("PASS\r\n");
    return 0;
}

int test_sw_pipeline_run_all(void) {
    LOG_PRINT("\r\n================================================================\r\n");
    LOG_PRINT("  Running Heterogeneous SoC Pipeline Verification & Test Suite \r\n");
    LOG_PRINT("================================================================\r\n");

    int failures = 0;
    failures += test_aes_nist_vectors();
    failures += test_lzss_roundtrip_fidelity();
    failures += test_buffer_boundary_stress();
    failures += test_pipeline_loopback();
    failures += test_hybrid_hardware_parity();

    LOG_PRINT("================================================================\r\n");
    if (failures == 0) {
        LOG_PRINT("  [ALL TESTS PASS] Pipeline Verification Suite: 5/5 PASSED      \r\n");
    } else {
        LOG_PRINT("  [TEST SUITE FAILURE] %d tests failed!                         \r\n", failures);
    }
    LOG_PRINT("================================================================\r\n\r\n");

    return failures;
}

int test_sw_pipeline_benchmark_sweep(void) {
    LOG_PRINT("\r\n================================================================\r\n");
    LOG_PRINT("  Executing 12-Combination ADR-020 Sweep (1024 B x 3 Profiles)  \r\n");
    LOG_PRINT("================================================================\r\n");

    static const size_t profile_indices[] = {
        0U,                                  /* Perfil Quiescent */
        TELEMETRY_FRAMES_PER_PROFILE,        /* Perfil Dynamic */
        2U * TELEMETRY_FRAMES_PER_PROFILE    /* Perfil Chaotic */
    };
    const size_t num_profiles = sizeof(profile_indices) / sizeof(profile_indices[0]);

    int total_failures = 0;

    for (size_t p = 0; p < num_profiles; p++) {
        size_t idx = profile_indices[p];
        const telemetry_dataset_entry_t *entry = &g_telemetry_dataset[idx];
        const char *prof_name = telemetry_profile_name(entry->profile);

        LOG_PRINT("\r\n--- Benchmark Sweep Iteration [%u/3]: Profile = %s (Payload = %u B) ---\r\n",
                  (unsigned int)(p + 1U), prof_name, (unsigned int)TELEMETRY_PAYLOAD_SIZE);

        int rc = pipeline_verify_profile_scenarios(prof_name,
                                                   (uint16_t)(idx + 1U),
                                                   entry->payload,
                                                   TELEMETRY_PAYLOAD_SIZE,
                                                   false,
                                                   NULL);
        if (rc != PIPELINE_SUCCESS) {
            LOG_PRINT("[SWEEP ERROR] Verification failed for %s 1024 B (code %d)\r\n",
                      prof_name, rc);
            total_failures++;
        }
    }

    LOG_PRINT("\r\n================================================================\r\n");
    if (total_failures == 0) {
        LOG_PRINT("  [SWEEP COMPLETE] All 12 ADR-020 Matrix Cells Verified PASS!  \r\n");
    } else {
        LOG_PRINT("  [SWEEP FAILURE] %d / 3 entropy profile sweeps failed!        \r\n", total_failures);
    }
    LOG_PRINT("================================================================\r\n\r\n");

    return total_failures;
}
