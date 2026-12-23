/*
 * monitor.c
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * Command shell on stdin/stdout.
 * Collects characters and parses commandstring.
 * Additional commands can easily be added.
 */

#include "monitor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"

#include "dsp.h"
#include "lcd.h"
#include "relay.h"
#include "si5351.h"
#include "usdr.h"

// Some special character ASCII codes
#define BS  8
#define CR  13
#define LF  10
#define SP  32
#define DEL 127

#define CMD_LEN  80
#define CMD_ARGS 16

char mon_cmd[CMD_LEN + 1];  // Command string buffer
char* argv[CMD_ARGS];       // Argument pointers
int nargs;                  // Nr of arguments

typedef struct {
  char* cmdstr;       // Command string
  int cmdlen;         // Command string length
  void (*cmd)(void);  // Command executive
  char* cmdsyn;       // Command syntax
  char* help;         // Command help text
} ShellCommand;

/*** Initialisation, called at startup ***/
void MonInit() {
  stdio_init_all();         // Initialize Standard IO
  mon_cmd[CMD_LEN] = '\0';  // Termination to be sure
  printf("\n");
  printf("=============\n");
  printf(" uSDR-Pico   \n");
  printf("  PE1ATM     \n");
  printf(" 2021, Udjat \n");
  printf("=============\n");
  printf("Pico> ");  // prompt
}

/*** ------------------------------------------------------------- ***/
/*** Below the definitions of the shell commands, add where needed ***/
/*** ------------------------------------------------------------- ***/

/*
 * Reboots the Pico as a USB mass storage device, ready to be programmed
 */
void MonFlash(void) { reset_usb_boot(1 << PICO_DEFAULT_LED_PIN, 0); }

/*
 * Dumps a defined range of Si5351 registers
 */
uint8_t si5351_reg[200];
void MonSi(void) {
  int base = 0, nreg = 0, i;

  if (nargs > 2) {
    base = atoi(argv[1]);
    nreg = atoi(argv[2]);
  }
  if ((base < 0) || (base + nreg > 200)) {
    return;
  }

  for (i = 0; i < 200; i++) {
    si5351_reg[i] = 0xaa;
  }
  SiGetReg(si5351_reg, (uint8_t)base, (uint8_t)nreg);
  for (i = 0; i < nreg; i++) {
    printf("%03d : %02x \n", base + i, (int)(si5351_reg[i]));
  }
  printf("\n");
}

/*
 * Dumps the VFO registers
 */
Vfo m_vfo;
void MonVfo(void) {
  int i = 0;

  if (nargs > 1) {
    i = atoi(argv[1]);
  }
  if ((i < 0) || (i > 1)) {
    return;
  }

  SiGetVfo(i, &m_vfo);  // Get local copy
  printf("Frequency: %lu\n", m_vfo.freq);
  printf("Phase    : %d\n", (int)(m_vfo.phase));
  printf("Ri       : %d\n", (int)(m_vfo.ri));
  printf("MSi      : %d\n", (int)(m_vfo.msi));
  printf("MSN      : %g\n\n", m_vfo.msn);
}

/*
 * Dumps the entire built-in and programmed characterset on the LCD
 */
void MonLt(void) {
  int c = PICO_ERROR_TIMEOUT;

  printf("Check LCD...");
  LcdTest();
  printf("\n");
  while (c == PICO_ERROR_TIMEOUT) {
    // NOTE: this is the only SDK way to read from stdin
    c = getchar_timeout_us(10L);
  }
  LcdClear(0, 0, LCD_WIDTH, LCD_HEIGHT, BLACK);
}

/*
 * Toggles the PTT status, overriding the HW signal
 */
bool ptt = false;
void MonPt(void) {
  if (ptt) {
    ptt = false;
    printf("PTT released\n");
  } else {
    ptt = true;
    printf("PTT active\n");
  }
  tx_enabled = ptt;
}

/*
 * BPF relay read or write
 */
void MonBp(void) {
  int ret;

  if ((nargs > 1) && (*argv[1] == 'w')) {
    if (nargs > 2) {
      ret = atoi(argv[2]);
      RelaySetBand(ret);
    }
    sleep_ms(1);
  }
  ret = RelayGetBand();
  printf("BPF relays: %02x\n", ret);
}

/*
 * RX relay read or write
 */
void MonRx(void) {
  int ret;

  if ((nargs > 1) && (*argv[1] == 'w')) {
    if (nargs > 2) {
      ret = atoi(argv[2]);
      RelaySetAttn(ret);
    }
    sleep_ms(1);
  }
  ret = RelayGetAttn();
  printf("Pre-amp relays: %02x\n", ret);
}

/*
 * Checks for overruns
 */
extern volatile int32_t dsp_overrun;
extern volatile int adccnt;
#if DSP_FFT == 1
extern volatile uint32_t dsp_tickx;
extern volatile int scale0;
extern volatile int scale1;
#endif
void MonOr(void) {
  printf("ADCcnt        : %d\n", adccnt);
  printf("DSP overruns  : %ld\n", dsp_overrun);
#if DSP_FFT == 1
  printf("DSP loop load : %lu%%\n", (100 * dsp_tickx) / 512);
  printf("FFT scale = %d, iFFT scale = %d\n", scale0, scale1);
#endif
}

/*
 * Bias and Levels
 */
extern volatile uint16_t if_agc, rx_agc, tx_agc;
extern volatile uint16_t adc_bias[3];
void MonAdc(void) {
  // Print results
  printf("Bias  : %u, %u, %u\n", adc_bias[0], adc_bias[1], adc_bias[2]);
  printf("RSSI  : %5u\n", GET_RSSI_LEVEL);
  printf("VOX   : %5u\n", GET_DSP_VOX);
  printf("IF-AGC: %5u\n", if_agc);
  printf("RX-AGC: %5u\n", rx_agc);
  printf("TX-AGC: %5u\n", tx_agc);
}

/*
 * Command shell table, organize the command functions above
 */
#define NCMD 9
ShellCommand shell[NCMD] = {
    {"flash", 5, &MonFlash, "flash", "Reboots into USB bootloader mode"},
    {"si", 2, &MonSi, "si <start> <nr of reg>", "Dumps Si5351 registers"},
    {"vfo", 3, &MonVfo, "vfo <id>", "Dumps vfo[id] registers"},
    {"lt", 2, &MonLt, "lt (no parameters)",
     "LCD test, dumps characterset on LCD"},
    {"or", 2, &MonOr, "or (no parameters)", "Returns overrun information"},
    {"pt", 2, &MonPt, "pt (no parameters)", "Toggles PTT status"},
    {"bp", 2, &MonBp, "bp {r|w} <value>", "Read or Write BPF relays"},
    {"rx", 2, &MonRx, "rx {r|w} <value>", "Read or Write RX relays"},
    {"adc", 3, &MonAdc, "adc (no parameters)", "Dump latest ADC readouts"}};

/*** ---------------------------------------- ***/
/*** Commandstring parser and monitor process ***/
/*** ---------------------------------------- ***/

#define ISALPHANUM(c) (((c) > ' ') && ((c) < 127))
#define ISWHITESP(c)  (((c) != '\0') && ((c) <= ' '))
#define ISEOL(c)      ((c) == '\0')
/*
 * Command line parser
 */
void MonParse(char* s) {
  char* p;
  int i;

  p = s;  // Set to start of string
  nargs = 0;
  // Skip leading whitespace
  while (ISWHITESP(*p)) {
    p++;
  }
  while (!ISEOL(*p)) {  // Check remaining stringlength >0
    argv[nargs++] = p;  // Store first valid char loc after whitespace
    // Skip non-whitespace
    while (ISALPHANUM(*p)) {
      p++;
    }
    // Skip separating whitespace
    while (ISWHITESP(*p)) {
      p++;
    }
  }
  // Nothing to do
  if (nargs == 0) {
    return;
  }

  for (i = 0; i < NCMD; i++) {  // Lookup shell command
    if (strncmp(argv[0], shell[i].cmdstr, shell[i].cmdlen) == 0) {
      break;
    }
  }
  if (i < NCMD) {
    (*shell[i].cmd)();            // Execute if found
  } else {                        // Unknown command
    for (i = 0; i < NCMD; i++) {  // Print help if no match
      printf("%s\n   %s\n", shell[i].cmdsyn, shell[i].help);
    }
  }
}

/*
 * Monitor process
 * This function collects characters from stdin until CR
 * Then the command is send to a parser and executed.
 */
void MonEvaluate(void) {
  static int i = 0;
  // NOTE: this is the only SDK way to read from stdin
  int c = getchar_timeout_us(10L);
  // Early bail out
  if (c == PICO_ERROR_TIMEOUT) {
    return;
  }

  switch (c) {
    case CR:                // CR : need to parse command string
      putchar('\n');        // Echo character, assume terminal appends CR
      mon_cmd[i] = '\0';    // Terminate command string
      if (i > 0) {          // something to parse?
        MonParse(mon_cmd);  // --> process command
      }
      i = 0;             // reset index
      printf("Pico> ");  // prompt
      break;
    case LF:
      break;  // Ignore, assume CR as terminator
    case BS:
      // One position back
      if (i > 0) {
        i--;
      }
      mon_cmd[i] = SP;  // Replace with whitespace
      putchar(BS);      // Erase sequence
      putchar(SP);
      putchar(BS);
      break;
    default:
      // Only allow alphanumeric
      if ((c < 32) || (c >= 127)) {
        break;
      }
      putchar((char)c);      // Echo character
      mon_cmd[i] = (char)c;  // store in command string
      // check range and increment
      if (i < CMD_LEN) {
        i++;
      }
      break;
  }
}
