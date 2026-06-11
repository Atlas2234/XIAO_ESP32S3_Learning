/*
#include <stdio.h> // Standard input/output library
#include "freertos/FreeRTOS.h" // FreeRTOS header for task management
#include "freertos/task.h" // FreeRTOS header for task creation and management
#include "driver/gpio.h" // GPIO driver header

#define LED_PIN GPIO_NUM_21 // GPIO pin number for the LED
#define LED_ON 0 // Active - low: 0 turns LED on
#define LED_OFF 1 // Active - low: 1 turns LED off

// ========= Basic Tasks Example ==========

// Task 1: Blink the onboard LED every 500ms
void task_blink(void *pvParameters){
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT); // Set LED pin as output

    // Blink the LED indefinitely
    while (1) {
        gpio_set_level(LED_PIN, LED_ON);
        vTaskDelay(pdMS_TO_TICKS(500)); // Delay for 500 milliseconds (convert ms to ticks)
        gpio_set_level(LED_PIN, LED_OFF);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// Task 2: Print a heartbeat every 1.2 seconds - runs indepedently
void task_heartbeat(void *pvParameters) {
    uint32_t count = 0;

    // Print heartbeat text indefinitely
    while (1) {
        printf("[HEARTBEAT] tick #%lu\n", count++);
        vTaskDelay(pdMS_TO_TICKS(1200));
    }
}

void app_main() {
    // xTaskCreate(function, name, stack_size, parameters, priority, handle)
    xTaskCreate(task_blink, "blink", 2048, NULL, 5, NULL); // Create the blink task
    xTaskCreate(task_heartbeat, "heartbeat", 2048, NULL, 5, NULL); // Create the heartbeat task
    // app_main returns - scheduler takes over
}
*/

// ========= Task Parameters Example ==========

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Define a structure to hold task parameters
typedef struct {
    const char *name;
    uint32_t    delay_ms;
} task_config_t;

void task_printer(void *pvParameters) {
    task_config_t *cfg = (task_config_t *)pvParameters;  // cast the void pointer

    while (1) {
        printf("[%s] Hello from task!\n", cfg->name);
        vTaskDelay(pdMS_TO_TICKS(cfg->delay_ms));
    }
}

void app_main(void) {
    // Create the task configurations - these must be static to persist after app_main returns
    static task_config_t cfg1 = { .name = "FAST", .delay_ms = 500  };
    static task_config_t cfg2 = { .name = "SLOW", .delay_ms = 2000 };

    // Create the two tasks with the different configurations
    xTaskCreate(task_printer, "fast_task", 2048, &cfg1, 5, NULL);
    xTaskCreate(task_printer, "slow_task", 2048, &cfg2, 5, NULL);

    // Note that the tasks are only created and ready, but they are not running yet. The scheduler will start running them after app_main returns.

    // app_main returns - scheduler takes over
}