/*
 * lcd_colors.h
 *
 * Created: Sep 2024
 * Author: Arjan te Marvelde
 */
#ifndef USDR_PICO_LCD_COLORS_H_
#define USDR_PICO_LCD_COLORS_H_

#include <stdint.h>

namespace usdr {

/*
 * Colour scheme
 * Mapping of (8+8+8)bit RGB to (5+6+5)bit SPI interface:
 * uint16_t c16 = ((c24&0x00f80000)>>8) |
 *                ((c24&0x0000fc00)>>5) |
 *                ((c24&0x000000f8)>>3);
 * The 16 basic EGA colors:
    0   black           #000000
    1   blue            #0000AA
    2   green           #008000
    3   cyan            #00AAAA
    4   red             #AA0000
    5   magenta         #AA00AA
    6   brown           #AA5500
    7   light gray      #AAAAAA
    8   dark gray       #555555
    9   light blue      #5555FF
    10  light green     #55FF55
    11  light cyan      #55FFFF
    12  light red       #FF5555
    13  light magenta   #FF55FF
    14  yellow          #FFFF55
    15  white           #FFFFFF

    See also: https://rgbcolorpicker.com/565/table
*/

inline constexpr uint16_t kBlack = 0x0000;      // 00000 000000 00000   00:00:00
inline constexpr uint16_t kBlue = 0x001f;       // 00000 000000 11111   00:00:1F
inline constexpr uint16_t kGreen = 0x0400;      // 00000 100000 00000   00:20:00
inline constexpr uint16_t kCyan = 0x07ff;       // 00000 111111 11111   00:3E:1F
inline constexpr uint16_t kRed = 0xf800;        // 11111 000000 00000   1F:00:00
inline constexpr uint16_t kMagenta = 0xf81f;    // 11111 000000 11111   1F:00:1F
inline constexpr uint16_t kBrown = 0xa145;      // 10100 001010 00101   14:06:05
inline constexpr uint16_t kLightGray = 0xd69a;  // 11010 110100 11010   1A:34:1A
inline constexpr uint16_t kDarkGray = 0xad55;   // 10101 101010 10101   15:2A:15
inline constexpr uint16_t kLightBlue = 0xa55f;  // 10101 110101 11100   15:35:1C
inline constexpr uint16_t kLightGreen =
    0x9772;                                     // 10010 111011 10010   12:3B:12
inline constexpr uint16_t kLightCyan = 0xdfff;  // 11011 111111 11111   1B:3F:1F
inline constexpr uint16_t kOrange = 0xfd20;     // 11111 011001 00000   1F:19:00
inline constexpr uint16_t kLightMagenta =
    0xfd1f;                                  // 11111 101000 11111   1F:28:1F
inline constexpr uint16_t kYellow = 0xffe0;  // 11111 111111 00000   1F:3F:00
inline constexpr uint16_t kWhite = 0xffff;   // 11111 111111 11111   1F:3E:1F
inline constexpr uint16_t kBackgroundBlue = 0x3a07;

// Extended colour table
inline constexpr uint16_t kTftAliceBlue = 0xF7DF;
inline constexpr uint16_t kTftAntiqueWhite = 0xFF5A;
inline constexpr uint16_t kTftAqua = 0x07FF;
inline constexpr uint16_t kTftAquamarine = 0x7FFA;
inline constexpr uint16_t kTftAzure = 0xF7FF;
inline constexpr uint16_t kTftBeige = 0xF7BB;
inline constexpr uint16_t kTftBisque = 0xFF38;
inline constexpr uint16_t kTftBlack = 0x0000;  // 0, 0, 0
inline constexpr uint16_t kTftBlanchedAlmond = 0xFF59;
inline constexpr uint16_t kTftBlue = 0x001F;  // 0, 0, 255
inline constexpr uint16_t kTftBlueViolet = 0x895C;
inline constexpr uint16_t kTftBrown = 0xA145;
inline constexpr uint16_t kTftBurlywood = 0xDDD0;
inline constexpr uint16_t kTftCadetBlue = 0x5CF4;
inline constexpr uint16_t kTftChartreuse = 0x7FE0;
inline constexpr uint16_t kTftChocolate = 0xD343;
inline constexpr uint16_t kTftCoral = 0xFBEA;
inline constexpr uint16_t kTftCornFlowerBlue = 0x64BD;
inline constexpr uint16_t kTftCornSilk = 0xFFDB;
inline constexpr uint16_t kTftCrimson = 0xD8A7;
inline constexpr uint16_t kTftCyan = 0x07FF;  // 0, 255, 255
inline constexpr uint16_t kTftDarkBlue = 0x0011;
inline constexpr uint16_t kTftDarkCyan = 0x03EF;  // 0, 128, 128
inline constexpr uint16_t kTftDarkCyan2 = 0x0451;
inline constexpr uint16_t kTftDarkGoldenRod = 0xBC21;
inline constexpr uint16_t kTftDarkGray = 0xAD55;
inline constexpr uint16_t kTftDarkGreen2 = 0x0320;
inline constexpr uint16_t kTftDarkGreen = 0x03E0;  // 0, 128, 0
inline constexpr uint16_t kTftDarkGrey = 0x7BEF;   // 128, 128, 128
inline constexpr uint16_t kTftDarkKhaki = 0xBDAD;
inline constexpr uint16_t kTftDarkMagenta = 0x8811;
inline constexpr uint16_t kTftDarkOliveGreen = 0x5345;
inline constexpr uint16_t kTftDarkOrange = 0xFC60;
inline constexpr uint16_t kTftDarkOrchid = 0x9999;
inline constexpr uint16_t kTftDarkRed = 0x8800;
inline constexpr uint16_t kTftDarkSalmon = 0xECAF;
inline constexpr uint16_t kTftDarkSeaGreen = 0x8DF1;
inline constexpr uint16_t kTftDarkSlateBlue = 0x49F1;
inline constexpr uint16_t kTftDarkSlateGray = 0x2A69;
inline constexpr uint16_t kTftDarkTurquoise = 0x067A;
inline constexpr uint16_t kTftDarkViolet = 0x901A;
inline constexpr uint16_t kTftDeepPink = 0xF8B2;
inline constexpr uint16_t kTftDeepSkyBlue = 0x05FF;
inline constexpr uint16_t kTftDimGray = 0x6B4D;
inline constexpr uint16_t kTftDodgerBlue = 0x1C9F;
inline constexpr uint16_t kTftFireBrick = 0xB104;
inline constexpr uint16_t kTftFloralWhite = 0xFFDE;
inline constexpr uint16_t kTftForestGreen = 0x2444;
inline constexpr uint16_t kTftFuchsia = 0xF81F;
inline constexpr uint16_t kTftGainsboro = 0xDEFB;
inline constexpr uint16_t kTftGhostWhite = 0xFFDF;
inline constexpr uint16_t kTftGold = 0xFEA0;
inline constexpr uint16_t kTftGoldenRod = 0xDD24;
inline constexpr uint16_t kTftGray = 0x8410;
inline constexpr uint16_t kTftGreen2 = 0x0400;
inline constexpr uint16_t kTftGreen = 0x07E0;        // 0, 255, 0
inline constexpr uint16_t kTftGreenYellow = 0xAFE5;  // 173, 255, 47
inline constexpr uint16_t kTftHoneyDew = 0xF7FE;
inline constexpr uint16_t kTftHotPink = 0xFB56;
inline constexpr uint16_t kTftIndianRed = 0xCAEB;
inline constexpr uint16_t kTftIndigo = 0x4810;
inline constexpr uint16_t kTftIvory = 0xFFFE;
inline constexpr uint16_t kTftKhaki = 0xF731;
inline constexpr uint16_t kTftLavender = 0xE73F;
inline constexpr uint16_t kTftLavenderBlush = 0xFF9E;
inline constexpr uint16_t kTftLawnGreen = 0x7FE0;
inline constexpr uint16_t kTftLemonChiffon = 0xFFD9;
inline constexpr uint16_t kTftLightBlue = 0xAEDC;
inline constexpr uint16_t kTftLightCoral = 0xF410;
inline constexpr uint16_t kTftLightCyan = 0xE7FF;
inline constexpr uint16_t kTftLightGoldenRodYellow = 0xFFDA;
inline constexpr uint16_t kTftLightGreen = 0x9772;
inline constexpr uint16_t kTftLightGrey = 0xC618;  // 192, 192, 192
inline constexpr uint16_t kTftLightGrey2 = 0xD69A;
inline constexpr uint16_t kTftLightPink = 0xFDB8;
inline constexpr uint16_t kTftLightSalmon = 0xFD0F;
inline constexpr uint16_t kTftLightSeaGreen = 0x2595;
inline constexpr uint16_t kTftLightSkyBlue = 0x867F;
inline constexpr uint16_t kTftLightSlateGray = 0x7453;
inline constexpr uint16_t kTftLightSteelBlue = 0xB63B;
inline constexpr uint16_t kTftLightYellow = 0xFFFC;
inline constexpr uint16_t kTftLime = 0x07E0;
inline constexpr uint16_t kTftLimeGreen = 0x3666;
inline constexpr uint16_t kTftLinen = 0xFF9C;
inline constexpr uint16_t kTftMagenta = 0xF81F;  // 255, 0, 255
inline constexpr uint16_t kTftMaroon = 0x7800;   // 128, 0, 0
inline constexpr uint16_t kTftMaroon2 = 0x8000;
inline constexpr uint16_t kTftMediumAquamarine = 0x6675;
inline constexpr uint16_t kTftMediumBlue = 0x0019;
inline constexpr uint16_t kTftMediumOrchid = 0xBABA;
inline constexpr uint16_t kTftMediumPurple = 0x939B;
inline constexpr uint16_t kTftMediumSeaGreen = 0x3D8E;
inline constexpr uint16_t kTftMediumSlateBlue = 0x7B5D;
inline constexpr uint16_t kTftMediumSpringGreen = 0x07D3;
inline constexpr uint16_t kTftMediumTurquoise = 0x4E99;
inline constexpr uint16_t kTftMediumVioletRed = 0xC0B0;
inline constexpr uint16_t kTftMidnightBlue = 0x18CE;
inline constexpr uint16_t kTftMintCream = 0xF7FF;
inline constexpr uint16_t kTftMistyRose = 0xFF3C;
inline constexpr uint16_t kTftMoccasin = 0xFF36;
inline constexpr uint16_t kTftNavajoWhite = 0xFEF5;
inline constexpr uint16_t kTftNavy = 0x000F;  // 0, 0, 128
inline constexpr uint16_t kTftNavy2 = 0x0010;
inline constexpr uint16_t kTftNavy3 = 0x0008;
inline constexpr uint16_t kTftOldLace = 0xFFBC;
inline constexpr uint16_t kTftOlive = 0x7BE0;  // 128, 128, 0
inline constexpr uint16_t kTftOlive2 = 0x8400;
inline constexpr uint16_t kTftOliveDrab = 0x6C64;
inline constexpr uint16_t kTftOrange = 0xFD20;  // 255, 165, 0
inline constexpr uint16_t kTftOrangeRed = 0xFA20;
inline constexpr uint16_t kTftOrchid = 0xDB9A;
inline constexpr uint16_t kTftPaleGoldenRod = 0xEF55;
inline constexpr uint16_t kTftPaleGreen = 0x9FD3;
inline constexpr uint16_t kTftPaleTurquoise = 0xAF7D;
inline constexpr uint16_t kTftPaleVioletRed = 0xDB92;
inline constexpr uint16_t kTftPapayaWhip = 0xFF7A;
inline constexpr uint16_t kTftPeachPuff = 0xFED7;
inline constexpr uint16_t kTftPeru = 0xCC27;
inline constexpr uint16_t kTftPink = 0xF81F;
inline constexpr uint16_t kTftPink2 = 0xFE19;
inline constexpr uint16_t kTftPlum = 0xDD1B;
inline constexpr uint16_t kTftPowderBlue = 0xB71C;
inline constexpr uint16_t kTftPurple = 0x780F;  // 128, 0, 128
inline constexpr uint16_t kTftPurple2 = 0x8010;
inline constexpr uint16_t kTftRed = 0xF800;  // 255, 0, 0
inline constexpr uint16_t kTftRosyBrown = 0xBC71;
inline constexpr uint16_t kTftRoyalBlue = 0x435C;
inline constexpr uint16_t kTftSaddleBrown = 0x8A22;
inline constexpr uint16_t kTftSalmon = 0xFC0E;
inline constexpr uint16_t kTftSandyBrown = 0xF52C;
inline constexpr uint16_t kTftSeaGreen = 0x2C4A;
inline constexpr uint16_t kTftSeaShell = 0xFFBD;
inline constexpr uint16_t kTftSienna = 0xA285;
inline constexpr uint16_t kTftSilver = 0xC618;
inline constexpr uint16_t kTftSkyBlue = 0x867D;
inline constexpr uint16_t kTftSlateBlue = 0x6AD9;
inline constexpr uint16_t kTftSlateGray = 0x7412;
inline constexpr uint16_t kTftSnow = 0xFFDF;
inline constexpr uint16_t kTftSpringGreen = 0x07EF;
inline constexpr uint16_t kTftSteelBlue = 0x4416;
inline constexpr uint16_t kTftTan = 0xD5B1;
inline constexpr uint16_t kTftTeal = 0x0410;
inline constexpr uint16_t kTftThistle = 0xDDFB;
inline constexpr uint16_t kTftTomato = 0xFB08;
inline constexpr uint16_t kTftTurquoise = 0x471A;
inline constexpr uint16_t kTftViolet = 0xEC1D;
inline constexpr uint16_t kTftWheat = 0xF6F6;
inline constexpr uint16_t kTftWhite = 0xFFFF;  // 255, 255, 255
inline constexpr uint16_t kTftWhiteSmoke = 0xF7BE;
inline constexpr uint16_t kTftYellow = 0xFFE0;  // 255, 255, 0
inline constexpr uint16_t kTftYellowGreen = 0x9E66;

}  // namespace usdr

#endif  // USDR_PICO_LCD_COLORS_H_
