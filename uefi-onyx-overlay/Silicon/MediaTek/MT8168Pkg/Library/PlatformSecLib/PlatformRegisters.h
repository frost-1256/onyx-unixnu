#ifndef _MT8168_PLATFORM_REGISTERS_H_
#define _MT8168_PLATFORM_REGISTERS_H_

//
// Display OVL0 Registers (base 0x1400B000)
//
#define OVL_SRC_CON                    0x002C
#define OVL_PITCH_OFFSET(x)            (0x0044 + 0x20 * (x))
#define OVL_CONST_BLEND                BIT28

//
// WatchDog Timer Registers (TOPRGU, base 0x10007000)
//
#define WDT_BASE                       0x10007000
#define WDT_MODE_KEY                   0x22000000

#endif /* _MT8168_PLATFORM_REGISTERS_H_ */
