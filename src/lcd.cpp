/*
 * lcd.cpp
 *
 * Created: Sep 2024
 * Author: Arjan te Marvelde
 *
 *
 * This file contains the driver for a Waveshare 240x320 colour LCD display,
 * based on a
 * IL9341 controller. In contrast with a 16x2 alphanumeric display, this one is
 * graphical and uses a SPI interface.
 * For alphanumeric solutions please download a previous version.

   kPinLcdBacklight         10          // Pin 14: LCD backlight, on
   kPinLcdReset             11          // Pin 15: LCD reset, on
   kPinLcdData              12          // Pin 16: LCD data/control, on
   kPinLcdSelect            13          // Pin 17: Not connected, do not use
   kPinLcdClock             14          // Pin 19: LCD SPI clock
   kPinLcdMosi              15          // Pin 20: LCD SPI data

 * The Waveshare TFT display and the ILI9341 controller have been configured for
 * a portrait orientation by default. The controller contains Graphic RAM memory
 * that refreshes the display in a certain order determined by some settings.
 * The writing of pixels from MCU into the GRAM also follows a certain preset
 * order. This writing is sequential, without specific addressing.
 * The default order is line (page) after line.
 * The order refresh and GRAM writing can be set with the Memory Access Control
 * command (0x36).
 *
 * This command has the following bits in the data field:
 * 7 - MY   Row address order, how pixels are transferred from MCU to GRAM
 * 6 - MX   Column address order, how pixels are transferred from MCU to GRAM
 * 5 - MV   Row/Column swap, write columns instead of rows. This is handy when
 *          display in landscape.
 * 4 - ML   Vertical refresh order, how pixels are transferred from GRAM to
 *          display
 * 3 - BGR  BGR color order instead of RGB
 * 2 - MH   Horizontal refresh order, how pixels are transferred from GRAM to
 *          display
 * 1 - X
 * 0 - X
 * You need to play with bits 7, 6 and 5 to get the proper orientation.
 * In my case 101 worked for a 320 wide x 240 high display with origin in the
 * upper left corner.
 * Changing the refresh order (ML or MH) will flip the display vertically or
 * horizontally respectively.
 *
 * Transferring actual pixel data from MCU to GRAM can be initiated by either
 * Memory write (0x2C) or Memory write continue (0x3C) commands. The first
 * command resets the page and column pointers to the page origin, while the
 * other command continues from the last position.
 */

#include "lcd.h"

#include "hardware/gpio.h"
#include "pico/stdlib.h"

#include "lcd_colors.h"
#include "usdr.h"

namespace usdr {
namespace {

constexpr uint32_t kOutputMask = (1u << kPinLcdBacklight) |
                                 (1u << kPinLcdReset) | (1u << kPinLcdData) |
                                 (1u << kPinLcdSelect);

/** ILI9341 commands **/
constexpr uint8_t kNop = 0x00;            // No Operation
constexpr uint8_t kSoftwareReset = 0x01;  // Software reset
constexpr uint8_t kSleepOn = 0x10;        // Sleep mode ON
constexpr uint8_t kSleepOff = 0x11;       // Sleep mode OFF
constexpr uint8_t kPartialModeOn = 0x12;  // Set partial mode
constexpr uint8_t kNormalModeOn = 0x13;   // Set normal mode
constexpr uint8_t kInverseOff = 0x20;     // Turn inverse mode OFF
constexpr uint8_t kInverseOn = 0x21;      // Turn inverse mode ON
constexpr uint8_t kSetGamma = 0x26;       // Set gamma
constexpr uint8_t kDisplayOff = 0x28;     // Turn display OFF
constexpr uint8_t kDisplayOn = 0x29;      // Turn display ON

constexpr uint8_t kSetColumn = 0x2A;  // Set column address
constexpr uint8_t kSetPage = 0x2B;    // Set page address
constexpr uint8_t kMemoryWrite =
    0x2C;  // Memory write, after reset window start location
constexpr uint8_t kSetColor = 0x2D;             // Color set
constexpr uint8_t kSetPartialArea = 0x30;       // Partial area set
constexpr uint8_t kScrollArea = 0x33;           // Vertical scrolling area
constexpr uint8_t kTearingOff = 0x34;           // Tear effect line OFF
constexpr uint8_t kTearingOn = 0x35;            // Tear effect line ON
constexpr uint8_t kMemoryAccessControl = 0x36;  // Memory access control
constexpr uint8_t kScrollStart = 0x37;          // Vertical scroll start address
constexpr uint8_t kIdleOff = 0x38;      // Idle mode off, full color range
constexpr uint8_t kIdleOn = 0x39;       // Idle mode on, reduced color range
constexpr uint8_t kPixelFormat = 0x3A;  // Pixel format set
constexpr uint8_t kMemoryWriteContinue =
    0x3C;  // Memory write, continuing from last location
constexpr uint8_t kSetTearScanline = 0x44;  // Set tear scanline
constexpr uint8_t kSetBrightness = 0x51;    // Set display brightness
constexpr uint8_t kWriteControl = 0x53;     // Write CTRL display
constexpr uint8_t kSetAdaptiveBrightness =
    0x55;                                    // Set adaptive brightness control
constexpr uint8_t kSetMinBrightness = 0x5E;  // Set CABC minimum brightness

constexpr uint8_t kRgbControl = 0xB0;           // RGB interface signal control
constexpr uint8_t kFrameControlNormal = 0xB1;   // Frame control (normal mode)
constexpr uint8_t kFrameControlIdle = 0xB2;     // Frame control (idle mode)
constexpr uint8_t kFrameControlPartial = 0xB3;  // Frame control (partial mode)
constexpr uint8_t kInversionControl = 0xB4;     // Display inversion control
constexpr uint8_t kBlankingControl = 0xB5;      // Blanking porch control
constexpr uint8_t kDisplayFunctionControl = 0xB6;  // Display function control

constexpr uint8_t kPowerControl1 = 0xC0;  // Power control 1
constexpr uint8_t kPowerControl2 = 0xC1;  // Power control 2
constexpr uint8_t kVcomControl1 = 0xC5;   // VCOM control 1
constexpr uint8_t kVcomControl2 = 0xC7;   // VCOM control 2

constexpr uint8_t kPositiveGamma = 0xE0;  // Positive gamma correction
constexpr uint8_t kNegativeGamma = 0xE1;  // Negative gamma correction

constexpr uint8_t HighByte(uint16_t value) { return value >> 8; }
constexpr uint8_t LowByte(uint16_t value) { return value & 0xff; }

}  // namespace

void Lcd::SendCommand(uint8_t command, std::initializer_list<uint8_t> data) {
  gpio_put(kPinLcdData, 0);
  spi_write_blocking(spi_, &command, 1);
  if (data.size() > 0) {
    SendData(data.begin(), data.size());
  }
}

void Lcd::SendData(const uint8_t* data, size_t length) {
  gpio_put(kPinLcdData, 1);
  spi_write_blocking(spi_, data, length);
}

void Lcd::Reset() {
  sleep_ms(20);
  gpio_put(kPinLcdReset, 0);
  sleep_ms(20);
  gpio_put(kPinLcdReset, 1);
  sleep_ms(100);  // Let ILI9341 finish (20ms does not work!)
}

bool Lcd::SetWindow(uint16_t x, uint16_t y, uint16_t width, uint16_t height) {
  if ((x >= kWidth) || (y >= kHeight) || (width > kWidth - x) ||
      (height > kHeight - y)) {
    return false;
  }

  const uint16_t x_end = x + width - 1;
  const uint16_t y_end = y + height - 1;
  SendCommand(kSetColumn,
              {HighByte(x), LowByte(x), HighByte(x_end), LowByte(x_end)});
  SendCommand(kSetPage,
              {HighByte(y), LowByte(y), HighByte(y_end), LowByte(y_end)});
  SendCommand(kMemoryWrite);  // Point at window start address
  return true;
}

bool Lcd::Clear(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                uint16_t color) {
  if (!SetWindow(x, y, width, height)) {
    return false;
  }

  uint8_t line[2 * kWidth];  // One display line
  for (int i = 0; i < width; ++i) {
    line[2 * i] = HighByte(color);
    line[2 * i + 1] = LowByte(color);
  }
  for (int i = 0; i < height; ++i) {
    SendData(line, 2 * width);
  }
  return true;
}

bool Lcd::PutChar(uint16_t x, uint16_t y, char c, const Font& font,
                  uint16_t foreground, uint16_t background) {
  if ((c < font.first) || (c > font.last)) {
    return false;
  }
  SetWindow(x, y, font.width, font.height);

  // Each line of a glyph starts at a new byte
  const int bytes_per_line = (font.width + 7) / 8;
  const uint8_t* line =
      &font.table[(c - font.first) * bytes_per_line * font.height];
  uint8_t pixels[kMaxFontPixels * 2];
  uint8_t* out = pixels;
  for (int row = 0; row < font.height; ++row) {
    for (int column = 0; column < font.width; ++column) {
      const bool is_set = line[column / 8] & (0x80 >> (column % 8));
      const uint16_t color = is_set ? foreground : background;
      *out++ = HighByte(color);
      *out++ = LowByte(color);
    }
    line += bytes_per_line;
  }
  SendData(pixels, out - pixels);
  return true;
}

bool Lcd::Write(uint16_t x, uint16_t y, const char* text, const Font& font,
                uint16_t foreground, uint16_t background) {
  for (; *text != '\0'; ++text) {
    if (!PutChar(x, y, *text, font, foreground, background)) {
      return false;
    }
    x += font.width;
  }
  return true;
}

/*
 * Initialize LCD interface and screen
 * Specific to ILI9341, code based on Waveshare 2.4" driver.
 * Correct settings found after much experimentation...
 */
void Lcd::Init() {
  /* Init output GPIOs, spi is initialized in main.cpp */
  gpio_init_mask(kOutputMask);
  gpio_set_dir_out_masked(kOutputMask);
  gpio_set_drive_strength(kPinLcdData, GPIO_DRIVE_STRENGTH_8MA);
  gpio_put(kPinLcdReset, 1);      // Non reset state
  gpio_put(kPinLcdBacklight, 1);  // Backlight off
  gpio_put(kPinLcdData, 1);       // Data transfer
  gpio_put(kPinLcdSelect, 0);     // Chip selected

  Reset();

  SendCommand(kSleepOff);  // Wake up chip

  /* Initialisation settings for Waveshare ILI9341 display          */
  /* As defined in ESP driver, need to experiment until it works... */
  SendCommand(0xEF, {0x03, 0x80, 0x02});
  SendCommand(0xCF, {0x00, 0xC1, 0x30});
  SendCommand(0xED, {0x64, 0x03, 0x12, 0x81});
  SendCommand(0xE8, {0x85, 0x00, 0x79});
  SendCommand(0xCB, {0x39, 0x2C, 0x00, 0x34, 0x02});
  SendCommand(0xF7, {0x20});
  SendCommand(0xEA, {0x00, 0x00});

  SendCommand(kPowerControl1, {0x1D});       // VRH[5:0]
  SendCommand(kPowerControl2, {0x12});       // SAP[2:0];BT[3:0]
  SendCommand(kVcomControl1, {0x33, 0x3F});  // ESP driver: 0x3E, 0x28
  SendCommand(kVcomControl2, {0x82});        // ESP driver: 0x86
  SendCommand(kPixelFormat, {0x55});  // 16 bits per pixel, (def=0x66, 18bpp)
  SendCommand(kIdleOff);
  // MY, MX, MV, ML, BGR, MH, (def=0x00)
  SendCommand(kMemoryAccessControl, {0xE8});
  // No clock divider, def=0x00; Frame rate, def=0x1B (70Hz)
  SendCommand(kFrameControlNormal, {0x00, 0x1B});
  // def=0x0A, 0x82
  SendCommand(kDisplayFunctionControl, {0x08, 0x82, 0x27});
  SendCommand(0xF2, {0x00});       // Gamma Function Disable
  SendCommand(kSetGamma, {0x01});  // Gamma curve selected
  SendCommand(kPositiveGamma, {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1,
                               0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00});
  SendCommand(kNegativeGamma, {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1,
                               0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F});

  SendCommand(kSetColor);
  uint8_t five_bit[32];  // Red and blue mappings 5bit -> 6bit
  for (int i = 0; i < 32; ++i) {
    five_bit[i] = i * 2 + 1;
  }
  uint8_t six_bit[64];  // Green mappings 6bit -> 6bit
  for (int i = 0; i < 64; ++i) {
    six_bit[i] = i;
  }
  SendData(five_bit, sizeof(five_bit));
  SendData(six_bit, sizeof(six_bit));
  SendData(five_bit, sizeof(five_bit));

  SendCommand(kDisplayOn);
}

void Lcd::Test() {
  // Dump font on display
  const Font& text_font = kFontUb;
  const int columns = kWidth / text_font.width;
  const int rows = kHeight / text_font.height;
  Clear(0, 0, kWidth, kHeight, kBlack);
  for (int row = 0; row < rows; ++row) {
    char text[64];
    for (int column = 0; column < columns; ++column) {
      text[column] = ' ' + columns * row + column;
    }
    text[columns] = '\0';
    if (!Write(0, row * text_font.height, text, text_font, kYellow,
               kDarkGray)) {
      break;
    }
  }

  sleep_ms(1000);

  // Dump EGA colors on display
  static constexpr struct {
    const char* name;
    uint16_t color;
  } kColors[] = {
      {"BLUE", kBlue},
      {"GREEN", kGreen},
      {"CYAN", kCyan},
      {"RED", kRed},
      {"MAGENTA", kMagenta},
      {"BROWN", kBrown},
      {"LGRAY", kLightGray},
      {"DGRAY", kDarkGray},
      {"LBLUE", kLightBlue},
      {"LGREEN", kLightGreen},
      {"LCYAN", kLightCyan},
      {"ORANGE", kOrange},
      {"LMAGENTA", kLightMagenta},
      {"YELLOW", kYellow},
      {"WHITE", kWhite},
  };
  const Font& font = kFont16;
  Clear(0, 0, kWidth, kHeight, kBlack);
  int y = 0;
  for (const auto& entry : kColors) {
    Write(0, y, entry.name, font, kWhite, kBlack);
    Write(12 * font.width, y, "            ", font, entry.color, entry.color);
    y += font.height;
  }
}

}  // namespace usdr
