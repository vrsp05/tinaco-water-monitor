/*
 * ============================================================================
 *  Tinaco Water Monitor — ESP32 Firmware
 *  Course:   MATH 215 (Multivariable Calculus) — Unit 5 Self-Directed Learning
 *  Hardware: ESP32 + HC-SR04 Ultrasonic Sensor + SunFounder 20x4 I2C LCD
 *
 *  Summary:
 *    Measures live distance (d) from a top-mounted HC-SR04 down to the water
 *    surface of a straight-walled cylindrical tank, applies a 9-sample median
 *    filter to reject false wall echoes, and computes real-time tank metrics
 *    derived from cylindrical triple integrals:
 *      - Water depth:     h     = D_empty - d
 *      - Volume:          V(h)  = pi * R^2 * h               (cm^3 = mL)
 *      - Mass:            m(h)  = rho_0 * pi * R^2 * h       (g)
 *      - Rooftop Weight:  W(h)  = (m(h) / 1000) * g          (N)
 *      - Center of Mass:  z_bar = h / 2                      (cm)
 *
 *  Wiring Note:
 *    HC-SR04 ECHO outputs 5V logic. Always route ECHO through a 1 kOhm / 2 kOhm
 *    voltage divider (~3.33V) before connecting to ESP32 GPIO 27.
 * ============================================================================
 */

#include <Wire.h>               // Built-in I2C communication library for the ESP32
#include <LiquidCrystal_I2C.h>  // Driver for HD44780 20x4 LCD via PCF8574 I2C backpack
#include <math.h>               // Standard C math library (constants/math helpers)

// -------------------- Pin Definitions --------------------
// 'constexpr' evaluates constants at compile time (uses zero RAM).
constexpr int TRIG_PIN = 26;  // Output: sends 10 us trigger pulse to HC-SR04
constexpr int ECHO_PIN = 27;  // Input:  reads 3.3V-stepped echo pulse from voltage divider
constexpr int I2C_SDA  = 21;  // Default ESP32 I2C data line for 20x4 LCD
constexpr int I2C_SCL  = 22;  // Default ESP32 I2C clock line for 20x4 LCD

// -------------------- Calibration Constants --------------------
// Update these 3 values after mounting the 3D-printed cap and running the pour test:
constexpr float R_INNER_CM = 3.50f;   // Effective inner radius R of the cylindrical tank (cm)
constexpr float D_EMPTY_CM = 11.1f;  // Sensor-to-bottom distance when tank is empty (cm)
constexpr float D_FULL_CM  = 3.30f;   // Sensor-to-water distance at 100% straight-wall mark (cm)

// Usable straight-wall height H (cm), used strictly to scale Fill % from 0% to 100%.
// Derived automatically from the two measured sensor endpoints.
constexpr float H_MAX_CM   = D_EMPTY_CM - D_FULL_CM;

// -------------------- Physical Constants --------------------
constexpr float RHO_WATER       = 1.0f;    // Fresh water density at room temp (g/cm^3; 1 mL = 1 g)
constexpr float GRAVITY         = 9.81f;   // Standard gravitational acceleration (m/s^2)
constexpr float SOUND_CM_PER_US = 0.0343f; // Speed of sound in air at ~20 C (343 m/s = 0.0343 cm/us)

// -------------------- Filtering Settings --------------------
// Median filtering rejects sudden outlier spikes caused by acoustic reflections
// off the narrow plastic bottle walls far better than a simple average.
constexpr int NUM_SAMPLES               = 9;     // Odd count yields a single exact middle value
constexpr int PING_INTERVAL_MS          = 40;    // Pause between pings so old echoes die out inside the bottle
constexpr unsigned long ECHO_TIMEOUT_US = 30000; // Abort pulseIn() after 30 ms (~5.1 m round-trip max)

// Instantiate 20-column x 4-row LCD object at standard I2C address 0x27
// (change to 0x3F if using an alternate PCF8574A backpack chip).
LiquidCrystal_I2C lcd(0x27, 20, 4);

// -------------------- Sensor Acquisition --------------------
// Fires one ultrasonic burst and returns the one-way distance in cm.
// Returns -1.0f if no echo pulse is detected before ECHO_TIMEOUT_US.
float readSingleDistanceCm() {
  // Ensure TRIG starts cleanly LOW for 2 us to prevent false triggering
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  // HC-SR04 datasheet requires at least a 10 us HIGH pulse to emit an 8-cycle 40 kHz burst
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // Measure how long ECHO stays HIGH (total round-trip time of flight in microseconds).
  // Returns 0 if no echo returns within ECHO_TIMEOUT_US.
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (duration == 0) {
    return -1.0f;  // Flag timeout error to caller
  }

  // Convert round-trip time (us) to one-way distance (cm): d = (t * v_sound) / 2
  return (duration * SOUND_CM_PER_US) / 2.0f;
}

// Collects NUM_SAMPLES readings, discards timeouts, sorts the valid samples,
// and returns the median distance in cm (or -1.0f if every ping timed out).
float readFilteredDistanceCm() {
  float samples[NUM_SAMPLES];  // Stack-allocated buffer for valid readings
  int validCount = 0;          // Tracks how many pings succeeded

  // Collect burst of readings spaced by PING_INTERVAL_MS
  for (int i = 0; i < NUM_SAMPLES; i++) {
    float d = readSingleDistanceCm();
    if (d > 0.0f) {
      samples[validCount++] = d;  // Store only valid positive distances
    }
    delay(PING_INTERVAL_MS);  // Allow acoustic reverberations in the cylinder to decay
  }

  // If every single ping failed, propagate the timeout fault upward
  if (validCount == 0) {
    return -1.0f;
  }

  // Sort valid samples in ascending order using in-place insertion sort.
  // Ideal for tiny embedded arrays (N <= 9): fast, deterministic, and zero heap allocation.
  for (int i = 1; i < validCount; i++) {
    float key = samples[i];
    int j = i - 1;
    while (j >= 0 && samples[j] > key) {
      samples[j + 1] = samples[j];  // Shift larger elements one slot to the right
      j--;
    }
    samples[j + 1] = key;  // Insert current sample into its sorted slot
  }

  // Return the middle element (the median), rejecting high/low echo spikes
  return samples[validCount / 2];
}

// -------------------- LCD Formatting Helper --------------------
// Safely writes a single 20-character line to the LCD.
// Padding with spaces overwrites leftover text from previous screens without
// calling lcd.clear(), which eliminates display flicker.
void printLcdRow(int row, const char* text) {
  char buf[21];  // 20 visible LCD characters + 1 null terminator ('\0')

  // "%-20.20s" formatting rules:
  //   '-'   = left-align the text
  //   '20'  = pad the right side with spaces up to 20 characters total
  //   '.20' = hard-cut anything longer than 20 chars so it cannot overflow
  //           onto another LCD row (on 20x4 screens, Row 0 overflows into Row 2)
  snprintf(buf, sizeof(buf), "%-20.20s", text);

  lcd.setCursor(0, row);  // Move cursor to column 0 of the target row (0–3)
  lcd.print(buf);         // Print the exact 20-character string
}

// -------------------- System Initialization --------------------
void setup() {
  // Start USB Serial at 115200 baud for live CSV telemetry and pour-test logging
  Serial.begin(115200);

  // Configure ultrasonic sensor GPIOs and force TRIG LOW during boot
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  // Initialize I2C bus on explicit ESP32 SDA/SCL pins, then power up the 20x4 LCD
  Wire.begin(I2C_SDA, I2C_SCL);
  lcd.init();
  lcd.backlight();

  // Show brief startup banner confirming LCD power, contrast, and I2C communication
  printLcdRow(0, "Tinaco Water Monitor");
  printLcdRow(1, "MATH 215 Unit 5 SDL");
  printLcdRow(2, "Initializing...");
  printLcdRow(3, "");

  // Print CSV column headers once so Serial Monitor logs can be pasted straight into Google Sheets
  Serial.println("d_sensor_cm,h_calc_cm,V_calc_mL,Fill_pct,Mass_g,Weight_N,z_bar_cm");

  delay(1000);  // Hold splash screen for 1 second before starting live measurements
}

// -------------------- Main Measurement & Calculus Loop --------------------
void loop() {
  // 'static' preserves this variable across loop() iterations without using a global.
  // It initializes to 0 only once on boot.
  static unsigned long timeoutCount = 0;

  // Acquire median-filtered ultrasonic distance (returns -1.0f if all pings fail)
  float dCm = readFilteredDistanceCm();

  // -------------------- Sensor Fault Handler --------------------
  if (dCm < 0.0f) {
    timeoutCount++;  // Increment consecutive failure counter (proves ESP32 is not frozen)
    char line[21];   // Temporary buffer for building dynamic 20-char LCD rows

    // Row 0: High-visibility banner (exact 20 chars) so fault state stands out immediately
    printLcdRow(0, "!! SENSOR TIMEOUT !!");

    // Row 1: Inject live pin constants (%d = signed int) so wiring info never goes stale
    snprintf(line, sizeof(line), "TRIG:%d  ECHO:%d", TRIG_PIN, ECHO_PIN);
    printLcdRow(1, line);

    // Row 2: Concrete hardware checklist (exact 20 chars) for quick bench debugging
    printLcdRow(2, "Check 5V/GND/Divider");

    // Row 3: Live heartbeat counter (%lu = unsigned long) confirming active retries
    snprintf(line, sizeof(line), "Retrying... #%lu", timeoutCount);
    printLcdRow(3, line);

    // Mirror the same fault and retry count to Serial Monitor for logging
    Serial.printf("ERROR: Sensor timeout (#%lu)\n", timeoutCount);

    delay(500);  // Wait 0.5 s before retrying so the counter updates at a readable pace
    return;      // Exit loop() early so invalid (-1.0) data never hits the calculus math
  }

  // Sensor responded with a valid distance—reset the consecutive timeout counter
  timeoutCount = 0;

  // -------------------- 1. Water Depth Conversion --------------------
  // Convert top-down sensor distance (d) to bottom-up water height (h = D_empty - d).
  // Clamp h to [0, H_MAX_CM] so minor empty-tank noise never produces negative volumes,
  // and overfills stay within the valid straight-wall cylindrical model.
  float hCm = constrain(D_EMPTY_CM - dCm, 0.0f, H_MAX_CM);

  // -------------------- 2. Cylindrical Triple-Integral Equations --------------------
  // Volume: V(h) = triple integral of r dz dr dtheta = pi * R^2 * h
  // Since R and h are in cm, cm^3 maps 1:1 to milliliters (mL).
  float volMl = PI * R_INNER_CM * R_INNER_CM * hCm;

  // Fill Percentage: ratio of current volume V(h) to max straight-wall volume V(H),
  // which simplifies to (h / H) * 100. Guard against divide-by-zero if H_MAX_CM <= 0.
  float fillPct = (H_MAX_CM > 0.0f) ? (hCm / H_MAX_CM) * 100.0f : 0.0f;

  // Water Mass (grams): m(h) = triple integral of rho_0 * r dz dr dtheta = rho_0 * V(h)
  float massG = RHO_WATER * volMl;

  // Rooftop Structural Weight (Newtons): W(h) = m_kg(h) * g = (massG / 1000) * 9.81
  float weightN = (massG / 1000.0f) * GRAVITY;

  // Vertical Center of Mass Height (cm): z_bar(h) = M_xy / m(h) = h / 2
  // (By cylindrical symmetry, x_bar = 0 and y_bar = 0 along the central axis.)
  float zBarCm = hCm / 2.0f;

  // -------------------- 3. Update 20x4 LCD Display --------------------
  // Fixed field widths (e.g., %4.1f, %6.1f) keep decimal points aligned so numbers
  // do not jump left and right across the screen as readings change.
  char line[21];

  // Row 0: Water height (cm) and Fill %  [e.g., "h:12.4cm Fill: 63.3%"]
  // Note: "%%" prints a literal '%' sign in snprintf.
  snprintf(line, sizeof(line), "h:%4.1fcm Fill:%5.1f%%", hCm, fillPct);
  printLcdRow(0, line);

  // Row 1: Calculated Volume (mL) and live raw sensor distance d (cm) for calibration
  // [e.g., "V: 577.3mL d:  9.3cm"]
  snprintf(line, sizeof(line), "V:%6.1fmL d:%5.1fcm", volMl, dCm);
  printLcdRow(1, line);

  // Row 2: Mass (g) and downward rooftop load Weight (N) [e.g., "M:  577g   W: 5.66 N"]
  snprintf(line, sizeof(line), "M:%5.0fg   W:%5.2f N", massG, weightN);
  printLcdRow(2, line);

  // Row 3: Vertical center-of-mass height z_bar (cm) [e.g., "z_bar:  6.20 cm     "]
  snprintf(line, sizeof(line), "z_bar:%6.2f cm", zBarCm);
  printLcdRow(3, line);

  // -------------------- 4. Serial CSV Telemetry --------------------
  // Outputs one comma-separated row matching the setup() header:
  // d_sensor_cm, h_calc_cm, V_calc_mL, Fill_pct, Mass_g, Weight_N, z_bar_cm
  Serial.printf("%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.2f\n",
                dCm, hCm, volMl, fillPct, massG, weightN, zBarCm);

  // Sampling cadence: 9 pings * 40 ms (~360 ms) + 600 ms delay ~= 1 full update per second
  delay(600);
}