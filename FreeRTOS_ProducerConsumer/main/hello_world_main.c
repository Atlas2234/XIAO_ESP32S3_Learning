#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

// This example demonstrates a simple producer-consumer pattern using FreeRTOS queues.

// Queue handle for sensor readings
static QueueHandle_t sensor_queue;

// Structure to hold sensor data
typedef struct {
    uint32_t timestamp_ms;
    float    temperature;
} sensor_reading_t;

// Producer: simulates reading a sensor every 1 second
void task_sensor(void *pvParameters) {
    float fake_temp = 20.0f;

    while (1) {
        // Create a fake sensor reading
        sensor_reading_t reading = {
            // Use the tick count as a timestamp (converted to ms)
            .timestamp_ms = xTaskGetTickCount() * portTICK_PERIOD_MS,
            // Simulate a temperature reading that changes over time
            .temperature  = fake_temp
        };
        // Increment the fake temperature for the next reading
        fake_temp += 0.5f;

        // Send into the queue — wait up to 100ms if full
        // pdPass indicates the item was successfully sent
        if (xQueueSend(sensor_queue, &reading, pdMS_TO_TICKS(100)) != pdPASS) {
            printf("[SENSOR] Queue full! Dropped reading.\n");
        }

        // Wait for 1 second before the next reading. 
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// Consumer: processes readings as they arrive
void task_logger(void *pvParameters) {
    sensor_reading_t reading;

    while (1) {
        // Block indefinitely until an item arrives
        if (xQueueReceive(sensor_queue, &reading, portMAX_DELAY) == pdPASS) {
            printf("[LOGGER] t=%lums  temp=%.1f°C\n",
                   reading.timestamp_ms, reading.temperature);
        }
    }
    // No need for a delay here since we're blocking on the queue receive
}

void app_main(void) {
    // Create a queue that can hold 5 sensor readings
    sensor_queue = xQueueCreate(5, sizeof(sensor_reading_t));

    // Create the producer and consumer tasks
    xTaskCreate(task_sensor, "sensor", 2048, NULL, 5, NULL);
    xTaskCreate(task_logger, "logger", 3072, NULL, 4, NULL);
}