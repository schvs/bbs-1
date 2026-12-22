/*
 * Bytebeat Synthesizer for Arduino Uno / Nano
 * 
 * Подключение:
 * - Пассивный пьезозуммер (через резистор 200 Ом) -> пин D9 и GND
 * - Потенциометр -> крайние выводы на 5V и GND, средний -> A0
 * - Тактовая кнопка -> пин D2 и GND (используется внутренний INPUT_PULLUP)
 */

#include <avr/io.h>
#include <avr/interrupt.h>

const uint8_t PIN_SPEAKER = 9;
const uint8_t PIN_POT     = A0;
const uint8_t PIN_BUTTON  = 2;

const uint8_t NUM_MODES = 12;

volatile uint32_t t = 0;          // Счётчик сэмплов (8000 тиков в секунду)
volatile uint8_t mode = 0;        // Текущая формула
volatile uint16_t potRaw = 512;   // Сырое значение потенциометра (0..1023)

// Переменные для антидребезга кнопки
bool lastButtonState = HIGH;
unsigned long lastDebounceTime = 0;
const unsigned long DEBOUNCE_DELAY = 180;

void setup() {
  pinMode(PIN_SPEAKER, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  cli(); // Отключаем глобальные прерывания на время настройки таймеров

  // --- 1. Настройка Timer1: Fast PWM 8-bit на пине D9 (~62.5 кГц) ---
  TCCR1A = _BV(COM1A1) | _BV(WGM10);
  TCCR1B = _BV(WGM12) | _BV(CS10); // Предделитель 1 -> 16 МГц / 256 = 62500 Гц
  OCR1A = 0;

  // --- 2. Настройка Timer2: прерывание ровно 8000 раз в секунду ---
  TCCR2A = _BV(WGM21);             // Режим CTC (сброс при совпадении)
  TCCR2B = _BV(CS21) | _BV(CS20);  // Предделитель 32 -> 16 МГц / 32 = 500 кГц
  OCR2A = 61;                      // 500000 / (61 + 1) = 8064 Гц (~8 кГц)
  TIMSK2 = _BV(OCIE2A);            // Разрешаем прерывание по совпадению OCR2A

  sei(); // Включаем прерывания обратно
}

// Прерывание с частотой ~8 кГц: здесь рождается звук
ISR(TIMER2_COMPA_vect) {
  uint8_t sample = 0;
  
  // Мапим значение потенциометра в удобные диапазоны для формул
  uint8_t p16 = (potRaw >> 6) + 1;    // Диапазон 1..16 (для битовых сдвигов)
  uint8_t p32 = (potRaw >> 5) + 1;    // Диапазон 1..32 (для множителей)
  uint8_t p255 = potRaw >> 2;         // Диапазон 0..255 (для масок и порогов)

  switch (mode) {
    case 0: // 1. Классика viznut (мелодичное 8-битное арпеджио)
      sample = t * ((t >> p16 | t >> 8) & 63 & t >> 4);
      break;

    case 1: // 2. Индустриальный грув (плотный ритмический рисунок)
      sample = t * ((t >> p16 | t >> 8) & 63);
      break;

    case 2: // 3. Космический бас и перекаты
      sample = (t * 5 & t >> 7) | (t * 3 & t >> p16);
      break;

    case 3: // 4. Ретро-аркада / 8-битный транс
      sample = (t * (t >> 5 | t >> 8)) >> (t >> p16);
      break;

    case 4: // 5. Сигналы узла связи / телеметрия спутника
      sample = t * ((t >> 9 | t >> 13) & 15) & (t >> p16);
      break;

    case 5: // 6. Глубокий пульсирующий дрон
      sample = ((t * (t >> 8 | t >> 9) & 46 & t >> 8)) ^ (t & t >> p16 | t >> 6);
      break;

    case 6: // 7. Жёсткое техно / дисторшн-бас
      sample = (t >> 6 | t | t >> (t >> p16)) * 10 + ((t >> 11) & 7);
      break;

    case 7: // 8. Ломаный ритм / IDM-глитч
      sample = (t * ((t >> 9 | t >> 13) & p32 & t >> 6));
      break;

    case 8: // 9. Мелодия в духе старых демосцен
      sample = ((t * 9) & (t >> 4)) | ((t * 5) & (t >> p16)) | ((t * 3) & (t / 1024));
      break;

    case 9: // 10. Фрактальная сирена / лазер
      sample = (t | (t >> p16 | t >> 7)) * t & (t >> 11 | t >> 9);
      break;

    case 10: // 11. Электрический треск / радиопомехи
      sample = ((t ^ (t >> p16)) * (t >> 7)) & p255;
      break;

    case 11: // 12. Гипнотический минимал-пульс
      sample = (t >> p16) * (t >> 4) | (t >> 5);
      break;
  }

  OCR1A = sample; // Отправляем 8-битный сэмпл в ШИМ на пине D9
  t++;
}

void loop() {
  // 1. Плавное считывание потенциометра (простой экспоненциальный фильтр)
  uint16_t currentPot = analogRead(PIN_POT);
  potRaw = (potRaw * 3 + currentPot) >> 2;

  // 2. Обработка нажатия кнопки переключения формул
  bool reading = digitalRead(PIN_BUTTON);

  if (reading == LOW && lastButtonState == HIGH) {
    if ((millis() - lastDebounceTime) > DEBOUNCE_DELAY) {
      mode = (mode + 1) % NUM_MODES; // Следующая формула по кругу
      t = 0;                         // Сбрасываем такт, чтобы трек пошёл с начала
      lastDebounceTime = millis();
    }
  }

  lastButtonState = reading;
}
