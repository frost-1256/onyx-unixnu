// SPDX-License-Identifier: BSD-2-Clause-Patent
// MediaTek MT8168 / MT8365 Clock table for UEFI (APMIXEDSYS / TOPCKGEN / INFRACFG).
// Verified against Linux drivers/clk/mediatek/clk-mt8365.c & amazon-onyx TRM Vol. 1.

#include <Library/ClockImplLib.h>

typedef enum {
  // Fixed Clocks
  TOP_F_FRTC,
  TOP_CLK26M,

  // PLLs (APMIXEDSYS 0x1000C000)
  AP_ARMPLL,
  AP_MAINPLL,
  AP_UNIV2PLL,
  AP_MFGPLL,
  AP_MSDCPLL,
  AP_MMPLL,

  // Fixed Factors
  TOP_SYSPLL_D2,
  TOP_SYSPLL1_D2,
  TOP_SYSPLL1_D4,
  TOP_SYSPLL1_D8,
  TOP_SYSPLL1_D16,
  TOP_SYSPLL_D3,
  TOP_SYSPLL2_D2,
  TOP_SYSPLL2_D4,
  TOP_SYSPLL2_D8,
  TOP_SYSPLL_D5,
  TOP_SYSPLL3_D2,
  TOP_SYSPLL3_D4,
  TOP_SYSPLL_D7,
  TOP_SYSPLL4_D2,
  TOP_SYSPLL4_D4,
  TOP_UNIVPLL,
  TOP_UNIVPLL_D2,
  TOP_UNIVPLL1_D2,
  TOP_UNIVPLL1_D4,
  TOP_UNIVPLL_D3,
  TOP_UNIVPLL2_D2,
  TOP_UNIVPLL2_D4,
  TOP_UNIVPLL2_D8,
  TOP_UNIVPLL_D5,
  TOP_UNIVPLL3_D2,
  TOP_UNIVPLL3_D4,
  TOP_MMPLL,
  TOP_MMPLL_D2,
  TOP_MFGPLL,
  TOP_MSDCPLL,
  TOP_MSDCPLL_D2,

  // TOPCKGEN Muxes (0x10000000)
  TOP_AXI_SEL,
  TOP_MM_SEL,
  TOP_MFG_SEL,
  TOP_UART_SEL,
  TOP_MSDC50_0_HCLK_SEL,
  TOP_MSDC50_0_SEL,
  TOP_MSDC30_1_SEL,
  TOP_I2C_SEL,

  // Aliases matching MsdcImplLib naming
  TOP_MSDC50_0,
  TOP_MSDC30_1,

  // INFRACFG Gates (0x10001000)
  INFRA_UART0,
  INFRA_MSDC0,
  INFRA_MSDC1,
  INFRA_MSDC0_SF,
  INFRA_MSDC1_SF,
  INFRA_AP_MSDC0,
  INFRA_MSDC0_SRC,
  INFRA_MSDC1_SRC,
  INFRA_PWRAP_TMR,
  INFRA_PWRAP_SPI,
  INFRA_PWRAP_SYS,
  INFRA_I2C0_AXI,
  INFRA_I2C1_AXI,
  INFRA_I2C2_AXI,
  INFRA_I2C3_AXI,

  MAX_CLOCK_ID,
} MT8168_CLOCK_ID;

STATIC CONST UINT32 TopAxiSelParents[] = {
  TOP_CLK26M,
  TOP_SYSPLL_D7,
  TOP_SYSPLL1_D4,
  TOP_SYSPLL3_D2,
};

STATIC CONST UINT32 TopMmSelParents[] = {
  TOP_CLK26M,
  TOP_MMPLL,
  TOP_SYSPLL1_D2,
  TOP_SYSPLL_D5,
  TOP_SYSPLL1_D4,
  TOP_UNIVPLL_D5,
  TOP_UNIVPLL1_D2,
  TOP_MMPLL_D2,
};

STATIC CONST UINT32 TopMfgSelParents[] = {
  TOP_CLK26M,
  TOP_MFGPLL,
  TOP_SYSPLL_D3,
  TOP_UNIVPLL_D3,
};

STATIC CONST UINT32 TopUartSelParents[] = {
  TOP_CLK26M,
  TOP_UNIVPLL2_D8,
};

STATIC CONST UINT32 TopMsdc50HclkSelParents[] = {
  TOP_CLK26M,
  TOP_SYSPLL1_D2,
  TOP_UNIVPLL1_D4,
  TOP_SYSPLL2_D2,
};

// MT8365/MT8168 msdc50_0_parents (note order differs from MT6768!)
STATIC CONST UINT32 TopMsdc50SelParents[] = {
  TOP_CLK26M,
  TOP_MSDCPLL,
  TOP_UNIVPLL1_D2,
  TOP_SYSPLL1_D2,
  TOP_UNIVPLL_D5,
  TOP_SYSPLL2_D2,
  TOP_UNIVPLL1_D4,
  TOP_SYSPLL4_D2,
};

// MT8365/MT8168 msdc30_1_parents
STATIC CONST UINT32 TopMsdc30SelParents[] = {
  TOP_CLK26M,
  TOP_MSDCPLL_D2,
  TOP_UNIVPLL2_D2,
  TOP_SYSPLL2_D2,
  TOP_UNIVPLL1_D4,
  TOP_SYSPLL1_D4,
  TOP_SYSPLL2_D4,
  TOP_UNIVPLL2_D8,
};

STATIC CONST UINT32 TopI2CSelParents[] = {
  TOP_CLK26M,
  TOP_UNIVPLL3_D4,
  TOP_UNIVPLL3_D2,
  TOP_SYSPLL1_D8,
  TOP_SYSPLL2_D8,
};

MTK_CLOCK_DESC gClocks[MAX_CLOCK_ID] = {
  // Fixed clocks
  { .Id = TOP_F_FRTC, .Name = "TOP_F_FRTC", .Type = ClockTypeFixed, .Fixed = 32768 },
  { .Id = TOP_CLK26M, .Name = "TOP_CLK26M", .Type = ClockTypeFixed, .Fixed = 26000000 },

  // APMIXEDSYS PLLs (exact MT8168/MT8365 offsets)
  {
    .Id = AP_ARMPLL, .Name = "AP_ARMPLL", .Controller = ClkApMixed, .Type = ClockTypePll,
    .Pll = {
      .BaseOffset = 0x30C, .PowerOffset = 0x318, .EnMask = BIT0, .ResetBarMask = 0,
      .PostDivOffset = 0x310, .PostDivShift = 24,
      .FMax = 3800000000ULL, .FMin = 1500000000ULL,
      .PcwOffset = 0x310, .PcwShift = 0, .PcwBits = 22, .PcwiBits = 8,
      .Parent = TOP_CLK26M,
    },
  },
  {
    .Id = AP_MAINPLL, .Name = "AP_MAINPLL", .Controller = ClkApMixed, .Type = ClockTypePll,
    .Pll = {
      .BaseOffset = 0x228, .PowerOffset = 0x234, .EnMask = 0xFF000001U, .ResetBarMask = BIT23,
      .PostDivOffset = 0x22C, .PostDivShift = 24,
      .FMax = 3800000000ULL, .FMin = 1500000000ULL,
      .PcwOffset = 0x22C, .PcwShift = 0, .PcwBits = 22, .PcwiBits = 8,
      .Parent = TOP_CLK26M,
    },
  },
  {
    .Id = AP_UNIV2PLL, .Name = "AP_UNIV2PLL", .Controller = ClkApMixed, .Type = ClockTypePll,
    .Pll = {
      .BaseOffset = 0x208, .PowerOffset = 0x214, .EnMask = 0xFF000001U, .ResetBarMask = BIT23,
      .PostDivOffset = 0x20C, .PostDivShift = 24,
      .FMax = 3800000000ULL, .FMin = 1500000000ULL,
      .PcwOffset = 0x20C, .PcwShift = 0, .PcwBits = 22, .PcwiBits = 8,
      .Parent = TOP_CLK26M,
    },
  },
  {
    .Id = AP_MFGPLL, .Name = "AP_MFGPLL", .Controller = ClkApMixed, .Type = ClockTypePll,
    .Pll = {
      .BaseOffset = 0x218, .PowerOffset = 0x224, .EnMask = BIT0, .ResetBarMask = 0,
      .PostDivOffset = 0x21C, .PostDivShift = 24,
      .FMax = 3800000000ULL, .FMin = 1500000000ULL,
      .PcwOffset = 0x21C, .PcwShift = 0, .PcwBits = 22, .PcwiBits = 8,
      .Parent = TOP_CLK26M,
    },
  },
  {
    .Id = AP_MSDCPLL, .Name = "AP_MSDCPLL", .Controller = ClkApMixed, .Type = ClockTypePll,
    .Pll = {
      .BaseOffset = 0x350, .PowerOffset = 0x35C, .EnMask = BIT0, .ResetBarMask = 0,
      .PostDivOffset = 0x354, .PostDivShift = 24,
      .FMax = 3800000000ULL, .FMin = 1500000000ULL,
      .PcwOffset = 0x354, .PcwShift = 0, .PcwBits = 22, .PcwiBits = 8,
      .Parent = TOP_CLK26M,
    },
  },
  {
    .Id = AP_MMPLL, .Name = "AP_MMPLL", .Controller = ClkApMixed, .Type = ClockTypePll,
    .Pll = {
      .BaseOffset = 0x330, .PowerOffset = 0x33C, .EnMask = BIT0, .ResetBarMask = 0,
      .PostDivOffset = 0x334, .PostDivShift = 24,
      .FMax = 3800000000ULL, .FMin = 1500000000ULL,
      .PcwOffset = 0x334, .PcwShift = 0, .PcwBits = 22, .PcwiBits = 8,
      .Parent = TOP_CLK26M,
    },
  },

  // Factors
  { .Id = TOP_SYSPLL_D2,   .Name = "TOP_SYSPLL_D2",   .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 2 } },
  { .Id = TOP_SYSPLL1_D2,  .Name = "TOP_SYSPLL1_D2",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 4 } },
  { .Id = TOP_SYSPLL1_D4,  .Name = "TOP_SYSPLL1_D4",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 8 } },
  { .Id = TOP_SYSPLL1_D8,  .Name = "TOP_SYSPLL1_D8",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 16 } },
  { .Id = TOP_SYSPLL1_D16, .Name = "TOP_SYSPLL1_D16", .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 32 } },
  { .Id = TOP_SYSPLL_D3,   .Name = "TOP_SYSPLL_D3",   .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 3 } },
  { .Id = TOP_SYSPLL2_D2,  .Name = "TOP_SYSPLL2_D2",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 6 } },
  { .Id = TOP_SYSPLL2_D4,  .Name = "TOP_SYSPLL2_D4",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 12 } },
  { .Id = TOP_SYSPLL2_D8,  .Name = "TOP_SYSPLL2_D8",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 24 } },
  { .Id = TOP_SYSPLL_D5,   .Name = "TOP_SYSPLL_D5",   .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 5 } },
  { .Id = TOP_SYSPLL3_D2,  .Name = "TOP_SYSPLL3_D2",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 10 } },
  { .Id = TOP_SYSPLL3_D4,  .Name = "TOP_SYSPLL3_D4",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 20 } },
  { .Id = TOP_SYSPLL_D7,   .Name = "TOP_SYSPLL_D7",   .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 7 } },
  { .Id = TOP_SYSPLL4_D2,  .Name = "TOP_SYSPLL4_D2",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 14 } },
  { .Id = TOP_SYSPLL4_D4,  .Name = "TOP_SYSPLL4_D4",  .Type = ClockTypeFactors, .Factor = { AP_MAINPLL, 1, 28 } },
  { .Id = TOP_UNIVPLL,     .Name = "TOP_UNIVPLL",     .Type = ClockTypeFactors, .Factor = { AP_UNIV2PLL, 1, 2 } },
  { .Id = TOP_UNIVPLL_D2,  .Name = "TOP_UNIVPLL_D2",  .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 2 } },
  { .Id = TOP_UNIVPLL1_D2, .Name = "TOP_UNIVPLL1_D2", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 4 } },
  { .Id = TOP_UNIVPLL1_D4, .Name = "TOP_UNIVPLL1_D4", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 8 } },
  { .Id = TOP_UNIVPLL_D3,  .Name = "TOP_UNIVPLL_D3",  .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 3 } },
  { .Id = TOP_UNIVPLL2_D2, .Name = "TOP_UNIVPLL2_D2", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 6 } },
  { .Id = TOP_UNIVPLL2_D4, .Name = "TOP_UNIVPLL2_D4", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 12 } },
  { .Id = TOP_UNIVPLL2_D8, .Name = "TOP_UNIVPLL2_D8", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 24 } },
  { .Id = TOP_UNIVPLL_D5,  .Name = "TOP_UNIVPLL_D5",  .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 5 } },
  { .Id = TOP_UNIVPLL3_D2, .Name = "TOP_UNIVPLL3_D2", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 10 } },
  { .Id = TOP_UNIVPLL3_D4, .Name = "TOP_UNIVPLL3_D4", .Type = ClockTypeFactors, .Factor = { TOP_UNIVPLL, 1, 20 } },
  { .Id = TOP_MMPLL,       .Name = "TOP_MMPLL",       .Type = ClockTypeFactors, .Factor = { AP_MMPLL, 1, 1 } },
  { .Id = TOP_MMPLL_D2,    .Name = "TOP_MMPLL_D2",    .Type = ClockTypeFactors, .Factor = { AP_MMPLL, 1, 2 } },
  { .Id = TOP_MFGPLL,      .Name = "TOP_MFGPLL",      .Type = ClockTypeFactors, .Factor = { AP_MFGPLL, 1, 1 } },
  { .Id = TOP_MSDCPLL,     .Name = "TOP_MSDCPLL",     .Type = ClockTypeFactors, .Factor = { AP_MSDCPLL, 1, 1 } },
  { .Id = TOP_MSDCPLL_D2,  .Name = "TOP_MSDCPLL_D2",  .Type = ClockTypeFactors, .Factor = { AP_MSDCPLL, 1, 2 } },

  // TOPCKGEN Muxes
  {
    .Id = TOP_AXI_SEL, .Name = "TOP_AXI_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x40, 0x44, 0x48, 0x04, 0, 2, 7, 0, TopAxiSelParents, ARRAY_SIZE (TopAxiSelParents) },
  },
  {
    .Id = TOP_MM_SEL, .Name = "TOP_MM_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x40, 0x44, 0x48, 0x04, 16, 3, 23, 2, TopMmSelParents, ARRAY_SIZE (TopMmSelParents) },
  },
  {
    .Id = TOP_MFG_SEL, .Name = "TOP_MFG_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x50, 0x54, 0x58, 0x04, 0, 2, 7, 4, TopMfgSelParents, ARRAY_SIZE (TopMfgSelParents) },
  },
  {
    .Id = TOP_UART_SEL, .Name = "TOP_UART_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x60, 0x64, 0x68, 0x04, 0, 1, 7, 8, TopUartSelParents, ARRAY_SIZE (TopUartSelParents) },
  },
  {
    .Id = TOP_MSDC50_0_HCLK_SEL, .Name = "TOP_MSDC50_0_HCLK_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x60, 0x64, 0x68, 0x04, 16, 2, 23, 10, TopMsdc50HclkSelParents, ARRAY_SIZE (TopMsdc50HclkSelParents) },
  },
  {
    .Id = TOP_MSDC50_0_SEL, .Name = "TOP_MSDC50_0_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x70, 0x74, 0x78, 0x04, 0, 3, 7, 12, TopMsdc50SelParents, ARRAY_SIZE (TopMsdc50SelParents) },
  },
  {
    .Id = TOP_MSDC30_1_SEL, .Name = "TOP_MSDC30_1_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0x70, 0x74, 0x78, 0x04, 16, 3, 23, 14, TopMsdc30SelParents, ARRAY_SIZE (TopMsdc30SelParents) },
  },
  {
    .Id = TOP_I2C_SEL, .Name = "TOP_I2C_SEL", .Controller = ClkTopCkGen, .Type = ClockTypeMuxGate,
    .MuxGate = { 0xB0, 0xB4, 0xB8, 0x04, 0, 3, 7, 28, TopI2CSelParents, ARRAY_SIZE (TopI2CSelParents) },
  },

  // Convenience aliases used by MsdcImplLib
  { .Id = TOP_MSDC50_0, .Name = "TOP_MSDC50_0", .Type = ClockTypeFactors, .Factor = { TOP_MSDC50_0_SEL, 1, 1 } },
  { .Id = TOP_MSDC30_1, .Name = "TOP_MSDC30_1", .Type = ClockTypeFactors, .Factor = { TOP_MSDC30_1_SEL, 1, 1 } },

  // INFRACFG Gates (IFR2=0x80/84/90, IFR3=0x88/8C/94, IFR5=0xC0/C4/C8; setclr: CLR=1 enables)
  { .Id = INFRA_UART0,     .Name = "INFRA_UART0",     .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0x80, 0x84, 0x90, 22, FALSE, TOP_UART_SEL } },
  { .Id = INFRA_MSDC0,     .Name = "INFRA_MSDC0",     .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0x88, 0x8C, 0x94,  2, FALSE, TOP_MSDC50_0_HCLK_SEL } },
  { .Id = INFRA_MSDC1,     .Name = "INFRA_MSDC1",     .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0x88, 0x8C, 0x94,  4, FALSE, TOP_AXI_SEL } },
  { .Id = INFRA_MSDC0_SF,  .Name = "INFRA_MSDC0_SF",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8,  0, FALSE, TOP_MSDC50_0_SEL } },
  { .Id = INFRA_MSDC1_SF,  .Name = "INFRA_MSDC1_SF",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8,  1, FALSE, TOP_MSDC50_0_SEL } },
  { .Id = INFRA_AP_MSDC0,  .Name = "INFRA_AP_MSDC0",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8,  7, FALSE, TOP_MSDC50_0_SEL } },
  { .Id = INFRA_MSDC0_SRC, .Name = "INFRA_MSDC0_SRC", .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8,  9, FALSE, TOP_MSDC50_0_SEL } },
  { .Id = INFRA_MSDC1_SRC, .Name = "INFRA_MSDC1_SRC", .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 10, FALSE, TOP_MSDC30_1_SEL } },
  { .Id = INFRA_PWRAP_TMR, .Name = "INFRA_PWRAP_TMR", .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 12, FALSE, TOP_CLK26M } },
  { .Id = INFRA_PWRAP_SPI, .Name = "INFRA_PWRAP_SPI", .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 13, FALSE, TOP_CLK26M } },
  { .Id = INFRA_PWRAP_SYS, .Name = "INFRA_PWRAP_SYS", .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 14, FALSE, TOP_CLK26M } },
  { .Id = INFRA_I2C0_AXI,  .Name = "INFRA_I2C0_AXI",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 24, FALSE, TOP_I2C_SEL } },
  { .Id = INFRA_I2C1_AXI,  .Name = "INFRA_I2C1_AXI",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 25, FALSE, TOP_I2C_SEL } },
  { .Id = INFRA_I2C2_AXI,  .Name = "INFRA_I2C2_AXI",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 26, FALSE, TOP_I2C_SEL } },
  { .Id = INFRA_I2C3_AXI,  .Name = "INFRA_I2C3_AXI",  .Controller = ClkInfraCfgAo, .Type = ClockTypeGate, .Gate = { 0xC0, 0xC4, 0xC8, 27, FALSE, TOP_I2C_SEL } },
};

UINTN gClockCount = ARRAY_SIZE (gClocks);
