// Run this first. It checks the screen, the memory and every control.
// You should see a border on all four edges, LEFT on the left, RIGHT on the right.
#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSans12pt7b.h>

GxEPD2_BW<GxEPD2_579_GDEY0579T93, GxEPD2_579_GDEY0579T93::HEIGHT>
    display(GxEPD2_579_GDEY0579T93(/*CS*/ 45, /*DC*/ 46, /*RST*/ 47, /*BUSY*/ 48));
const int pins[] = {6, 4, 5, 2, 1};
const char* names[] = {"Dial up", "Dial down", "Dial press", "Menu", "Exit"};

void show(const char* last, bool quick) {
  display.setFullWindow();
  display.fillScreen(GxEPD_WHITE);
  display.drawRect(0, 0, 792, 272, GxEPD_BLACK);
  display.drawRect(3, 3, 786, 266, GxEPD_BLACK);
  display.drawLine(396, 0, 396, 271, GxEPD_BLACK);
  display.setTextColor(GxEPD_BLACK);
  display.setFont(&FreeSansBold18pt7b);
  display.setCursor(140, 90);
  display.print("LEFT");
  display.setCursor(530, 90);
  display.print("RIGHT");
  display.setFont(&FreeSans12pt7b);
  display.setCursor(30, 160);
  display.print(psramFound() ? "Extra memory: OK" : "Extra memory: OFF - set OPI PSRAM");
  display.setCursor(430, 160);
  display.print("Last control used:");
  display.setCursor(430, 200);
  display.print(last);
  display.display(quick);
  display.powerOff();
}

void setup() {
  Serial.begin(115200);
  pinMode(7, OUTPUT);
  digitalWrite(7, HIGH);  // screen power
  delay(100);
  SPI.begin(12, -1, 11, 45);
  display.init(115200, true, 2, false);
  display.setRotation(0);
  for (int p : pins) pinMode(p, INPUT_PULLUP);
  show("none yet - try them all", false);
}

void loop() {
  for (int i = 0; i < 5; i++)
    if (digitalRead(pins[i]) == LOW) {
      Serial.println(names[i]);
      show(names[i], true);
      while (digitalRead(pins[i]) == LOW) delay(10);
    }
  delay(5);
}
