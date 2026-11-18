# Модуль 4.2 Домашнє завдання: I²C знайомство

Домашнє завдання: I²C знайомство

Опис роботи з дисплеєм в LMS.

## Завдання

Ознайомитися з документацією на компоненти для практичного заняття

- OLED дисплей SSD1306
- RTC DS1307
- Memory AT24C32E

Скласти план роботи з дисплеєм (послідовність даних які треба відправити на які адреси). Наприклад:

- Display OFF (0xAE)
- set multiplex (для висоти: 0x1F для 32, 0x3F для 64)
- set display offset (0xD3, 0x00)
- set start line (0x40)
- addressing mode (0x20, 0x00/0x02 залежно від плану)
- segment remap (0xA0/0xA1)
- COM scan direction (0xC0/0xC8)
- COM pins config (0xDA, значення залежить від 32/64)
- contrast (0x81, value)
- precharge (0xD9, value)
- vcomh (0xDB, value)
- charge pump / regulator enable (якщо є; у SSD1306 це 0x8D, 0x14)
- Display ON (0xAF)

Опційно: намалювати блок-схему.
