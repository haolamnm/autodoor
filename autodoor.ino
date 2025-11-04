#include <DHT.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>


// RAIN SENSOR
#define RAIN_PWR_PIN 3
#define RAIN_DO_PIN 4

// DHT11 SENSOR
#define DHT11_PIN 2

// LM393 PHOTODIODE LIGHT SENSOR
#define LM393_PIN A1

// RELAY OPTO
#define RELAY_PIN 10

// SSD1306 OLED I2C 0.91-INCH 128x32
// PIN: A4(SDA), A5(SCL)
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C

// STEP MOTOR KV4234 J2B009
#define MOTOR_DIR_PIN 8
#define MOTOR_STEP_PIN 9
#define STEPS_PER_REV 200

// THRESHOLDS FOR LOGIC
#define THRESHOLD_CYCLES 5
#define LOW_LIGHT_LEVEL 800
#define HIGH_LIGHT_LEVEL 300
#define HIGH_TEMP_C 40
#define HIGH_HUMID 70


// INIT
DHT dht11(DHT11_PIN, DHT11);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);


// STATE
enum OpenState { OPEN, CLOSE };
enum TintState { TINT, CLEAR };

OpenState curr_open_state = OPEN;
TintState curr_tint_state = CLEAR;

OpenState next_open_state = OPEN;
TintState next_tint_state = CLEAR;


// CYCLES COUNT
int open_cycles_cnt = 0;
int tint_cycles_cnt = 0;


// REASON
String open_reason = "DFLT_O";
String tint_reason = "DFLT_C";


// SENSOR DATA
struct SensorData {
  int rain;
  int light;
  float humid;
  float tempc;
  bool dht_valid;
};


void setup(void) {
  Serial.begin(9600);

  pinMode(RAIN_PWR_PIN, OUTPUT);
  pinMode(RAIN_DO_PIN, INPUT);
  Serial.println(F("[OK] Rain"));

  dht11.begin();
  delay(2000);
  Serial.println(F("[OK] DHT11"));

  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("[ERR] Display"));
    while (true) {};
  }
  Serial.println(F("[OK] Display"));

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
  Serial.println(F("[OK] Relay"));

  pinMode(MOTOR_DIR_PIN, OUTPUT);
  pinMode(MOTOR_STEP_PIN, OUTPUT);
  Serial.println(F("[OK] Motor"));
}


SensorData data;


void loop(void) {
  read_sensors(data);
  process_open_logic(data);
  process_tint_logic(data);
  print_serial_monitor(data);
  print_oled_display(data);
  delay(5000);
}


void read_sensors(SensorData &data) {
  digitalWrite(RAIN_PWR_PIN, HIGH);
  delay(50);
  data.rain = digitalRead(RAIN_DO_PIN);
  digitalWrite(RAIN_PWR_PIN, LOW);

  data.humid = dht11.readHumidity();
  data.tempc = dht11.readTemperature();

  if (isnan(data.humid) || isnan(data.tempc)) {
    Serial.println(F("[ERR] DHT"));
    data.humid = 0;
    data.tempc = 0;
    data.dht_valid = false;
  } else {
    data.dht_valid = true;
  }

  data.light = analogRead(LM393_PIN);
}


void process_open_logic(const SensorData &data) {
  OpenState desired_open_state;
  String reason = "";
  bool is_raining = (data.rain == LOW);
  bool is_night = (data.light > LOW_LIGHT_LEVEL);
  bool is_hot = (data.dht_valid && data.tempc > HIGH_TEMP_C && data.humid > HIGH_HUMID && data.light < HIGH_LIGHT_LEVEL);

  if (is_raining) {
    desired_open_state = CLOSE;
    reason = "RAIN";
  } else if (is_night) {
    desired_open_state = CLOSE;
    reason = "NIGHT";
  } else if (is_hot) {
    desired_open_state = CLOSE;
    reason = "HOT";
  } else {
    desired_open_state = OPEN;
    reason = "DFLT_O";
  }

  if (desired_open_state != curr_open_state) {
    if (desired_open_state == next_open_state) {
      open_cycles_cnt++;
      if (open_cycles_cnt >= THRESHOLD_CYCLES) {
        open_reason = reason;
        execute_open_action(desired_open_state);
        curr_open_state = desired_open_state;
        open_cycles_cnt = 0;
      }
    } else {
      next_open_state = desired_open_state;
      open_cycles_cnt = 1;
    }
  } else {
    open_reason = reason;
    next_open_state = curr_open_state;
    open_cycles_cnt = 0;
  }
}


void process_tint_logic(const SensorData &data) {
  TintState desired_tint_state;
  String reason = "";
  bool is_night = (data.light > LOW_LIGHT_LEVEL);
  bool is_hot = (data.dht_valid && data.tempc > HIGH_TEMP_C && data.humid > HIGH_HUMID && data.light < HIGH_LIGHT_LEVEL);

  if (is_hot) {
    desired_tint_state = TINT;
    reason = "HOT";
  } else if (is_night) {
    desired_tint_state = TINT;
    reason = "NIGHT";
  } else {
    desired_tint_state = CLEAR;
    reason = "DFLT_C";
  }

  if (desired_tint_state != curr_tint_state) {
    if (desired_tint_state == next_tint_state) {
      tint_cycles_cnt++;
      if (tint_cycles_cnt >= THRESHOLD_CYCLES) {
        tint_reason = reason;
        execute_tint_action(desired_tint_state);
        curr_tint_state = desired_tint_state;
        tint_cycles_cnt = 0;
      }
    } else {
      next_tint_state = desired_tint_state;
      tint_cycles_cnt = 1;
    }
  } else {
    tint_reason = reason;
    next_tint_state = curr_tint_state;
    tint_cycles_cnt = 0;
  }
}


void execute_open_action(OpenState state) {
  if (state == curr_open_state) return;
  
  if (state == OPEN) {
    open_door();
  } else {
    close_door();
  }
}


void execute_tint_action(TintState state) {
  if (state == curr_tint_state) return;
  
  if (state == TINT) {
    tint_door();
  } else {
    clear_door();
  }
}


void open_door(void) {
  Serial.println(F("[ACT] Open"));
  digitalWrite(MOTOR_DIR_PIN, HIGH);

  for (int i = 0; i < STEPS_PER_REV * 5; i++) {
    digitalWrite(MOTOR_STEP_PIN, HIGH);
    delayMicroseconds(3000);
    digitalWrite(MOTOR_STEP_PIN, LOW);
    delayMicroseconds(3000);
  }
  delay(2000);
}


void close_door(void) {
  Serial.println(F("[ACT] Close"));
  digitalWrite(MOTOR_DIR_PIN, LOW);

  for (int i = 0; i < STEPS_PER_REV * 5; i++) {
    digitalWrite(MOTOR_STEP_PIN, HIGH);
    delayMicroseconds(3000);
    digitalWrite(MOTOR_STEP_PIN, LOW);
    delayMicroseconds(3000);
  }
  delay(2000);
}


void tint_door(void) {
  Serial.println(F("[ACT] Tint"));
  digitalWrite(RELAY_PIN, HIGH);
  delay(2000);
}


void clear_door(void) {
  Serial.println(F("[ACT] Clear"));
  digitalWrite(RELAY_PIN, LOW);
  delay(2000);
}


void print_serial_monitor(const SensorData &data) {
  Serial.print(F("R:"));
  Serial.print(data.rain);
  Serial.print(F(" H:"));
  Serial.print((int)data.humid);
  Serial.print(F(" T:"));
  Serial.print((int)data.tempc);
  Serial.print(F(" L:"));
  Serial.print(data.light);
  if (!data.dht_valid) {
    Serial.print(F(" DHT:ERR"));
  }
  Serial.println();

  Serial.print(F("Cur:"));
  Serial.print(curr_open_state == OPEN ? 'O' : 'C');
  Serial.print(curr_tint_state == TINT ? 'T' : 'L');
  Serial.print(F(" Nxt:"));
  Serial.print(next_open_state == OPEN ? 'O' : 'C');
  Serial.print(next_tint_state == TINT ? 'T' : 'L');
  Serial.print(F(" ("));
  Serial.print(open_cycles_cnt > tint_cycles_cnt ? open_cycles_cnt : tint_cycles_cnt);
  Serial.print('/');
  Serial.print(THRESHOLD_CYCLES);
  Serial.println(')');

  Serial.print(F("Why: "));
  Serial.print(open_reason);
  Serial.print(F(" | "));
  Serial.println(tint_reason);
  Serial.println();
}


void print_oled_display(const SensorData &data) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);

  display.print(F("R:"));
  display.print(data.rain);
  display.print(F(" H:"));
  display.print((int)data.humid);
  display.print(F(" T:"));
  display.print((int)data.tempc);
  display.print(F(" L:"));
  display.println(data.light);

  if (!data.dht_valid) {
    display.println(F("DHT ERR!"));
  }

  display.display();
}