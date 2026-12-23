#ifndef USDR_PICO_RELAY_H_
#define USDR_PICO_RELAY_H_
/*
 * relay.h
 *
 * Created: Nov 2021
 * Author: Arjan te Marvelde
 *
 * See relay.c for more information
 */

/* RelaySetBand() values */
#define REL_LPF2  0x01
#define REL_BPF6  0x02
#define REL_BPF12 0x04
#define REL_BPF24 0x08
#define REL_BPF40 0x10

/* RelaySetAttn() values */
#define REL_ATT_30 0x06
#define REL_ATT_20 0x04
#define REL_ATT_10 0x02
#define REL_ATT_00 0x00
#define REL_PRE_10 0x01

void RelaySetBand(int val);
void RelaySetAttn(int val);
int RelayGetBand(void);
int RelayGetAttn(void);
void RelayInit(void);

#endif  // USDR_PICO_RELAY_H_
