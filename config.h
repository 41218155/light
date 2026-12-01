#pragma once
// CIRCUS Pi EZ Start Kit+ / NodeMCU-32S: official pin map.
constexpr int RED_PIN = 16;
constexpr int YELLOW_PIN = 12;
constexpr int GREEN_PIN = 13;
constexpr int SDA_PIN = 21;
constexpr int SCL_PIN = 22;
constexpr bool LED_ACTIVE_HIGH = true;
// Change to false to compile without an OLED library.
#define ENABLE_OLED 1
// 1 = SH1106, 0 = SSD1306. Check your display variant if blank.
#define OLED_SH1106 1
constexpr unsigned char OLED_ADDRESS = 0x3C;
constexpr int BUZZER_PIN = 14;
constexpr char SERVICE_UUID[] = "137ca960-9c2b-47b5-92a1-c92760658480";
constexpr char COMMAND_UUID[] = "137ca961-9c2b-47b5-92a1-c92760658480";
constexpr char STATUS_UUID[] = "137ca962-9c2b-47b5-92a1-c92760658480";
