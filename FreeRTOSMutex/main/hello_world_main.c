#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

// This example demonstrates how to use a mutex to protect access to the UART
// when multiple tasks are printing to the console. The mutex ensures that
// the output from each task is not interleaved, making it easier to read.

// Comment out the f(xSemaphoreTake...) and xSemaphoreGive calls in the tasks to see how the output becomes interleaved.

// Create a mutex handle
static SemaphoreHandle_t uart_mutex;

// Task A: Writes three lines to the console every second
void task_writer_a(void *pvParameters) {
    while (1) {
        // Take mutex — wait up to 1000ms
        // If we get the mutex, we can safely print without interleaving
        if (xSemaphoreTake(uart_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
            // Critical section — only one task here at a time
            printf("[Task A] Line 1\n");
            vTaskDelay(pdMS_TO_TICKS(1)); // Short delay to increase chance of interleaving if mutex is not used. Printf is thread-safe, so this is added to simulate a longer critical section.
            printf("[Task A] Line 2\n");
            vTaskDelay(pdMS_TO_TICKS(1));
            printf("[Task A] Line 3\n");
            xSemaphoreGive(uart_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// Task B: Writes three lines to the console every 1.5 seconds
void task_writer_b(void *pvParameters) {
    while (1) {
        if (xSemaphoreTake(uart_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
            printf("[Task B] Line 1\n");
            vTaskDelay(pdMS_TO_TICKS(1)); // Short delay to increase chance of interleaving if mutex is not used. Printf is thread-safe, so this is added to simulate a longer critical section.
            printf("[Task B] Line 2\n");
            vTaskDelay(pdMS_TO_TICKS(1));
            printf("[Task B] Line 3\n");
            xSemaphoreGive(uart_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}

void app_main(void) {
    // Create the mutex before starting the tasks
    uart_mutex = xSemaphoreCreateMutex();

    // Create the tasks that will write to the console
    xTaskCreate(task_writer_a, "writer_a", 2048, NULL, 5, NULL);
    xTaskCreate(task_writer_b, "writer_b", 2048, NULL, 5, NULL);
}