/*
 * si5351.cpp
 *
 * Created: Jan 2020
 * Author: Arjan
 *
 * Driver for the SI5351A VCO
 *
 * Provides
 * - VFO0, two outputs on clk0 and clk1 with configurable phase difference
 * - VFO1, auxiliary single output on clk2



Si5351 principle of operation:
==============================
Crystal frequency Fxtal (usually 25MHz) is multiplied in a PLL by MSN to obtain
Fvco.
PLLs A and B have independent MSN values, leading to two Fvco frequencies.
The output Fout on each channel (i) can be derived from either Fvco.
Fvco must be between 600MHz and 900MHz, but the spec is more relaxed in reality.
In the second stage, an Fvco is divided by MSi and Ri to obtain the output
frequency Fout.
Only certain values of MSi and Ri are allowed when quadrature output is
required.

Tuning stragtegy:
MSi and Ri are selected to be in the ballpark of desired frequency range.
MSN is then used for tuning Fout.

Details:
========

             +-------+             +-------+     +------+
   Fxtal --> | * MSN | -- Fvco --> | / MSi | --> | / Ri | -- Fout -->
             +-------+             +-------+     +------+

 MSN determines:          Fvco = Fxtal * (MSN)      , where MSN = a + b/c
 MSi and Ri determine:    Fout = Fvco / (Ri*MSi)    , where MSi = a + b/c
 (note: different a, b and c)


 ---Derivation of the register values, that determine MSN and MSi---
 P1 = 128*a + Floor(128*b/c) - 512
      calculated for MSN tuning, P1 = 750MHz/Fout for MSi integer mode
 P2 = 128*b - c*Floor(128*b/c)
      calculated for MSN tuning, P2 = 0 for MSi integer mode
 P3 = c
      P3 = c = 1000000 for MSN tuning, P3 = 1 for MSi integer mode


 This VFO implementation assigns PLLA to VFO 0 (clk0 and clk1), and PLLB to VFO
 1 (clk2)

 The algorithm to get from required Fout to synthesizer settings:
 | calculate new <MSN> from the desired <Fout>,
 |   based on the current <Ri> and <MSi>
 | if MSN is still inside [600/Fxtal, 900/Fxtal]
 | then
 |   just update the MSN related registers
 | else
 |   re-calculate <MSi>, <Ri> and <MSN> from desired <Fout>
 |   write the <MSi> and <Ri> parameter registers, including phase offset
 |     (MSi equals phase offset for 90 deg, use INV to shift 180deg more)
 |   write the <MSN> parameter registers
 |   reset PLL
 (this all assumes that the current settings are consistent, i.e. must be
 initialized at startup)

Calculate MSi:
    MSi = 750MHz/(Fout*Ri)  // Target for mid-band, i.e. Fvco=750MHz
    MSi &= 0xfe // Make it even, minimum is 4 in case of integer mode

Calculate MSN:
    MSN = MSi*Ri*Fout/Fxtal (spec mandates between 24 and 36, but could be
    stretched)


Some boundary values, assuming 600M < Fvco < 900M.
With low end 400M, Low MHz is multiplied with 2/3.
------------+--------------+-----------------------+
Ri      MSi :   a   b   c  |    Low MHz   High MHz
1         4 :   4   0   1  | 150.000000 225.000000
1       126 : 126   0   1  |   4.761905   7.142857
32        4 :   4   0   1  |   4.687500   7.031250
32      126 :  126  0   1  |   0.148810   0.223214
128       4 :   4   0   1  |   1.171875   1.757813
128     126 :  126  0   1  |   0.037202   0.055804

NOTE: Phase offsets
The PHOFF is given as a multiple of 1/(4*Fvco), so when MSi == PHOFF the shift
will be 90deg.
It also implies that MSi must be an integer, and Ri == 1.

Only use MSi even-integers, i.e. a=[4, 6, 8..126], b=0 and c=100000, and set INT
bits in reg 22, 23.
Quadrature Phase offsets (i.e. delay):
- Phase offset for MS0 (reg 165) must be 0 (cos: delay = 0),
- Phase offset for MS1 (reg 166) must be equal to divider MS1 for 90 deg
  (sin: delay = MSi / 4*Fvco),
- Set INV bit (reg 17) to add 180 deg.

This implies that minimum Fout is 4.762MHz at Fvco = 600MHz.
Additional flip/flop dividers are needed to get down to 80m band frequencies, or
Fvco must be tuned below spec.


Control Si5351 (see AN619):
===========================
----+---------+---------+---------+---------+---------+---------+---------+---------+
 @  |    7    |    6    |    5    |    4    |    3    |    2    |    1    |    0    |
----+---------+---------+---------+---------+---------+---------+---------+---------+
  0 |SYS_INIT |  LOL_B  |  LOL_A  |   LOS   |      Reserved     |      REVID[1:0]   |
  1 |SYS_INIT |  LOS_B  |  LOL_A  |   LOS   |                Reserved               |
    |    _STKY|    _STKY|    _STKY|    _STKY|                Reserved               |
  2 |SYS_INIT |  LOS_B  |  LOL_A  |   LOS   |                Reserved               |
    |    _MASK|    _MASK|    _MASK|    _MASK|                Reserved               |
  3 |                   Reserved                      | CLK2_EN | CLK1_EN | CLK0_EN |
====
  9 |                   Reserved                      |OEB_MASK2|OEB_MASK1|OEB_MASK0|
====
 15 |  CLKIN_DIV[2:0]   |    0    |    0    | PLLB_SRC| PLLA_SRC|    0    |    0    |
 16 | CLK0_PDN| MS0_INT | MS0_SRC | CLK0_INV|   CLK0_SRC[1:0]   |   CLK0_IDRV[1:0]  |
 17 | CLK1_PDN| MS1_INT | MS1_SRC | CLK1_INV|   CLK1_SRC[1:0]   |   CLK1_IDRV[1:0]  |
 18 | CLK2_PDN| MS2_INT | MS2_SRC | CLK2_INV|   CLK2_SRC[1:0]   |   CLK2_IDRV[1:0]  |
====
 22 | Reserved| FBA_INT |                          Reserved                         |
 23 | Reserved| FBB_INT |                          Reserved                         |
 24 |      Reserved     |   CLK2_DIS_STATE  |   CLK1_DIS_STATE  |   CLK0_DIS_STATE  |
====
 26 |                                  MSNA_P3[15:8]                                |
 27 |                                  MSNA_P3[7:0]                                 |
 28 |                         Reserved                          |   MSNA_P1[17:16]  |
 29 |                                  MSNA_P1[15:8]                                |
 30 |                                  MSNA_P1[7:0]                                 |
 31 |             MSNA_P3[19:16]            |             MSNA_P2[19:16]            |
 32 |                                  MSNA_P2[15:8]                                |
 33 |                                  MSNA_P2[7:0]                                 |

 34: Same pattern for PLLB

 42 |                                  MS0_P3[15:8]                                 |
 43 |                                  MS0_P3[7:0]                                  |
 44 | Reserved|      R0_DIV[2:0]            |  MS0_DIVBY4[1:0]  |   MS0_P1[17:16]   |
 45 |                                  MS0_P1[15:8]                                 |
 46 |                                  MS0_P1[7:0]                                  |
 47 |              MS0_P3[19:16]            |              MS0_P2[19:16]            |
 48 |                                  MS0_P2[15:8]                                 |
 49 |                                  MS0_P2[7:0]                                  |

 50: Same pattern for CLK1

 58: Same pattern for CLK2

====
165 | Reserved|                          CLK0_PHOFF[6:0]                            |
166 | Reserved|                          CLK1_PHOFF[6:0]                            |
167 | Reserved|                          CLK2_PHOFF[6:0]                            |
====
177 | PLLB_RST| Reserved| PLLA_RST|                     Reserved                    |
====
183 |       XTAL_CL     |                         Reserved                          |
====
 *
 */

#include "si5351.h"

#include <math.h>
#include <stdio.h>

#include "usdr.h"

namespace usdr {
namespace {

// SI5351 register address definitions
constexpr uint8_t kRegClkOe = 3;
constexpr uint8_t kRegClk0Ctl = 16;
constexpr uint8_t kRegClk2Ctl = 18;
constexpr uint8_t kRegSynthPllA = 26;
constexpr uint8_t kRegSynthPllB = 34;
constexpr uint8_t kRegSynthMs0 = 42;
constexpr uint8_t kRegSynthMs1 = 50;
constexpr uint8_t kRegSynthMs2 = 58;
constexpr uint8_t kRegSpreadSpectrum = 149;
constexpr uint8_t kRegClk1Phoff = 166;
constexpr uint8_t kRegPllReset = 177;

// CLK_OE register 3 masks, set bits to disable
constexpr uint8_t kVfo0Disable = 0b00000011;  // clk0 and clk1
constexpr uint8_t kVfo1Disable = 0b00000100;  // clk2

// CLKi_CTL register 16, 17, 18 values
// 0b01000000: Set integer mode
// 0b00100000: Select PLL B as MS source (default 0 = PLL A)
// 0b00010000: Invert output (i.e. phase + 180deg)
// 0b00001100: Select output source: 11=MS, 00=XTAL direct
// 0b00000011: Select output drive, increasingly: 2-4-6-8 mA
//             Play with this to get a nice block output
constexpr uint8_t kClkInvert = 0b00010000;
constexpr uint8_t kVfo0Ctl = 0b00001101;  // nonINT, PLLA, nonINV, SRC=MS, 4mA
constexpr uint8_t kVfo1Ctl = 0b00101101;  // nonINT, PLLB, nonINV, SRC=MS, 4mA

// PLL_RESET register 177 values
constexpr uint8_t kPllBReset = 0b10001100;
constexpr uint8_t kPllAReset = 0b00101100;

// Replace with measured crystal frequency of XTAL for CL = 10pF (default)
constexpr uint32_t kXtalFreq = 25001414;
constexpr uint32_t kVcoLow = 400000000;  // Should be 600MHz, but 400 works too
constexpr uint32_t kVcoHigh = 900000000;
constexpr uint32_t kVcoTarget = 700000000;  // Used to choose MSi
constexpr uint32_t kMaxMsi = 126;    // Limited by the phase offset register
constexpr uint32_t kPllC = 1000000;  // Parameter c for PLL-A and -B setting

constexpr uint8_t Byte0(uint32_t value) { return value & 0xff; }
constexpr uint8_t Byte1(uint32_t value) { return (value >> 8) & 0xff; }

// Exponent of the highest power of 2 that fits in value
constexpr uint8_t Log2(uint8_t value) {
  uint8_t result = 0;
  while (value >>= 1) {
    ++result;
  }
  return result;
}

// Calculates the MSN that gives the frequency stored in the VFO
double MsnForFreq(const Vfo& vfo) {
  return (static_cast<double>(vfo.freq) * vfo.msi) / kXtalFreq;
}

}  // namespace

Si5351::Si5351(i2c_inst_t* bus) : device_(bus, kI2cAddressVfo) {}

void Si5351::Enable(int index, bool enable) {
  if (!IsValid(index)) {
    return;
  }

  uint8_t data[2] = {kRegClkOe, 0};
  device_.Write(data, 1, /*nostop=*/true);
  device_.ReadBlocking(&data[1], 1);

  const uint8_t mask = (index == 0) ? kVfo0Disable : kVfo1Disable;
  data[1] = enable ? (data[1] & ~mask) : (data[1] | mask);
  device_.Write(data, 2);
}

void Si5351::ReadRegisters(uint8_t* data, uint8_t first, uint8_t length) const {
  if (device_.Write(&first, 1, /*nostop=*/true) < 0) {
    printf("I2C write error\n");
  }
  if (device_.Read(data, length) < 0) {
    printf("I2C read error\n");
  }
}

/*
 * Set up MSN PLL divider for a VFO, using the msn value stored in the VFO
 * Optimize for speed, this may be called with short intervals
 * See also SiLabs AN619 section 3.2
 * VFO 0 refers to PLL A, VFO 1 refers to PLL B
 *
 * MSN = a + b/c
 * c = 1000000                            (Fxtal/c step size)
 * P1 = 128*a + Floor(128*b/c) - 512
 * P2 = 128*b - c*Floor(128*b/c)
 * P3 = c
 */
void Si5351::WriteMsn(int index) {
  const double msn = vfo_[index].msn;
  // a is integer part of MSN, b is c * fraction part of MSN
  const uint32_t a = static_cast<uint32_t>(floor(msn));
  const uint32_t b =
      static_cast<uint32_t>((msn - static_cast<double>(a)) * kPllC);
  const uint32_t quotient = 128 * b / kPllC;
  const uint32_t p1 = 128 * a + quotient - 512;
  const uint32_t p2 = 128 * b - kPllC * quotient;

  const uint8_t data[] = {
      (index == 0) ? kRegSynthPllA : kRegSynthPllB,
      Byte1(kPllC),
      Byte0(kPllC),
      static_cast<uint8_t>((p1 >> 16) & 0x03),
      Byte1(p1),
      Byte0(p1),
      static_cast<uint8_t>(((kPllC >> 12) & 0xf0) | ((p2 >> 16) & 0x0f)),
      Byte1(p2),
      Byte0(p2),
  };
  device_.Write(data, sizeof(data));
}

/*
 * Set up registers with MS and R divider, using values stored in the VFO
 * In this implementation we only use integer mode, i.e. b=0 and P3=1
 *
 * MSi = a + b/c
 * c = 1, b=0
 * P1 = 128*a - 512
 * P2 = 0
 * P3 = c
 */
void Si5351::WriteMsi(int index) {
  const Vfo& vfo = vfo_[index];
  const uint32_t p1 = 128 * static_cast<uint32_t>(vfo.msi) - 512;

  uint8_t divider[] = {
      (index == 0) ? kRegSynthMs0 : kRegSynthMs2,
      0x00,
      0x01,
      static_cast<uint8_t>(((p1 >> 16) & 0x03) | (Log2(vfo.ri) << 4)),
      Byte1(p1),
      Byte0(p1),
      0x00,
      0x00,
      0x00,
  };
  device_.Write(divider, sizeof(divider));

  if (index == 0) {
    // Also set clk 1 and phase offset
    divider[0] = kRegSynthMs1;  // Same data in synthesizer
    device_.Write(divider, sizeof(divider));

    // Phase offset equal to MSi gives 90 deg, inverting clk1 adds 180 deg
    uint8_t offset = 0;
    uint8_t clk1_ctl = kVfo0Ctl;
    switch (vfo.phase) {
      case Phase::k0Deg:
        break;
      case Phase::k90Deg:
        offset = vfo.msi;
        break;
      case Phase::k180Deg:
        clk1_ctl |= kClkInvert;
        break;
      case Phase::k270Deg:
        offset = vfo.msi;
        clk1_ctl |= kClkInvert;
        break;
    }
    const uint8_t phase_offset[] = {kRegClk1Phoff, offset};
    device_.Write(phase_offset, sizeof(phase_offset));
    const uint8_t control[] = {kRegClk0Ctl, kVfo0Ctl, clk1_ctl};
    device_.Write(control, sizeof(control));
  } else {
    const uint8_t control[] = {kRegClk2Ctl, kVfo1Ctl};
    device_.Write(control, sizeof(control));
  }

  // Reset the PLLs (use with care, this causes a click)
  const uint8_t reset[] = {kRegPllReset, kPllAReset | kPllBReset};
  device_.Write(reset, sizeof(reset));
}

/*
 * This function needs to be invoked at regular intervals, e.g. 10x per sec. See
 * hmi.cpp
 * Calculate required MSN setting, MSN = MSi*Ri*Fout/Fxtal based on required
 * frequency
 *
 * If still in range,
 *  then just set MSN registers
 * else,
 *  recalculate MSi and Ri as well
 *  set MSN, MSi and Ri registers (implicitly resets PLL)
 */
bool Si5351::Evaluate(int index, uint32_t freq) {
  if (!IsValid(index) || (vfo_[index].freq == freq)) {
    return false;
  }

  Vfo& vfo = vfo_[index];
  // Required Fvco with the current dividers, may need more than 32 bits
  const uint64_t fvco = static_cast<uint64_t>(freq) * vfo.msi * vfo.ri;
  if ((fvco >= kVcoLow) && (fvco < kVcoHigh)) {
    vfo.msn = static_cast<double>(fvco) / kXtalFreq;
    WriteMsn(index);
  } else {
    // Pre-scale Ri, stretch down Ri=1 range to 3MHz
    // Otherwise use just 32 and 128
    vfo.ri = (freq < 1000000) ? 128 : ((freq < 3000000) ? 32 : 1);

    // MSi must be even. The maximum is used at the low end of the Ri=1 range
    const uint32_t msi = (kVcoTarget / (freq * vfo.ri)) & ~1u;
    vfo.msi = (msi > kMaxMsi) ? kMaxMsi : msi;

    vfo.msn = static_cast<double>(freq) * vfo.msi * vfo.ri / kXtalFreq;
    vfo.phase = (index == 1) ? Phase::k0Deg : Phase::k270Deg;  // Hard coded

    WriteMsn(index);
    WriteMsi(index);
  }

  vfo.freq = freq;  // Adopt new freq
  return true;
}

void Si5351::Init() {
  // Disable spread spectrum (startup state is undefined)
  const uint8_t spread_spectrum[] = {kRegSpreadSpectrum, 0x00};
  device_.Write(spread_spectrum, sizeof(spread_spectrum));

  // First time init of clock control registers
  const uint8_t control[] = {kRegClk0Ctl, kVfo0Ctl, kVfo0Ctl, kVfo1Ctl};
  device_.Write(control, sizeof(control));

  // Initialize VFO values
  vfo_[0].freq = 7074000;
  vfo_[0].phase = Phase::k270Deg;
  vfo_[0].ri = 1;
  vfo_[0].msi = 106;
  vfo_[0].msn = MsnForFreq(vfo_[0]);

  vfo_[1].freq = 10000000;
  vfo_[1].phase = Phase::k0Deg;
  vfo_[1].ri = 1;
  vfo_[1].msi = 76;
  vfo_[1].msn = MsnForFreq(vfo_[1]);

  // Commit settings
  for (int i = 0; i < kNumVfos; ++i) {
    WriteMsn(i);
    WriteMsi(i);
  }

  // Enable only VFO 0 outputs
  Enable(0, true);
  Enable(1, false);
}

}  // namespace usdr
