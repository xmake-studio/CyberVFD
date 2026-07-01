#include "StringUtils.h"

// Получение длины строки в символах UTF-8
int utf8Length(const String &str) {
    int length = 0;
    for (unsigned int i = 0; i < str.length(); ) {
        byte c = str[i];
        if (c < 0x80) i += 1; // Однобайтовый символ (ASCII)
        else if ((c & 0xE0) == 0xC0) i += 2; // Двухбайтовый
        else if ((c & 0xF0) == 0xE0) i += 3; // Трехбайтовый
        else if ((c & 0xF8) == 0xF0) i += 4; // Четырехбайтовый
        else i++; // Неизвестный/ошибочный байт
        length++;
    }
    return length;
}

// Получение символа по индексу
String utf8CharAt(const String &str, int index) {
    String result = "";
    int current = 0;
    int strLength = utf8Length(str);
    
    if (index < 0 || index >= strLength) return result; // Проверка индекса

    for (unsigned int i = 0; i < str.length(); ) {
        if (current == index) {
            // Определение количества байт в символе
            int bytes = 1;
            byte c = str[i];
            if (c < 0x80) bytes = 1;
            else if ((c & 0xE0) == 0xC0) bytes = 2;
            else if ((c & 0xF0) == 0xE0) bytes = 3;
            else if ((c & 0xF8) == 0xF0) bytes = 4;

            // Сборка символа
            for (int j = 0; j < bytes && i + j < str.length(); j++) {
                result += str[i + j];
            }
            break;
        }
        
        // Переход к следующему символу
        byte c = str[i];
        if (c < 0x80) i += 1;
        else if ((c & 0xE0) == 0xC0) i += 2;
        else if ((c & 0xF0) == 0xE0) i += 3;
        else if ((c & 0xF8) == 0xF0) i += 4;
        else i++;
        current++;
    }
    return result;
}

// Удаление символа по индексу
String utf8RemoveCharAt(String &str, int index) {
    int current = 0;
    int strLength = utf8Length(str);
    
    if (index < 0 || index >= strLength) return str; // Проверка индекса

    for (unsigned int i = 0; i < str.length(); ) {
        if (current == index) {
            // Определение количества байт в символе
            int bytes = 1;
            byte c = str[i];
            if (c < 0x80) bytes = 1;
            else if ((c & 0xE0) == 0xC0) bytes = 2;
            else if ((c & 0xF0) == 0xE0) bytes = 3;
            else if ((c & 0xF8) == 0xF0) bytes = 4;

            // Удаление символа
            str.remove(i, bytes);
            break;
        }
        
        // Переход к следующему символу
        byte c = str[i];
        if (c < 0x80) i += 1;
        else if ((c & 0xE0) == 0xC0) i += 2;
        else if ((c & 0xF0) == 0xE0) i += 3;
        else if ((c & 0xF8) == 0xF0) i += 4;
        else i++;
        current++;
    }
    return str;
}

// Поиск байтовой позиции символа по его индексу
unsigned int getBytePositionByCharIndex(const String &str, int index) {
    unsigned int bytePos = 0;
    int current = 0;
    while (bytePos < str.length() && current < index) {
        byte c = str[bytePos];
        if (c < 0x80) bytePos += 1;
        else if ((c & 0xE0) == 0xC0) bytePos += 2;
        else if ((c & 0xF0) == 0xE0) bytePos += 3;
        else if ((c & 0xF8) == 0xF0) bytePos += 4;
        else bytePos++;
        current++;
    }
    return bytePos;
}

// Вставка UTF-8 символа на указанный индекс
String utf8Insert(const String &str, int index, const String &charToInsert) {
    if(charToInsert.length() == 0) {
        return str;
    }
    int strLength = utf8Length(str);
    int insertIndex = constrain(index, 0, strLength);

    // Найти байтовую позицию вставки
    unsigned int bytePos = getBytePositionByCharIndex(str, insertIndex);

    // Разделить строку на две части и вставить символ
    String part1 = str.substring(0, bytePos);
    String part2 = str.substring(bytePos);
    return part1 + charToInsert + part2;
}

// Извлечение подстроки по индексу символа и длине
String utf8Substring(const String &str, int startIndex, int length) {
    int totalChars = utf8Length(str);

    // Валидация индекса и длины
    if (startIndex < 0) startIndex = 0;
    if (startIndex >= totalChars) return String(); // Индекс вне диапазона
    if (length <= 0) return String(); // Длина <= 0
    if (startIndex + length > totalChars) {
        length = totalChars - startIndex; // Обрезаем до конца строки
    }

    // Найти байтовые позиции начала и конца подстроки
    unsigned int startByte = getBytePositionByCharIndex(str, startIndex);
    unsigned int endByte = getBytePositionByCharIndex(str, startIndex + length);

    // Ограничение endByte длиной строки
    if (endByte > str.length()) endByte = str.length();

    // Извлечение подстроки
    return str.substring(startByte, endByte);
}

// Циклическое смещение строки влево на заданное количество символов
String utf8RotateLeft(const String &str, int offset) {
    int totalChars = utf8Length(str);

    // Валидация
    if (totalChars <= 1 || offset <= 0) return str;

    // Ограничиваем смещение длиной строки
    offset = offset % totalChars;

    if (offset == 0) return str; // Нет смещения

    // Найти байтовую позицию символа, на котором будет разрыв
    unsigned int splitBytePos = getBytePositionByCharIndex(str, offset);

    // Разделить строку на две части
    String part1 = str.substring(0, splitBytePos);     // Первая часть (offset символов)
    String part2 = str.substring(splitBytePos);        // Остальная часть

    // Собрать строку с новым порядком
    return part2 + part1;
}

String utf8rus2(String source)
{
  int i,j,k;
  unsigned char n;
  k = source.length(); 
  i = j = 0;
  while (i < k) {
    n = source[i]; i++;

    if (n >= 127) {
      switch (n) {
        case 208: {
          n = source[i];
          if (n == 129) { source[i] = 192; } // перекодируем букву Ё
          i++;
          break;
        }
        case 209: {
          n = source[i];
          if (n == 145) { source[i] = 193; } // перекодируем букву ё
          i++;
          break;
        }
      }
    }
  }
  return source;
}