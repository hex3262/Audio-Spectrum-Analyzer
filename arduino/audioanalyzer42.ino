// 42-band audio spectrum analyzer using MSGEQ7 chips configured for 44x11 LED matrix
// https://www.btf-lighting.com/de-intl/products/ws2812b-mini-led-smd-2427-digital-11x44-22x22-digital-flexible-led-panel-screen-individually-addressable-dc5v
// Copyright (c) 2026 by Carsten Emde <ce@ceek.de>
// Licensed under the terms of the MIT license

#include <avr/io.h>
#include <util/delay.h>
#include <Adafruit_NeoPixel.h>
#include <stdint.h>

//#define VERBOSE
//#define LEDTEST
//#define MATRIX44x22
//#define Q2
#define RAINBOW

#ifdef MATRIX44x22
#define ROWS 22
#define ALLROWS 22
#define MATRIXCOLS 22
#define ROW_RED 20
#define ROW_YELLOW 18
#define DECAY_FRAMES 0    // Drop 1 LED every ~50 ms (60 dB/s decay rate)
#define HOLD_FRAMES 4    // ~300 ms hold at ~25 ms/frame
#define DB_PER_LED 1.0    // 1.0 dB/LED = 22 dB range (matches MSGEQ7 stopband!)
#define LOOPDELAY 1
#else
#define ROWS 11
#define ALLROWS 11
#define MATRIXCOLS 11
#define ROW_RED 10
#define ROW_YELLOW 9
#define DECAY_FRAMES 2    // Drop 1 LED every ~50 ms (60 dB/s decay rate)
#define HOLD_FRAMES 12    // ~300 ms hold at ~25 ms/frame
#define DB_PER_LED 2.0    // 2.0 dB/LED = 22 dB range (matches MSGEQ7 stopband!)
#define LOOPDELAY 5
#endif
#define COLUMNS 42
#define ALLCOLUMNS 44
#define LEFTMARGIN ((ALLCOLUMNS - COLUMNS) / 2)
#define DATA_PIN 9
#define STROBE_PIN 2
#define RESET_PIN 7
#define MODE_PIN 4
#define NUMPIXELS ROWS * ALLCOLUMNS
#define MATRIXROWS 44
#define NOISE 135
#define BANDS 7
#define CHIPS (COLUMNS / BANDS)
#define TOTAL_BANDS (CHIPS * BANDS)
#define NOISE_MARGIN 25   // Extra headroom above idle DC offset + filter bleed

struct TopPoint {
  int position;
  int peakpause;
};
struct FilterBand {
  float frequency;
  uint8_t chipID;
  uint8_t bandID;
};
struct colortuple {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

bool mode21Bands;
int rawValues[CHIPS][BANDS];
int sortedDisplay[TOTAL_BANDS];
FilterBand dynamicFilterMap[TOTAL_BANDS];
Adafruit_NeoPixel pixels = Adafruit_NeoPixel(NUMPIXELS, DATA_PIN, NEO_GRB + NEO_KHZ800);
const float baseFrequencies[BANDS] = {63.0, 160.0, 400.0, 1000.0, 2500.0, 6250.0, 16000.0};
int chipTops[CHIPS];
float chipClocks[CHIPS];
uint16_t dbThresholds[ROWS];
TopPoint peaks[COLUMNS];
int noiseFloor[TOTAL_BANDS];

#ifdef RAINBOW
const struct colortuple rainbow[42] = {
 { 114,   1,   0 },  { 101,   9,   0 },  {  92,  15,   0 },  {  85,  20,   0 },  {  79,  25,   0 },  {  75,  30,   0 },  {  70,  34,   0 },
 {  66,  39,   0 },  {  61,  45,   0 },  {  56,  52,   0 },  {  47,  56,   0 },  {  34,  58,   0 },  {  19,  61,   0 },  {   3,  65,   0 },
 {   0,  64,  12 },  {   0,  64,  23 },  {   0,  63,  33 },  {   0,  62,  42 },  {   0,  62,  50 },  {   0,  61,  59 },  {   0,  57,  64 },
 {   0,  53,  68 },  {   0,  49,  73 },  {   0,  45,  79 },  {   0,  41,  85 },  {   0,  36,  95 },  {   0,  29, 110 },  {   0,  18, 144 },
 {   7,   0, 235 },  {  16,   0, 207 },  {  26,   0, 179 },  {  36,   0, 156 },  {  49,   0, 138 },  {  63,   0, 122 },  {  78,   0, 106 },
 {  94,   0,  89 },  {  99,   0,  65 },  { 103,   0,  47 },  { 107,   0,  33 },  { 109,   0,  22 },  { 112,   0,  13 },  { 113,   0,   6 }
};

void setrgb(int row, int column, int *r, int *g, int *b) {
  int rainbowred = rainbow[column].r;
  int rainbowgreen = rainbow[column].g;
  int rainbowblue = rainbow[column].b;

  if (row < ROW_YELLOW) {
    *r = rainbowred;
    *g = rainbowgreen;
    *b = rainbowblue;
  } else if (row >= ROW_YELLOW && row < ROW_RED) {
    *r = 255;
    *g = 255;
    *b = 0;
  } else {
    *r = 255;
    *g = 0;
    *b = 0;
  }
}
#else
void setrgb(int row, int column, int *r, int *g, int *b) {
  if (row < ROW_YELLOW) {
    *r = 0;
    *g = 100;
    *b = 0;
  } else if (row >= ROW_YELLOW && row < ROW_RED) {
    *r = 100;
    *g = 100;
    *b = 0;
  } else {
    *r = 100;
    *g = 0;
    *b = 0;
  }
}
#endif

void sortAnalogValues() {
  int raw;

  for (uint8_t i = 0; i < TOTAL_BANDS; i++) {
    uint8_t sourceChip = dynamicFilterMap[i].chipID;
    uint8_t sourceBand = dynamicFilterMap[i].bandID;
    raw = rawValues[sourceChip][sourceBand];
    if (raw > NOISE)
      sortedDisplay[i] = raw;
    else
      sortedDisplay[i] = 0;
  }
}

int getLEDIndex(uint8_t band, uint8_t row) {
  int physicalBand;

  if (band >= MATRIXROWS || row >= MATRIXCOLS)
    return 0;
 
  if (row % 2 == (row >= 11) ? 1 : 0)
    physicalBand = (COLUMNS - 1) - band + (MATRIXROWS - COLUMNS) - LEFTMARGIN;
  else
    physicalBand = band + LEFTMARGIN;

  return (row * MATRIXROWS) + physicalBand;
}

void updateLEDMatrix() {
  for (uint8_t band = 0; band < COLUMNS; band++) {
    int r, g, b;
    int barHeight = -1; // -1 means column is completely dark (below noise floor)

    // 1. Convert linear ADC value to dB row height using lookup table
    for (uint8_t row = 0; row < ROWS; row++) {
      if (sortedDisplay[band] >= dbThresholds[row]) {
        barHeight = row;
      } else {
        break;
      }
    }

    // 2. Update Peak-Hold Ballistics (Hold + Constant-dB Decay)
    if (barHeight >= peaks[band].position) {
      peaks[band].position = barHeight;
      peaks[band].peakpause = HOLD_FRAMES; // Reset hold timer
    } else if (peaks[band].position >= 0) {
      if (peaks[band].peakpause > 0) {
        peaks[band].peakpause--;           // Still in hold phase
      } else {
        peaks[band].position--;            // Drop 1 row (3 dB)
        peaks[band].peakpause = DECAY_FRAMES; // Wait DECAY_FRAMES before next drop
      }
    }

    // 3. Render Bar + Peak Dot (using matching zone colors via setrgb)
    for (uint8_t row = 0; row < ROWS; row++) {
      int ledID = getLEDIndex(band, row);

      if ((int)row <= barHeight || (row == peaks[band].position && peaks[band].position >= 0)) {
        setrgb(row, band, &r, &g, &b);
        pixels.setPixelColor(ledID, pixels.Color(r, g, b));
      } else {
        pixels.setPixelColor(ledID, pixels.Color(0, 0, 0));
      }
    }
  }
  pixels.show();
}

void setupClocks() {
  pinMode(46, OUTPUT);
  pinMode(6,  OUTPUT);
  pinMode(5,  OUTPUT);
  pinMode(11, OUTPUT);
  pinMode(10, OUTPUT);
  pinMode(13, OUTPUT);

  // 1. Timer 5A on Pin 46
  TCCR5A = _BV(COM5A0);
  TCCR5B = _BV(WGM52) | _BV(CS50);
  chipTops[0] = mode21Bands ? 152: 185;
  OCR5A = chipTops[0];

  // 2. Timer 4A on Pin 6
  TCCR4A = _BV(COM4A0);
  TCCR4B = _BV(WGM42) | _BV(CS40);
  chipTops[1] = mode21Bands ? 152 : 116;
  OCR4A = chipTops[1];

  // 3. Timer 3A on Pin 5
  TCCR3A = _BV(COM3A0);
  TCCR3B = _BV(WGM32) | _BV(CS30);
  chipTops[2] = mode21Bands ? 80 : 85;
  OCR3A = chipTops[2];

  // 4. Timer 1A on Pin 11
  TCCR1A = _BV(COM1A0);
  TCCR1B = _BV(WGM12) | _BV(CS10);
  chipTops[3] = mode21Bands ? 80 : 53;
  OCR1A = chipTops[3];

  // 5. Timer 2A on Pin 10 (8-bit timer)
  TCCR2A = _BV(COM2A0) | _BV(WGM21);
  TCCR2B = _BV(CS20);
  chipTops[4] = mode21Bands ? 43 : 39;
  OCR2A  = chipTops[4];

  // 6. Timer 0A on Pin 13 (8-bit timer)
  TIMSK0 = 0; // Disable Arduino's millis() overflow ISR so zero interrupts fire
  TCCR0A = _BV(COM0A0) | _BV(WGM01);
  TCCR0B = _BV(CS00);
  chipTops[5] = mode21Bands ? 43 : 24;
  OCR0A = chipTops[5];
}

void setup() {
  int index = 0;

  Serial.begin(115200);
  delay(500);
  Serial.println();

  pinMode(MODE_PIN, INPUT_PULLUP);
  mode21Bands = (digitalRead(MODE_PIN) == LOW);

  setupClocks();

  for (uint8_t chip = 0; chip < CHIPS; chip++) {
    chipClocks[chip] = F_CPU / (2.0 * 1.0 * (chipTops[chip] + 1.0));
    for (uint8_t band = 0; band < BANDS; band++) {
      dynamicFilterMap[index].chipID = chip;
      dynamicFilterMap[index].bandID = band;
      dynamicFilterMap[index].frequency = baseFrequencies[band] * (chipClocks[chip] / 165000.0);
      index++;
    }
  }
  
  float maxClean = 1023.0 - (NOISE + NOISE_MARGIN);
  for (uint8_t r = 0; r < ROWS; r++) {
    float db = -((ROWS - 1 - r) * DB_PER_LED);
    dbThresholds[r] = (uint16_t)(maxClean * pow(10.0, db / 20.0));
  }

  // Initialize peaks off-screen
  for (uint8_t c = 0; c < COLUMNS; c++) {
    peaks[c].position = -1;
    peaks[c].peakpause = 0;
  }

  for (int i = 0; i < TOTAL_BANDS - 1; i++) {
    for (int j = 0; j < TOTAL_BANDS - i - 1; j++) {
      if (dynamicFilterMap[j].frequency > dynamicFilterMap[j + 1].frequency) {
        FilterBand temp = dynamicFilterMap[j];
        dynamicFilterMap[j] = dynamicFilterMap[j + 1];
        dynamicFilterMap[j + 1] = temp;
      }
    }
  }

#ifdef VERBOSE
  Serial.print("Mode 21: ");
  Serial.println(mode21Bands ? "YES" : "no");

  Serial.println("Top and frequency values:");
  for (uint8_t chip = 0; chip < CHIPS; chip++) {
    Serial.print("Chip #"); Serial.print(chip);
    Serial.print(", top: "); Serial.print(chipTops[chip]);   
    if (chip) {
      Serial.print(" ("); Serial.print(chipTops[chip] - chipTops[chip-1]); Serial.print(")");
    }
    Serial.print(", freq: "); Serial.print(chipClocks[chip], 2); Serial.println(" Hz");
  }

  Serial.println();
  Serial.println("Sorted filters:");
  for (int i = 0; i < TOTAL_BANDS; i++) {
    Serial.print("Display band "); Serial.print(i);
    Serial.print(": Freq = "); Serial.print(dynamicFilterMap[i].frequency);
    Serial.print(" Hz -> Chip #"); Serial.print(dynamicFilterMap[i].chipID);
    Serial.print(", MSGEQ7 band "); Serial.println(dynamicFilterMap[i].bandID);
  }
#else
  Serial.println("Mid-frequencies per band:");
  Serial.print("[");
  for (int i = 0; i < TOTAL_BANDS; i++) {
    if (i)
      Serial.print(", ");
    Serial.print(dynamicFilterMap[i].frequency);
  }
  Serial.println("]");
  Serial.println("Chip # per band:");
  Serial.print("[");
  for (int i = 0; i < TOTAL_BANDS; i++) {
    if (i)
      Serial.print(", ");
    Serial.print(dynamicFilterMap[i].chipID);
  }
  Serial.println("]");
#endif

  pinMode(STROBE_PIN, OUTPUT);
  pinMode(RESET_PIN, OUTPUT);
  pinMode(DATA_PIN, OUTPUT);
  pixels.setBrightness(10); // set Brightness
  pixels.begin();
  pinMode(STROBE_PIN, OUTPUT);
  pinMode(RESET_PIN, OUTPUT);
#ifdef LEDTEST
  for (int i = 0; i < NUMPIXELS; i++) {
    uint8_t colno;
    if (((i / ALLCOLUMNS) % 2) == (i >= (ALLCOLUMNS * 11) ? 0 : 1))
      colno = (i % ALLCOLUMNS);
    else
      colno = (ALLCOLUMNS - 1) - (i % ALLCOLUMNS);
    if (colno == 0 || colno == ALLCOLUMNS - 1) {
      pixels.setPixelColor(i, pixels.Color(100, 100, 100));
    } else {
      colno -= LEFTMARGIN;
      pixels.setPixelColor(i, pixels.Color(rainbow[colno].r, rainbow[colno].g, rainbow[colno].b));
    }
  }
  pixels.show();
  _delay_ms(2000);
  pixels.clear();
  pixels.show();
#endif
}

void loop() {
  digitalWrite(RESET_PIN, HIGH);
  _delay_us(25);
  digitalWrite(RESET_PIN, LOW);
   _delay_us(300);

  if (mode21Bands) {
    for (uint8_t band = 0; band < BANDS; band++) {
      uint32_t chip0, chip1, chip2, chip3, chip4, chip5;
      digitalWrite(STROBE_PIN, LOW);
      _delay_us(150);
      chip0 = analogRead(A0);
      chip1 = analogRead(A1);
      chip2 = analogRead(A2);
      chip3 = analogRead(A3);
      chip4 = analogRead(A4);
      chip5 = analogRead(A5);
#ifdef Q2
      rawValues[0][band] = rawValues[1][band] = (chip0 * chip1) / 700;
      rawValues[2][band] = rawValues[3][band] = (chip2 * chip3) / 700;
      rawValues[4][band] = rawValues[5][band] = (chip4 * chip5) / 700;
#else
      rawValues[0][band] = rawValues[1][band] = (chip0 + chip1) / 2;
      rawValues[2][band] = rawValues[3][band] = (chip2 + chip3) / 2;
      rawValues[4][band] = rawValues[5][band] = (chip4 + chip5) / 2;
#endif
      digitalWrite(STROBE_PIN, HIGH);
      _delay_us(80);
    }
  } else {
    for (uint8_t band = 0; band < BANDS; band++) {
#ifdef FAKE
      int fakebase = 128;
      rawValues[0][band] = fakebase;
      rawValues[1][band] = fakebase * 2;
      rawValues[2][band] = fakebase * 3;
      rawValues[3][band] = fakebase * 4;
      rawValues[4][band] = fakebase * 5;
      rawValues[5][band] = fakebase * 6;
#else
      digitalWrite(STROBE_PIN, LOW);
      _delay_us(150);
#ifdef Q2
      uint32_t chip0, chip1, chip2, chip3, chip4, chip5;
      chip0 = analogRead(A0);
      chip1 = analogRead(A1);
      chip2 = analogRead(A2);
      chip3 = analogRead(A3);
      chip4 = analogRead(A4);
      chip5 = analogRead(A5);

      rawValues[0][band] = (chip0 * chip0) / 700;
      rawValues[1][band] = (chip1 * chip1) / 700;
      rawValues[2][band] = (chip2 * chip2) / 700;
      rawValues[3][band] = (chip3 * chip3) / 700;
      rawValues[4][band] = (chip4 * chip4) / 700;
      rawValues[5][band] = (chip5 * chip5) / 700;
#else
      rawValues[0][band] = analogRead(A0);
      rawValues[1][band] = analogRead(A1);
      rawValues[2][band] = analogRead(A2);
      rawValues[3][band] = analogRead(A3);
      rawValues[4][band] = analogRead(A4);
      rawValues[5][band] = analogRead(A5);
#endif
      digitalWrite(STROBE_PIN, HIGH);
      _delay_us(80);
#endif
    }
  }

  sortAnalogValues();
  updateLEDMatrix();
  _delay_ms(LOOPDELAY);
}

