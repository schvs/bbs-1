const uint8_t PIN_SPEAKER = 9;
const uint8_t PIN_POT     = A0;

// Пины 6 кнопок прямого выбора формул
const uint8_t MODE_PINS[6] = {2, 3, 4, 5, 6, 7};

// Пины 2 кнопок живых перформанс-эффектов
const uint8_t PIN_BTN_STUTTER = 8;
const uint8_t PIN_BTN_DOUBLE  = 10;

volatile uint32_t t = 0;            // Основной счётчик сэмплов (8 кГц)
volatile uint32_t stutterStart = 0; // Точка начала микро-лупа для Stutter
volatile uint8_t mode = 0;          // Активная формула (0..5)
volatile uint16_t potRaw = 512;     // Значение потенциометра (0..1023)

// Флаги активных эффектов (обновляются в loop, читаются в прерывании)
volatile bool fxStutter = false;
volatile bool fxDouble  = false;

// Переменные антидребезга для кнопок 1..6
bool lastModeBtnState[6] = {HIGH, HIGH, HIGH, HIGH, HIGH, HIGH};
unsigned long lastDebounceTime[6] = {0, 0, 0, 0, 0, 0};
const unsigned long DEBOUNCE_DELAY = 120;

void setup() {
  pinMode(PIN_SPEAKER, OUTPUT);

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

  // --- Timer2: прерывание ровно ~8000 раз в секунду ---
  TCCR2A = _BV(WGM21);
  TCCR2B = _BV(CS21) | _BV(CS20);
  OCR2A = 61;
  TIMSK2 = _BV(OCIE2A);

  sei();
}

// Прерывание ~8 кГц: генерация звука и эффектов в реальном времени
ISR(TIMER2_COMPA_vect) {
  uint8_t sample = 0;

  // Масштабирование потенциометра под разные параметры
  uint8_t p16 = (potRaw >> 6) + 1; // 1..16
  uint8_t p32 = (potRaw >> 5) + 1; // 1..32

  // Если зажата кнопка Stutter, зацикливаем последние 512 сэмплов (~64 мс)
  uint32_t activeT = fxStutter ? (stutterStart + (t & 511)) : t;

  switch (mode) {
    case 0: // Пэд 1: Классика viznut (мелодичное 8-битное арпеджио)
      sample = activeT * ((activeT >> p16 | activeT >> 8) & 63 & activeT >> 4);
      break;

    case 1: // Пэд 2: Индустриальный грув (плотный ритм)
      sample = activeT * ((activeT >> p16 | activeT >> 8) & 63);
      break;

    case 2: // Пэд 3: Космический бас и перекаты
      sample = (activeT * 5 & activeT >> 7) | (activeT * 3 & activeT >> p16);
      break;

    case 3: // Пэд 4: Ретро-аркада / 8-битный транс
      sample = (activeT * (activeT >> 5 | activeT >> 8)) >> (activeT >> p16);
      break;

    case 4: // Пэд 5: Сигналы узла связи / телеметрия
      sample = activeT * ((activeT >> 9 | activeT >> 13) & 15) & (activeT >> p16);
      break;

    case 5: // Пэд 6: Жёсткий техно-бас / IDM-глитч
      sample = (activeT * ((activeT >> 9 | activeT >> 13) & p32 & activeT >> 6));
      break;
  }

  OCR1A = sample;

  // Если зажата кнопка 2x Speed — время бежит вдвое быстрее (октава вверх)
  t += fxDouble ? 2 : 1;
}

void loop() {
  // 1. Сглаженное чтение потенциометра (атомарное обновление)
  uint16_t currentPot = analogRead(PIN_POT);
  uint16_t smoothed = (potRaw * 3 + currentPot) >> 2;
  noInterrupts();
  potRaw = smoothed;
  interrupts();

  // 2. Опрос 6 кнопок прямого выбора формул
  for (uint8_t i = 0; i < 6; i++) {
    bool reading = digitalRead(MODE_PINS[i]);

    if (reading == LOW && lastModeBtnState[i] == HIGH) {
      if ((millis() - lastDebounceTime[i]) > DEBOUNCE_DELAY) {
        noInterrupts();
        mode = i;
        t = 0; // Старт новой формулы с начала такта
        interrupts();
        lastDebounceTime[i] = millis();
      }
    }
    lastModeBtnState[i] = reading;
  }

  // 3. Опрос перформанс-кнопок (работают мгновенно, пока удерживаешь)
  bool stutterPressed = (digitalRead(PIN_BTN_STUTTER) == LOW);
  if (stutterPressed && !fxStutter) {
    // Фиксируем момент нажатия, чтобы зациклить текущий кусок ритма
    noInterrupts();
    stutterStart = t;
    fxStutter = true;
    interrupts();
  } else if (!stutterPressed && fxStutter) {
    fxStutter = false;
  }

  fxDouble = (digitalRead(PIN_BTN_DOUBLE) == LOW);
}
