/**
 ******************************************************************************
 * @file    fonts.h
 * @author  MCD Application Team
 * @version V1.0.0
 * @date    18-February-2014
 * @brief   Header for fonts.c file
 ******************************************************************************
 * @attention
 *
 * <h2><center>&copy; COPYRIGHT(c) 2014 STMicroelectronics</center></h2>
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *   1. Redistributions of source code must retain the above copyright notice,
 *      this list of conditions and the following disclaimer.
 *   2. Redistributions in binary form must reproduce the above copyright notice,
 *      this list of conditions and the following disclaimer in the documentation
 *      and/or other materials provided with the distribution.
 *   3. Neither the name of STMicroelectronics nor the names of its contributors
 *      may be used to endorse or promote products derived from this software
 *      without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 ******************************************************************************
 */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef USDR_PICO_FONTS_H_
#define USDR_PICO_FONTS_H_
#include "pico/stdlib.h"

#define FON_MAXPIX 32 * 50

// ASCII
typedef struct {
  const uint8_t* table;
  uint8_t width;   // Width Pixels
  uint8_t height;  // Height Pixels
  char first;      // First Character
  char last;       // Last Character
} Font;

extern Font font8;       // Courier 5x8
extern Font font16;      // Courier 12x16
extern Font font20;      // Courier 14x20
extern Font font24;      // Courier 17x24
extern Font font7spp;    // 7 Segments plus
extern Font font_ub;     // Ubuntu 24x32
extern Font font_ubb;    // Ubuntu bold 24x32
extern Font font_ar;     // Arial Round 16x24
extern Font font_gr;     // Grotesk 16x32
extern Font font_sym16;  // Various symbols 16x16
extern Font font_sym32;  // Various symbols 32x32

#endif  // USDR_PICO_FONTS_H_

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
