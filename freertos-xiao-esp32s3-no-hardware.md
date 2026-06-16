# FreeRTOS with Xiao ESP32-S3 — No Extra Hardware Edition
> Just the board, a USB-C cable, and ESP-IDF. Everything else is the onboard LED or serial output.

---

## What You'll Be Using

- **Onboard user LED** — yellow LED on **GPIO21**, **active-low** (set to 0 turns it ON, set to 1 turns it OFF)
- **Serial monitor** — `idf.py monitor` or VS Code's ESP-IDF: Monitor Device command shows all `printf()` output

That's it. No breadboard, no wires, no buttons, no extra LEDs.

> **Important — active-low LED:** Every example flips the usual logic. Where you'd normally write `gpio_set_level(LED, 1)` to turn an LED on, you write `gpio_set_level(LED, 0)` here. I've defined `LED_ON` and `LED_OFF` macros to make this obvious.

---

## Project Setup (Once)

In VS Code:
1. `Ctrl+Shift+P` → `ESP-IDF: New project`
2. Pick **esp32s3** as target
3. Start from the **hello_world** template
4. Replace the contents of `main/hello_world_main.c` with the code from each stage below

To run: `Ctrl+Shift+P` → `ESP-IDF: Build, Flash and start a monitor on your device`

---

## Stage 1 — Tasks (The Foundation of Everything)

A **task** is FreeRTOS's unit of execution — like a thread. Each task is an infinite loop that
runs concurrently with other tasks.

### Project 1A — LED Task + Printer Task

One task blinks the onboard LED, another prints messages. They run independently.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#define LED_PIN  GPIO_NUM_21
#define LED_ON   0      // active-low: 0 turns LED on
#define LED_OFF  1      // active-low: 1 turns LED off

// Task 1: blink the onboard LED every 500ms
void task_blink(void *pvParameters) {
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    while (1) {
        gpio_set_level(LED_PIN, LED_ON);
        vTaskDelay(pdMS_TO_TICKS(500));
        gpio_set_level(LED_PIN, LED_OFF);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// Task 2: print a heartbeat every 1.2 seconds — runs independently
void task_heartbeat(void *pvParameters) {
    uint32_t count = 0;

    while (1) {
        printf("[HEARTBEAT] tick #%lu\n", count++);
        vTaskDelay(pdMS_TO_TICKS(1200));
    }
}

void app_main(void) {
    // xTaskCreate(function, name, stack_size, parameters, priority, handle)
    xTaskCreate(task_blink,     "blink",     2048, NULL, 5, NULL);
    xTaskCreate(task_heartbeat, "heartbeat", 2048, NULL, 5, NULL);
    // app_main returns — scheduler takes over
}
```

**What to observe:** The LED blinks steadily while heartbeat messages print on a different cadence. Two things happening at once on a single core — that's concurrency.


### Project 1B — Task Parameters

Pass configuration into a task at creation time using the `pvParameters` argument.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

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
    // Must be static — they need to persist after app_main returns
    static task_config_t cfg1 = { .name = "FAST", .delay_ms = 500  };
    static task_config_t cfg2 = { .name = "SLOW", .delay_ms = 2000 };

    xTaskCreate(task_printer, "fast_task", 2048, &cfg1, 5, NULL);
    xTaskCreate(task_printer, "slow_task", 2048, &cfg2, 5, NULL);
}
```

### What You Learned in Stage 1
- `xTaskCreate()` for spawning tasks
- `vTaskDelay()` + `pdMS_TO_TICKS()` for timing
- Passing parameters into tasks
- Tasks are `while(1)` loops that never return

---

## Stage 2 — Queues (Task Communication)

Tasks need to send data to each other safely. **Queues** are thread-safe FIFO buffers built into FreeRTOS.

### Project 2A — Producer / Consumer

The classic pattern: one task generates data, another processes it.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

static QueueHandle_t sensor_queue;

typedef struct {
    uint32_t timestamp_ms;
    float    temperature;
} sensor_reading_t;

// Producer: simulates reading a sensor every 1 second
void task_sensor(void *pvParameters) {
    float fake_temp = 20.0f;

    while (1) {
        sensor_reading_t reading = {
            .timestamp_ms = xTaskGetTickCount() * portTICK_PERIOD_MS,
            .temperature  = fake_temp
        };
        fake_temp += 0.5f;

        // Send into the queue — wait up to 100ms if full
        if (xQueueSend(sensor_queue, &reading, pdMS_TO_TICKS(100)) != pdPASS) {
            printf("[SENSOR] Queue full! Dropped reading.\n");
        }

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
}

void app_main(void) {
    sensor_queue = xQueueCreate(5, sizeof(sensor_reading_t));  // holds 5 items

    xTaskCreate(task_sensor, "sensor", 2048, NULL, 5, NULL);
    xTaskCreate(task_logger, "logger", 3072, NULL, 4, NULL);
}
```

### Project 2B — Simulated ISR with Queue

In real firmware, an interrupt (a button press, a DMA completion) often kicks off work in a task.
Since we have no button, we'll use a **periodic software interrupt** — an ESP timer that fires
from interrupt context, mimicking a real ISR. The pattern you learn is identical to what you'd
use with a real button or sensor interrupt.

The LED toggles each time the "interrupt" fires, so you can see it working.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_timer.h"

#define LED_PIN  GPIO_NUM_21
#define LED_ON   0
#define LED_OFF  1

static QueueHandle_t event_queue;

typedef struct {
    uint32_t event_id;
    uint64_t timestamp_us;
} event_t;

// "ISR" — called from a hardware timer interrupt context
// Must be fast, must use ISR-safe FreeRTOS functions
static void IRAM_ATTR event_isr(void *arg) {
    static uint32_t id = 0;
    event_t evt = {
        .event_id     = id++,
        .timestamp_us = esp_timer_get_time()
    };
    // xQueueSendFromISR is the ISR-safe version of xQueueSend
    BaseType_t higher_priority_task_woken = pdFALSE;
    xQueueSendFromISR(event_queue, &evt, &higher_priority_task_woken);
    if (higher_priority_task_woken) {
        portYIELD_FROM_ISR();
    }
}

// Handler task: wakes up when the ISR posts to the queue
void task_event_handler(void *pvParameters) {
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
    event_queue = xQueueCreate(10, sizeof(event_t));

    // Create a hardware-timer-driven "interrupt" that fires every 750ms
    const esp_timer_create_args_t timer_args = {
        .callback = &event_isr,
        .name     = "fake_isr"
    };
    esp_timer_handle_t fake_isr_timer;
    esp_timer_create(&timer_args, &fake_isr_timer);
    esp_timer_start_periodic(fake_isr_timer, 750000);  // 750ms in microseconds

    xTaskCreate(task_event_handler, "evt_handler", 3072, NULL, 6, NULL);
}
```

**Why this matters:** The ISR-to-task pattern (interrupt fires → posts to queue → task wakes up
and handles it) is one of the most important patterns in embedded firmware. You're learning the
real pattern here, just with a timer simulating the interrupt source.

### What You Learned in Stage 2
- `xQueueCreate()`, `xQueueSend()`, `xQueueReceive()` with timeouts
- ISR-safe queue functions (`xQueueSendFromISR`)
- The `IRAM_ATTR` keyword for ISR functions
- `portYIELD_FROM_ISR()` for waking high-priority tasks immediately

---

## ===Bookmark===

## Stage 3 — Semaphores & Mutexes (Synchronization)

- **Binary Semaphore:** One task signals another that something happened
- **Mutex:** Protects a shared resource from concurrent access

### Project 3A — Binary Semaphore

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t data_ready_sem;

void task_data_producer(void *pvParameters) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(2000));  // simulate work
        printf("[PRODUCER] Data ready!\n");
        xSemaphoreGive(data_ready_sem);   // signal the consumer
    }
}

void task_data_consumer(void *pvParameters) {
    while (1) {
        if (xSemaphoreTake(data_ready_sem, portMAX_DELAY) == pdTRUE) {
            printf("[CONSUMER] Processing data...\n");
            vTaskDelay(pdMS_TO_TICKS(500));
            printf("[CONSUMER] Done.\n");
        }
    }
}

void app_main(void) {
    data_ready_sem = xSemaphoreCreateBinary();

    xTaskCreate(task_data_producer, "producer", 2048, NULL, 5, NULL);
    xTaskCreate(task_data_consumer, "consumer", 2048, NULL, 5, NULL);
}
```

### Project 3B — Mutex (Protecting Shared State)

Two tasks both want to print multi-line messages. Without a mutex their output interleaves and
becomes unreadable. With a mutex, each task's block of output stays together.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t uart_mutex;

void task_writer_a(void *pvParameters) {
    while (1) {
        // Take mutex — wait up to 1000ms
        if (xSemaphoreTake(uart_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
            // Critical section — only one task here at a time
            printf("[Task A] Line 1\n");
            printf("[Task A] Line 2\n");
            printf("[Task A] Line 3\n");
            xSemaphoreGive(uart_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void task_writer_b(void *pvParameters) {
    while (1) {
        if (xSemaphoreTake(uart_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
            printf("[Task B] Line 1\n");
            printf("[Task B] Line 2\n");
            printf("[Task B] Line 3\n");
            xSemaphoreGive(uart_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}

void app_main(void) {
    uart_mutex = xSemaphoreCreateMutex();

    xTaskCreate(task_writer_a, "writer_a", 2048, NULL, 5, NULL);
    xTaskCreate(task_writer_b, "writer_b", 2048, NULL, 5, NULL);
}
```

**Try it both ways:** Comment out the `xSemaphoreTake` / `xSemaphoreGive` calls and watch the output
get scrambled. That's a race condition. The mutex is what fixes it.

**Rule of thumb:**
- **Semaphore** = one task signals another that an event occurred
- **Mutex** = protect a shared resource from concurrent access

---

## Stage 4 — Software Timers

Run a callback after a delay (one-shot) or repeatedly — without dedicating a whole task to it.

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "driver/gpio.h"

#define LED_PIN GPIO_NUM_21
#define LED_ON  0
#define LED_OFF 1

static TimerHandle_t blink_timer;
static TimerHandle_t timeout_timer;

void blink_callback(TimerHandle_t xTimer) {
    static int state = LED_OFF;
    state = (state == LED_ON) ? LED_OFF : LED_ON;
    gpio_set_level(LED_PIN, state);
}

void timeout_callback(TimerHandle_t xTimer) {
    printf("One-shot timer fired! Stopping blink and turning LED off.\n");
    xTimerStop(blink_timer, 0);
    gpio_set_level(LED_PIN, LED_OFF);
}

void app_main(void) {
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_PIN, LED_OFF);

    // Repeating timer: blink every 300ms
    blink_timer = xTimerCreate(
        "blink",
        pdMS_TO_TICKS(300),
        pdTRUE,              // auto-reload (repeating)
        NULL,
        blink_callback
    );

    // One-shot timer: fires once after 5 seconds
    timeout_timer = xTimerCreate(
        "timeout",
        pdMS_TO_TICKS(5000),
        pdFALSE,             // no auto-reload
        NULL,
        timeout_callback
    );

    xTimerStart(blink_timer, 0);
    xTimerStart(timeout_timer, 0);
}
```

**What you'll see:** LED blinks fast for 5 seconds, then stops. All without a single task —
the timer service handles the callbacks for you.

**Important:** Never call blocking functions (`vTaskDelay`, `xQueueReceive` with a timeout) inside
a timer callback. They run on a shared timer service task — blocking one blocks them all.

---

## Stage 5 — Capstone: Sensor Monitor System

Combines tasks + queue + mutex + timer into a realistic firmware architecture.

**What it does:**
- A timer "samples" a fake sensor every 500ms (acts like a real ADC interrupt)
- Readings flow through a queue to a processing task
- Output is protected by a mutex so logs stay clean
- The onboard LED blinks faster when values exceed a threshold (visual alert)

```c
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"
#include "driver/gpio.h"

#define LED_PIN          GPIO_NUM_21
#define LED_ON           0
#define LED_OFF          1
#define ALERT_THRESHOLD  75.0f
#define QUEUE_LENGTH     10

typedef struct {
    uint32_t id;
    float    value;
} reading_t;

static QueueHandle_t     reading_queue;
static SemaphoreHandle_t log_mutex;
static TimerHandle_t     sample_timer;
static volatile bool     alert_active = false;
static uint32_t          reading_id   = 0;

// Thread-safe logger — multiple tasks can call this
void safe_log(const char *tag, const char *msg, float value) {
    if (xSemaphoreTake(log_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        printf("[%s] %s %.2f\n", tag, msg, value);
        xSemaphoreGive(log_mutex);
    }
}

// Timer callback: sample the (fake) sensor, push to queue
void sample_timer_cb(TimerHandle_t xTimer) {
    reading_t r = {
        .id    = reading_id++,
        .value = 50.0f + (rand() % 50)   // fake sensor: 50–99
    };
    xQueueSend(reading_queue, &r, 0);    // never block in a timer callback
}

// Processing task: reads from queue, checks threshold, sets alert flag
void task_processor(void *pvParameters) {
    reading_t r;
    while (1) {
        if (xQueueReceive(reading_queue, &r, portMAX_DELAY) == pdPASS) {
            safe_log("PROC", "Reading", r.value);

            if (r.value > ALERT_THRESHOLD) {
                alert_active = true;
                safe_log("ALERT", "Threshold exceeded!", r.value);
            } else {
                alert_active = false;
            }
        }
    }
}

// LED task: fast blink when alert active, slow blink otherwise
void task_led(void *pvParameters) {
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    while (1) {
        gpio_set_level(LED_PIN, LED_ON);
        vTaskDelay(pdMS_TO_TICKS(alert_active ? 100 : 800));
        gpio_set_level(LED_PIN, LED_OFF);
        vTaskDelay(pdMS_TO_TICKS(alert_active ? 100 : 800));
    }
}

// Stats task: report queue depth every 3 seconds
void task_stats(void *pvParameters) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(3000));
        UBaseType_t waiting = uxQueueMessagesWaiting(reading_queue);
        if (xSemaphoreTake(log_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            printf("[STATS] Queue: %u waiting | Total readings: %lu | Alert: %s\n",
                   waiting, reading_id, alert_active ? "YES" : "no");
            xSemaphoreGive(log_mutex);
        }
    }
}

void app_main(void) {
    reading_queue = xQueueCreate(QUEUE_LENGTH, sizeof(reading_t));
    log_mutex     = xSemaphoreCreateMutex();

    sample_timer = xTimerCreate("sample", pdMS_TO_TICKS(500),
                                pdTRUE, NULL, sample_timer_cb);
    xTimerStart(sample_timer, 0);

    xTaskCreate(task_processor, "processor", 4096, NULL, 5, NULL);
    xTaskCreate(task_led,       "led",       2048, NULL, 4, NULL);
    xTaskCreate(task_stats,     "stats",     2048, NULL, 3, NULL);
}
```

**What you'll see:** LED blinks slowly most of the time, occasionally speeds up when the fake
sensor crosses 75. The serial monitor shows readings, alerts, and periodic stats lines —
all neatly separated thanks to the mutex.

---

## Xiao ESP32-S3 — Quick Reference

| Resource | Pin / Detail |
|----------|--------------|
| User LED (yellow) | GPIO21, **active-low** |
| Charge LED | Not user-controllable |
| BOOT button | Tied to GPIO0 (also a strapping pin — avoid for general I/O) |
| RESET button | Hardware reset only — not readable from code |
| USB serial | Used automatically by `printf` and `idf.py monitor` |

---

## Common ESP-IDF / FreeRTOS Pitfalls

**LED won't turn on** — Did you remember it's active-low? `gpio_set_level(LED_PIN, 0)` turns it ON.

**Stack overflow** — Task crashes randomly, panic shows "Stack canary watchpoint triggered."
→ Increase the stack size in `xTaskCreate()`. Start at 4096 if unsure.

**Watchdog timer reset** — ESP32 reboots after ~5 seconds.
→ You're starving the idle task. Make sure every task calls `vTaskDelay()` regularly.

**Garbled `printf` output** — Two tasks printing at once.
→ Protect with a mutex (see Stage 3B / capstone).

**Timer callback never fires** — You called a blocking function inside it.
→ Timer callbacks must return quickly. Push work to a task via a queue instead.

**Forgetting `pdMS_TO_TICKS()`** — Delays are wildly wrong.
→ Always wrap milliseconds with `pdMS_TO_TICKS()` when passing to FreeRTOS APIs.

---

## What to Build Next (Still No Extra Hardware)

1. **WiFi heartbeat** — Connect to WiFi in one task, blink LED in another, print signal strength every 5s
2. **HTTP client task** — Fetch a small JSON endpoint over WiFi, parse it, log values
3. **MQTT publisher** — Publish fake "sensor" data to a public broker like `test.mosquitto.org`
4. **NVS state machine** — Use Non-Volatile Storage to persist a counter across reboots, log the count on each boot

All of these use the same RTOS patterns from this guide — they just add WiFi or storage on top.
You can build each one with just the Xiao ESP32-S3 and a USB cable.

---

*Guide covers FreeRTOS with ESP-IDF v5.x on Seeed Xiao ESP32-S3 — no external components needed.*
