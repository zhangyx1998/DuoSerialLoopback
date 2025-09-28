#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#include <stdint.h>

#include <tinyusb.h>
#include <tinyusb_default_config.h> // NEW: for TINYUSB_DEFAULT_CONFIG()
#include <tusb_cdc_acm.h>

#include "driver/gpio.h"
#include "pinout.h"

static const char *TAG = "example";
static uint8_t buf[CONFIG_TINYUSB_CDC_RX_BUFSIZE + 1];

#define ITF(val) static_cast<tinyusb_cdcacm_itf_t>(val)

// Blink task
static void blink_task(void *pvParameter) {
  auto pin = (gpio_num_t)(uintptr_t)pvParameter;
  gpio_reset_pin(pin);
  gpio_set_direction(pin, GPIO_MODE_OUTPUT);
  unsigned state = 0;
  while (1) {
    gpio_set_level(pin, state);
    state = !state;
    vTaskDelay(pdMS_TO_TICKS(1000)); // 1 second delay
  }
}

static void tinyusb_cdc_rx_callback(int itf, cdcacm_event_t *event) {
  (void)event;
  size_t rx_size = 0;

  esp_err_t ret = tinyusb_cdcacm_read(ITF(itf), buf,
                                      CONFIG_TINYUSB_CDC_RX_BUFSIZE, &rx_size);
  if (ret == ESP_OK && rx_size > 0) {
    ESP_LOGI(TAG, "Data from channel %d (len=%u):", itf, (unsigned)rx_size);
    ESP_LOG_BUFFER_HEXDUMP(TAG, buf, rx_size, ESP_LOG_INFO);

    // echo back
    tinyusb_cdcacm_write_queue(ITF(itf), buf, rx_size);
    tinyusb_cdcacm_write_flush(ITF(itf), 0);
  } else if (ret != ESP_OK) {
    ESP_LOGE(TAG, "CDC read error: %s", esp_err_to_name(ret));
  }
}

// (Optional) USB device lifecycle events (attach/detach etc.)
static void device_event_handler(tinyusb_event_t *event, void *arg) {
  (void)arg;
  switch (event->id) {
  case TINYUSB_EVENT_ATTACHED:
    ESP_LOGI(TAG, "USB attached");
    break;
  case TINYUSB_EVENT_DETACHED:
    ESP_LOGI(TAG, "USB detached");
    break;
  default:
    break;
  }
}

extern "C" void app_main(void) {
  // Two blinking LEDs
  xTaskCreate(blink_task, "blink_task0", configMINIMAL_STACK_SIZE * 2,
              (void *)LED_BUILTIN, 5, NULL);
  xTaskCreate(blink_task, "blink_task1", configMINIMAL_STACK_SIZE * 2,
              (void *)LED_GREEN, 5, NULL);

  // --- TinyUSB 2.0 style device install ---
  // Start from defaults, then override fields when needed.
  tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG(
      device_event_handler /* optional */, NULL /* user arg */);

  // If you have custom descriptors, set them here:
  // extern tusb_desc_device_t my_device_desc;
  // tusb_cfg.descriptor.device = &my_device_desc;
  // extern uint8_t my_fs_cfg_desc[];
  // tusb_cfg.descriptor.full_speed_config = my_fs_cfg_desc;
  // #if TUD_OPT_HIGH_SPEED
  // extern uint8_t my_hs_cfg_desc[];
  // tusb_cfg.descriptor.high_speed_config = my_hs_cfg_desc;
  // extern tusb_desc_device_qualifier_t my_device_qualifier;
  // tusb_cfg.descriptor.qualifier = &my_device_qualifier;
  // #endif

  // If you use an external PHY you initialized yourself, tell esp_tinyusb not
  // to touch PHY: tusb_cfg.phy.skip_setup = true;   // See v2.0.0 breaking
  // changes

  ESP_ERROR_CHECK(tinyusb_driver_install(
      &tusb_cfg)); // NEW layout & defaults.  [oai_citation:3‡ESP Component
                   // Registry](https://components.espressif.com/components/espressif/esp_tinyusb)

  // --- CDC-ACM init (no usb_dev field anymore) ---
  tinyusb_config_cdcacm_t acm_cfg = {
      .cdc_port = TINYUSB_CDC_ACM_0,
      .callback_rx = &tinyusb_cdc_rx_callback,
      .callback_rx_wanted_char = NULL,
      .callback_line_state_changed = NULL,
      .callback_line_coding_changed = NULL,
  };
  ESP_ERROR_CHECK(tusb_cdc_acm_init(
      &acm_cfg)); // Updated API example in README.  [oai_citation:4‡ESP
                  // Component
                  // Registry](https://components.espressif.com/components/espressif/esp_tinyusb)

#if (CONFIG_TINYUSB_CDC_COUNT > 1)
  acm_cfg.cdc_port = TINYUSB_CDC_ACM_1;
  ESP_ERROR_CHECK(tusb_cdc_acm_init(&acm_cfg));
#endif
}
