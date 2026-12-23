#ifndef USDR_PICO_FIX_FFT_H_
#define USDR_PICO_FIX_FFT_H_
/*
 * fix_fft.h
 *
 * Created: Apr 2022
 * Author: Arjan te Marvelde
 *
 * See fix_fft.c for more information
 */

#include <stdbool.h>
#include <stdint.h>

#define FFT_SIZE  1024  // Use this for buffer allocations
#define FFT_ORDER 10    // FFT_SIZE = 1 << FFT_ORDER

int FixFft(int16_t* fr, int16_t* fi, bool inverse);

#endif  // USDR_PICO_FIX_FFT_H_
