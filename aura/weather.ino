#include <Arduino.h>
#include <WiFiManager.h>
#include <esp_task_wdt.h>
#include <ArduinoJson.h>
#include <time.h>
#include <lvgl.h>
#ifdef AURA_GUITION
#include "guition/panel.h"
#else
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#endif
#include <Preferences.h>
#include "esp_system.h"
#include "translations.h"
#include "forecast.h"
#include "weather_client.h"
#include "recovery.h"

#ifdef AURA_GUITION
constexpr int SCREEN_WIDTH = LCD_WIDTH;
constexpr int SCREEN_HEIGHT = LCD_HEIGHT;
#else
#define XPT2046_IRQ 36   // T_IRQ
#define XPT2046_MOSI 32  // T_DIN
#define XPT2046_MISO 39  // T_OUT
#define XPT2046_CLK 25   // T_CLK
#define XPT2046_CS 33    // T_CS
#define LCD_BACKLIGHT_PIN 21
constexpr int SCREEN_WIDTH = 240;
constexpr int SCREEN_HEIGHT = 320;
#define DRAW_BUF_SIZE (SCREEN_WIDTH * SCREEN_HEIGHT / 10 * (LV_COLOR_DEPTH / 8))

#endif
constexpr bool squarePanel = SCREEN_WIDTH == 480;

void setBacklight(uint8_t value) {
#ifdef AURA_GUITION
  ledcWrite(PIN_LCD_BACKLIGHT, value);
#else
  analogWrite(LCD_BACKLIGHT_PIN, value);
#endif
}

#define LATITUDE_DEFAULT "46.49142"
#define LONGITUDE_DEFAULT "7.56031"
#define LOCATION_DEFAULT "Adelboden, Bern"


// Night mode starts at 10pm and ends at 6am
#define NIGHT_MODE_START_HOUR 22
#define NIGHT_MODE_END_HOUR 6

#ifdef AURA_GUITION
LV_FONT_DECLARE(temperature_64);
#endif
LV_FONT_DECLARE(lv_font_montserrat_latin_12);
LV_FONT_DECLARE(lv_font_montserrat_latin_14);
LV_FONT_DECLARE(lv_font_montserrat_latin_16);
LV_FONT_DECLARE(lv_font_montserrat_latin_20);
LV_FONT_DECLARE(lv_font_montserrat_latin_42);

static Language current_language = LANG_EN;

// Font selection based on language
const lv_font_t* get_font_12() {
  return &lv_font_montserrat_latin_12;
}

const lv_font_t* get_font_14() {
  return &lv_font_montserrat_latin_14;
}

const lv_font_t* get_font_16() {
  return &lv_font_montserrat_latin_16;
}

const lv_font_t* get_font_20() {
  return &lv_font_montserrat_latin_20;
}

const lv_font_t* get_font_42() {
  return &lv_font_montserrat_latin_42;
}

#ifndef AURA_GUITION
SPIClass touchscreenSPI = SPIClass(VSPI);
XPT2046_Touchscreen touchscreen(XPT2046_CS, XPT2046_IRQ);
uint32_t draw_buf[DRAW_BUF_SIZE / 4];
#endif

// Preferences
static Preferences prefs;
static bool use_fahrenheit = false;
static bool use_24_hour = false; 
static bool use_night_mode = false;
static char latitude[16] = LATITUDE_DEFAULT;
static char longitude[16] = LONGITUDE_DEFAULT;
static String location = String(LOCATION_DEFAULT);
static JsonDocument geoDoc, lastForecast;
static JsonArray geoResults;

// Screen dimming variables
static bool night_mode_active = false;
static bool temp_screen_wakeup_active = false;
static lv_timer_t *temp_screen_wakeup_timer = nullptr;

// UI components
static lv_obj_t *lbl_today_temp;
static lv_obj_t *lbl_update;
static lv_obj_t *lbl_place;
static Recovery recovery;
static NetworkJob network;
static uint32_t locationId = 0, searchId = 0;
static String pendingSearch;
static bool hourly_visible = false;
static bool clockStarted = false;
static bool haveWeather = false;
static char lastStamp[17] = {};

static uint32_t brightness = 255;
static bool lightBackground = false;

lv_color_t surface(bool forecast) {
  if (lightBackground) return lv_color_hex(forecast ? 0xe5f1ff : 0xffffff);
  return lv_color_hex(forecast ? 0x092036 : 0x020911);
}

lv_color_t ink(bool accent) {
  if (lightBackground) return lv_color_hex(accent ? 0x004369 : 0x030b15);
  return lv_color_hex(accent ? 0x97edff : 0xffffff);
}
static lv_obj_t *lbl_today_feels_like;
static lv_obj_t *img_today_icon;
static lv_obj_t *lbl_forecast;
static lv_obj_t *box_daily;
static lv_obj_t *box_hourly;
static lv_obj_t *lbl_daily_day[7];
static lv_obj_t *lbl_daily_high[7];
static lv_obj_t *lbl_daily_low[7];
static lv_obj_t *img_daily[7];
static lv_obj_t *lbl_hourly[7];
static lv_obj_t *lbl_precipitation_probability[7];
static lv_obj_t *lbl_hourly_temp[7];
static lv_obj_t *img_hourly[7];
static lv_obj_t *lbl_loc;
static lv_obj_t *loc_ta;
static lv_obj_t *results_dd;
static lv_obj_t *btn_close_loc;
static lv_obj_t *btn_close_obj;
static lv_obj_t *kb;
static lv_obj_t *settings_win;
static lv_obj_t *location_win = nullptr;
static lv_obj_t *unit_switch;
static lv_obj_t *clock_24hr_switch;
static lv_obj_t *night_mode_switch;
static lv_obj_t *language_dropdown;
static lv_obj_t *lbl_clock;

// Weather icons
LV_IMG_DECLARE(icon_blizzard);
LV_IMG_DECLARE(icon_blowing_snow);
LV_IMG_DECLARE(icon_clear_night);
LV_IMG_DECLARE(icon_cloudy);
LV_IMG_DECLARE(icon_drizzle);
LV_IMG_DECLARE(icon_flurries);
LV_IMG_DECLARE(icon_haze_fog_dust_smoke);
LV_IMG_DECLARE(icon_heavy_rain);
LV_IMG_DECLARE(icon_heavy_snow);
LV_IMG_DECLARE(icon_isolated_scattered_tstorms_day);
LV_IMG_DECLARE(icon_isolated_scattered_tstorms_night);
LV_IMG_DECLARE(icon_mostly_clear_night);
LV_IMG_DECLARE(icon_mostly_cloudy_day);
LV_IMG_DECLARE(icon_mostly_cloudy_night);
LV_IMG_DECLARE(icon_mostly_sunny);
LV_IMG_DECLARE(icon_partly_cloudy);
LV_IMG_DECLARE(icon_partly_cloudy_night);
LV_IMG_DECLARE(icon_scattered_showers_day);
LV_IMG_DECLARE(icon_scattered_showers_night);
LV_IMG_DECLARE(icon_showers_rain);
LV_IMG_DECLARE(icon_sleet_hail);
LV_IMG_DECLARE(icon_snow_showers_snow);
LV_IMG_DECLARE(icon_strong_tstorms);
LV_IMG_DECLARE(icon_sunny);
LV_IMG_DECLARE(icon_tornado);
LV_IMG_DECLARE(icon_wintry_mix_rain_snow);

// Weather Images
LV_IMG_DECLARE(image_blizzard);
LV_IMG_DECLARE(image_blowing_snow);
LV_IMG_DECLARE(image_clear_night);
LV_IMG_DECLARE(image_cloudy);
LV_IMG_DECLARE(image_drizzle);
LV_IMG_DECLARE(image_flurries);
LV_IMG_DECLARE(image_haze_fog_dust_smoke);
LV_IMG_DECLARE(image_heavy_rain);
LV_IMG_DECLARE(image_heavy_snow);
LV_IMG_DECLARE(image_isolated_scattered_tstorms_day);
LV_IMG_DECLARE(image_isolated_scattered_tstorms_night);
LV_IMG_DECLARE(image_mostly_clear_night);
LV_IMG_DECLARE(image_mostly_cloudy_day);
LV_IMG_DECLARE(image_mostly_cloudy_night);
LV_IMG_DECLARE(image_mostly_sunny);
LV_IMG_DECLARE(image_partly_cloudy);
LV_IMG_DECLARE(image_partly_cloudy_night);
LV_IMG_DECLARE(image_scattered_showers_day);
LV_IMG_DECLARE(image_scattered_showers_night);
LV_IMG_DECLARE(image_showers_rain);
LV_IMG_DECLARE(image_sleet_hail);
LV_IMG_DECLARE(image_snow_showers_snow);
LV_IMG_DECLARE(image_strong_tstorms);
LV_IMG_DECLARE(image_sunny);
LV_IMG_DECLARE(image_tornado);
LV_IMG_DECLARE(image_wintry_mix_rain_snow);

void create_ui();
void refreshSettings();
void create_settings_window();
static void screen_event_cb(lv_event_t *e);
static void settings_event_handler(lv_event_t *e);
const lv_img_dsc_t *choose_image(int wmo_code, int is_day);
const lv_img_dsc_t *choose_icon(int wmo_code, int is_day);

// Screen dimming functions
bool night_mode_should_be_active();
void activate_night_mode();
void deactivate_night_mode();
void check_for_night_mode();
void handle_temp_screen_wakeup_timeout(lv_timer_t *timer);


int day_of_week(int y, int m, int d) {
  static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (m < 3) y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

String hour_of_day(int hour) {
  const LocalizedStrings* strings = get_strings(current_language);
  if(hour < 0 || hour > 23) return String(strings->invalid_hour);

  if (use_24_hour) {
    if (hour < 10)
      return String("0") + String(hour);
    else
      return String(hour);
  } else {
    if(hour == 0)   return String("12") + strings->am;
    if(hour == 12)  return String(strings->noon);

    bool isMorning = (hour < 12);
    String suffix = isMorning ? strings->am : strings->pm;

    int displayHour = hour % 12;

    return String(displayHour) + suffix;
  }
}

String urlencode(const String &str) {
  String encoded = "";
  char buf[5];
  for (size_t i = 0; i < str.length(); i++) {
    char c = str.charAt(i);
    // Unreserved characters according to RFC 3986
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
      encoded += c;
    } else {
      // Percent-encode others
      sprintf(buf, "%%%02X", (unsigned char)c);
      encoded += buf;
    }
  }
  return encoded;
}

static void update_clock(lv_timer_t *timer) {
  struct tm timeinfo;

  check_for_night_mode();

  if (!getLocalTime(&timeinfo, 0)) return;

  const LocalizedStrings* strings = get_strings(current_language);
  char buf[16];
  if (use_24_hour) {
    snprintf(buf, sizeof(buf), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
  } else {
    int hour = timeinfo.tm_hour % 12;
    if(hour == 0) hour = 12;
    const char *ampm = (timeinfo.tm_hour < 12) ? strings->am : strings->pm;
    snprintf(buf, sizeof(buf), "%d:%02d%s", hour, timeinfo.tm_min, ampm);
  }
  lv_label_set_text(lbl_clock, buf);
}

static void ta_event_cb(lv_event_t *e) {
  lv_obj_t *ta = (lv_obj_t *)lv_event_get_target(e);
  lv_obj_t *kb = (lv_obj_t *)lv_event_get_user_data(e);

  // Show keyboard
  lv_keyboard_set_textarea(kb, ta);
  lv_obj_move_foreground(kb);
  lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
}

static void kb_event_cb(lv_event_t *e) {
  lv_obj_t *kb = static_cast<lv_obj_t *>(lv_event_get_target(e));
  lv_obj_add_flag((lv_obj_t *)lv_event_get_target(e), LV_OBJ_FLAG_HIDDEN);

  if (lv_event_get_code(e) == LV_EVENT_READY) {
    const char *loc = lv_textarea_get_text(loc_ta);
    if (strlen(loc) > 0) {
      do_geocode_query(loc);
    }
  }
}

static void ta_defocus_cb(lv_event_t *e) {
  lv_obj_add_flag((lv_obj_t *)lv_event_get_user_data(e), LV_OBJ_FLAG_HIDDEN);
}

void touchscreen_read(lv_indev_t *indev, lv_indev_data_t *data) {
  static bool wakeTap = false;
#ifdef AURA_GUITION
  uint16_t x, y;
  if (guition::readTouch(x, y)) {
#else
  if (touchscreen.tirqTouched() && touchscreen.touched()) {
    TS_Point p = touchscreen.getPoint();

    int x = map(p.x, 200, 3700, 1, SCREEN_WIDTH);
    int y = map(p.y, 240, 3800, 1, SCREEN_HEIGHT);
#endif

    if (night_mode_active) {
      if (!temp_screen_wakeup_active) {
        wakeTap = true;
        temp_screen_wakeup_active = true;
        setBacklight(brightness);
        temp_screen_wakeup_timer = lv_timer_create(handle_temp_screen_wakeup_timeout, 15000, nullptr);
        lv_timer_set_repeat_count(temp_screen_wakeup_timer, 1);
      } else {
        lv_timer_reset(temp_screen_wakeup_timer);
      }
    }
    if (wakeTap) {
      data->state = LV_INDEV_STATE_RELEASED;
      return;
    }

    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = x;
    data->point.y = y;
  } else {
    wakeTap = false;
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);

  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return millis(); });

#ifdef AURA_GUITION
  guition::begin();
#else
  pinMode(LCD_BACKLIGHT_PIN, OUTPUT);
  // Init touchscreen
  touchscreenSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  touchscreen.begin(touchscreenSPI);
  touchscreen.setRotation(0);

  lv_display_t *disp = lv_tft_espi_create(SCREEN_WIDTH, SCREEN_HEIGHT, draw_buf, sizeof(draw_buf));
#endif
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchscreen_read);

  // Load saved prefs
  prefs.begin("weather", false);
  String lat = prefs.getString("latitude", LATITUDE_DEFAULT);
  lat.toCharArray(latitude, sizeof(latitude));
  String lon = prefs.getString("longitude", LONGITUDE_DEFAULT);
  lon.toCharArray(longitude, sizeof(longitude));
  use_fahrenheit = prefs.getBool("useFahrenheit", false);
  location = prefs.getString("location", LOCATION_DEFAULT);
  use_night_mode = prefs.getBool("useNightMode", false);
  brightness = constrain(prefs.getUInt("brightness", 255), 1U, 255U);
  lightBackground = prefs.getBool("lightBg", false);
  Serial.printf("Aura display %s, brightness %u/255\n", lightBackground ? "light" : "dark", brightness);
  use_24_hour = prefs.getBool("use24Hour", true);
  current_language = (Language)prefs.getUInt("language", LANG_DE);
  setBacklight(brightness);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFiManager wm;
  // Only unprovisioned devices should wait for someone to configure Wi-Fi.
  if (wm.getWiFiIsSaved()) {
    WiFi.begin();
  } else {
    wm.setAPCallback(apModeCallback);
    wm.startConfigPortal(DEFAULT_CAPTIVE_SSID);
  }
  lv_obj_clean(lv_scr_act());
  create_ui();
  // The screen survives lv_obj_clean(), so install its handlers only once.
  lv_obj_add_event_cb(lv_scr_act(), screen_event_cb, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_scr_act(), screen_event_cb, LV_EVENT_LONG_PRESSED, nullptr);
  lv_timer_create(update_clock, 1000, NULL);
  network.begin();
  recovery.lastWifi = millis();
  esp_task_wdt_config_t watchdog = {45000, 1, true};
  ESP_ERROR_CHECK(esp_task_wdt_reconfigure(&watchdog));
  ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
}

void flush_wifi_splashscreen(uint32_t ms = 200) {
  uint32_t start = millis();
  while (millis() - start < ms) {
    lv_timer_handler();
    delay(5);
  }
}

void apModeCallback(WiFiManager *mgr) {
  wifi_splash_screen();
  flush_wifi_splashscreen();
}

void loop() {
  lv_timer_handler();
  serviceNetwork();
  esp_task_wdt_reset();
  delay(5);
}

static void styleBackground(lv_obj_t *scr) {
  lv_obj_set_style_bg_color(scr, surface(false), LV_PART_MAIN);
  if (squarePanel && !lightBackground) {
    lv_obj_set_style_bg_grad_color(scr, lv_color_hex(0x234767), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, LV_PART_MAIN);
  } else {
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_NONE, LV_PART_MAIN);
  }
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
}

void wifi_splash_screen() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_clean(scr);
  styleBackground(scr);

  const LocalizedStrings* strings = get_strings(current_language);
  lv_obj_t *lbl = lv_label_create(scr);
  lv_label_set_text(lbl, strings->wifi_config);
  lv_obj_set_style_text_color(lbl, ink(false), 0);
  lv_obj_set_style_text_font(lbl, get_font_14(), LV_PART_MAIN);
  lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(lbl);
  lv_scr_load(scr);
}

static void layoutForecastItem(int i, lv_obj_t *name, lv_obj_t *primary, lv_obj_t *secondary, lv_obj_t *icon) {
  lv_obj_set_style_text_color(name, ink(false), 0);
  lv_obj_set_style_text_color(primary, ink(false), 0);
  lv_obj_set_style_text_color(secondary, ink(true), 0);
  lv_obj_set_style_text_font(name, get_font_16(), 0);
  lv_obj_set_style_text_font(primary, squarePanel ? get_font_20() : get_font_16(), 0);
  lv_obj_set_style_text_font(secondary, get_font_16(), 0);
  lv_label_set_text(secondary, "");
  if (squarePanel) {
    // Seven 64 px columns. Downsample the full weather artwork for sharper symbols.
    const int x = (i - 3) * 64;
    lv_obj_align(name, LV_ALIGN_TOP_MID, x, 18);
    lv_img_set_src(icon, &image_partly_cloudy);
    lv_image_set_scale(icon, 144);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, x, 27);
    lv_obj_align(primary, LV_ALIGN_TOP_MID, x, 119);
    lv_obj_align(secondary, LV_ALIGN_TOP_MID, x, 157);
  } else {
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 2, i * 24);
    lv_obj_align(primary, LV_ALIGN_TOP_RIGHT, 0, i * 24);
    lv_obj_align(secondary, LV_ALIGN_TOP_RIGHT, -55, i * 24);
    lv_img_set_src(icon, &icon_partly_cloudy);
    lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 72, i * 24);
  }
}

void create_ui() {
  const lv_font_t *bodyFont = squarePanel ? get_font_20() : get_font_16();
  const lv_font_t *captionFont = squarePanel ? get_font_16() : get_font_12();
  constexpr int valueX = squarePanel ? 86 : 50;
  lv_obj_t *scr = lv_scr_act();
  styleBackground(scr);

  if (squarePanel) {
    lbl_place = lv_label_create(scr);
    lv_obj_set_size(lbl_place, 328, lv_font_get_line_height(bodyFont));
    lv_label_set_long_mode(lbl_place, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(lbl_place, bodyFont, 0);
    lv_obj_set_style_text_color(lbl_place, ink(false), 0);
    lv_label_set_text(lbl_place, location.c_str());
    lv_obj_align(lbl_place, LV_ALIGN_TOP_LEFT, 22, 16);
  }
  img_today_icon = lv_img_create(scr);
  lv_img_set_src(img_today_icon, &image_partly_cloudy);
  lv_obj_align(img_today_icon, LV_ALIGN_TOP_MID, squarePanel ? -123 : -64, squarePanel ? 77 : 4);
  if (squarePanel) lv_image_set_scale(img_today_icon, 384);

  const LocalizedStrings* strings = get_strings(current_language);

  lbl_update = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_update, captionFont, 0);
  lv_obj_set_style_text_color(lbl_update, ink(false), 0);
  lv_obj_align(lbl_update, LV_ALIGN_TOP_MID, valueX, squarePanel ? 166 : 94);
  lv_label_set_text(lbl_update, "");

  lbl_today_temp = lv_label_create(scr);
  lv_label_set_text(lbl_today_temp, strings->temp_placeholder);
  lv_obj_set_style_text_font(lbl_today_temp, &lv_font_montserrat_32, LV_PART_MAIN);
  lv_obj_align(lbl_today_temp, LV_ALIGN_TOP_MID, valueX, squarePanel ? 54 : 23);
  lv_obj_set_style_text_color(lbl_today_temp, ink(false), LV_PART_MAIN);

  lbl_today_feels_like = lv_label_create(scr);
  lv_label_set_text(lbl_today_feels_like, strings->feels_like_temp);
  lv_obj_set_style_text_font(lbl_today_feels_like, bodyFont, LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl_today_feels_like, ink(false), LV_PART_MAIN);
  lv_obj_align(lbl_today_feels_like, LV_ALIGN_TOP_MID, valueX, squarePanel ? 133 : 71);

  lbl_forecast = lv_label_create(scr);
  lv_label_set_text(lbl_forecast, strings->seven_day_forecast);
  lv_obj_set_style_text_font(lbl_forecast, captionFont, LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl_forecast, ink(false), LV_PART_MAIN);
  lv_obj_align(lbl_forecast, LV_ALIGN_TOP_LEFT, squarePanel ? 22 : 20, squarePanel ? 225 : 110);

  box_daily = lv_obj_create(scr);
  lv_obj_set_size(box_daily, squarePanel ? 448 : 220, squarePanel ? 204 : 180);
  lv_obj_align(box_daily, LV_ALIGN_TOP_LEFT, squarePanel ? 16 : 10, squarePanel ? 260 : 135);
  lv_obj_set_style_bg_color(box_daily, surface(true), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(box_daily, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(box_daily, 4, LV_PART_MAIN);
  lv_obj_set_style_border_width(box_daily, 0, LV_PART_MAIN);
  lv_obj_clear_flag(box_daily, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(box_daily, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_style_pad_all(box_daily, squarePanel ? 0 : 6, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(box_daily, 0, LV_PART_MAIN);
  lv_obj_add_event_cb(box_daily, daily_cb, LV_EVENT_CLICKED, NULL);

  for (int i = 0; i < 7; i++) {
    lbl_daily_day[i] = lv_label_create(box_daily);
    lbl_daily_high[i] = lv_label_create(box_daily);
    lbl_daily_low[i] = lv_label_create(box_daily);
    img_daily[i] = lv_img_create(box_daily);

    layoutForecastItem(i, lbl_daily_day[i], lbl_daily_high[i], lbl_daily_low[i], img_daily[i]);
  }

  box_hourly = lv_obj_create(scr);
  lv_obj_set_size(box_hourly, squarePanel ? 448 : 220, squarePanel ? 204 : 180);
  lv_obj_align(box_hourly, LV_ALIGN_TOP_LEFT, squarePanel ? 16 : 10, squarePanel ? 260 : 135);
  lv_obj_set_style_bg_color(box_hourly, surface(true), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(box_hourly, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(box_hourly, 4, LV_PART_MAIN);
  lv_obj_set_style_border_width(box_hourly, 0, LV_PART_MAIN);
  lv_obj_clear_flag(box_hourly, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(box_hourly, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_style_pad_all(box_hourly, squarePanel ? 0 : 6, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(box_hourly, 0, LV_PART_MAIN);
  lv_obj_add_event_cb(box_hourly, hourly_cb, LV_EVENT_CLICKED, NULL);

  for (int i = 0; i < 7; i++) {
    lbl_hourly[i] = lv_label_create(box_hourly);
    lbl_precipitation_probability[i] = lv_label_create(box_hourly);
    lbl_hourly_temp[i] = lv_label_create(box_hourly);
    img_hourly[i] = lv_img_create(box_hourly);

    layoutForecastItem(i, lbl_hourly[i], lbl_hourly_temp[i], lbl_precipitation_probability[i], img_hourly[i]);
  }

  lv_obj_add_flag(box_hourly, LV_OBJ_FLAG_HIDDEN);

  // Create clock label in the top-right corner
  lbl_clock = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_clock, bodyFont, LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl_clock, ink(true), LV_PART_MAIN);
  lv_label_set_text(lbl_clock, "");
  lv_obj_align(lbl_clock, LV_ALIGN_TOP_RIGHT, squarePanel ? -22 : -10, squarePanel ? 16 : 2);
  clearWeather();
}

void populate_results_dropdown() {
  String options;
  for (JsonObject item : geoResults) {
    if (!item["name"].is<const char *>() || !item["latitude"].is<float>() ||
        !item["longitude"].is<float>()) return;
    if (options.length()) options += "\n";
    options += item["name"].as<const char *>();
    for (const char *key : {"admin2", "admin1", "country_code"}) {
      if (item[key].is<const char *>()) {
        options += ", ";
        options += item[key].as<const char *>();
      }
    }
  }
  if (geoResults.size() > 0) {
    lv_dropdown_set_options(results_dd, options.c_str());
    lv_dropdown_set_selected(results_dd, 0);
    lv_obj_add_flag(results_dd, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(btn_close_loc, lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn_close_loc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_close_loc, lv_palette_darken(LV_PALETTE_GREEN, 1), LV_STATE_PRESSED);
    lv_obj_add_flag(btn_close_loc, LV_OBJ_FLAG_CLICKABLE);
  }
}

static void location_save_event_cb(lv_event_t *e) {
  JsonArray *pres = static_cast<JsonArray *>(lv_event_get_user_data(e));
  uint16_t idx = lv_dropdown_get_selected(results_dd);

  if (idx >= pres->size()) return;
  JsonObject obj = (*pres)[idx];
  double lat = obj["latitude"].as<double>();
  double lon = obj["longitude"].as<double>();

  snprintf(latitude, sizeof(latitude), "%.6f", lat);
  snprintf(longitude, sizeof(longitude), "%.6f", lon);
  prefs.putString("latitude", latitude);
  prefs.putString("longitude", longitude);

  String opts;
  const char *name = obj["name"];
  const char *admin = obj["admin1"];
  const char *district = obj["admin2"];
  opts += name;
  if (district) { opts += ", "; opts += district; }
  if (admin) {
    opts += ", ";
    opts += admin;
  }

  prefs.putString("location", opts);
  location = prefs.getString("location");
  if (squarePanel) lv_label_set_text(lbl_place, location.c_str());

  ++locationId;
  lastForecast.clear();
  clearWeather();
  lv_label_set_text(lbl_loc, opts.c_str());
  recovery.requested = true;

  ++searchId;
  pendingSearch = "";
  lv_keyboard_set_textarea(kb, nullptr);
  lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_del(location_win);
  geoDoc.clear();
  location_win = nullptr;
}

static void location_cancel_event_cb(lv_event_t *e) {
  ++searchId;
  pendingSearch = "";
  lv_keyboard_set_textarea(kb, nullptr);
  lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_del(location_win);
  geoDoc.clear();
  location_win = nullptr;
}

static void screen_event_cb(lv_event_t *e) {
  if (settings_win) return;
  if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) {
    toggleBackground();
    return;
  }
  create_settings_window();
}

void daily_cb(lv_event_t *e) {
  hourly_visible = true;
  const LocalizedStrings* strings = get_strings(current_language);
  lv_obj_add_flag(box_daily, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lbl_forecast, strings->hourly_forecast);
  lv_obj_clear_flag(box_hourly, LV_OBJ_FLAG_HIDDEN);
}

void hourly_cb(lv_event_t *e) {
  hourly_visible = false;
  const LocalizedStrings* strings = get_strings(current_language);
  lv_obj_add_flag(box_hourly, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lbl_forecast, strings->seven_day_forecast);
  lv_obj_clear_flag(box_daily, LV_OBJ_FLAG_HIDDEN);
}


static void reset_wifi_event_handler(lv_event_t *e) {
  const LocalizedStrings* strings = get_strings(current_language);
  lv_obj_t *mbox = lv_msgbox_create(lv_scr_act());
  lv_obj_t *title = lv_msgbox_add_title(mbox, strings->reset);
  lv_obj_set_style_margin_left(title, 10, 0);
  lv_obj_set_style_text_font(title, get_font_16(), 0);

  lv_obj_t *text = lv_msgbox_add_text(mbox, strings->reset_confirmation);
  lv_obj_set_style_text_font(text, get_font_12(), 0);
  lv_msgbox_add_close_button(mbox);

  lv_obj_t *btn_no = lv_msgbox_add_footer_button(mbox, strings->cancel);
  lv_obj_set_style_text_font(btn_no, get_font_12(), 0);
  lv_obj_t *btn_yes = lv_msgbox_add_footer_button(mbox, strings->reset);
  lv_obj_set_style_text_font(btn_yes, get_font_12(), 0);

  lv_obj_set_style_bg_color(btn_yes, lv_palette_main(LV_PALETTE_RED), LV_PART_MAIN);
  lv_obj_set_style_bg_color(btn_yes, lv_palette_darken(LV_PALETTE_RED, 1), LV_STATE_PRESSED);
  lv_obj_set_style_text_color(btn_yes, lv_color_white(), LV_PART_MAIN);

  lv_obj_set_width(mbox, 230);
  lv_obj_center(mbox);

  lv_obj_set_style_border_width(mbox, 2, LV_PART_MAIN);
  lv_obj_set_style_border_color(mbox, lv_color_black(), LV_PART_MAIN);
  lv_obj_set_style_border_opa(mbox, LV_OPA_COVER,   LV_PART_MAIN);
  lv_obj_set_style_radius(mbox, 4, LV_PART_MAIN);

  lv_obj_add_event_cb(btn_yes, reset_confirm_yes_cb, LV_EVENT_CLICKED, mbox);
  lv_obj_add_event_cb(btn_no, reset_confirm_no_cb, LV_EVENT_CLICKED, mbox);
}

static void reset_confirm_yes_cb(lv_event_t *e) {
  lv_obj_t *mbox = (lv_obj_t *)lv_event_get_user_data(e);
  Serial.println("Clearing Wi-Fi creds and rebooting");
  WiFiManager wm;
  wm.resetSettings();
  delay(100);
  esp_restart();
}

static void reset_confirm_no_cb(lv_event_t *e) {
  lv_obj_t *mbox = (lv_obj_t *)lv_event_get_user_data(e);
  lv_obj_del(mbox);
}

static void change_location_event_cb(lv_event_t *e) {
  if (location_win) return;

  create_location_dialog();
}

void create_location_dialog() {
  const LocalizedStrings* strings = get_strings(current_language);
  location_win = lv_win_create(lv_scr_act());
  lv_obj_t *title = lv_win_add_title(location_win, strings->change_location);
  lv_obj_t *header = lv_win_get_header(location_win);
  lv_obj_set_style_height(header, squarePanel ? 44 : 30, 0);
  lv_obj_set_style_text_font(title, get_font_16(), 0);
  lv_obj_set_style_margin_left(title, 10, 0);
  lv_obj_set_size(location_win, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_center(location_win);

  lv_obj_t *cont = lv_win_get_content(location_win);

  lv_obj_t *lbl = lv_label_create(cont);
  lv_label_set_text(lbl, strings->city);
  lv_obj_set_style_text_font(lbl, get_font_14(), LV_PART_MAIN);
  lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 5, 10);

  loc_ta = lv_textarea_create(cont);
  lv_textarea_set_one_line(loc_ta, true);
  lv_textarea_set_max_length(loc_ta, 48);
  lv_textarea_set_placeholder_text(loc_ta, strings->city_placeholder);
  lv_obj_set_width(loc_ta, SCREEN_WIDTH - 70);
  lv_obj_align_to(loc_ta, lbl, LV_ALIGN_OUT_RIGHT_MID, 5, 0);

  lv_obj_add_event_cb(loc_ta, ta_event_cb, LV_EVENT_CLICKED, kb);
  lv_obj_add_event_cb(loc_ta, ta_defocus_cb, LV_EVENT_DEFOCUSED, kb);

  lv_obj_t *lbl2 = lv_label_create(cont);
  lv_label_set_text(lbl2, strings->search_results);
  lv_obj_set_style_text_font(lbl2, get_font_14(), LV_PART_MAIN);
  lv_obj_align(lbl2, LV_ALIGN_TOP_LEFT, 5, 50);

  results_dd = lv_dropdown_create(cont);
  lv_obj_set_width(results_dd, SCREEN_WIDTH - 40);
  lv_obj_align(results_dd, LV_ALIGN_TOP_LEFT, 5, 70);
  lv_obj_set_style_text_font(results_dd, get_font_14(), LV_PART_MAIN);
  lv_obj_set_style_text_font(results_dd, get_font_14(), LV_PART_SELECTED);

  lv_obj_t *list = lv_dropdown_get_list(results_dd);
  lv_obj_set_style_text_font(list, get_font_14(), LV_PART_MAIN);

  lv_dropdown_set_options(results_dd, "");
  lv_obj_clear_flag(results_dd, LV_OBJ_FLAG_CLICKABLE);

  btn_close_loc = lv_btn_create(cont);
  lv_obj_set_size(btn_close_loc, 80, 40);
  lv_obj_align(btn_close_loc, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  lv_obj_add_event_cb(btn_close_loc, location_save_event_cb, LV_EVENT_CLICKED, &geoResults);
  lv_obj_set_style_bg_color(btn_close_loc, lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btn_close_loc, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(btn_close_loc, lv_palette_darken(LV_PALETTE_GREY, 1), LV_STATE_PRESSED);
  lv_obj_clear_flag(btn_close_loc, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t *lbl_close = lv_label_create(btn_close_loc);
  lv_label_set_text(lbl_close, strings->save);
  lv_obj_set_style_text_font(lbl_close, get_font_14(), LV_PART_MAIN);
  lv_obj_center(lbl_close);

  lv_obj_t *btn_cancel_loc = lv_btn_create(cont);
  lv_obj_set_size(btn_cancel_loc, 80, 40);
  lv_obj_align_to(btn_cancel_loc, btn_close_loc, LV_ALIGN_OUT_LEFT_MID, -5, 0);
  lv_obj_add_event_cb(btn_cancel_loc, location_cancel_event_cb, LV_EVENT_CLICKED, &geoResults);

  lv_obj_t *lbl_cancel = lv_label_create(btn_cancel_loc);
  lv_label_set_text(lbl_cancel, strings->cancel);
  lv_obj_set_style_text_font(lbl_cancel, get_font_14(), LV_PART_MAIN);
  lv_obj_center(lbl_cancel);
}

void toggleBackground() {
  lightBackground = !lightBackground;
  prefs.putBool("lightBg", lightBackground);
  kb = nullptr;
  lv_obj_clean(lv_scr_act());
  create_ui();
  refreshSettings();
  update_clock(nullptr);
}

void create_settings_window() {
  if (settings_win) return;

  int vertical_element_spacing = squarePanel ? 32 : 21;

  const LocalizedStrings* strings = get_strings(current_language);
  settings_win = lv_win_create(lv_scr_act());

  lv_obj_t *header = lv_win_get_header(settings_win);
  lv_obj_set_style_height(header, squarePanel ? 44 : 30, 0);

  lv_obj_t *title = lv_win_add_title(settings_win, strings->aura_settings);
  lv_obj_set_style_text_font(title, get_font_14(), 0);
  lv_obj_set_style_margin_left(title, 4, 0);

  // Offer the opposite polarity in the title bar, away from the Wi-Fi reset.
  lv_obj_t *contrast = lv_win_add_button(settings_win, nullptr, 63);
  lv_obj_set_style_pad_all(contrast, 0, 0);
  lv_obj_t *caption = lv_label_create(contrast);
  lv_obj_set_style_text_font(caption, get_font_12(), 0);
  lv_label_set_text(caption, current_language == LANG_DE ?
                    (lightBackground ? "Dunkel" : "Hell") : (lightBackground ? "Dark" : "Light"));
  lv_obj_center(caption);
  lv_obj_add_event_cb(contrast, [](lv_event_t *) {
    prefs.putUInt("brightness", brightness);
    prefs.putBool("useFahrenheit", use_fahrenheit);
    prefs.putBool("use24Hour", use_24_hour);
    prefs.putBool("useNightMode", use_night_mode);
    settings_win = nullptr;
    toggleBackground();
  }, LV_EVENT_CLICKED, nullptr);

  lv_obj_center(settings_win);
  lv_obj_set_width(settings_win, SCREEN_WIDTH);

  lv_obj_t *cont = lv_win_get_content(settings_win);

  // Brightness
  lv_obj_t *lbl_b = lv_label_create(cont);
  lv_label_set_text(lbl_b, strings->brightness);
  lv_obj_set_style_text_font(lbl_b, get_font_12(), LV_PART_MAIN);
  lv_obj_align(lbl_b, LV_ALIGN_TOP_LEFT, 0, 5);
  lv_obj_t *slider = lv_slider_create(cont);
  lv_slider_set_range(slider, 1, 255);
  uint32_t saved_b = brightness;
  lv_slider_set_value(slider, saved_b, LV_ANIM_OFF);
  lv_obj_set_width(slider, squarePanel ? 260 : 100);
  lv_obj_align_to(slider, lbl_b, LV_ALIGN_OUT_RIGHT_MID, 10, 0);

  lv_obj_add_event_cb(slider, [](lv_event_t *e){
    lv_obj_t *s = (lv_obj_t*)lv_event_get_target(e);
    uint32_t v = lv_slider_get_value(s);
    setBacklight(v);
    brightness = v;
  }, LV_EVENT_VALUE_CHANGED, NULL);

  // 'Night mode' switch
  lv_obj_t *lbl_night_mode = lv_label_create(cont);
  lv_label_set_text(lbl_night_mode, strings->use_night_mode);
  lv_obj_set_style_text_font(lbl_night_mode, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(lbl_night_mode, lbl_b, LV_ALIGN_OUT_BOTTOM_LEFT, 0, vertical_element_spacing);

  night_mode_switch = lv_switch_create(cont);
  lv_obj_align_to(night_mode_switch, lbl_night_mode, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
  if (use_night_mode) {
    lv_obj_add_state(night_mode_switch, LV_STATE_CHECKED);
  } else {
    lv_obj_remove_state(night_mode_switch, LV_STATE_CHECKED);
  }
  lv_obj_add_event_cb(night_mode_switch, settings_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

  // 'Use F' switch
  lv_obj_t *lbl_u = lv_label_create(cont);
  lv_label_set_text(lbl_u, strings->use_fahrenheit);
  lv_obj_set_style_text_font(lbl_u, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(lbl_u, lbl_night_mode, LV_ALIGN_OUT_BOTTOM_LEFT, 0, vertical_element_spacing);

  unit_switch = lv_switch_create(cont);
  lv_obj_align_to(unit_switch, lbl_u, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
  if (use_fahrenheit) {
    lv_obj_add_state(unit_switch, LV_STATE_CHECKED);
  } else {
    lv_obj_remove_state(unit_switch, LV_STATE_CHECKED);
  }
  lv_obj_add_event_cb(unit_switch, settings_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

  // 24-hr time switch
  lv_obj_t *lbl_24hr = lv_label_create(cont);
  lv_label_set_text(lbl_24hr, strings->use_24hr);
  lv_obj_set_style_text_font(lbl_24hr, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(lbl_24hr, unit_switch, LV_ALIGN_OUT_RIGHT_MID, 6, 0);

  clock_24hr_switch = lv_switch_create(cont);
  lv_obj_align_to(clock_24hr_switch, lbl_24hr, LV_ALIGN_OUT_RIGHT_MID, 6, 0);
  if (use_24_hour) {
    lv_obj_add_state(clock_24hr_switch, LV_STATE_CHECKED);
  } else {
    lv_obj_clear_state(clock_24hr_switch, LV_STATE_CHECKED);
  }
  lv_obj_add_event_cb(clock_24hr_switch, settings_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

  // Current Location label
  lv_obj_t *lbl_loc_l = lv_label_create(cont);
  lv_label_set_text(lbl_loc_l, strings->location);
  lv_obj_set_style_text_font(lbl_loc_l, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(lbl_loc_l, lbl_u, LV_ALIGN_OUT_BOTTOM_LEFT, 0, vertical_element_spacing);

  lbl_loc = lv_label_create(cont);
  lv_obj_set_width(lbl_loc, squarePanel ? 320 : 125);
  lv_label_set_long_mode(lbl_loc, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_label_set_text(lbl_loc, location.c_str());
  lv_obj_set_style_text_font(lbl_loc, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(lbl_loc, lbl_loc_l, LV_ALIGN_OUT_RIGHT_MID, 5, 0);

  // Language selection
  lv_obj_t *lbl_lang = lv_label_create(cont);
  lv_label_set_text(lbl_lang, strings->language_label);
  lv_obj_set_style_text_font(lbl_lang, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(lbl_lang, lbl_loc_l, LV_ALIGN_OUT_BOTTOM_LEFT, 0, vertical_element_spacing);

  language_dropdown = lv_dropdown_create(cont);
  lv_dropdown_set_options(language_dropdown, "English\nEspañol\nDeutsch\nFrançais\nTürkçe\nSvenska\nItaliano");
  lv_dropdown_set_selected(language_dropdown, current_language);
  lv_obj_set_width(language_dropdown, 120);
  lv_obj_set_style_text_font(language_dropdown, get_font_12(), LV_PART_MAIN);
  lv_obj_set_style_text_font(language_dropdown, get_font_12(), LV_PART_SELECTED);
  lv_obj_t *list = lv_dropdown_get_list(language_dropdown);
  lv_obj_set_style_text_font(list, get_font_12(), LV_PART_MAIN);
  lv_obj_align_to(language_dropdown, lbl_lang, LV_ALIGN_OUT_RIGHT_MID, 10, 0);
  lv_obj_add_event_cb(language_dropdown, settings_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

  // Location search button
  lv_obj_t *btn_change_loc = lv_btn_create(cont);
  lv_obj_align_to(btn_change_loc, lbl_lang, LV_ALIGN_OUT_BOTTOM_LEFT, 0, vertical_element_spacing);

  lv_obj_set_size(btn_change_loc, 100, 40);
  lv_obj_add_event_cb(btn_change_loc, change_location_event_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *lbl_chg = lv_label_create(btn_change_loc);
  lv_label_set_text(lbl_chg, strings->location_btn);
  lv_obj_set_style_text_font(lbl_chg, get_font_12(), LV_PART_MAIN);
  lv_obj_center(lbl_chg);

  // Hidden keyboard object
  if (!kb) {
    kb = lv_keyboard_create(lv_scr_act());
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(kb, kb_event_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, kb_event_cb, LV_EVENT_CANCEL, NULL);
  }

  // Reset WiFi button
  lv_obj_t *btn_reset = lv_btn_create(cont);
  lv_obj_set_style_bg_color(btn_reset, lv_palette_main(LV_PALETTE_RED), LV_PART_MAIN);
  lv_obj_set_style_bg_color(btn_reset, lv_palette_darken(LV_PALETTE_RED, 1), LV_STATE_PRESSED);
  lv_obj_set_style_text_color(btn_reset, lv_color_white(), LV_PART_MAIN);
  lv_obj_set_size(btn_reset, 100, 40);
  lv_obj_align_to(btn_reset, btn_change_loc, LV_ALIGN_OUT_RIGHT_MID, 12, 0);

  lv_obj_add_event_cb(btn_reset, reset_wifi_event_handler, LV_EVENT_CLICKED, nullptr);

  lv_obj_t *lbl_reset = lv_label_create(btn_reset);
  lv_label_set_text(lbl_reset, strings->reset_wifi);
  lv_obj_set_style_text_font(lbl_reset, get_font_12(), LV_PART_MAIN);
  lv_obj_center(lbl_reset);

  // Close Settings button
  btn_close_obj = lv_btn_create(cont);
  lv_obj_set_size(btn_close_obj, 80, 40);
  lv_obj_align(btn_close_obj, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  lv_obj_add_event_cb(btn_close_obj, settings_event_handler, LV_EVENT_CLICKED, NULL);

  // Cancel button
  lv_obj_t *lbl_btn = lv_label_create(btn_close_obj);
  lv_label_set_text(lbl_btn, strings->close);
  lv_obj_set_style_text_font(lbl_btn, get_font_12(), LV_PART_MAIN);
  lv_obj_center(lbl_btn);
}

static void settings_event_handler(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  lv_obj_t *tgt = (lv_obj_t *)lv_event_get_target(e);

  if (tgt == unit_switch && code == LV_EVENT_VALUE_CHANGED) {
    use_fahrenheit = lv_obj_has_state(unit_switch, LV_STATE_CHECKED);
  }

  if (tgt == clock_24hr_switch && code == LV_EVENT_VALUE_CHANGED) {
    use_24_hour = lv_obj_has_state(clock_24hr_switch, LV_STATE_CHECKED);
  }

  if (tgt == night_mode_switch && code == LV_EVENT_VALUE_CHANGED) {
    use_night_mode = lv_obj_has_state(night_mode_switch, LV_STATE_CHECKED);
  }

  if (tgt == language_dropdown && code == LV_EVENT_VALUE_CHANGED) {
    current_language = (Language)lv_dropdown_get_selected(language_dropdown);
    // Update the UI immediately to reflect language change
    lv_obj_del(settings_win);
    settings_win = nullptr;
    
    // Save preferences and recreate UI with new language
    prefs.putUInt("brightness", brightness);
    prefs.putBool("useFahrenheit", use_fahrenheit);
    prefs.putBool("use24Hour", use_24_hour);
    prefs.putBool("useNightMode", use_night_mode);
    prefs.putUInt("language", current_language);

    lv_keyboard_set_textarea(kb, nullptr);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    
    // Recreate the main UI with the new language
    kb = nullptr;
    lv_obj_clean(lv_scr_act());
    create_ui();
    refreshSettings();
    return;
  }

  if (tgt == btn_close_obj && code == LV_EVENT_CLICKED) {
    prefs.putUInt("brightness", brightness);
    prefs.putBool("useFahrenheit", use_fahrenheit);
    prefs.putBool("use24Hour", use_24_hour);
    prefs.putBool("useNightMode", use_night_mode);
    prefs.putUInt("language", current_language);

    lv_keyboard_set_textarea(kb, nullptr);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);

    lv_obj_del(settings_win);
    settings_win = nullptr;

    refreshSettings();
  }
}

// Screen dimming functions implementation
bool night_mode_should_be_active() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 0)) return false;

  if (!use_night_mode) return false;
  
  int hour = timeinfo.tm_hour;
  return (hour >= NIGHT_MODE_START_HOUR || hour < NIGHT_MODE_END_HOUR);
}

void activate_night_mode() {
  setBacklight(0);
  night_mode_active = true;
}

void deactivate_night_mode() {
  setBacklight(brightness);
  night_mode_active = false;
}

void check_for_night_mode() {
  bool night_mode_time = night_mode_should_be_active();

  if (night_mode_time && !night_mode_active && !temp_screen_wakeup_active) {
    activate_night_mode();
  } else if (!night_mode_time && night_mode_active) {
    deactivate_night_mode();
  }
}

void handle_temp_screen_wakeup_timeout(lv_timer_t *timer) {
  if (temp_screen_wakeup_active) {
    temp_screen_wakeup_active = false;

    if (night_mode_should_be_active()) {
      activate_night_mode();
    }
  }
  
  if (temp_screen_wakeup_timer) {
    // LVGL deletes this one-shot timer after the callback.
    temp_screen_wakeup_timer = nullptr;
  }
}

void do_geocode_query(const char *q) {
  ++searchId;
  lv_obj_clear_flag(btn_close_loc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(results_dd, LV_OBJ_FLAG_CLICKABLE);
  lv_dropdown_set_options(results_dd, recovery.online ? "..." : "Offline");
  lv_obj_set_style_bg_color(btn_close_loc, lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
  pendingSearch = String("https://geocoding-api.open-meteo.com/v1/search?name=") + urlencode(q) + "&count=10";
}

void clearWeather() {
  haveWeather = false;
  lastStamp[0] = 0;
  lv_obj_add_flag(box_daily, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(box_hourly, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_today_icon, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lbl_today_temp, "--");
  lv_label_set_text(lbl_today_feels_like, "");
  lv_label_set_text(lbl_forecast, "");
  lv_label_set_text(lbl_update, "...");
}

void refreshSettings() {
  if (!lastForecast.isNull()) {
    strlcpy(lastStamp, lastForecast["current"]["time"].as<const char *>(), sizeof(lastStamp));
    renderForecast(lastForecast);
    if (!recovery.online || recovery.failures) showFailure(!recovery.online);
  } else {
    recovery.requested = true;
  }
}

String forecastUrl() {
  return String("https://api.open-meteo.com/v1/forecast?latitude=")
               + latitude + "&longitude=" + longitude
               + "&current=temperature_2m,apparent_temperature,is_day,weather_code"
               + "&daily=temperature_2m_min,temperature_2m_max,weather_code"
               + "&hourly=temperature_2m,precipitation_probability,is_day,weather_code"
               + "&forecast_hours=7"
               + "&timezone=auto";

}

void renderForecast(JsonDocument &doc) {
  float t_now = doc["current"]["temperature_2m"].as<float>();
  float t_ap = doc["current"]["apparent_temperature"].as<float>();
  int code_now = doc["current"]["weather_code"].as<int>();
  int is_day = doc["current"]["is_day"].as<int>();

  if (use_fahrenheit) {
    t_now = t_now * 9.0 / 5.0 + 32.0;
    t_ap = t_ap * 9.0 / 5.0 + 32.0;
  }
  const LocalizedStrings* strings = get_strings(current_language);

  int offset = doc["utc_offset_seconds"];
  char zone[32];
  snprintf(zone, sizeof(zone), "UTC%s%d:%02d", offset > 0 ? "-" : "+",
           abs(offset) / 3600, abs(offset) / 60 % 60);
  setenv("TZ", doc["timezone"] == "Europe/Zurich" ? "CET-1CEST,M3.5.0,M10.5.0/3" : zone, 1);
  tzset();

  const char *forecastUnit = squarePanel ? "" : (use_fahrenheit ? "F" : "C");
  char unit = use_fahrenheit ? 'F' : 'C';
  const char *stamp = doc["current"]["time"];
  lv_label_set_text_fmt(lbl_update, "%s %s", current_language == LANG_DE ? "Stand" : "As of", stamp + 11);
  Serial.printf("Aura Adelboden build | %s | %.1f %c\n", stamp, t_now, unit);
  haveWeather = true;
  lv_obj_clear_flag(img_today_icon, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(hourly_visible ? box_hourly : box_daily, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lbl_forecast, hourly_visible ? strings->hourly_forecast : strings->seven_day_forecast);
  lv_label_set_text_fmt(lbl_today_temp, "%.1f°%c", t_now, unit);
  // Fit the actual glyphs, including signs, rounding and the unit, beside the 100 px icon.
  const char *value = lv_label_get_text(lbl_today_temp);
#ifdef AURA_GUITION
  const lv_font_t *sizes[] = {&temperature_64, &lv_font_montserrat_48, &lv_font_montserrat_38};
#else
  const lv_font_t *sizes[] = {&lv_font_montserrat_38, &lv_font_montserrat_32, &lv_font_montserrat_28};
#endif
  for (auto font : sizes) {
    lv_obj_set_style_text_font(lbl_today_temp, font, 0);
    if (squarePanel) lv_obj_set_y(lbl_today_temp, 122 - lv_font_get_line_height(font));
    if (lv_text_get_width(value, strlen(value), font, 0) <= (squarePanel ? 258 : 132)) break;
  }
  lv_label_set_text_fmt(lbl_today_feels_like, "%s %d°%c", strings->feels_like_temp, (int)lroundf(t_ap), unit);
  fogContrast(img_today_icon, code_now);
  lv_img_set_src(img_today_icon, choose_image(code_now, is_day));

  JsonArray times = doc["daily"]["time"].as<JsonArray>();
  JsonArray tmin = doc["daily"]["temperature_2m_min"].as<JsonArray>();
  JsonArray tmax = doc["daily"]["temperature_2m_max"].as<JsonArray>();
  JsonArray weather_codes = doc["daily"]["weather_code"].as<JsonArray>();

  for (int i = 0; i < 7; i++) {
    const char *date = times[i];
    int year = atoi(date + 0);
    int mon = atoi(date + 5);
    int dayd = atoi(date + 8);
    int dow = day_of_week(year, mon, dayd);
    const char *dayStr = (i == 0 && current_language != LANG_FR) ? strings->today : strings->weekdays[dow];

    float mn = tmin[i].as<float>();
    float mx = tmax[i].as<float>();
    if (use_fahrenheit) {
      mn = mn * 9.0 / 5.0 + 32.0;
      mx = mx * 9.0 / 5.0 + 32.0;
    }

    lv_label_set_text_fmt(lbl_daily_day[i], "%s", dayStr);
    lv_label_set_text_fmt(lbl_daily_high[i], "%d°%s", (int)lroundf(mx), forecastUnit);
    lv_label_set_text_fmt(lbl_daily_low[i], "%d°%s", (int)lroundf(mn), forecastUnit);
    fogContrast(img_daily[i], weather_codes[i]);
    lv_img_set_src(img_daily[i], (squarePanel ? choose_image : choose_icon)(weather_codes[i].as<int>(), (i == 0) ? is_day : 1));
  }

  JsonArray hours = doc["hourly"]["time"].as<JsonArray>();
  JsonArray hourly_temps = doc["hourly"]["temperature_2m"].as<JsonArray>();
  JsonArray precipitation_probabilities = doc["hourly"]["precipitation_probability"].as<JsonArray>();
  JsonArray hourly_weather_codes = doc["hourly"]["weather_code"].as<JsonArray>();
  JsonArray hourly_is_day = doc["hourly"]["is_day"].as<JsonArray>();

  for (int i = 0; i < 7; i++) {
    const char *date = hours[i];  // "YYYY-MM-DD"
    int hour = atoi(date + 11);
    String hour_name = hour_of_day(hour);

    float precipitation_probability = precipitation_probabilities[i].as<float>();
    float temp = hourly_temps[i].as<float>();
    if (use_fahrenheit) {
      temp = temp * 9.0 / 5.0 + 32.0;
    }

    if (i == 0 && current_language != LANG_FR) {
      lv_label_set_text(lbl_hourly[i], strings->now);
    } else {
      lv_label_set_text(lbl_hourly[i], hour_name.c_str());
    }
    if (precipitation_probabilities[i].is<float>())
      lv_label_set_text_fmt(lbl_precipitation_probability[i], "%d%%", (int)lroundf(precipitation_probability));
    else
      lv_label_set_text(lbl_precipitation_probability[i], "--");
    if (i == 0 && current_language != LANG_FR) temp = t_now;
    lv_label_set_text_fmt(lbl_hourly_temp[i], "%d°%s", (int)lroundf(temp), forecastUnit);
    fogContrast(img_hourly[i], hourly_weather_codes[i]);
    lv_img_set_src(img_hourly[i], (squarePanel ? choose_image : choose_icon)(hourly_weather_codes[i].as<int>(), hourly_is_day[i].as<int>()));
  }
}

void fogContrast(lv_obj_t *image, int code) {
  lv_obj_set_style_image_recolor(image, ink(false), 0);
  lv_obj_set_style_image_recolor_opa(image, code == 45 || code == 48 ? LV_OPA_70 : LV_OPA_TRANSP, 0);
}

const lv_img_dsc_t* choose_image(int code, int is_day) {
  switch (code) {
    // Clear sky
    case  0:
      return is_day
        ? &image_sunny
        : &image_clear_night;

    // Mainly clear
    case  1:
      return is_day
        ? &image_mostly_sunny
        : &image_mostly_clear_night;

    // Partly cloudy
    case  2:
      return is_day
        ? &image_partly_cloudy
        : &image_partly_cloudy_night;

    // Overcast
    case  3:
      return &image_cloudy;

    // Fog / mist
    case 45:
    case 48:
      return &image_haze_fog_dust_smoke;

    // Drizzle (light → dense)
    case 51:
    case 53:
    case 55:
      return &image_drizzle;

    // Freezing drizzle
    case 56:
    case 57:
      return &image_sleet_hail;

    // Rain: slight showers
    case 61:
      return is_day
        ? &image_scattered_showers_day
        : &image_scattered_showers_night;

    // Rain: moderate
    case 63:
      return &image_showers_rain;

    // Rain: heavy
    case 65:
      return &image_heavy_rain;

    // Freezing rain
    case 66:
    case 67:
      return &image_wintry_mix_rain_snow;

    // Snow fall (light, moderate, heavy) & snow showers (light)
    case 71:
    case 73:
    case 75:
    case 85:
      return &image_snow_showers_snow;

    // Snow grains
    case 77:
      return &image_flurries;

    // Rain showers (slight → moderate)
    case 80:
    case 81:
      return is_day
        ? &image_scattered_showers_day
        : &image_scattered_showers_night;

    // Rain showers: violent
    case 82:
      return &image_heavy_rain;

    // Heavy snow showers
    case 86:
      return &image_heavy_snow;

    // Thunderstorm (light)
    case 95:
      return is_day
        ? &image_isolated_scattered_tstorms_day
        : &image_isolated_scattered_tstorms_night;

    // Thunderstorm with hail
    case 96:
    case 99:
      return &image_strong_tstorms;

    // Fallback for any other code
    default:
      return is_day
        ? &image_mostly_cloudy_day
        : &image_mostly_cloudy_night;
  }
}

const lv_img_dsc_t* choose_icon(int code, int is_day) {
  switch (code) {
    // Clear sky
    case  0:
      return is_day
        ? &icon_sunny
        : &icon_clear_night;

    // Mainly clear
    case  1:
      return is_day
        ? &icon_mostly_sunny
        : &icon_mostly_clear_night;

    // Partly cloudy
    case  2:
      return is_day
        ? &icon_partly_cloudy
        : &icon_partly_cloudy_night;

    // Overcast
    case  3:
      return &icon_cloudy;

    // Fog / mist
    case 45:
    case 48:
      return &icon_haze_fog_dust_smoke;

    // Drizzle (light → dense)
    case 51:
    case 53:
    case 55:
      return &icon_drizzle;

    // Freezing drizzle
    case 56:
    case 57:
      return &icon_sleet_hail;

    // Rain: slight showers
    case 61:
      return is_day
        ? &icon_scattered_showers_day
        : &icon_scattered_showers_night;

    // Rain: moderate
    case 63:
      return &icon_showers_rain;

    // Rain: heavy
    case 65:
      return &icon_heavy_rain;

    // Freezing rain
    case 66:
    case 67:
      return &icon_wintry_mix_rain_snow;

    // Snow fall (light, moderate, heavy) & snow showers (light)
    case 71:
    case 73:
    case 75:
    case 85:
      return &icon_snow_showers_snow;

    // Snow grains
    case 77:
      return &icon_flurries;

    // Rain showers (slight → moderate)
    case 80:
    case 81:
      return is_day
        ? &icon_scattered_showers_day
        : &icon_scattered_showers_night;

    // Rain showers: violent
    case 82:
      return &icon_heavy_rain;

    // Heavy snow showers
    case 86:
      return &icon_heavy_snow;

    // Thunderstorm (light)
    case 95:
      return is_day
        ? &icon_isolated_scattered_tstorms_day
        : &icon_isolated_scattered_tstorms_night;

    // Thunderstorm with hail
    case 96:
    case 99:
      return &icon_strong_tstorms;

    // Fallback for any other code
    default:
      return is_day
        ? &icon_mostly_cloudy_day
        : &icon_mostly_cloudy_night;
  }
}

void showFailure(bool offline) {
  const bool de = current_language == LANG_DE;
  if (haveWeather) {
    lv_label_set_text_fmt(lbl_update, "%s %.5s %.5s", offline ? "Offline" : (de ? "Alt" : "Stale"), lastStamp + 5, lastStamp + 11);
  } else {
    lv_label_set_text(lbl_update, offline ? "Offline" : (de ? "Keine Daten" : "No data"));
  }
}

void finishNetwork(uint32_t now) {
  auto &doc = network.response;
  if (network.search) {
    if (location_win && network.generation == searchId) {
      lv_dropdown_set_options(results_dd, network.ok ? "---" : "Offline");
      if (network.ok) {
        geoDoc = std::move(doc);
        geoResults = geoDoc["results"].as<JsonArray>();
        populate_results_dropdown();
      }
    }
  } else if (network.generation == locationId) {
    bool valid = network.ok && validForecast(doc) && recentForecast(doc, time(nullptr));
    if (valid) {
      strlcpy(lastStamp, doc["current"]["time"].as<const char *>(), sizeof(lastStamp));
      lastForecast = std::move(doc);
      renderForecast(lastForecast);
    }
    if (!valid || !recovery.online) showFailure(!recovery.online);
    recovery.complete(valid, now);
    if (!valid) Serial.printf("Aura retry in %u seconds\n", recovery.retryAfter / 1000);
    // Refresh DHCP and DNS when associated but the transport keeps failing.
    static unsigned transportFailures = 0;
    if (network.transportFailed && recovery.online) {
      if (++transportFailures >= 6) {
        transportFailures = 0;
        WiFi.disconnect(false, false);
      }
    } else transportFailures = 0;
  }
  doc.clear();
  network.busy = false;
}

void serviceNetwork() {
  uint32_t now = millis();
  if (recovery.connection(WiFi.status() == WL_CONNECTED, now)) {
    Serial.println(recovery.online ? "Aura WiFi connected" : "Aura WiFi offline");
    if (recovery.online) {
      if (!clockStarted || time(nullptr) < 1700000000) {
        configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        clockStarted = true;
      }
    } else showFailure(true);
  }
  if (network.busy) {
    if (network.ready.load()) finishNetwork(now);
    else if (now - network.started > 45000UL) {
      Serial.println("Aura network task stalled");
      ESP.restart();
    }
  }
  if (!recovery.online) {
    if (!haveWeather && strcmp(lv_label_get_text(lbl_update), "Offline")) showFailure(true);
    if (recovery.reconnectDue(now)) {
      Serial.println("Aura WiFi reconnect");
      if (recovery.reconnects % 30 == 0 && !network.busy) {
        WiFi.mode(WIFI_OFF);
        WiFi.mode(WIFI_STA);
        WiFi.begin();
      } else WiFi.reconnect();
    }
    return;
  }
  if (network.busy) return;
  // Certificate validation needs a plausible system clock after a cold boot.
  if (time(nullptr) < 1700000000) {
    if (!haveWeather && strcmp(lv_label_get_text(lbl_update), "NTP ...")) lv_label_set_text(lbl_update, "NTP ...");
    static uint32_t lastSync = 0;
    if (now - lastSync >= 60000UL) {
      configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
      lastSync = now;
    }
    return;
  }
  if (pendingSearch.length()) {
    network.start(pendingSearch, true, searchId);
    pendingSearch = "";
  } else if (recovery.due(now)) {
    recovery.requested = false;
    network.start(forecastUrl(), false, locationId);
  }
}
