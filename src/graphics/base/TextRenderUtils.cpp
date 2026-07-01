#include "TextRenderUtils.h"
#include "vector"
#include "utils/StringUtils.h"

void setTextHeight(GrayCanvas* gfx, int8_t desiredHeight, bool isBold) {
    const GFXfont* fontArray = isBold 
    ? FreeSansBoldFonts 
    : FreeSansFonts;
  
    const GFXfont* bestFont = nullptr;
    uint8_t bestSize = 0;
    int16_t closestDiff = INT16_MAX;
  
    for (uint8_t i = 0; i < fontCount; i++) {
      const uint8_t size = fontSizes[i];
      const int16_t diff = static_cast<int16_t>(size) - desiredHeight;
      const int16_t absDiff = abs(diff);
  
      // Приоритет: меньшая разница
      if (absDiff < closestDiff) {
          closestDiff = absDiff;
          bestSize = size;
          bestFont = &fontArray[i];
      }
      // При равной разнице выбираем меньший шрифт (для экономии пространства)
      else if (absDiff == closestDiff && diff < 0) {
          bestSize = size;
          bestFont = &fontArray[i];
      }
    }
  
    if (bestFont) {
      gfx->setFont(bestFont);
      gfx->setTextSize(1); // Сброс масштаба
      
      // Рассчет масштаба только для увеличения
      if (desiredHeight > bestSize) {
          const uint8_t scale = static_cast<uint8_t>(
              round(static_cast<float>(desiredHeight)/bestSize)
          );
          gfx->setTextSize(scale > 0 ? scale : 1);
      }
    }
  }
  
  std::vector<String> splitString(const String& input, const String& delimiters) {
    std::vector<String> result;
    String token;
    //bool tokenOfDelimeters;
    
    for (char c : input) {
        // Проверяем, является ли текущий символ разделителем
        if (delimiters.indexOf(c) != -1) {
            if (token.length() > 0) {
              if(c != '\n') {
                token += c;
              }
              result.push_back(token);
              //result.back();
              //result.pop_back();
              token = "";
              if(c == '\n') {
                token += c;
              }
            }else {
              //if(c != '\n')
              //{
                //auto back = result.back();
                //result.pop_back();
                //back += c;
                result.push_back(String(c));
              //}else{
              //  result.push_back("\n");
              //}
            }
        } else {
            token += c;
        }
    }
    
    // Добавляем последний токен, если есть
    if (token.length() > 0) {
        result.push_back(token);
    }
    
    return result;
  }
  
  Rect drawTextInRect(GrayCanvas* gfx, String txt, Rect rect, int8_t aligmentX, int8_t aligmentY, bool fillBg, int lineSpacing, const char* delimiters) 
  {
    int16_t cx, cy;
    return drawTextInRect(gfx, txt, rect, aligmentX, aligmentY, UINT16_MAX, &cx, &cy, true, fillBg, lineSpacing, delimiters);
  }

  Rect drawTextInRect(GrayCanvas* gfx, String text, Rect rect, int8_t aligmentX, int8_t aligmentY, uint16_t symbolIndex, int16_t* cursorPosX, int16_t* cursorPosY, bool renderText, bool fillBg, int lineSpacing, const char* delimiters) 
  {
    const auto _wrap = gfx->wrapFlag();

    bool findCursorPos = symbolIndex != UINT16_MAX;

    if(findCursorPos && text.length() == 0){
      text = " "; //yep, for empty text and cursor
    }
    
    //const auto text = utf8rus2(txt.c_str());

    Rect resultingRect = Rect();
    
    gfx->setTextWrap(false);
    //lineSpacing += 1;
     // Получаем параметры шрифта
     int16_t fontHeight, fontYOffset;
     if (gfx->font()) {
        // Для пользовательских шрифтов
          GFXglyph *glyph = &gfx->font()->glyph[1];
          uint8_t firstChar = gfx->font()->first;
          uint8_t c = 'R'; // Берем символ с известной высотой
          if (c >= firstChar && c - firstChar < gfx->font()->last) {
              glyph = &gfx->font()->glyph[c - firstChar];
          }
          fontHeight = glyph->height;
         fontYOffset = gfx->font()->yAdvance - fontHeight;//glyph->yOffset;
         fontYOffset /= 2;
         fontYOffset += 1;
     } else {
         fontHeight = 8; // Значение по умолчанию для встроенного шрифта
         fontYOffset = 0;
     }

     fontHeight *= gfx->tsy();
     fontYOffset *= gfx->tsy();

     int lineHeight = fontHeight + fontYOffset + lineSpacing;
  
     // Разбиваем текст на токены
     std::vector<String> tokens = splitString(text, delimiters);
  
     // Разбиваем на строки
     std::vector<String> lines;
     String currentLine;
     int currentWidth = 0;
     int maxLineWidth = 0;
  
     int index = 0;

     for (const String& token : tokens) {
         int16_t x1, y1;
         uint16_t tokenWidth, th;
         bool mustBeNewLine = token.startsWith("\n");
         const auto _token = mustBeNewLine ? token.substring(1) : token;
         // Учитываем реальную ширину с учетом смещения
  
         String newCurrentLine = currentLine + _token;
         gfx->getTextBounds(newCurrentLine, 0, 0, &x1, &y1, &tokenWidth, &th);
         int realWidth = abs(x1) + tokenWidth;
         
  
         // Проверяем, помещается ли токен в текущую строку
         /* (currentLine.isEmpty()) {
             // Если строка пуста - добавляем токен всегда
             currentLine = _token;
             currentWidth = realWidth;
         } else*/ 
         {
             // Проверяем с учетом пробела между токенами
             /*int spaceWidth = 0;
             uint16_t _w;
             if (!currentLine.isEmpty() && !_token.startsWith(" ")) {
                 getTextBounds(" ", 0, 0, &x1, &y1, &_w, &th);
                 spaceWidth = _w;
             }*/
  
             if (realWidth < rect.w && !mustBeNewLine) {
                 currentLine = newCurrentLine;
                 currentWidth = realWidth;
             } else {
                 // Сохраняем текущую строку
                 if(mustBeNewLine)
                 {
                   lines.push_back(currentLine + '\n');
                 }else{
                   lines.push_back(currentLine);
                 }
                 maxLineWidth = std::max(maxLineWidth, currentWidth);
  
                 if(mustBeNewLine && _token.length() == 0 && index + 1 == tokens.size())
                 {
                  currentLine = "\n";
                 }else{
                  currentLine = _token;
                 }
                 // Начинаем новую строку
                 currentWidth = realWidth - currentWidth;
             }
         }

        index++;
     }
  
     if (currentLine.length() > 0) {
         lines.push_back(currentLine);
         maxLineWidth = std::max(maxLineWidth, currentWidth);
     }
  
     // Вычисляем позицию по вертикали
     int totalHeight = lines.size() * lineHeight - lineSpacing;
     int startY = rect.y + fontHeight;
     
     switch (aligmentY) {
         case ALIG_TOP:
             startY = rect.y + fontHeight;
             break;
         case ALIG_CENTER:
             startY = rect.y + (rect.h - totalHeight) / 2 + fontHeight;
             break;
         case ALIG_BOTTOM:
             startY = rect.y + rect.h - totalHeight + fontHeight;
             break;
     }
  
     
     if(!gfx->font())
     {
       startY -= fontHeight;
     }else{
       startY -= 1;  
     }

     uint16_t currSymbolIndex;
  
     // Отрисовка строк
     for (int i = 0; i < lines.size(); i++) {
         String line = lines[i];

         auto _line = line;
         _line.replace("\n", "");
         
         // Измеряем реальную ширину строки
         int16_t x1, y1;
         uint16_t lineWidth, th;
         gfx->getTextBounds(_line, 0, 0, &x1, &y1, &lineWidth, &th);
         int realLineWidth = x1 + lineWidth;
    
          // Вычисляем позицию по горизонтали
          int xPos = rect.x;
          switch (aligmentX) {
              case ALIG_LEFT:
                  xPos = rect.x - x1; // Учитываем смещение шрифта
                  break;
              case ALIG_CENTER:
                  xPos = rect.x + (rect.w - realLineWidth) / 2 - x1;
                  break;
              case ALIG_RIGHT:
                  xPos = rect.x + rect.w - realLineWidth - x1;
                  break;
          }

          auto y = startY + i * lineHeight;
          int16_t x2, y2;
          uint16_t w2, h2;
          gfx->getTextBounds(_line, xPos, y, &x2, &y2, &w2, &h2);
          auto fillingRect = Rect(x2, y2, w2, h2);
          resultingRect = resultingRect.encapsulate(fillingRect);
         if(fillBg && renderText)
         {
          gfx->fillRect(fillingRect.x, fillingRect.y, fillingRect.w, fillingRect.h, gfx->bg());
         }
         // Отрисовываем строку
         gfx->setCursor(xPos, y);
         if(findCursorPos)
         {
          auto len = utf8Length(line);
          auto newLen = currSymbolIndex + len;
          if(newLen <= symbolIndex)
          {
            if(renderText || newLen == symbolIndex)
            {
              gfx->print(_line);
            }
          }
          else
          {
            auto ind = symbolIndex - currSymbolIndex;
            _line = utf8Substring(line, 0, ind);
            _line.replace("\n", "");
            gfx->print(_line);
            *cursorPosX = gfx->getCursorX();
            *cursorPosY = gfx->getCursorY();
            if(renderText)
            {
              _line = utf8Substring(line, ind, len - ind);
              _line.replace("\n", "");
              gfx->print(_line);
            }
            findCursorPos = false;
          }
          currSymbolIndex += len;
         }else if(renderText){
           gfx->print(_line);
         }
        }
        
        if(findCursorPos)
        {
          *cursorPosX = gfx->getCursorX();
          *cursorPosY = gfx->getCursorY();
        }
        
    //gfx->print(tokens[tokens.size() - 1].length());
    gfx->setTextWrap(_wrap);

    return resultingRect;
  }
  
  Rect getScreenRect(GrayCanvas* gfx)
  { 
    Rect screenRect;
    screenRect.w = gfx->width();
    screenRect.h = gfx->height();
    screenRect.x = 0;
    screenRect.y = 0;
    return screenRect;
  }