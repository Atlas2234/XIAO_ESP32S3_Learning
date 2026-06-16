#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

// This example demonstrates a simple producer-consumer scenario using FreeRTOS semaphores. In a real application, the producer could be a sensor reading data and the consumer could be processing that data. The producer signals the consumer when new data is ready using a binary semaphore.
// The main idea is that the producer and consumer tasks run concurrently, and the producer uses a semaphore to notify the consumer when it has produced new data. The consumer waits for the semaphore to be given by the producer before it processes the data. This is a common pattern in real-time operating systems to synchronize tasks and manage shared resources.

// Create a binary semaphore to signal when data is ready
// SemaphoreHandle_t is a type/struct defined in semphr.h, which is a handle to a semaphore object.
static SemaphoreHandle_t data_ready_sem;


// Producer task simulates data production and signals the consumer when data is ready.
void task_data_producer(void *pvParameters) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(2000));  // simulate work
        printf("[PRODUCER] Data ready!\n");
        xSemaphoreGive(data_ready_sem);   // signal the consumer
    }
}

// Consumer task waits for the producer to signal that data is ready, then processes it.
void task_data_consumer(void *pvParameters) {
    while (1) {
        if (xSemaphoreTake(data_ready_sem, portMAX_DELAY) == pdTRUE) {
            printf("[CONSUMER] Processing data...\n");
            vTaskDelay(pdMS_TO_TICKS(500)); // simulate processing time
            printf("[CONSUMER] Done.\n"); // signal that processing is done
        }
    }
}

void app_main(void) {
    // Create the binary semaphore before starting the tasks
    data_ready_sem = xSemaphoreCreateBinary();

    // Create the producer and consumer tasks
    xTaskCreate(task_data_producer, "producer", 2048, NULL, 5, NULL);
    xTaskCreate(task_data_consumer, "consumer", 2048, NULL, 5, NULL);
}