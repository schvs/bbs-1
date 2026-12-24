// === КАЛИБРОВОЧНЫЕ НАСТРОЙКИ ===
const uint8_t  SAMPLE_RATE_OCR = 61;   // Частота дискретизации: 61 (~8 кГц, стандарт), 44 (~11 кГц, выше/быстрее), 77 (~6.4 кГц, ниже/жирнее)
const uint16_t STUTTER_MASK    = 511;  // Длина петли эффекта Stutter в сэмплах (только степени двойки минус 1: 127, 255, 511, 1023, 2047)
const uint8_t  PITCH_SHIFT_X   = 2;    // Множитель скорости для кнопки 2x Speed (2 = октава вверх, 3 или 4 = выше)
const uint8_t  POT_MIN_SHIFT   = 1;    // Минимальный сдвиг для крутилки p16 (увеличьте до 2..3, если в крайнем положении тишина)
const uint8_t  POT_SMOOTH      = 2;    // Сглаживание потенциометра (2 = плавно, 3 = максимально стабильно без шума)
const unsigned long DEBOUNCE_DELAY = 120; // Защита от дребезга кнопок в мс (увеличьте до 180, если кнопки срабатывают дважды)

// === ПИНЫ ПОДКЛЮЧЕНИЯ ===
const uint8_t PIN_SPEAKER     = 9;
const uint8_t PIN_POT         = A0;
const uint8_t PIN_LED         = 13;    // Встроенный светодиод для индикации текущего банка
const uint8_t MODE_PINS[6]    = {2, 3, 4, 5, 6, 7};
const uint8_t PIN_BTN_STUTTER = 8;
const uint8_t PIN_BTN_DOUBLE  = 10;

volatile uint32_t t = 0;               // Счётчик сэмплов
volatile uint32_t stutterStart = 0;    // Точка старта лупа для Stutter
volatile uint8_t  bank = 0;            // Текущий банк (0..3)
volatile uint8_t  slot = 0;            // Выбранный пэд в банке (0..5)
volatile uint16_t potRaw = 512;        // Значение потенциометра (0..1023)

volatile bool fxStutter = false;
volatile bool fxDouble  = false;

bool lastModeBtnState[6] = {HIGH, HIGH, HIGH, HIGH, HIGH, HIGH};
unsigned long lastDebounceTime[6] = {0, 0, 0, 0, 0, 0};
bool bankComboLocked = false;

void setup() {
  pinMode(PIN_SPEAKER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);

  for (uint8_t i = 0; i < 6; i++) {
    pinMode(MODE_PINS[i], INPUT_PULLUP);
  }
  pinMode(PIN_BTN_STUTTER, INPUT_PULLUP);
  pinMode(PIN_BTN_DOUBLE, INPUT_PULLUP);

  cli();

  // --- Timer1: Fast PWM 8-bit на пине D9 (~62.5 кГц) ---
  TCCR1A = _BV(COM1A1) | _BV(WGM10);
  TCCR1B = _BV(WGM12) | _BV(CS10);
  OCR1A = 0;

  // --- Timer2: прерывание генерации звука ---
  TCCR2A = _BV(WGM21);
  TCCR2B = _BV(CS21) | _BV(CS20);
  OCR2A = SAMPLE_RATE_OCR;
  TIMSK2 = _BV(OCIE2A);

  sei();
}

ISR(TIMER2_COMPA_vect) {
  uint8_t sample = 0;

  uint8_t p8   = (potRaw >> 7) + POT_MIN_SHIFT; // ~1..8
  uint8_t p16  = (potRaw >> 6) + POT_MIN_SHIFT; // ~1..16
  uint8_t p32  = (potRaw >> 5) + POT_MIN_SHIFT; // ~1..32
  uint8_t p255 = potRaw >> 2;                   // 0..255

  uint32_t activeT = fxStutter ? (stutterStart + (t & STUTTER_MASK)) : t;
  uint8_t activeMode = (bank * 6) + slot;

  switch (activeMode) {
    // === БАНК 1 (Классика и база) ===
    case 0:  sample = activeT * ((activeT >> p16 | activeT >> 8) & 63 & activeT >> 4); break;
    case 1:  sample = activeT * ((activeT >> p16 | activeT >> 8) & 63); break;
    case 2:  sample = (activeT * 5 & activeT >> 7) | (activeT * 3 & activeT >> p16); break;
    case 3:  sample = (activeT * (activeT >> 5 | activeT >> 8)) >> (activeT >> p16); break;
    case 4:  sample = activeT * ((activeT >> 9 | activeT >> 13) & 15) & (activeT >> p16); break;
    case 5:  sample = ((activeT * (activeT >> 8 | activeT >> 9) & 46 & activeT >> 8)) ^ (activeT & activeT >> p16 | activeT >> 6); break;

    // === БАНК 2 (Техно, глитч и демосцена) ===
    case 6:  sample = (activeT >> 6 | activeT | activeT >> (activeT >> p16)) * 10 + ((activeT >> 11) & 7); break;
    case 7:  sample = (activeT * ((activeT >> 9 | activeT >> 13) & p32 & activeT >> 6)); break;
    case 8:  sample = ((activeT * 9) & (activeT >> 4)) | ((activeT * 5) & (activeT >> p16)) | ((activeT * 3) & (activeT / 1024)); break;
    case 9:  sample = (activeT | (activeT >> p16 | activeT >> 7)) * activeT & (activeT >> 11 | activeT >> 9); break;
    case 10: sample = ((activeT ^ (activeT >> p16)) * (activeT >> 7)) & p255; break;
    case 11: sample = (activeT >> p16) * (activeT >> 4) | (activeT >> 5); break;

    // === БАНК 3 (Чиптюн, кислота и рейв) ===
    case 12: sample = activeT * (42 & activeT >> p16); break;
    case 13: sample = (activeT * ((activeT >> 9 | activeT >> 13) & 25 & activeT >> p16)); break;
    case 14: sample = ((activeT >> p8) * (activeT >> 9)) ^ (activeT >> 4); break;
    case 15: sample = (activeT * ((activeT >> 3 | activeT >> p16) & 63)) & (activeT >> 4); break;
    case 16: sample = ((activeT * (activeT >> 8 | activeT >> 9) & 46 & activeT >> p16)) ^ (activeT & activeT >> 13 | activeT >> 6); break;
    case 17: sample = ((activeT * 3) & (activeT >> p8)) + ((activeT * 5) & (activeT >> 7)) + ((activeT * 7) & (activeT >> 8)); break;

    // === БАНК 4 (Эксперименты, фракталы и нойз) ===
    case 18: sample = ((activeT >> 4) * (activeT >> p16)) ^ ((activeT >> 5) * (activeT >> 8)); break;
    case 19: sample = ((activeT * p8) & (activeT >> 6)) | ((activeT * 3) & (activeT >> 8)) ^ (activeT >> 9); break;
    case 20: sample = activeT & (activeT >> p16); break;
    case 21: sample = (activeT * (activeT >> p16 | activeT >> 11)) & 255; break;
    case 22: sample = ((activeT >> 5 | activeT << 4) + (activeT >> p16)) ^ (activeT >> 3); break;
    case 23: sample = ((activeT * (activeT >> p16)) ^ (activeT >> 4)) | (activeT >> 8); break;
  }

  OCR1A = sample;
  t += fxDouble ? PITCH_SHIFT_X : 1;
}

void loop() {
  // 1. Сглаженное чтение потенциометра с настройкой POT_SMOOTH
  uint16_t currentPot = analogRead(PIN_POT);
  uint16_t weight = (1 << POT_SMOOTH) - 1;
  uint16_t smoothed = (potRaw * weight + currentPot) >> POT_SMOOTH;
  noInterrupts();
  potRaw = smoothed;
  interrupts();

  // 2. Опрос 6 пэдов выбора формулы в текущем банке
  for (uint8_t i = 0; i < 6; i++) {
    bool reading = digitalRead(MODE_PINS[i]);

    if (reading == LOW && lastModeBtnState[i] == HIGH) {
      if ((millis() - lastDebounceTime[i]) > DEBOUNCE_DELAY) {
        noInterrupts();
        slot = i;
        t = 0;
        interrupts();
        lastDebounceTime[i] = millis();
      }
    }
    lastModeBtnState[i] = reading;
  }

  // 3. Опрос кнопок эффектов (7 и 8) и смена банка (7 + 8)
  bool stutterPressed = (digitalRead(PIN_BTN_STUTTER) == LOW);
  bool doublePressed  = (digitalRead(PIN_BTN_DOUBLE) == LOW);

  if (stutterPressed && doublePressed) {
    if (!bankComboLocked) {
      noInterrupts();
      bank = (bank + 1) % 4;
      t = 0;
      fxStutter = false;
      fxDouble = false;
      interrupts();
      bankComboLocked = true;
    }
  } else {
    if (!stutterPressed && !doublePressed) {
      bankComboLocked = false;
    }

    if (stutterPressed && !fxStutter && !bankComboLocked) {
      noInterrupts();
      stutterStart = t;
      fxStutter = true;
      interrupts();
    } else if (!stutterPressed && fxStutter) {
      fxStutter = false;
    }

    fxDouble = (doublePressed && !bankComboLocked);
  }

  // 4. Индикация номера банка светодиодом D13 (1..4 коротких вспышки)
  unsigned long cycle = millis() % 1600;
  uint8_t blinkIndex = cycle / 220;
  bool ledOn = (blinkIndex <= bank) && ((cycle % 220) < 90);
  digitalWrite(PIN_LED, ledOn ? HIGH : LOW);
}
