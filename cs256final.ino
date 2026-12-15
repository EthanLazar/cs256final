#include <SSD1306Wire.h>
#include "Adafruit_NeoPixel.h"
#include <tdr_table.h>
#include <ESP32Servo.h>
#include <VL53L0X.h>
#include <Wire.h>
SSD1306Wire lcd(0x3c, SDA, SCL);

#define TRIG 5
#define ECHO 16

#define BUTTON0 34 // primary extra button for modules
#define BUTTON1 0 // button to change selected module
#define BUTTON2 35 // secondary extra button for modules
#define BUTTON_DEBOUNCE_TIME 100 // in ms

#define ZONE_SELECTION_TIME 4000 // time to select a zone, in ms

#define RING_PIN 25
#define RING_TIME 250 // time that one color on the ring shows, in ms

#define TOUCH_THRESHOLD 25
#define NUM_TOUCH_PINS 7
#define CHORD_SELECTION_TIME 4000 // time to select chord, in ms
#define POTENTIOMETER_SELECTION_TIME 5000 // time to hold the correct potentiometer value, in ms

#define TIME 600000 // amount of time for timer, in ms
#define TOTAL_STRIKES 3 // how many strikes is a loss

#define TEMP_POWER 2
#define TEMP_INPUT A10

#define POT A0
#define PHOTOPOWER 23
#define PHOTOOUTPUT A19
#define PHOTO_READ_COUNT 8

#define SPRITE_WIDTH 3
#define SERVO 23
#define MAZE_START_X 20
#define MAZE_START_Y 20
#define MAZE_SIZE 20 
#define NUM_SQUARES 5
#define SERVO_SELECTION_TIME 5000

#define RED 0xFF0000
#define GREEN 0x00FF00
#define BLUE 0x0000FF
#define PURPLE 0xFF00FF
#define TEAL 0x00FFFF
#define YELLOW 0xFFFF00

enum class tempUnit {
  Delisle,
  Romer,
  Rankine,
  Reaumur
};

enum class module {
  module1,
  module2,
  module3,
  module4,
  module5,
  module6
};

int modulesWon = 0;

Adafruit_NeoPixel ring = Adafruit_NeoPixel(16, RING_PIN, NEO_GRB + NEO_KHZ800); // 16 LEDs

int ringColors[15];

const int touchPins[] = {T3, T4, T5, T6, T7, T8, T9};

String prevChord = "";

module activeModule = (module)0;

Servo pointer; 


void setup() {
  randomSeed(analogRead(A17)); // sample analog pin as random seed
  pinMode(BUTTON0, INPUT_PULLUP); // set up button0
  pinMode(BUTTON1, INPUT_PULLUP); // set up button1
  pinMode(BUTTON2, INPUT_PULLUP); // set up button2
  pinMode(TRIG, OUTPUT); // set up distance sensor pins
  pinMode(ECHO, INPUT);
  digitalWrite(TRIG, LOW);
  pinMode(TEMP_POWER, OUTPUT);
  lcd.init();
  lcd.flipScreenVertically();
  lcd.setFont(ArialMT_Plain_16);

  ring.begin();
  ring.setBrightness(64); // should not be abrasively bright
  ring.clear(); // clear all pixels
  ring.show();

  pointer.attach(SERVO);

  // Serial.begin(115200);

  setupDistanceModule();

  setupRingModule();

  setupTempModule();
  // for(int i = 0; i < 15; i++){ // placeholder
  //   switch(i % 3){
  //     case 0:
  //       ringColors[i] = 0xFF0000;
  //       break;
  //     case 1:
  //       ringColors[i] = 0x00FF00;
  //       break;
  //     default:
  //       ringColors[i] = 0x0000FF;
  //   }
  // }
}

unsigned long lastStrikeTime = 0;
unsigned long gameTimeUntilLastStrike = 0;
int strikes = 0;

void strike(){
  gameTimeUntilLastStrike = getTimer();
  lastStrikeTime = millis();
  strikes++;
}


int photoUncoveredReading = 0;
bool photoModuleCompleted = false;
bool photoModuleFailed = false;

void initializePhotoresistor() {
  pinMode(PHOTOPOWER, OUTPUT);
  digitalWrite(PHOTOPOWER, HIGH);
  pinMode(PHOTOOUTPUT, INPUT);
  delay(10);

  photoUncoveredReading = 0;
  for (int i = 0; i < PHOTO_READ_COUNT; i++) {
    photoUncoveredReading += analogRead(PHOTOOUTPUT);
  }
  photoUncoveredReading /= PHOTO_READ_COUNT;
}

bool isPhotoresistorCovered() {
  int reading = 0;
  for (int i = 0; i < PHOTO_READ_COUNT; i++) {
    reading += analogRead(PHOTOOUTPUT);
  }
  reading /= PHOTO_READ_COUNT;

  int threshold = photoUncoveredReading / 5;
  if (threshold < 100) {
    threshold = 100;
  }

  int difference = reading > photoUncoveredReading
    ? reading - photoUncoveredReading
    : photoUncoveredReading - reading;
  return difference >= threshold;
}

void runPhotoModule(unsigned long gameTime) {
  static bool initialized = false;
  static bool covered = false;
  static bool completed = false;
  static int requiredSeconds = 0;
  static unsigned long coveredSince = 0;

  if(!initialized){
    initializePhotoresistor();
    requiredSeconds = ((TIME - gameTime) / 1000) % 10;
    initialized = true;
  }

  String targetText = "Cover for ";
  targetText += requiredSeconds;
  targetText += " sec";
  lcd.drawString(0, 0, targetText);

  if(completed){
    photoModuleCompleted = true;
    lcd.drawString(0, 20, "module won!");
    return;
  }

  if(isPhotoresistorCovered()){
    if(!covered){
      coveredSince = millis();
      covered = true;
    }
    lcd.drawString(0, 20, "Release to check");
  }else if(covered){
    unsigned long coveredDuration = millis() - coveredSince;
    unsigned long targetDuration = (unsigned long)requiredSeconds * 1000UL;
    unsigned long minimumDuration = targetDuration > 3000UL ? targetDuration - 3000UL : 0;
    covered = false;
    if(coveredDuration >= minimumDuration && coveredDuration <= targetDuration + 3000UL){
      completed = true;
      modulesWon++;
      lcd.drawString(0, 20, "module won!");
    }else{
      // strike();
      lcd.drawString(0, 20, "Strike!");
    }
  }else{
    lcd.drawString(0, 20, "Cover sensor");
  }
}


String correctChord;

void setupRingModule(){
  for(int i = 0; i < 13; i++){
    ringColors[i] = 0;
  }
  ringColors[13] = 1;
  ringColors[14] = 1;
  bool freeNotes[] = {true, true, true, true, true, true, true};
  int correctNotes[3] = {10, 10, 10};
  for(int i = 0; i < 3; i++){
    int j = getRandomTrueIndex(freeNotes, 7);
    freeNotes[j] = false;
    for(int k = 0; k < 3; k++){ // add note to correctNotes in sorted order
      if(j < correctNotes[k]){
        for(int l = 2; l > k; l--){
          correctNotes[l] = correctNotes[l - 1];
        }
        correctNotes[k] = j;
        break;
      }
    }
    int k = getRandomZeroIndex(ringColors, 15);
    // Serial.println(k);
    if(k + 3 < 15 && ringColors[k + 3] == 0){
      ringColors[k + 3] = 1;
    }
    if(i == 0){
      if(k + 7 < 15 && ringColors[k + 7] == 0){
        ringColors[k + 7] = 1;
      }
      if(k - 7 >= 0 && ringColors[k - 7] == 0){
        ringColors[k - 7] = 1;
      }
    }
    for(int l = k - 3; l < k; l++){
      if(l >= 0 && ringColors[l] == 0){
        ringColors[l] = 1;
      }
    }
    switch(j){
      case 0:
        ringColors[k] = PURPLE;
        ringColors[k + 1] = BLUE;
        ringColors[k + 2] = YELLOW;
        break;
      case 1:
        ringColors[k] = YELLOW;
        ringColors[k + 1] = RED;
        ringColors[k + 2] = BLUE;
        break;
      case 2:
        ringColors[k] = BLUE;
        ringColors[k + 1] = TEAL;
        ringColors[k + 2] = PURPLE;
        break;
      case 3:
        ringColors[k] = GREEN;
        ringColors[k + 1] = RED;
        ringColors[k + 2] = YELLOW;
        break;
      case 4:
        ringColors[k] = PURPLE;
        ringColors[k + 1] = YELLOW;
        ringColors[k + 2] = GREEN;
        break;
      case 5:
        ringColors[k] = TEAL;
        ringColors[k + 1] = GREEN;
        ringColors[k + 2] = RED;
        break;
      case 6:
        ringColors[k] = GREEN;
        ringColors[k + 1] = TEAL;
        ringColors[k + 2] = TEAL;
        break;
    }
  }
  correctChord = "";
  for(int i = 0; i < 3; i++){
    correctChord += correctNotes[i];
  }
  for(int i = 0; i < 15; i++){
    if(ringColors[i] == 0 || ringColors[i] == 1){
      int disallowedColors[] = {0, 0, 0, 0, 0, 0};
      if(i != 0){
        switch(ringColors[i - 1]){
          case RED:
            addUnique(disallowedColors, BLUE, 6);
            addUnique(disallowedColors, YELLOW, 6);
            break;
          case GREEN:
            addUnique(disallowedColors, RED, 6);
            addUnique(disallowedColors, TEAL, 6);
            break;
          case BLUE:
            addUnique(disallowedColors, YELLOW, 6);
            addUnique(disallowedColors, TEAL, 6);
            break;
          case YELLOW:
            addUnique(disallowedColors, RED, 6);
            addUnique(disallowedColors, GREEN, 6);
            break;
          case PURPLE:
            addUnique(disallowedColors, BLUE, 6);
            addUnique(disallowedColors, YELLOW, 6);
            break;
          case TEAL:
            addUnique(disallowedColors, PURPLE, 6);
            addUnique(disallowedColors, GREEN, 6);
            addUnique(disallowedColors, TEAL, 6);
            break;
        }
      }
      if(i != 14){
        switch(ringColors[i + 1]){
          case RED:
            addUnique(disallowedColors, YELLOW, 6);
            addUnique(disallowedColors, GREEN, 6);
            break;
          case GREEN:
            addUnique(disallowedColors, YELLOW, 6);
            addUnique(disallowedColors, TEAL, 6);
            break;
          case BLUE:
            addUnique(disallowedColors, PURPLE, 6);
            addUnique(disallowedColors, RED, 6);
            break;
          case YELLOW:
            addUnique(disallowedColors, BLUE, 6);
            addUnique(disallowedColors, RED, 6);
            addUnique(disallowedColors, PURPLE, 6);
            break;
          case PURPLE:
            addUnique(disallowedColors, TEAL, 6);
            break;
          case TEAL:
            addUnique(disallowedColors, BLUE, 6);
            addUnique(disallowedColors, TEAL, 6);
            break;
        }
      }
      // {RED, GREEN, BLUE, YELLOW, PURPLE, TEAL}
      int allowedIndices[] = {0, 1, 2, 3, 4, 5};
      int allowedIndicesLen = 6;
      for(int j = 0; j < 6 && disallowedColors[j] != 0; j++){
        int colorIndex;
        switch(disallowedColors[j]){
          case RED:
            colorIndex = 0;
            break;
          case GREEN:
            colorIndex = 1;
            break;
          case BLUE:
            colorIndex = 2;
            break;
          case YELLOW:
            colorIndex = 3;
            break;
          case PURPLE:
            colorIndex = 4;
            break;
          case TEAL:
            colorIndex = 5;
            break;
        }
        if(removeUnique(allowedIndices, allowedIndicesLen, colorIndex)){
          allowedIndicesLen--;
        }
      }
      ringColors[i] = ((int[]){RED, GREEN, BLUE, YELLOW, PURPLE, TEAL})[allowedIndices[random(allowedIndicesLen)]];
    }
  }
}

bool addUnique(int list[], int len, int item){ // only adds if not in list, zero is empty space, returns if added
  for(int i = 0; i < len; i++){
    if(list[i] == 0){
      list[i] = item;
      return true;
    }else if(list[i] == item){
      return false;
    }
  }
  return false;
}

bool removeUnique(int list[], int len, int item){ // returns if successfully removed
  for(int i = 0; i < len; i++){
    if(list[i] == item){
      for(int j = i; j < len - 1; j++){
        list[j] = list[j + 1];
      }
      list[len - 1] = 0;
      return true;
    }
  }
  return false;
}

int correctZone;
String zoneHints[6];

void setupDistanceModule(){
  correctZone = random(6);
  for(int i = 0; i < 6; i++){
    zoneHints[i] = "";
  }
  bool correctZoneInFirstThree = correctZone <= 2;
  zoneHints[random(6)] = correctZoneInFirstThree ? "SHORT" : "SHORTER";
  for(int targetZone = correctZoneInFirstThree ? 2 : 3; 0 <= targetZone && targetZone <= 5; targetZone += correctZoneInFirstThree ? -1 : 1){ // target a zone to be eliminated from possibility
    if(targetZone == correctZone){
      continue;
    }
    if(targetZone == 0 && randomChance(1, 2)){
      zoneHints[getRandomEmptyIndex(zoneHints, 6)] = "FUR";
    }else if(targetZone == 5 && randomChance(1, 2)){
      zoneHints[getRandomEmptyIndex(zoneHints, 6)] = "FAR";
    }else{
      bool freeSpaces[3] = {false, false, false}; // are target index and adjacent indices empty
      int numFreeSpaces = 0;
      if(zoneHints[targetZone].equals("")){
        freeSpaces[1] = true;
        numFreeSpaces++;
      }
      if(targetZone != 0 && zoneHints[targetZone - 1].equals("")){
        freeSpaces[0] = true;
        numFreeSpaces++;
      }
      if(targetZone != 5 && zoneHints[targetZone + 1].equals("")){
        freeSpaces[2] = true;
        numFreeSpaces++;
      }
      if(numFreeSpaces == 0){
        if(targetZone == 0){
          zoneHints[getRandomEmptyIndex(zoneHints, 6)] = "FUR";
        }else if(targetZone == 5){
          zoneHints[getRandomEmptyIndex(zoneHints, 6)] = "FAR";
        }else{
          setupDistanceModule(); // fully restart setup, should not ever happen but who knows
          return;
        }
      }else{
        int roll = random(numFreeSpaces);
        int i = -1;
        while(roll >= 0){
          i++;
          if(freeSpaces[i]){
            roll--;
          }
        }
        switch(i){
          case 0:
            zoneHints[targetZone - 1] = "FURTHER";
            break;
          case 1:
            zoneHints[targetZone] = "JACKPOT";
            break;
          case 2:
            zoneHints[targetZone + 1] = "FARTHER";
            break;
        }
      }
    }
  }
  for(int i = 0; i < 6; i++){ // fill nonessential hint slots with random hints that do not matter
    if(!zoneHints[i].equals("")){
      continue;
    }
    if(i != 5 && zoneHints[i + 1].equals("") && randomChance(4, 5)){
      int offset = random(2);
      zoneHints[i + offset] = offset == 0 ? "LONGER" : "LONG";
      zoneHints[i + 1 - offset] = randomChance(3, 5) ? ((String[]){"SHORT", "SHORTER"})[random(2)] : (randomChance(1, 2) ? ((String[]){"FAR", "FUR"})[random(2)] : ((String[]){"FURTHER", "JACKPOT", "FARTHER"})[random(3)]);
      i++;
    }else{
      switch(i - correctZone){
        case 0:
          zoneHints[i] = randomChance(1, 2) ? "FURTHER" : "FARTHER";
          break;
        case 1:
          zoneHints[i] = randomChance(1,2) ? "JACKPOT" : "FARTHER";
          break;
        case -1:
          zoneHints[i] = randomChance(1, 2) ? "JACKPOT" : "FURTHER";
          break;
        default:
          String choices[] = {"FURTHER", "JACKPOT", "FARTHER"};
          zoneHints[i] = choices[random(3)];
          break;
      }
    }
  }
}

int getRandomEmptyIndex(String arr[], int len){
  int emptyIndices[len];
  int count = 0;

  for(int i = 0; i < len; i++){
    if(arr[i].equals("")){
      emptyIndices[count++] = i;
    }
  }

  return count > 0 ? emptyIndices[random(count)] : -1;
}

int getRandomTrueIndex(bool arr[], int len){
  int trueIndices[len];
  int count = 0;

  for(int i = 0; i < len; i++){
    if(arr[i]){
      trueIndices[count++] = i;
    }
  }

  return count > 0 ? trueIndices[random(count)] : -1;
}

int getRandomZeroIndex(int arr[], int len){
  int zeroIndices[len];
  int count = 0;

  for(int i = 0; i < len; i++){
    if(arr[i] == 0){
      zeroIndices[count++] = i;
    }
  }

  return count > 0 ? zeroIndices[random(count)] : -1;
}

bool randomChance(int num, int denom){ // random num/denom chance to succeed
  return random(denom) < num;
}

tempUnit temp_unit = (tempUnit)random(4);

double convertToUnit(double temp_c) {
  double temp_u;
  switch (temp_unit)
  {
  case tempUnit::Delisle:
    temp_u = (100-temp_c) * (3.0/2.0);
    break;

  case tempUnit::Romer:
    temp_u = temp_c*(21.0/40.0)+7.5;
    break;

  case tempUnit::Rankine:
    temp_u = ((9.0/5.0)*temp_c)+491.67;
    break;
  
  case tempUnit::Reaumur:
    temp_u = temp_c * (4.0/5.0);
    break;
  }
  return temp_u;
}

double temp;
double base_temp;

double temp_table[2] = {2, 4};

int temp_unit_indices[4][3] = {
  {1, 2, 13}, //delisle
  {3, 8, 11}, //romer
  {12, 15, 7},//rankine
  {4, 5, 6}   //reaumur
};

int temp_unit_colors[4] = {RED, PURPLE, TEAL, BLUE};

double temp_change = 0;
double temp_lower_bound;
double temp_upper_bound;

void setupTempModule() {
  bool appears = false;
  for(int i = 0; i < 3; i++) {
    if(ringColors[temp_unit_indices[(int)temp_unit][i]-1] == temp_unit_colors[(int)temp_unit]){
      appears = true;
    }
  }

  temp_change = temp_table[appears];
  double base_resistance = getTDR();
  base_temp = getTemperature(base_resistance);
  temp = base_temp;
  temp_lower_bound = base_temp + temp_change;
  temp_upper_bound = base_temp + temp_change + 1.0;
}

unsigned long button_timeouts[] = {0, 0, 0};
int prevs[] = {0, 0, 0};
int currs[] = {0, 0, 0};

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
  return getDistZone(readDistance());
}

int getDistZone(float dist){ // average of last few medians, returns distance zone
  distq1[dqi1] = dist;
  dqi1 = (dqi1 + 1) % DISTQ1LEN;
  distq2[dqi2] = getMedian(distq1, DISTQ1LEN);
  dqi2 = (dqi2 + 1) % DISTQ2LEN;
  return max(0, min((int)(getAverage(distq2, DISTQ2LEN) / 10), 5));
}

unsigned long getTimer(){ // returns amount of game time elapsed, in ms
  return gameTimeUntilLastStrike + (unsigned long)((millis() - lastStrikeTime) * getTimerFactor());
}

float getTimerFactor(){
  switch(strikes){
    case 1:
      return 1.5f;
    case 2:
      return 2.0f;
    default:
      return 1.0f;
  }
}

bool temp_check = false;
bool temp_module_completed = false;

int temp_timeout = 0;
int temp_delay = 500;

#define K 10
// Return analog voltage in millivolt
double readMillivolt() {
  digitalWrite(TEMP_POWER, HIGH); // power on
  delay(1); // delay slightly for voltage to stablize
  double avg = 0.0;
  for(byte i=0;i<K;i++) {
    avg += analogReadMilliVolts(TEMP_INPUT); // read K times and take average
  }
  digitalWrite(TEMP_POWER, LOW); // power off
  return avg/K;
}

unsigned long getTDR() {
  double mv = readMillivolt();
  //Vcc = 3.3V, Vout = mv, R1 = 100K, R2 = TDR
  long R2 = 100000/(3.3/(mv/1000)-1);
  return R2;
}

double getTemperature(unsigned long tdr) {
  int upperBound = NUMBER_TABLE_ELEMENTS-1;
  int lowerBound = 0;
  while(upperBound >= lowerBound){
    int middle = (lowerBound + upperBound) / 2;
    if(tdr_table[middle][0] == tdr){
      return tdr_table[middle][1];
    }
    if(tdr_table[middle][0] < tdr){
      lowerBound = middle+1;
    }
    else{
      upperBound = middle-1;
    }
  }

  double interp = (double)(tdr - tdr_table[upperBound][0]) * 
    (double)(tdr_table[lowerBound][1] - tdr_table[upperBound][1]) /
    (double)(tdr_table[lowerBound][0] - tdr_table[upperBound][0]) +
    tdr_table[upperBound][1];
  return interp;
}

void runTempModule(){
  String text = "Temp: ";
  text += convertToUnit(temp);
  //text += "°C";
  lcd.drawString(0, 20, text); //put this wherever it fits into the overall screen
                                 // the buffer isn't cleared, so this will add it onto the rest of the screen
  if(temp_module_completed) {
    lcd.drawString(0, 40, "Module Complete");
  }
  
  if(millis() > temp_timeout){
    // display temperature value  
    unsigned long tdr = getTDR();
    
    temp = getTemperature(tdr);
    
    if(temp_check && !temp_module_completed) {
      if(temp > temp_lower_bound && temp < temp_upper_bound){
        //lcd.drawString(0, 50, "Module Complete");
        //do module completed things here
        modulesWon++;
        temp_module_completed = true;
      }
      else{
        //lcd.drawString(0, 50, "Module Failed");
        //do module failed things here
        strike();
        temp_check = false;
      }
    }

    temp_timeout = millis() + temp_delay;
  }
}

int x=MAZE_START_X + MAZE_SIZE/2 - SPRITE_WIDTH/2, y=MAZE_START_Y + MAZE_SIZE/2 - SPRITE_WIDTH/2;

int jump_table[4][NUM_SQUARES-1] = {
  {0, 1, 1, 0},
  {1, 0, 1, 1},
  {0, 1, 1, 0},
  {1, 1, 0, 1}
};

int sprite_square = 0;

int position = 4;
int last_position = 0;
unsigned long timeEnteredServo = 0;

void tryMove() {
  if(jump_table[4-position][sprite_square] == 0) {
    sprite_square++;
    x += MAZE_SIZE;
    lcd.display();
  }
  else {
    //lcd.drawString(60, 50, "module failed");
    strike();
    sprite_square = 0;
    x = MAZE_START_X + MAZE_SIZE/2 - SPRITE_WIDTH/2;
    lcd.display();
  }
}

void drawMaze() {
  for(int i = 0; i < NUM_SQUARES; i++) {
    lcd.drawRect(MAZE_START_X + i*MAZE_SIZE, MAZE_START_Y, MAZE_SIZE, MAZE_SIZE);
  } 
  lcd.fillRect(x, y, SPRITE_WIDTH, SPRITE_WIDTH);
}

bool servo_module_complete = false;

void runServoModule() {
  if(!servo_module_complete) {
    int percent_done = (int)(100.0f * (millis() - timeEnteredServo) / SERVO_SELECTION_TIME);
    lcd.drawProgressBar(0, 40, 100, 20, percent_done);
    lcd.display();
    if(percent_done >= 100) {
      timeEnteredServo = millis();
      tryMove();
      if(sprite_square == NUM_SQUARES-1){
        modulesWon++;
      }
    }
  }
  else{
    lcd.drawString(60, 50, "module won!");
  }
}

int prevZone = 0;
unsigned long timeEnteredZone = 0;
bool distModuleWon = false;

bool button0_pressed;
bool button1_pressed;
bool button2_pressed;

void runDistModule(){
  if(distModuleWon){
    lcd.drawString(0, 0, "Module Complete");
  }else{
    float rawDist = readDistance();
    int zone = getDistZone(rawDist);
    if(zone != prevZone){
      timeEnteredZone = millis();
    }else if(millis() - timeEnteredZone >= ZONE_SELECTION_TIME){
      if(zone == correctZone){
        distModuleWon = true;
        modulesWon++;
      }else{
        timeEnteredZone = millis();
        strike();
      }
    }
    prevZone = zone;
    String text = "Zone: ";
    text += zone;
    lcd.drawString(0, 0, text);
    lcd.drawString(0, 20, zoneHints[zone]);
    lcd.drawProgressBar(0, 40, 100, 20, (int)(100.0f * (millis() - timeEnteredZone) / ZONE_SELECTION_TIME));
  }
}

unsigned long timeEnteredChord = 0;
bool ringModuleWon = false;

void runRingDisplay(){
  ring.clear();
  int i = (int)(millis() / (float)RING_TIME) % 15;
  ring.setPixelColor(i + 1, ringColors[i]);
  // for(int i = 0; i < 15; i++){
  //   ring.setPixelColor(i + 1, ringColors[i]);
  // }
  ring.show();
}

void runRingModule(){
  if(ringModuleWon){
    lcd.drawString(0, 0, "Module Complete");
  }else{
    String chord = "";
    for(int j = 0; j < NUM_TOUCH_PINS; j++){
      if(touchRead(touchPins[j]) < TOUCH_THRESHOLD){
        chord += j;
      }
    }
    if(!chord.equals(prevChord)){
      timeEnteredChord = millis();
    }else if(!chord.equals("") && millis() - timeEnteredChord >= CHORD_SELECTION_TIME){
      if(chord.equals(correctChord)){
        ringModuleWon = true;
        modulesWon++;
      }else{
        timeEnteredChord = millis();
        strike();
      }
    }
    prevChord = chord;
    lcd.drawString(0, 0, chord);
    if(!chord.equals("")){
      lcd.drawProgressBar(0, 40, 100, 20, (int)(100.0f * (millis() - timeEnteredChord) / CHORD_SELECTION_TIME));
    }
  }
}

int currentPot;
int correctPot;
void setupPotentiometerModule(){
  int pot = analogRead(POT);
  currentPot = pot / 256;
  correctPot = random(16);
  while(currentPot == correctPot){
    correctPot = random(16);
  }
}

bool pot_module_completed = false;
void runPotentiometerModule(){
  static bool initialized = false;
  static bool matching = false;
  static unsigned long matchingSince = 0;

  if(!initialized){
    setupPotentiometerModule();
    initialized = true;
  }

  currentPot = (int) analogRead(POT) / 256.0;
  char targetLetter;
  switch(correctPot){
    case 0: targetLetter = 'a'; break;
    case 1: targetLetter = 'b'; break;
    case 2: targetLetter = 'c'; break;
    case 3: targetLetter = 'd'; break;
    case 4: targetLetter = 'e'; break;
    case 5: targetLetter = 'f'; break;
    case 6: targetLetter = 'g'; break;
    case 7: targetLetter = 'h'; break;
    case 8: targetLetter = 'i'; break;
    case 9: targetLetter = 'j'; break;
    case 10: targetLetter = 'k'; break;
    case 11: targetLetter = 'l'; break;
    case 12: targetLetter = 'm'; break;
    case 13: targetLetter = 'n'; break;
    case 14: targetLetter = 'o'; break;
    case 15: targetLetter = 'p'; break;
    default: targetLetter = '?'; break;
  }
  String targetText = "Target: ";
  targetText += targetLetter;
  String currentText = "Current: ";
  currentText += currentPot;
  lcd.drawString(0, 0, targetText);
  lcd.drawString(0, 20, currentText);

  if(pot_module_completed){
    lcd.drawString(60, 50, "module won!");
    lcd.display();
    return;
  }

  if(currentPot == correctPot){
    if(!matching){
      matchingSince = millis();
      matching = true;
    }else if(millis() - matchingSince >= POTENTIOMETER_SELECTION_TIME){
      pot_module_completed = true;
      modulesWon++;
      lcd.drawString(60, 50, "module won!");
      lcd.display();
    }
  }else{
    matching = false;
  }
}

void drawTimer(unsigned long gameTime){
  unsigned long gameTimeLeft = TIME - gameTime;
  int minsLeft = gameTimeLeft / 60000;
  int secsOnTimer = (gameTimeLeft / 1000) % 60;
  String colonText = secsOnTimer < 10 ? ":0" : ":";
  String strikeText;
  switch(strikes){
    case 1:
      strikeText = " X";
      break;
    case 2:
      strikeText = " XX";
      break;
    default:
      strikeText = "";
      break;
  }
  lcd.drawString(70, 40, minsLeft + colonText + secsOnTimer + strikeText);
}

void drawLossScreen(){
  lcd.drawString(0, 0, "You lost!");
  ring.clear();
}

bool buttonIsPressed(int i){ // handles debounce
  if(prevs[i] == 1 && currs[i] == 0 && millis() > button_timeouts[i]){
    button_timeouts[i] = millis() + BUTTON_DEBOUNCE_TIME;
    return true;
  }else{
    return false;
  }
}

void loop() {
  if(modulesWon == 5){
    ring.clear();
    ring.show();
    lcd.clear();
    lcd.drawString(0, 0, "YOU WON!");
    lcd.display();
  }else{
    currs[0] = digitalRead(BUTTON0);
    currs[1] = digitalRead(BUTTON1);
    currs[2] = digitalRead(BUTTON2);
    // Serial.println(getTimer());
    unsigned long gameTime = getTimer(); // in ms
    lcd.clear();
    if(strikes == TOTAL_STRIKES || gameTime >= TIME){
      drawLossScreen();
    }else{
      if(buttonIsPressed(1)) {
        timeEnteredZone = millis();
        timeEnteredChord = millis();
        timeEnteredServo = millis();
        activeModule = (module)(((int)activeModule + 1)%6);
        if(activeModule == module::module5) { //setup for entering module 5
          drawMaze();
        }
      }
      if(buttonIsPressed(0)){
        if(activeModule == module::module5 && position < 4){
          position++;
        }
      }
      if(buttonIsPressed(2)){
        if(activeModule == module::module5 && position > 1){
          position--;
        }
        if(activeModule == module::module2){
          temp_check = true;
        }
      }
      if(position != last_position){
        last_position = position;
        pointer.write(position * 36);
      }

      String text = "";
      text += (int)activeModule + 1;
      text += "/6";
      lcd.drawString(100, 0, text);

      drawTimer(gameTime);
      runRingDisplay();

      if(activeModule == module::module1){
        runPotentiometerModule();
      }else if(activeModule == module::module2){
        runTempModule();
      }else if(activeModule == module::module3){ //runs if ultrasonic distance sensor module is active
        runDistModule();
      }else if(activeModule == module::module4) {
        runRingModule();
      }else if(activeModule == module::module5) {
        drawMaze();
        runServoModule();
      } else if(activeModule == module::module6) {
        runPhotoModule(gameTime);
      }

      // if(buttonIsPressed(2)){
      //   strike();
      // }
    }
    lcd.display();
    ring.show();
    prevs[0] = currs[0];
    prevs[1] = currs[1];
    prevs[2] = currs[2];
  }
}
