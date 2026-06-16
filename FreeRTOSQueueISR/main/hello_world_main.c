#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_timer.h"

#define LED_PIN  GPIO_NUM_21
#define LED_ON   0
#define LED_OFF  1

// Queue for passing events from the ISR to the handler task
static QueueHandle_t event_queue;

// Event structure to hold data passed from the ISR to the handler task
typedef struct {
    uint32_t event_id;
    uint64_t timestamp_us;
} event_t;

// "ISR" — called from a hardware timer interrupt context
// Must be fast, must use ISR-safe FreeRTOS functions
// IRAM_ATTR forces this function to live in RAM instead of flash. ISRs must execute instantly - reading from flash is too slow and can cause issues during certain flash operations.
static void IRAM_ATTR event_isr(void *arg) {
    // In a real application, this would be triggered by a hardware interrupt. For this example, it's called by a timer callback to simulate an ISR.

    // Create an event with a unique ID and timestamp, then post it to the queue
    static uint32_t id = 0; // Static variable to keep track of event IDs across ISR calls
    event_t evt = {
        .event_id     = id++,
        .timestamp_us = esp_timer_get_time()
    };

    // Post the event to the queue.
    // xQueueSendFromISR is the ISR-safe version of xQueueSend. You cannot use regular FreRTOS api calls inside an ISR because they might block. An ISR must never block.
    // xQueueSendFromISR sets higher_priority_task_woken to pdTRUE if posting the event to the queue caused a task with higher priority than the currently running task to unblock. This is important for ensuring that the unblocked task runs immediately after the ISR if it has higher priority.
    // The reason that xQueueSendFromISR does not trigger a context switch itself is because ISRs can sometimes post to multiple queues before returning, and you don't want to trigger a context switch after each post if multiple posts are made. Instead, you check the higher_priority_task_woken flag after all posts are done and trigger a context switch if needed.
    BaseType_t higher_priority_task_woken = pdFALSE;
    xQueueSendFromISR(event_queue, &evt, &higher_priority_task_woken);

    /* 
        Normally the context switch only happens on the next tick. But if the task waiting on this queue has higher priority than whatever was running when the interrupt fired,
        we want it to run immediately when the ISR exits not wait up to 1ms for the next tick.
    */
    if (higher_priority_task_woken) {
        portYIELD_FROM_ISR(); // Request a context switch to the higher priority task that was just unblocked by posting to the queue if the unblocked task has higher priority than the currently running task. This ensures that the unblocked task runs immediately after the ISR if it has higher priority.
    }
}

// Handler task: wakes up when the ISR posts to the queue
void task_event_handler(void *pvParameters) {
    // This task waits for events posted by the ISR and toggles the LED accordingly
    event_t evt;
    int led_state = LED_OFF;
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_PIN, LED_OFF);

    while (1) {
        if (xQueueReceive(event_queue, &evt, portMAX_DELAY) == pdPASS) {
            led_state = (led_state == LED_ON) ? LED_OFF : LED_ON;
            gpio_set_level(LED_PIN, led_state);
            printf("[EVENT] id=%lu  t=%llu us  led=%s\n",
                   evt.event_id, evt.timestamp_us,
                   led_state == LED_ON ? "ON" : "OFF");
        }
    }
}

void app_main(void) {
    // Create a queue capable of holding 10 event_t structures
    event_queue = xQueueCreate(10, sizeof(event_t));

    // Create a hardware-timer-driven "interrupt" that fires every 750ms
    // In a real application, this would be a hardware interrupt, but for this example we use a timer callback to simulate it.

    // The esp timer is a hardware timer peripheral. It fires a its callback from interrupt context, so it's a good way to simulate an ISR for this example.
    // Basically it calls  the callback function every time the timer expires, and in our case the callback is an ISR that posts to the queue.
    const esp_timer_create_args_t timer_args = {
        .callback = &event_isr, // This function - which is an ISR for our example - will be called from the timer interrupt context
        .name     = "fake_isr"
    };

    // Create and start the timer
    esp_timer_handle_t fake_isr_timer;
    esp_timer_create(&timer_args, &fake_isr_timer);
    // Start the timer with a period of 750ms (750,000 microseconds)
    esp_timer_start_periodic(fake_isr_timer, 750000);  // 750ms in microseconds

    // Create the handler task that will process events from the queue
    xTaskCreate(task_event_handler, "evt_handler", 3072, NULL, 6, NULL);
}