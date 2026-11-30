/**
 * @file trigger_gpio.h
 * @brief Driver de disparo por borda de descida no GPIO 32 (Cora Z7 PMOD JA1).
 *
 * Configura o GPIO 32 com pull-up interno e interrupcao GPIO_INTR_NEGEDGE para
 * detectar o pulso ativo em nivel baixo vindo do pino PMOD JA1 (Y18) da Cora Z7,
 * notificando a tarefa SPI TX via xTaskNotifyFromISR() com janela de lockout
 * configuravel contra repique eletrico.
 */

#ifndef TRIGGER_GPIO_H
#define TRIGGER_GPIO_H

#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Pino dedicado de entrada de disparo por hardware (pulso ativo baixo em Cora Z7 PMOD JA1). */
#define TRIGGER_GPIO_PIN 32

/**
 * @brief Inicializa a interrupcao de borda de descida no GPIO 32 e vincula a tarefa alvo.
 *
 * Opera sem alocacao dinamica de memoria. Pode ser chamada apos o inicio do
 * escalonador FreeRTOS a partir da tarefa SPI TX (com xTaskGetCurrentTaskHandle()).
 *
 * @param target_task Handle da tarefa FreeRTOS notificada a cada borda aceita
 * @param lockout_ms  Intervalo minimo (ms) entre bordas de disparo aceitas
 * @return esp_err_t  ESP_OK em sucesso, ou codigo de erro ESP-IDF
 */
esp_err_t trigger_gpio_init(TaskHandle_t target_task, uint32_t lockout_ms);

/**
 * @brief Retorna o total de disparos de borda de descida aceitos no GPIO 32.
 *
 * @return uint32_t Contagem de disparos aceitos desde a inicializacao
 */
uint32_t trigger_gpio_get_count(void);

/**
 * @brief Le o nivel logico atual do GPIO 32 (1 = repouso alto, 0 = pulso ativo baixo).
 *
 * @return int Nivel logico atual do GPIO 32 (0 ou 1)
 */
int trigger_gpio_get_level(void);

/**
 * @brief Remove o handler de interrupcao do GPIO 32 e desabilita interrupcoes no pino.
 */
void trigger_gpio_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* TRIGGER_GPIO_H */
