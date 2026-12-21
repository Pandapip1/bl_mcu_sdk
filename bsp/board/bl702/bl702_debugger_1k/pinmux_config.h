#ifndef _PINMUX_CONFIG_H
#define _PINMUX_CONFIG_H

/* Tang Nano 1K (Tang_Nano_6100 schematic):
 *   JTAG TDI/TDO/TMS/TCK -> GPIO0/1/2/15
 *   active-low LED       -> GPIO17
 *   BOOT strap           -> GPIO28
 * There is no UART between the BL702 and the FPGA; GPIO23/26/27 only reach
 * header P5 and are left unconfigured. */
#define CONFIG_GPIO0_FUNC  GPIO_FUN_UNUSED
#define CONFIG_GPIO1_FUNC  GPIO_FUN_UNUSED
#define CONFIG_GPIO2_FUNC  GPIO_FUN_UNUSED
#define CONFIG_GPIO7_FUNC  GPIO_FUN_USB
#define CONFIG_GPIO8_FUNC  GPIO_FUN_USB
#define CONFIG_GPIO15_FUNC GPIO_FUN_UNUSED
#define CONFIG_GPIO17_FUNC GPIO_FUN_UNUSED
#define CONFIG_GPIO28_FUNC GPIO_FUN_UNUSED

#endif
