#pragma once
#include <ArduinoJson.h>
#include <atomic>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>

// Only the worker touches the response and URL between start() and ready.
// All LVGL objects stay on the Arduino loop task.
struct NetworkJob {
  TaskHandle_t task = nullptr;
  std::atomic<bool> ready{false};
  String url;
  JsonDocument response;
  bool transportFailed = false;
  bool busy = false, search = false, ok = false;
  uint32_t started = 0, generation = 0;

  struct Body {
    String data;
    size_t limit;
    bool overflow = false;
  };
  static esp_err_t receive(esp_http_client_event_t *event) {
    if (event->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
    auto &body = *static_cast<Body *>(event->user_data);
    if (body.overflow || event->data_len > body.limit - body.data.length() ||
        !body.data.concat(static_cast<const char *>(event->data), event->data_len)) {
      body.overflow = true;
      return ESP_FAIL;
    }
    return ESP_OK;
  }
  bool download() {
    transportFailed = true;
    Body body{"", search ? 16384U : 8192U};
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.timeout_ms = 8000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.event_handler = receive;
    config.user_data = &body;
    config.disable_auto_redirect = true;
    config.buffer_size_tx = 1024;
    auto client = esp_http_client_init(&config);
    if (!client) return false;
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    transportFailed = err != ESP_OK;
    Serial.printf("Aura %s HTTP %d, %s, %u bytes, heap %u\n",
                  search ? "search" : "forecast", status, esp_err_to_name(err),
                  body.data.length(), ESP.getFreeHeap());
    return err == ESP_OK && status == 200 && !body.overflow &&
           !deserializeJson(response, body.data);
  }
  static void worker(void *ctx) {
    auto &job = *static_cast<NetworkJob *>(ctx);
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      job.ok = job.download();
      job.ready.store(true);
    }
  }
  void begin() {
    if (xTaskCreate(worker, "weather", 12288, this, 1, &task) != pdPASS)
      ESP.restart();
  }
  void start(const String &target, bool geo, uint32_t id) {
    url = target;
    generation = id;
    started = millis();
    busy = true;
    search = geo;
    ready.store(false);
    xTaskNotifyGive(task);
  }
};
