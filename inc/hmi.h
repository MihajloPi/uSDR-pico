#ifndef USDR_PICO_HMI_H_
#define USDR_PICO_HMI_H_
/*
 * hmi.h
 *
 * Created: Apr 2021
 * Author: Arjan te Marvelde
 *
 * See hmi.c for more information
 */

#include <stdbool.h>

extern bool ptt_active;

void HmiInit(void);
void HmiEvaluate(void);

#endif  // USDR_PICO_HMI_H_
