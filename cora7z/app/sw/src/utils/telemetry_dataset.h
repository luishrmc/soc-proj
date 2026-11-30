/**
 * @file telemetry_dataset.h
 * @brief Conjunto de dados embarcado (Embedded Dataset) residente em memoria flash.
 *
 * Gerado automaticamente por esp32/scripts/generate_telemetry.py. Nao editar manualmente.
 */

#ifndef TELEMETRY_DATASET_H
#define TELEMETRY_DATASET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TELEMETRY_DATASET_SEED        42U
#define TELEMETRY_FRAMES_PER_PROFILE  10U
#define TELEMETRY_DATASET_FRAME_COUNT 30U
#define TELEMETRY_PAYLOAD_SIZE        1024U
#define TELEMETRY_RECORD_SIZE         16U
#define TELEMETRY_RECORDS_PER_FRAME   64U

typedef enum {
    TELEMETRY_PROFILE_QUIESCENT = 0,
    TELEMETRY_PROFILE_DYNAMIC   = 1,
    TELEMETRY_PROFILE_CHAOTIC   = 2
} telemetry_entropy_profile_t;

typedef struct {
    telemetry_entropy_profile_t profile;
    const uint8_t payload[TELEMETRY_PAYLOAD_SIZE];
} telemetry_dataset_entry_t;

/** @brief Retorna o nome legivel do perfil de entropia ("Quiescent", "Dynamic", "Chaotic"). */
const char *telemetry_profile_name(telemetry_entropy_profile_t profile);

extern const telemetry_dataset_entry_t g_telemetry_dataset[TELEMETRY_DATASET_FRAME_COUNT];

#ifdef __cplusplus
}
#endif

#endif /* TELEMETRY_DATASET_H */
