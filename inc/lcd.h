/*
 * lcd.h
 *
 * Created: Sep 2024
 * Author: Arjan te Marvelde
 *
 * See lcd.cpp for more information
 */
#ifndef USDR_PICO_LCD_H_
#define USDR_PICO_LCD_H_

#include <initializer_list>
#include <stddef.h>
#include <stdint.h>

#include "hardware/spi.h"

#include "fonts.h"

namespace usdr {

class Lcd {
 public:
  static constexpr uint16_t kWidth = 320;
  static constexpr uint16_t kHeight = 240;

  explicit Lcd(spi_inst_t* spi) : spi_(spi) {}
  Lcd(const Lcd&) = delete;
  Lcd& operator=(const Lcd&) = delete;

  void Init();

  // Fills a window with one colour. Returns false if it is out of range.
  bool Clear(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
             uint16_t color);

  // Draws a character, or a null terminated string.
  // Return false if a character is not in the font. The position is not
  // checked!
  bool PutChar(uint16_t x, uint16_t y, char c, const Font& font,
               uint16_t foreground, uint16_t background);
  bool Write(uint16_t x, uint16_t y, const char* text, const Font& font,
             uint16_t foreground, uint16_t background);

  // Test routine called from serial monitor
  void Test();

 private:
  void Reset();
  bool SetWindow(uint16_t x, uint16_t y, uint16_t width, uint16_t height);
  void SendCommand(uint8_t command, std::initializer_list<uint8_t> data = {});
  void SendData(const uint8_t* data, size_t length);

  spi_inst_t* spi_;
};

}  // namespace usdr

#endif  // USDR_PICO_LCD_H_
