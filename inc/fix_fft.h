/*
 * fix_fft.h
 *
 * Created: Apr 2022
 * Author: Arjan te Marvelde
 *
 * See fix_fft.cpp for more information
 */
#ifndef USDR_PICO_FIX_FFT_H_
#define USDR_PICO_FIX_FFT_H_

#include <stdint.h>

namespace usdr {

inline constexpr int kFftOrder = 10;
inline constexpr int kFftSize = 1 << kFftOrder;  // For buffer allocations

// In-place FFT of kFftSize samples, or inverse FFT when inverse is set.
// Returns the number of times the data was scaled down by 2.
int FixFft(int16_t* fr, int16_t* fi, bool inverse);

}  // namespace usdr

#endif  // USDR_PICO_FIX_FFT_H_
