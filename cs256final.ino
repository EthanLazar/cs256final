#include <SSD1306Wire.h>
#include "Adafruit_NeoPixel.h"
SSD1306Wire lcd(0x3c, SDA, SCL);

#define TRIG 5
#define ECHO 16

#define BUTTON 0 // button to change selected module
#define BUTTON_DEBOUNCE_TIME 500 // in ms

#define ZONE_SELECTION_TIME 4000 // time to select a zone, in ms

#define RING_PIN 25
#define RING_TIME 250 // time that one color on the ring shows, in ms

#define TOUCH_THRESHOLD 25
#define NUM_TOUCH_PINS 8
#define CHORD_SELECTION_TIME 4000 // time to select chord, in ms

Adafruit_NeoPixel ring = Adafruit_NeoPixel(16, RING_PIN, NEO_GRB + NEO_KHZ800); // 16 LEDs

int ringColors[15];

const int touchPins[] = {T0, T3, T4, T5, T6, T7, T8, T9};

String prevChord = "";

unsigned long lastButtonTime = 0;

void setup() {
  pinMode(BUTTON, INPUT_PULLUP); // set up button
  pinMode(TRIG, OUTPUT); // set up distance sensor pins
  pinMode(ECHO, INPUT);
  digitalWrite(TRIG, LOW);
  lcd.init();
  lcd.flipScreenVertically();
  lcd.setFont(ArialMT_Plain_16);

  ring.begin();
  ring.setBrightness(64); // should not be abrasively bright
  ring.clear(); // clear all pixels
  ring.show();

  // Serial.begin(115200);

  for(int i = 0; i < 15; i++){ // placeholder
    switch(i % 3){
      case 0:
        ringColors[i] = 0xFF0000;
        break;
      case 1:
        ringColors[i] = 0x00FF00;
        break;
      default:
        ringColors[i] = 0x0000FF;
    }
  }
}

// maybe redo readDistance() as non-blocking?

// read distance sensor, return in units of centimeters
float readDistance() {
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10); // 10us pulse to start sensing
  digitalWrite(TRIG, LOW);
  unsigned long timeout=micros()+26233L; // timeout to prevent infinite loop
  while((digitalRead(ECHO)==LOW)&&(micros()<timeout));
  unsigned long start_time = micros();
  timeout=start_time+26233L;
  while((digitalRead(ECHO)==HIGH)&&(micros()<timeout));
  unsigned long lapse = micros() - start_time;
  return lapse*0.01716f;
}


// #define DIST_HIGH
// #define DIST_PARTITIONS
#define DISTQ1LEN 7
#define DISTQ2LEN 7
float distq1[DISTQ1LEN]; // distance queue 1, stores last three raw ditance readings
float distq2[DISTQ2LEN]; // distance queue 2, stores last three median distance readings
int dqi1 = 0;
int dqi2 = 0;

float getMedian(float a[], int len){ // not optimized for lengthy arrays
  float sorted[len];
  for(int i = 0; i < len; i++){
    sorted[i] = a[i];
    for(int j = i; j > 0; j--){
      if(sorted[j - 1] > sorted[j]){
        float temp = sorted[j - 1];
        sorted[j - 1] = sorted[j];
        sorted[j] = temp;
      }else{
        break;
      }
    }
  }
  return sorted[len / 2];
}

float getAverage(float a[], int len){
  float sum = 0;
  for(int i = 0; i < len; i++){
    sum += a[i];
  }
  return sum / len;
}

int getDistZone(){
  getDistZone(readDistance());
}

int getDistZone(float dist){ // average of last few medians, returns distance zone
  distq1[dqi1] = dist;
  dqi1 = (dqi1 + 1) % DISTQ1LEN;
  distq2[dqi2] = getMedian(distq1, DISTQ1LEN);
  dqi2 = (dqi2 + 1) % DISTQ2LEN;
  // String text = "";
  // for (int i = 0; i < DISTQ1LEN; i++) {
  //   text += String(distq1[i]);
  //   text += " ";
  // }
  // for (int i = 0; i < DISTQ2LEN; i++) {
  //   text += String(distq2[i]);
  //   text += " ";
  // }
  // Serial.println(text);
  return (int)(getAverage(distq2, DISTQ2LEN) / 10);
}

int prevZone = 0;
unsigned long timeEnteredZone = 0;
bool zoneSelected = false;

bool distanceModuleSelected = false;

unsigned long timeEnteredChord = 0;
bool chordSelected = false;

void loop() {
  if(digitalRead(BUTTON) == LOW && millis() >= lastButtonTime + BUTTON_DEBOUNCE_TIME){
    lastButtonTime = millis();
    timeEnteredZone = millis();
    timeEnteredChord = millis();
    distanceModuleSelected = !distanceModuleSelected;
  }

  ring.clear();
  int i = (int)(millis() / (float)RING_TIME) % 15;
  ring.setPixelColor(i + 1, ringColors[i]);
  ring.show();

  if(distanceModuleSelected){
    if(zoneSelected){
      lcd.clear();
      String text = "Selected zone: ";
      text += prevZone;
      lcd.drawString(0, 0, text);
      lcd.display();
    }else{
      float rawDist = readDistance();
      int zone = getDistZone(rawDist);
      zone = max(0, min(zone, 5)); // clamp between 0 and 5, inclusive
      if(zone != prevZone){
        timeEnteredZone = millis();
      }else if(millis() - timeEnteredZone >= ZONE_SELECTION_TIME){
        zoneSelected = true;
        return;
      }
      prevZone = zone;
      lcd.clear();
      String text = "Zone: ";
      text += zone;
      lcd.drawString(0, 0, text);
      text = "Raw: ";
      text += rawDist;
      lcd.drawString(0, 20, text);
      lcd.drawProgressBar(0, 40, 100, 20, (int)(100.0f * (millis() - timeEnteredZone) / ZONE_SELECTION_TIME));
      lcd.display();
    }
  }else{
    if(chordSelected){
      lcd.clear();
      lcd.drawString(0, 0, "Selected chord:");
      lcd.drawString(0, 20, prevChord);
      lcd.display();
    }else{
      lcd.clear();
      String chord = "";
      for(int j = 0; j < NUM_TOUCH_PINS; j++){
        if(touchRead(touchPins[j]) < TOUCH_THRESHOLD){
          chord += j;
        }
      }
      if(!chord.equals(prevChord)){
        timeEnteredChord = millis();
      }else if(!chord.equals("") && millis() - timeEnteredChord >= CHORD_SELECTION_TIME){
        chordSelected = true;
        return;
      }
      prevChord = chord;
      lcd.drawString(0, 0, chord);
      if(!chord.equals("")){
        lcd.drawProgressBar(0, 40, 100, 20, (int)(100.0f * (millis() - timeEnteredChord) / CHORD_SELECTION_TIME));
      }
      lcd.display();
    }
  }
}
