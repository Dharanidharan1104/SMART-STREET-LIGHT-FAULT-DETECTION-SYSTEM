#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------- PIN SETTINGS ----------
#define OLED_SDA     21
#define OLED_SCL     22
#define OLED_ADDR    0x3C
#define ACS_PIN      34
#define RELAY_PIN    26
#define RELAY_ACTIVE_LOW true

// ---------- ACS712 SETTINGS ----------
#define SENSITIVITY  0.185
#define DIVIDER_GAIN 1.5

// ---------- LIGHT SETTINGS ----------
#define RATED_A      0.50
#define OPEN_A       0.15
#define LOW_A        (RATED_A * 0.5)
#define OVERLOAD_A   (RATED_A * 2.0)
#define RETRY_MS     10000

Adafruit_SSD1306 display(128, 64, &Wire, -1);

enum Fault {
  F_OFF,
  F_NORMAL,
  F_BULB,
  F_LOW,
  F_SHORT
};

float offsetMv = 2500;
bool relayOn = true;
unsigned long tripTime = 0;
Fault lastFault = F_NORMAL;
int faultCount = 0;

void setRelay(bool on) {
  relayOn = on;
  digitalWrite(RELAY_PIN,
    (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

float readCurrentRMS() {
  const int N = 600;
  double sum = 0;

  for (int i = 0; i < N; i++) {
    float mv =
      analogReadMilliVolts(ACS_PIN) * DIVIDER_GAIN;

    float a =
      (mv - offsetMv) / 1000.0 / SENSITIVITY;

    sum += a * a;
    delayMicroseconds(150);
  }

  return sqrt(sum / N);
}

Fault classify(float amps) {
  if (!relayOn) return F_OFF;
  if (amps > OVERLOAD_A) return F_SHORT;
  if (amps < OPEN_A) return F_BULB;
  if (amps < LOW_A) return F_LOW;

  return F_NORMAL;
}

void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  setRelay(false);

  analogReadResolution(12);
  analogSetPinAttenuation(ACS_PIN, ADC_11db);

  Wire.begin(OLED_SDA, OLED_SCL);

  if (!display.begin(
      SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED not found!");
    while (true) delay(1000);
  }

  display.setTextColor(SSD1306_WHITE);
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Street Light Monitor");
  display.setCursor(0, 20);
  display.println("Calibrating...");
  display.display();

  delay(1000);

  double sum = 0;

  for (int i = 0; i < 1000; i++) {
    sum +=
      analogReadMilliVolts(ACS_PIN) * DIVIDER_GAIN;
    delay(2);
  }

  offsetMv = sum / 1000.0;

  Serial.printf("Offset mV: %.1f\n", offsetMv);

  setRelay(true);
  delay(1500);
}

void loop() {
  float amps = readCurrentRMS();

  if (amps < 0.05) amps = 0;

  Fault f = classify(amps);

  if (f == lastFault) {
    faultCount++;
  } else {
    faultCount = 0;
    lastFault = f;
  }

  Fault confirmed =
    (faultCount >= 2) ? f : F_NORMAL;

  if (!relayOn) confirmed = F_OFF;

  // Short circuit detection
  if (confirmed == F_SHORT && relayOn) {
    setRelay(false);
    tripTime = millis();
  }

  // Automatic retry
  if (!relayOn && tripTime &&
      millis() - tripTime > RETRY_MS) {
    tripTime = 0;
    setRelay(true);
    delay(1500);
  }

  const char* title;
  const char* cause;

  switch (relayOn ? confirmed :
          (tripTime ? F_SHORT : F_OFF)) {

    case F_NORMAL:
      title = "NORMAL";
      cause = "Light working OK";
      break;

    case F_BULB:
      title = "BULB FAULT";
      cause = "Bulb fused/wire cut";
      break;

    case F_LOW:
      title = "LOW CURR";
      cause = "Partial/dim fault";
      break;

    case F_SHORT:
      title = "SHORT CKT";
      cause = "Relay tripped!";
      break;

    default:
      title = "LIGHT OFF";
      cause = "Relay is OFF";
      break;
  }

  // OLED DISPLAY
  display.clearDisplay();
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.print("Relay:");
  display.print(relayOn ? "ON " : "OFF");

  display.setCursor(70, 0);
  display.print(amps, 2);
  display.print(" A");

  display.setCursor(0, 14);
  display.print("FAULT STATUS:");

  display.setTextSize(2);
  display.setCursor(0, 28);
  display.print(title);

  display.setTextSize(1);
  display.setCursor(0, 54);
  display.print(cause);

  display.display();

  Serial.printf(
    "%.2f A | %s | %s\n",
    amps, title, cause
  );

  delay(300);
}
