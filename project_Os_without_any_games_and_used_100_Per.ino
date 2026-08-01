#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ==========================================
// PIN DEFINITIONS
// ==========================================
#define TRIG_PIN     5
#define ECHO_PIN     6

#define DHTPIN       7
#define DHTTYPE      DHT11
DHT dht(DHTPIN, DHTTYPE);

#define PIN_VRX      A0
#define PIN_VRY      A1
#define PIN_SW       2
#define PIN_POT      A2
#define PIN_LIGHT    A3
#define PIN_BTNA     3     
#define PIN_BTNB     4     

#define RGB_R_PIN    9
#define RGB_G_PIN    10
#define RGB_B_PIN    11
#define BUZZER_PIN   12

// ==========================================
// DISPLAY PARAMETERS
// ==========================================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET   -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

LiquidCrystal_I2C lcd(0x27, 16, 2);

// Custom CGRAM Characters for LCD stored in PROGMEM
const byte charAM[8]     PROGMEM = { B11111, B00101, B11111, B00000, B10001, B11011, B10101, B10001 };
const byte charPM[8]     PROGMEM = { B11111, B00101, B00111, B00000, B10001, B11011, B10101, B10001 };
const byte charTemp[8]   PROGMEM = { B00100, B00100, B00100, B00100, B01010, B10001, B10001, B01110 };
const byte charDegC[8]   PROGMEM = { B11000, B11000, B00011, B00100, B01000, B01000, B00100, B00011 };
const byte charDegF[8]   PROGMEM = { B11000, B11000, B00000, B01110, B01000, B01110, B01000, B01000 };
const byte charHum[8]    PROGMEM = { B00100, B01010, B10001, B10001, B11111, B10001, B01110, B00000 };
const byte char24Icon[8] PROGMEM = { B01010, B11111, B10001, B10101, B10111, B10001, B11111, B01010 };
const byte charSS[8]     PROGMEM = { B00010, B00101, B01000, B10011, B10011, B01000, B00101, B10010 };

const byte icon12[8] PROGMEM = { B10001, B11111, B10000, B00010, B10001, B11011, B10110, B00000 };
const byte icon24[8] PROGMEM = { B00010, B10001, B11001, B10110, B10000, B00111, B00100, B11111 };

const char* keys[4][3] = {
  {"1", "2", "3"},
  {"4", "5", "6"},
  {"7", "8", "9"},
  {"AM", "0", "PM"}
};

int cursorRow = 0;
int cursorCol = 0;
unsigned long lastLightUpdate = 0;

// ==========================================
// STATE MACHINE & SYSTEM VARIABLES
// ==========================================
enum State { 
  MAIN_MENU, 
  TIME_MENU, 
  SETTING_TIME, 
  SETTING_TIME_FORMAT, 
  SETTING_TEMP_FORMAT, 
  RGB_MENU,
  SOUND_MENU,
  SOUND_MIXER,
  BOT_FACE,
  SCREEN_SAVER_MENU,
  SCREEN_SAVER_TIME, 
  SCREEN_SAVER_SHAPES,
  DISPLAY_POWER_MENU,
  LIGHT_METER
};

//Menu Varibles

State currentState = MAIN_MENU;
int mainMenuOption = 0; 
int timeMenuOption = 0;   
int soundMenuOption = 0;
bool buttonClickSound = false;
int screenSaverMenuOption = 0;
int displayPowerMenuOption = 0;
bool isFahrenheit = false; 
bool is24HourMode = false;  
bool lcdBacklightOn = true;
bool oledScreenOn = true;

//int screenSaverX = 0;
//int screenSaverY = 0;

int rVal = 0, gVal = 0, bVal = 0;
int selChan = 0;          
bool rgbEdit = false;
bool ledOff = true;

char inputDigits[6] = {'_', '_', '_', '_', '_' ,'_'};
int digitCount = 0;
bool isPM = false;
bool timeSelectedAMPM = false;

unsigned long lastSecondMillis = 0;
int currentHours = 12;
int currentMinutes = 0;
int currentSeconds = 0;
bool clockIsPM = false;

int currentTemp = 0;
int currentHum = 0;
unsigned long lastDHTMillis = 0;

int ssX = 10, ssY = 20;
int ssDX = 2, ssDY = 1;
int saverShapeX = 0;

const int THRESHOLD = 400;
unsigned long lastJoyMove = 0;
const int joyDelay = 250; 
unsigned long lastBtnPress = 0;

bool oledNeedsRedraw = true;
int lastDisplayedHours = -1;
int lastDisplayedMinutes = -1;
bool lastDisplayedPM = false;
int lastDisplayedTemp = -99;
int lastDisplayedHum = -99;
bool lastDisplayedFahr = false;
bool lastDisplayed24h = false;

State lastDisplayedState = (State)-1;
int lastDisplayedMainOpt = -1;
int lastDisplayedTimeOpt = -1;
int lastDisplayedSSOpt = -1;
int lastDisplayedDPMOpt = -1;

// ==========================================
// HELPER FUNCTIONS
// ==========================================
void createCharFromProgmem(uint8_t slot, const byte* pmemChar) {
  byte buffer[8];
  for (int i = 0; i < 8; i++) {
    buffer[i] = pgm_read_byte(pmemChar + i);
  }
  lcd.createChar(slot, buffer);
}

void turnOffRGB() { 
  digitalWrite(RGB_R_PIN, HIGH); 
  digitalWrite(RGB_G_PIN, HIGH); 
  digitalWrite(RGB_B_PIN, HIGH); 
}

void applyRGB() { 
  if (ledOff) {
    turnOffRGB(); 
  } else { 
    analogWrite(RGB_R_PIN, 255 - rVal); 
    analogWrite(RGB_G_PIN, 255 - gVal); 
    analogWrite(RGB_B_PIN, 255 - bVal); 
  } 
}

void getMenuDescription(char* descBuffer) {
  switch (currentState) {
    case MAIN_MENU:
      switch (mainMenuOption) {
        case 0: strncpy_P(descBuffer, PSTR("Time Menu  "), 11); break;
        case 1: strncpy_P(descBuffer, PSTR("Temp Format"), 11); break;
        case 2: strncpy_P(descBuffer, PSTR("RGB Tuning "), 11); break;
        case 3: strncpy_P(descBuffer, PSTR("Sounds     "), 11); break;
        case 4: strncpy_P(descBuffer, PSTR("Bot Face   "), 11); break;
        case 5: strncpy_P(descBuffer, PSTR("Scren Saver"), 11); break;
        case 6: strncpy_P(descBuffer, PSTR("Disp Power "), 11); break;
        case 7: strncpy_P(descBuffer, PSTR("Light Meter "), 11); break;
        default: strncpy_P(descBuffer, PSTR("Main Menu  "), 11); break;
      }
      break;

    case TIME_MENU:
      switch (timeMenuOption) {
        case 0: strncpy_P(descBuffer, PSTR("Set Time   "), 11); break;
        case 1: strncpy_P(descBuffer, PSTR("Time Format"), 11); break;
        default: strncpy_P(descBuffer, PSTR("Time Menu  "), 11); break;
      }
      break;

    case SCREEN_SAVER_MENU:
      switch (screenSaverMenuOption) {
        case 0: strncpy_P(descBuffer, PSTR("  Time   "), 11); descBuffer[0] = 7; break; 
        case 1: strncpy_P(descBuffer, PSTR("  Shapes "), 11); descBuffer[0] = 7; break; 
        default: strncpy_P(descBuffer, PSTR("Scren Saver  "), 11); break;
      }
      break;

    case DISPLAY_POWER_MENU:
      switch (displayPowerMenuOption) {
        case 0: strncpy_P(descBuffer, PSTR("LCD Backlgt"), 11); break;
        case 1: strncpy_P(descBuffer, PSTR("OLED Power "), 11); break;
        default: strncpy_P(descBuffer, PSTR("Disp Power "), 11); break;
      }
      break;

    case SETTING_TIME:
      strncpy_P(descBuffer, PSTR("Set Time   "), 11);
      break;

    case SETTING_TIME_FORMAT:
      strncpy_P(descBuffer, PSTR("Time Format"), 11);
      break;

    case SETTING_TEMP_FORMAT:
      strncpy_P(descBuffer, PSTR("Temp Format"), 11);
      break;

    case RGB_MENU:
      strncpy_P(descBuffer, PSTR("RGB Tuning "), 11);
      break;

    case SOUND_MIXER:
      strncpy_P(descBuffer, PSTR("Sound Mixer"), 11);
      break;

    case BOT_FACE:
      strncpy_P(descBuffer, PSTR("Bot Face   "), 11);
      break;

    case SCREEN_SAVER_TIME:
    case SCREEN_SAVER_SHAPES:
      strncpy_P(descBuffer, PSTR("Screen Save  "), 11);
      break;

    case LIGHT_METER:
    strncpy_P(descBuffer, PSTR("Light Meter"), 11);
    break;

    default:
      strncpy_P(descBuffer, PSTR("Clock System"), 11);
      break;
  }
  descBuffer[11] = '\0';
}

// ==========================================
// SETUP
// ==========================================
void setup() {
  Serial.begin(9600);

  Wire.begin();
  #if defined(WIRE_HAS_TIMEOUT)
    Wire.setWireTimeout(3000, true);
  #endif

  pinMode(PIN_BTNA, INPUT_PULLUP);
  pinMode(PIN_BTNB, INPUT_PULLUP);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(RGB_R_PIN, OUTPUT);
  pinMode(RGB_G_PIN, OUTPUT);
  pinMode(RGB_B_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(PIN_SW, INPUT_PULLUP);

  turnOffRGB();

  dht.begin();

  lcd.init();
  lcd.backlight();
  
  createCharFromProgmem(0, charAM);
  createCharFromProgmem(1, charPM);
  createCharFromProgmem(2, charTemp);
  createCharFromProgmem(3, charDegC);
  createCharFromProgmem(4, charDegF);
  createCharFromProgmem(5, charHum);
  createCharFromProgmem(6, char24Icon);
  createCharFromProgmem(7, charSS);

  lcd.setCursor(0, 0);
  lcd.print(F("System Booting.."));

  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { 
    Serial.println(F("OLED init failed"));
  } else {
    display.clearDisplay();
    display.display();
  }

  lcd.clear();
  lastSecondMillis = millis();
  oledNeedsRedraw = true;
}

// ==========================================
// MAIN LOOP
// ==========================================
void loop() {
  updateSoftwareClock();
  updateDHTSensor();
  displayRunningTimeLCD();

  handleJoystickNavigation();

  if (currentState == BOT_FACE) {
    drawBotFaceOLED(); 
  } else if (currentState == SCREEN_SAVER_TIME) {
    drawScreenSaverTimeOLED(); 
  } else if (currentState == SCREEN_SAVER_SHAPES) {
    drawScreenSaverShapesOLED();}
    else if (currentState == SOUND_MENU) {
    drawSoundMenuOLED();
} else if (currentState == SOUND_MIXER) {
    drawSoundMixerOLED();
  } else if (currentState == RGB_MENU) {
    drawRGBMenuOLED();
}
else if (currentState == LIGHT_METER) {
    if (millis() - lastLightUpdate >= 500) {   // update every 0.5 seconds
        lastLightUpdate = millis();
        drawLightMeterOLED();
    }
}
else if (!oledScreenOn) {
    display.clearDisplay();
    display.display();
  } else if (oledNeedsRedraw) {
    if (currentState == MAIN_MENU) {
      drawMainMenuOLED();
    } else if (currentState == TIME_MENU) {
      drawTimeMenuOLED();
    } else if (currentState == SCREEN_SAVER_MENU) {
      drawScreenSaverMenuOLED();
    } else if (currentState == DISPLAY_POWER_MENU) {
      drawDisplayPowerMenuOLED();
    } else if (currentState == SETTING_TIME) {
      drawKeypadOLED();
    } else if (currentState == SETTING_TIME_FORMAT) {
      drawTimeFormatOLED();
    } else if (currentState == SETTING_TEMP_FORMAT) {
      drawTempFormatOLED();
    }else if (currentState == LIGHT_METER) {
    if (millis() - lastLightUpdate >= 150) {   //Light meter update every 150 ms
        lastLightUpdate = millis();
        drawLightMeterOLED();
    }
  }
    oledNeedsRedraw = false;
  }

  if (digitalRead(PIN_BTNA) == LOW && millis() - lastBtnPress > 200) {
    lastBtnPress = millis();
     playClick();

    if (!oledScreenOn) {
      oledScreenOn = true;
      oledNeedsRedraw = true;
      return;
    }

    if (currentState == MAIN_MENU) {
      if (mainMenuOption == 0) {
        currentState = TIME_MENU;
        timeMenuOption = 0;
      } else if (mainMenuOption == 1) {
        currentState = SETTING_TEMP_FORMAT;
      } else if (mainMenuOption == 2) {
        currentState = RGB_MENU;
      } else if (mainMenuOption == 3) {
        currentState = SOUND_MENU;
        soundMenuOption = 0;
      } else if (mainMenuOption == 4) {
        currentState = BOT_FACE;
      } else if (mainMenuOption == 5) {
        currentState = SCREEN_SAVER_MENU;
        screenSaverMenuOption = 0;
      } else if (mainMenuOption == 6) {
        currentState = DISPLAY_POWER_MENU;
        displayPowerMenuOption = 0;
      } else if (mainMenuOption == 7) {
        currentState = LIGHT_METER;
        }
      } 
    else if (currentState == TIME_MENU) {
      if (timeMenuOption == 0) {
        currentState = SETTING_TIME;
        resetSettingInputs();
      } else if (timeMenuOption == 1) {
        currentState = SETTING_TIME_FORMAT;
      }
    } 
    else if (currentState == SCREEN_SAVER_MENU) {
      if (screenSaverMenuOption == 0) {
        currentState = SCREEN_SAVER_TIME;
        //screenSaverX = analogRead(PIN_VRX);
        //screenSaverY = analogRead(PIN_VRY);
      } else if (screenSaverMenuOption == 1) {
        currentState = SCREEN_SAVER_SHAPES;
        saverShapeX = 0;
      }
    }
    else if (currentState == DISPLAY_POWER_MENU) {
      if (displayPowerMenuOption == 0) {
        lcdBacklightOn = !lcdBacklightOn;
        if (lcdBacklightOn) lcd.backlight();
        else lcd.noBacklight();
      } else if (displayPowerMenuOption == 1) {
        oledScreenOn = !oledScreenOn;
      }
    }
    else if (currentState == SETTING_TIME) {
      handleKeySelection();
    } 
    else if (currentState == SETTING_TIME_FORMAT) {
      currentState = TIME_MENU;
      lastDisplayedHours = -1; 
    } 
    else if (currentState == SETTING_TEMP_FORMAT) {
      currentState = MAIN_MENU;
      lastDHTMillis = 0; 
    } 
    else if (currentState == RGB_MENU) {
      if (selChan == 3) {
        if (rVal > 0 || gVal > 0 || bVal > 0) {
          ledOff = !ledOff; 
          if (ledOff) {
            turnOffRGB();
          }
          rgbEdit = false;
        }
      } else {
        rgbEdit = !rgbEdit;
        ledOff = false;
      }
    }

        else if (currentState == SOUND_MENU) {
      if (soundMenuOption == 0) {
        currentState = SOUND_MIXER;
      } else {
        buttonClickSound = !buttonClickSound;
      }
    }
    else if (currentState == SOUND_MIXER) {
  noTone(BUZZER_PIN);
  currentState = SOUND_MENU;
}
else if (currentState == BOT_FACE) {
      currentState = MAIN_MENU;
    }
    else if (currentState == SCREEN_SAVER_TIME || currentState == SCREEN_SAVER_SHAPES) {
      currentState = SCREEN_SAVER_MENU;
    }
    oledNeedsRedraw = true;
  }

  if (digitalRead(PIN_BTNB) == LOW && millis() - lastBtnPress > 200) {
    lastBtnPress = millis();
     playClick();

    if (!oledScreenOn) {
      oledScreenOn = true;
      oledNeedsRedraw = true;
      return;
    }

     else if (currentState == SETTING_TIME) {
      handleBackDelete();
    } else if (currentState == SETTING_TIME_FORMAT) {
      currentState = TIME_MENU;
    } else if (currentState == TIME_MENU) {
      currentState = MAIN_MENU;
    } else if (currentState == SCREEN_SAVER_MENU) {
      currentState = MAIN_MENU;
    } else if (currentState == DISPLAY_POWER_MENU) {
      currentState = MAIN_MENU;
    } else if (currentState == SCREEN_SAVER_TIME || currentState == SCREEN_SAVER_SHAPES) {
      currentState = SCREEN_SAVER_MENU;
    } else if (currentState == SOUND_MIXER) {
    noTone(BUZZER_PIN);
    currentState = SOUND_MENU;
    }
    else if (currentState != MAIN_MENU) {
      currentState = MAIN_MENU;
    }
    oledNeedsRedraw = true;
  }

  if (digitalRead(PIN_SW) == LOW && millis() - lastBtnPress > 200) {
    lastBtnPress = millis();
     playClick();

    if (!oledScreenOn) {
      oledScreenOn = true;
      oledNeedsRedraw = true;
      return;
    }

    if (currentState == SCREEN_SAVER_TIME || currentState == SCREEN_SAVER_SHAPES) {
      currentState = SCREEN_SAVER_MENU;
      oledNeedsRedraw = true;
    }
  }
}

// ==========================================
// NAVIGATION & INPUT HANDLING
// ==========================================
void handleJoystickNavigation() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastJoyMove > joyDelay) {
    int valX = analogRead(PIN_VRX);
    int valY = analogRead(PIN_VRY);
    bool moved = false;
    
    if (abs(valX - 512) > 200 || abs(valY - 512) > 200) {
      if (!oledScreenOn) {
        oledScreenOn = true;
        oledNeedsRedraw = true;
        lastJoyMove = currentMillis;
        return;
      }
    }

    if (currentState == SCREEN_SAVER_TIME || currentState == SCREEN_SAVER_SHAPES) {
      if (abs(valX - 512) > 200 || abs(valY - 512) > 200) {
        currentState = SCREEN_SAVER_MENU;
        oledNeedsRedraw = true;
        lastJoyMove = currentMillis;
        return;
      }
    }

    if (currentState == MAIN_MENU) {
      if (valY < (512 - THRESHOLD)) {
        mainMenuOption = (mainMenuOption - 1 + 8) % 8;
        moved = true;
      } else if (valY > (512 + THRESHOLD)) {
        mainMenuOption = (mainMenuOption + 1) % 8;
        moved = true;
      }
    } 
    else if (currentState == TIME_MENU) {
      if (valY < (512 - THRESHOLD) || valY > (512 + THRESHOLD)) {
        timeMenuOption = (timeMenuOption == 0) ? 1 : 0;
        moved = true;
      }
    }
    else if (currentState == SCREEN_SAVER_MENU) {
      if (valY < (512 - THRESHOLD) || valY > (512 + THRESHOLD)) {
        screenSaverMenuOption = (screenSaverMenuOption == 0) ? 1 : 0;
        moved = true;
      }
    }
    else if (currentState == DISPLAY_POWER_MENU) {
      if (valY < (512 - THRESHOLD) || valY > (512 + THRESHOLD)) {
        displayPowerMenuOption = (displayPowerMenuOption == 0) ? 1 : 0;
        moved = true;
      }
    }
    else if (currentState == RGB_MENU) {
      if (valY < (512 - THRESHOLD)) {
        selChan = (selChan - 1 + 4) % 4;
        moved = true;
      } else if (valY > (512 + THRESHOLD)) {
        selChan = (selChan + 1) % 4;
        moved = true;
      }
    }

    else if (currentState == SOUND_MENU) {
      
    if (valY < (512 - THRESHOLD) || valY > (512 + THRESHOLD)) {
        soundMenuOption = (soundMenuOption == 0) ? 1 : 0;
        moved = true;
    }
}
    else if (currentState == SETTING_TIME_FORMAT) {
      if (valY < (512 - THRESHOLD) || valY > (512 + THRESHOLD)) {
        is24HourMode = !is24HourMode;
        moved = true;
      }
    }
    else if (currentState == SETTING_TEMP_FORMAT) {
      if (valY < (512 - THRESHOLD) || valY > (512 + THRESHOLD)) {
        isFahrenheit = !isFahrenheit;
        moved = true;
      }
    } 
    else if (currentState == SETTING_TIME) {
      if (valY < (512 - THRESHOLD)) {
        cursorRow = (cursorRow - 1 + 4) % 4;
        moved = true;
      } else if (valY > (512 + THRESHOLD)) {
        cursorRow = (cursorRow + 1) % 4;
        moved = true;
      }

      if (valX < (512 - THRESHOLD)) {
        cursorCol = (cursorCol - 1 + 3) % 3;
        moved = true;
      } else if (valX > (512 + THRESHOLD)) {
        cursorCol = (cursorCol + 1 + 3) % 3;
        moved = true;
      }
    }

    if (moved) {
      lastJoyMove = currentMillis;
      oledNeedsRedraw = true;
    }
  }
}

// ==========================================
// OLED UI RENDERERS
// ==========================================
void drawMainMenuOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  
  display.setCursor(15, 0);
  display.println(F("=== MAIN MENU ==="));

  int pageStart = (mainMenuOption / 4) * 4;

  for (int i = 0; i < 4; i++) {
    int opt = pageStart + i;
    if (opt >= 8) break;

    display.setCursor(5, 16 + (i * 12));
    display.print(mainMenuOption == opt ? F("> ") : F("  "));

    switch (opt) {
      case 0: display.println(F("1. Time")); break;
      case 1: display.println(F("2. Temp Format")); break;
      case 2: display.println(F("3. RGB Lighting")); break;
      case 3: display.println(F("4. Sounds")); break;
      case 4: display.println(F("5. Bot Face")); break;
      case 5: display.println(F("6. Screen Saver")); break;
      case 6: display.println(F("7. Display Power")); break;
      case 7: display.println(F("8. Light Meter")); break;
    }
  }

  display.display();
}

void drawLightMeterOLED() {
    int light = analogRead(PIN_LIGHT);

    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(18, 0);
    display.println(F("LIGHT METER"));

    display.setCursor(0, 18);
    display.print(F("Raw: "));
    display.println(light);

    int percent = map(light, 0, 1023, 0, 100);

    display.setCursor(0, 32);
    display.print(F("Level: "));
    display.print(percent);
    display.println(F("%"));

    display.drawRect(0, 50, 128, 10, SSD1306_WHITE);
    display.fillRect(1, 51, map(light, 0, 1023, 0, 126), 8, SSD1306_WHITE);

    display.display();
}


void drawRGBMenuOLED() {
  int pot = analogRead(PIN_POT);
  int mappedVal = map(pot, 0, 1023, 0, 255);

  if (rgbEdit && !ledOff) {
    if (selChan == 0) rVal = mappedVal;
    else if (selChan == 1) gVal = mappedVal;
    else if (selChan == 2) bVal = mappedVal;
  }
  applyRGB();

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(10, 0);
  display.println(F("=== RGB TUNING ==="));

  display.setCursor(5, 16);
  if (selChan == 0) display.print(rgbEdit ? F(">> R: ") : F(">  R: "));
  else display.print(F("   R: "));
  display.println(rVal);

  display.setCursor(5, 28);
  if (selChan == 1) display.print(rgbEdit ? F(">> G: ") : F(">  G: "));
  else display.print(F("   G: "));
  display.println(gVal);

  display.setCursor(5, 40);
  if (selChan == 2) display.print(rgbEdit ? F(">> B: ") : F(">  B: "));
  else display.print(F("   B: "));
  display.println(bVal);

  if (rVal > 0 || gVal > 0 || bVal > 0) {
    display.setCursor(5, 52);
    display.print(selChan == 3 ? F("> ") : F("  "));
    
    if (ledOff) {
      display.print(F("[ TURN LED ON ]"));
    } else {
      display.print(F("[ TURN LED OFF ]"));
    }
  }

  display.display();
}

void drawSoundMixerOLED() {
  int freq = map(analogRead(PIN_POT), 0, 1023, 200, 2000);
  tone(BUZZER_PIN, freq);

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(10, 0);
  display.println(F("=== SOUND MIXER ==="));

  display.setCursor(5, 20);
  display.println(F("Rotate POT for Freq"));

  display.setCursor(5, 40);
  display.print(F("Frequency: "));
  display.print(freq);
  display.println(F(" Hz"));

  display.setCursor(5, 54);
  display.println(F("Press B to Exit"));

  display.display();
}

void drawTimeMenuOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(20, 0);
  display.println(F("=== TIME MENU ==="));

  display.setCursor(5, 20);
  display.print(timeMenuOption == 0 ? F("> ") : F("  "));
  display.println(F("Set Time"));

  display.setCursor(5, 36);
  display.print(timeMenuOption == 1 ? F("> ") : F("  "));
  display.println(F("Time Format"));

  display.display();
}

void drawSoundMenuOLED() {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);

    display.setCursor(20,0);
    display.println(F("=== SOUND ==="));

    display.setCursor(5,20);
    display.print(soundMenuOption == 0 ? F("> ") : F("  "));
    display.println(F("Sound Mixer"));

    display.setCursor(5,36);
    display.print(soundMenuOption == 1 ? F("> ") : F("  "));
    display.print(F("Button Click: "));
    display.println(buttonClickSound ? F("ON") : F("OFF"));

    display.display();
}

void drawScreenSaverMenuOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(5, 0);
  display.println(F("=== SCREEN SAVER ==="));

  display.setCursor(5, 20);
  display.print(screenSaverMenuOption == 0 ? F("> ") : F("  "));
  display.println(F(" Time"));

  display.setCursor(5, 36);
  display.print(screenSaverMenuOption == 1 ? F("> ") : F("  "));
  display.println(F(" Shapes"));

  display.display();
}

void drawDisplayPowerMenuOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(5, 0);
  display.println(F("== DISPLAY POWER =="));

  display.setCursor(5, 20);
  display.print(displayPowerMenuOption == 0 ? F("> ") : F("  "));
  display.print(F("LCD Backlight: "));
  display.println(lcdBacklightOn ? F("ON") : F("OFF"));

  display.setCursor(5, 36);
  display.print(displayPowerMenuOption == 1 ? F("> ") : F("  "));
  display.print(F("OLED Screen: "));
  display.println(oledScreenOn ? F("ON") : F("OFF"));

  display.display();
}

void drawTimeFormatOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(10, 0);
  display.println(F("Select Time Format:"));

  display.setCursor(15, 20);
  display.print(!is24HourMode ? F("> ") : F("  "));
  display.print(F(" 12 "));
  display.drawBitmap(60, 20, icon12, 8, 8, SSD1306_WHITE);

  display.setCursor(15, 38);
  display.print(is24HourMode ? F("> ") : F("  "));
  display.print(F(" 24 "));
  display.drawBitmap(60, 38, icon24, 8, 8, SSD1306_WHITE);

  display.display();
}

void drawBotFaceOLED() {
  long distance = getUltrasonicDistance();

  display.clearDisplay();

  int leftEyeX = 35, rightEyeX = 93;
  int eyeY = 25;
  int eyeWidth = 32, eyeHeight = 28;
  int pupilXOffset = 0;
  int pupilSize = 6;
  int eyeAngleOffset = 0; 

  if (distance < 300) { 
    pupilXOffset = map(constrain(distance, 10, 90), 10, 90, -8, 8);
    
    if (distance < 30) {
      pupilSize = 9;
      eyeAngleOffset = 6; 
    } else if (distance < 60) {
      pupilSize = 7;
      eyeAngleOffset = 3; 
    } else {
      eyeAngleOffset = 0; 
    }
  }

  display.drawRoundRect(leftEyeX - eyeWidth/2, (eyeY - eyeHeight/2) + eyeAngleOffset/2, eyeWidth, eyeHeight - eyeAngleOffset, 6, SSD1306_WHITE);
  display.drawRoundRect(rightEyeX - eyeWidth/2, (eyeY - eyeHeight/2) + eyeAngleOffset/2, eyeWidth, eyeHeight - eyeAngleOffset, 6, SSD1306_WHITE);

  display.fillCircle(leftEyeX + pupilXOffset, eyeY, pupilSize, SSD1306_WHITE);
  display.fillCircle(rightEyeX + pupilXOffset, eyeY, pupilSize, SSD1306_WHITE);

  if (distance < 30) {
    display.drawTriangle(54, 48, 74, 48, 64, 56, SSD1306_WHITE);
  } else if (distance < 60) {
    display.drawLine(52, 50, 76, 50, SSD1306_WHITE);
  } else {
    display.drawPixel(52, 49, SSD1306_WHITE);
    display.drawPixel(76, 49, SSD1306_WHITE);
    display.drawLine(53, 50, 75, 50, SSD1306_WHITE);
  }

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(30, 56);
  if (distance < 300) {
    display.print(F("Dist: "));
    display.print(distance);
    display.print(F("cm"));
  } else {
    display.print(F("Searching.."));
  }

  display.display();
  delay(30); 
}

void drawScreenSaverTimeOLED() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  int textWidth;
  if (is24HourMode)
    textWidth = 60;
  else
    textWidth = 78;

  ssX += ssDX;
  ssY += ssDY;

  if (ssX < 0) {
    ssX = 0;
    ssDX = -ssDX;
  }
  if (ssX > SCREEN_WIDTH - textWidth) {
    ssX = SCREEN_WIDTH - textWidth;
    ssDX = -ssDX;
  }

  if (ssY < 0) {
    ssY = 0;
    ssDY = -ssDY;
  }
  if (ssY > SCREEN_HEIGHT - 16) {
    ssY = SCREEN_HEIGHT - 16;
    ssDY = -ssDY;
  }

  display.setTextSize(2);
  display.setCursor(ssX, ssY);

  if (is24HourMode) {
    int h24 = currentHours;
    if (clockIsPM && currentHours < 12) h24 += 12;
    if (!clockIsPM && currentHours == 12) h24 = 0;

    char buf[6];
    sprintf(buf, "%02d:%02d", h24, currentMinutes);
    display.print(buf);
  } else {
    char buf[6];
    sprintf(buf, "%02d:%02d", currentHours, currentMinutes);
    display.print(buf);

    display.setTextSize(1);
    display.setCursor(ssX + 62, ssY + 5);
    display.print(clockIsPM ? F("PM") : F("AM"));
  }

  display.display();
  delay(30);
}

void drawScreenSaverShapesOLED() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  saverShapeX = (saverShapeX + 2) % 128;

  display.drawRect(saverShapeX, 10, 20, 20, SSD1306_WHITE);
  display.drawCircle(128 - saverShapeX, 40, 10, SSD1306_WHITE);

  display.display();
  delay(30);
}

void drawTempFormatOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(10, 0);
  display.println(F("Select Unit Format:"));
  display.println();

  display.setCursor(15, 20);
  display.print(!isFahrenheit ? F("> ") : F("  "));
  display.println(F("Celsius (*C)"));

  display.setCursor(15, 35);
  display.print(isFahrenheit ? F("> ") : F("  "));
  display.println(F("Fahrenheit (*F)"));

  display.display();
}

void drawKeypadOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  display.setCursor(0, 0);
  display.print(F("Time: "));
  
  for(int i = 0; i < 6; i++) {
    display.write(inputDigits[i]); 
    if(i == 1 || i == 3) display.write(':');
  }
  if(timeSelectedAMPM) display.print(isPM ? F(" PM") : F(" AM"));

  int startX = 20;
  int startY = 16;
  int cellW = 30;
  int cellH = 12;

  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 3; c++) {
      int x = startX + c * cellW;
      int y = startY + r * cellH;

      if (r == cursorRow && c == cursorCol) {
        display.fillRect(x - 2, y - 1, 26, 11, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
      } else {
        display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
      }

      display.setCursor(x, y);
      display.print(keys[r][c]);
    }
  }
  display.display();
}

// ==========================================
// KEYPAD & TIME LOGIC
// ==========================================
void handleKeySelection() {
  const char* selected = keys[cursorRow][cursorCol];

  if (strcmp(selected, "AM") == 0) {
    isPM = false;
    timeSelectedAMPM = true;
  } else if (strcmp(selected, "PM") == 0) {
    isPM = true;
    timeSelectedAMPM = true;
  } else {
    if (digitCount < 6) {
      inputDigits[digitCount] = selected[0];
      digitCount++;
    }
  }

  if (digitCount == 6 && timeSelectedAMPM) {
    int hh = (inputDigits[0] - '0') * 10 + (inputDigits[1] - '0');
    int mm = (inputDigits[2] - '0') * 10 + (inputDigits[3] - '0');
    int ss = (inputDigits[4] - '0') * 10 + (inputDigits[5] - '0');

    if (hh >= 1 && hh <= 12 && mm >= 0 && mm <= 59 && ss >= 0 && ss <= 59) {
      currentHours = hh;
      currentMinutes = mm;
      currentSeconds = ss;
      clockIsPM = isPM;
      lastSecondMillis = millis();

      lastDisplayedHours = -1;
      lastDisplayedMinutes = -1;

      currentState = TIME_MENU;
    }
  }
}

void handleBackDelete() {
  if (timeSelectedAMPM) {
    timeSelectedAMPM = false;
  } else if (digitCount > 0) {
    digitCount--;
    inputDigits[digitCount] = '_';
  } else {
    currentState = TIME_MENU;
  }
}

void resetSettingInputs() {
  digitCount = 0;
  for(int i = 0; i < 6; i++) inputDigits[i] = '_';
  isPM = false;
  timeSelectedAMPM = false;
  cursorRow = 0;
  cursorCol = 0;
}

// ==========================================
// SYSTEM HELPERS & UTILITIES
// ==========================================
long getUltrasonicDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 20000); 
  if (duration == 0) return 300; 
  return duration * 0.0343 / 2;
}

void updateDHTSensor() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastDHTMillis >= 2000) { 
    lastDHTMillis = currentMillis;
    float h = dht.readHumidity();
    float t = dht.readTemperature(isFahrenheit);

    if (!isnan(h)) currentHum = (int)h;
    if (!isnan(t)) currentTemp = (int)t;
  }
}

void playClick() {
  if (!buttonClickSound) return;

  tone(BUZZER_PIN, 1200, 40);   // 1200 Hz for 40 ms
}

void updateSoftwareClock() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastSecondMillis >= 1000) {
    lastSecondMillis += 1000;
    currentSeconds++;

    if (currentSeconds >= 60) {
      currentSeconds = 0;
      currentMinutes++;

      if (currentMinutes >= 60) {
        currentMinutes = 0;
        currentHours++;

        if (currentHours > 12) {
          currentHours = 1;
        }
        if (currentHours == 12 && currentMinutes == 0 && currentSeconds == 0) {
          clockIsPM = !clockIsPM; 
        }
      }
    }
  }
}

void displayRunningTimeLCD() {
  if (currentHours != lastDisplayedHours || 
      currentMinutes != lastDisplayedMinutes || 
      clockIsPM != lastDisplayedPM ||
      currentTemp != lastDisplayedTemp ||
      currentHum != lastDisplayedHum ||
      isFahrenheit != lastDisplayedFahr ||
      is24HourMode != lastDisplayed24h ||
      currentState != lastDisplayedState ||
      mainMenuOption != lastDisplayedMainOpt ||
      timeMenuOption != lastDisplayedTimeOpt ||
      screenSaverMenuOption != lastDisplayedSSOpt ||
      displayPowerMenuOption != lastDisplayedDPMOpt) {

    lastDisplayedHours = currentHours;
    lastDisplayedMinutes = currentMinutes;
    lastDisplayedPM = clockIsPM;
    lastDisplayedTemp = currentTemp;
    lastDisplayedHum = currentHum;
    lastDisplayedFahr = isFahrenheit;
    lastDisplayed24h = is24HourMode;
    lastDisplayedState = currentState;
    lastDisplayedMainOpt = mainMenuOption;
    lastDisplayedTimeOpt = timeMenuOption;
    lastDisplayedSSOpt = screenSaverMenuOption;
    lastDisplayedDPMOpt = displayPowerMenuOption;

    lcd.setCursor(0, 0);

    if (is24HourMode) {
      int h24 = currentHours;
      if (clockIsPM && currentHours < 12) h24 += 12;
      if (!clockIsPM && currentHours == 12) h24 = 0;

      lcd.write((byte)6); 
      if (h24 < 10) lcd.print(F("0"));
      lcd.print(h24);
      lcd.print(F(":"));
      lcd.print(currentMinutes < 10 ? F("0") : F(""));
      lcd.print(currentMinutes);
      lcd.print(F(" ")); 

    } else {
      if (currentHours < 10) lcd.print(F(" "));
      lcd.print(currentHours);
      lcd.print(F(":"));
      lcd.print(currentMinutes < 10 ? F("0") : F(""));
      lcd.print(currentMinutes);

      lcd.write(clockIsPM ? (byte)1 : (byte)0);
      lcd.print(F(" "));
    }

    lcd.write((byte)2); 
    if (currentTemp >= 0 && currentTemp < 10) lcd.print(F("0"));
    lcd.print(currentTemp);
    lcd.write(isFahrenheit ? (byte)4 : (byte)3); 

    lcd.print(F(" "));

    lcd.write((byte)5); 
    if (currentHum >= 0 && currentHum < 10) lcd.print(F("0"));
    lcd.print(currentHum);
    lcd.print(F("%"));

    lcd.setCursor(0, 1);
    
    char desc[12];
    getMenuDescription(desc);

    lcd.print(desc);      
    lcd.print(F(" "));    
    lcd.print(F("    ")); 
  }
}