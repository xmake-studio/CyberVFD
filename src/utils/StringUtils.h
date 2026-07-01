#include <Arduino.h>

// Получение длины строки в символах UTF-8
int utf8Length(const String &str);

// Получение символа по индексу
String utf8CharAt(const String &str, int index);

// Удаление символа по индексу
String utf8RemoveCharAt(String &str, int index);

// Вставка UTF-8 символа на указанный индекс
String utf8Insert(const String &str, int index, const String &charToInsert);

// Извлечение подстроки по индексу символа и длине
String utf8Substring(const String &str, int startIndex, int length);

// Циклическое смещение строки влево на заданное количество символов
String utf8RotateLeft(const String &str, int offset);

String utf8rus2(String source);