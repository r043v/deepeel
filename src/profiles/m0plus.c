// Cortex-M0+ boards: Gamebuino META (SAMD21G18) and Pokitto (LPC11U68).
#include "profile.h"
#include "../platform/platform.h"

const DpPlatInfo dp_info_meta = {
    .id = "meta",
    .cli = { "meta", "explore" },
    .exts = " .bin ",
    .native_system = "meta", .scout = DP_SCOUT_EARLY,
    .explore = { .visits = 200000, .path_steps = 200000, .total = 40000000ull },
};

const DpPlatInfo dp_info_pokitto = {
    .id = "pokitto",
    .cli = { "pokitto", "explore" },
    .exts = " .bin ",
    .native_system = "pokitto", .scout = DP_SCOUT_EARLY,
    .explore = { .visits = 200000, .path_steps = 200000, .total = 40000000ull },
};

#define R(a, n, c) { (a), (a), n, c, 3, DP_IMPL_MODELLED }
#define RW(a, n, c, i) { (a), (a), n, c, 3, (i) | DP_IMPL_MODELLED }

static const DpIoReg meta_io[] = {
    R(0x40000800, "SYSCTRL_INTENCLR", "sys"),
    R(0x4000080c, "SYSCTRL_PCLKSR", "sys"),
    RW(0x40000844, "SYSCTRL_DPLLCTRLA", "sys", DP_IMPL_EVENT),
    RW(0x40000848, "SYSCTRL_DPLLRATIO", "sys", DP_IMPL_EVENT),
    RW(0x4000084c, "SYSCTRL_DPLLCTRLB", "sys", DP_IMPL_EVENT),
    RW(0x40000850, "SYSCTRL_DPLLSTATUS", "sys", DP_IMPL_EVENT),
    RW(0x40000c00, "GCLK_CTRL", "sys", DP_IMPL_EVENT),
    R(0x40000c01, "GCLK_STATUS", "sys"),
    RW(0x40000c02, "GCLK_CLKCTRL", "sys", DP_IMPL_EVENT),
    RW(0x40000c04, "GCLK_GENCTRL", "sys", DP_IMPL_EVENT),
    RW(0x40000c08, "GCLK_GENDIV", "sys", DP_IMPL_EVENT),
    RW(0x41004004, "NVMCTRL_CTRLB", "sys", DP_IMPL_EVENT),
    R(0x41004008, "NVMCTRL_PARAM", "sys"),
    RW(0x41004014, "NVMCTRL_STATUS", "sys", DP_IMPL_EVENT),
    RW(0x4100401c, "NVMCTRL_ADDR", "sys", DP_IMPL_EVENT),
    RW(0x41004020, "NVMCTRL_LOCK", "sys", DP_IMPL_EVENT),
    RW(0x41004400, "PORT_A_DIR", "gpio", DP_IMPL_MODELLED),
    RW(0x41004404, "PORT_A_DIRCLR", "gpio", DP_IMPL_MODELLED),
    RW(0x41004408, "PORT_A_DIRSET", "gpio", DP_IMPL_MODELLED),
    RW(0x4100440c, "PORT_A_DIRTGL", "gpio", DP_IMPL_MODELLED),
    RW(0x41004410, "PORT_A_OUT", "gpio", DP_IMPL_MODELLED),
    RW(0x41004414, "PORT_A_OUTCLR", "gpio", DP_IMPL_MODELLED),
    RW(0x41004418, "PORT_A_OUTSET", "gpio", DP_IMPL_MODELLED),
    RW(0x4100441c, "PORT_A_OUTTGL", "gpio", DP_IMPL_MODELLED),
    R(0x41004420, "PORT_A_IN", "input"),
    RW(0x41004424, "PORT_A_CTRL", "gpio", DP_IMPL_MODELLED),
    RW(0x41004428, "PORT_A_WRCONFIG", "gpio", DP_IMPL_MODELLED),
    RW(0x41004430, "PORT_A_PMUX0", "gpio", DP_IMPL_MODELLED),
    RW(0x41004434, "PORT_A_PMUX1", "gpio", DP_IMPL_MODELLED),
    RW(0x41004440, "PORT_A_PINCFG0", "gpio", DP_IMPL_MODELLED),
    RW(0x41004480, "PORT_B_DIR", "gpio", DP_IMPL_MODELLED),
    RW(0x41004484, "PORT_B_DIRCLR", "gpio", DP_IMPL_MODELLED),
    RW(0x41004488, "PORT_B_DIRSET", "gpio", DP_IMPL_MODELLED),
    RW(0x4100448c, "PORT_B_DIRTGL", "gpio", DP_IMPL_MODELLED),
    RW(0x41004490, "PORT_B_OUT", "gpio", DP_IMPL_MODELLED),
    RW(0x41004494, "PORT_B_OUTCLR", "gpio", DP_IMPL_MODELLED),
    RW(0x41004498, "PORT_B_OUTSET", "gpio", DP_IMPL_MODELLED),
    RW(0x4100449c, "PORT_B_OUTTGL", "gpio", DP_IMPL_MODELLED),
    R(0x410044a0, "PORT_B_IN", "input"),
    RW(0x410044a4, "PORT_B_CTRL", "gpio", DP_IMPL_MODELLED),
    RW(0x410044a8, "PORT_B_WRCONFIG", "gpio", DP_IMPL_MODELLED),
    RW(0x410044b0, "PORT_B_PMUX0", "gpio", DP_IMPL_MODELLED),
    RW(0x410044b4, "PORT_B_PMUX1", "gpio", DP_IMPL_MODELLED),
    RW(0x410044c0, "PORT_B_PINCFG0", "gpio", DP_IMPL_MODELLED),
    RW(0x41004800, "DMAC_CTRL", "dma", DP_IMPL_DMA_SRC),
    RW(0x4100480c, "DMAC_CRCSTATUS", "dma", DP_IMPL_EVENT),
    RW(0x41004810, "DMAC_SWTRIGCTRL", "dma", DP_IMPL_DMA_SRC),
    RW(0x41004820, "DMAC_INTPEND", "interrupt", DP_IMPL_IRQ),
    R(0x41004824, "DMAC_BUSYCH", "dma"),
    RW(0x41004834, "DMAC_BASEADDR", "dma", DP_IMPL_DMA_SRC),
    RW(0x41004838, "DMAC_WRBADDR", "dma", DP_IMPL_DMA_SRC),
    RW(0x4100483c, "DMAC_CHID", "dma", DP_IMPL_DMA_SRC),
    RW(0x41004840, "DMAC_CHCTRLA", "dma", DP_IMPL_DMA_SRC),
    RW(0x41004844, "DMAC_CHCTRLB", "dma", DP_IMPL_DMA_SRC),
    RW(0x4100484c, "DMAC_CHINTENSET", "dma", DP_IMPL_IRQ),
    RW(0x41004850, "DMAC_CHINTFLAG", "dma", DP_IMPL_IRQ),
    RW(0x42001800, "SERCOM4_CTRLA", "serial", DP_IMPL_EVENT),
    RW(0x42001804, "SERCOM4_CTRLB", "serial", DP_IMPL_EVENT),
    RW(0x4200180c, "SERCOM4_BAUD", "serial", DP_IMPL_EVENT),
    RW(0x42001818, "SERCOM4_INTFLAG", "interrupt", DP_IMPL_IRQ | DP_IMPL_EVENT),
    RW(0x4200181c, "SERCOM4_STATUS", "serial", DP_IMPL_EVENT),
    RW(0x42001828, "SERCOM4_DATA", "serial", DP_IMPL_EVENT),
    RW(0x42001c00, "SERCOM5_CTRLA", "serial", DP_IMPL_EVENT),
    RW(0x42001c04, "SERCOM5_CTRLB", "serial", DP_IMPL_EVENT),
    RW(0x42001c18, "SERCOM5_INTFLAG", "interrupt", DP_IMPL_IRQ | DP_IMPL_EVENT),
    RW(0x42001c28, "SERCOM5_DATA", "serial", DP_IMPL_EVENT),
    RW(0x42003000, "TC4_CTRLA", "timer", DP_IMPL_EVENT),
    RW(0x42003004, "TC4_CTRLBCLR", "timer", DP_IMPL_EVENT),
    RW(0x4200300c, "TC4_INTEN", "interrupt", DP_IMPL_IRQ | DP_IMPL_EVENT),
    RW(0x42003010, "TC4_INTFLAG", "interrupt", DP_IMPL_IRQ | DP_IMPL_EVENT),
    R(0x42003014, "TC4_STATUS", "timer"),
    RW(0x42003018, "TC4_COUNT", "timer", DP_IMPL_EVENT),
    RW(0x42003400, "TC5_CTRLA", "timer", DP_IMPL_EVENT),
    RW(0x42003404, "TC5_CTRLBCLR", "timer", DP_IMPL_EVENT),
    RW(0x4200340c, "TC5_INTEN", "interrupt", DP_IMPL_IRQ | DP_IMPL_EVENT),
    RW(0x42003410, "TC5_INTFLAG", "interrupt", DP_IMPL_IRQ | DP_IMPL_EVENT),
    R(0x42003414, "TC5_STATUS", "timer"),
    RW(0x42003418, "TC5_COUNT", "timer", DP_IMPL_EVENT),
    RW(0x42004000, "ADC_CTRLA", "analog", DP_IMPL_EVENT),
    RW(0x42004018, "ADC_RESULT", "analog", DP_IMPL_EVENT),
    RW(0x42004800, "DAC_CTRLA", "sound", DP_IMPL_EVENT),
    RW(0x42004804, "DAC_STATUS", "sound", DP_IMPL_EVENT),
    RW(0x42004808, "DAC_DATA", "sound", DP_IMPL_EVENT),
    RW(0x42004809, "DAC_DATABUF", "sound", DP_IMPL_EVENT),
    RW(0xe000e010, "SYST_CSR", "timer", DP_IMPL_EVENT | DP_IMPL_IRQ),
    RW(0xe000e014, "SYST_RVR", "timer", DP_IMPL_EVENT),
    RW(0xe000e018, "SYST_CVR", "timer", DP_IMPL_EVENT),
    R(0xe000e01c, "SYST_CALIB", "timer"),
    RW(0xe000e100, "NVIC_ISER", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e180, "NVIC_ICER", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e200, "NVIC_ISPR", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e280, "NVIC_ICPR", "interrupt", DP_IMPL_IRQ),
    R(0xe000e400, "NVIC_IPR0", "interrupt"),
    R(0xe000ed00, "CPUID", "sys"),
    RW(0xe000ed04, "ICSR", "interrupt", DP_IMPL_IRQ),
    RW(0xe000ed08, "VTOR", "sys", DP_IMPL_MODELLED),
    RW(0xe000ed0c, "AIRCR", "sys", DP_IMPL_MODELLED),
    RW(0xe000ed20, "SHPR3", "interrupt", DP_IMPL_IRQ),
    RW(0x60000000, "IOBUS_PORT", "gpio", DP_IMPL_MODELLED),
};

#define PK_CT(base, n) \
    RW((base) + 0x00, n "_IR", "timer", DP_IMPL_IRQ | DP_IMPL_EVENT), \
    RW((base) + 0x04, n "_TCR", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x08, n "_TC", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x0c, n "_PR", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x10, n "_PC", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x14, n "_MCR", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x18, n "_MR0", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x1c, n "_MR1", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x20, n "_MR2", "timer", DP_IMPL_EVENT), \
    RW((base) + 0x24, n "_MR3", "timer", DP_IMPL_EVENT)
#define PK_SSP(base, n) \
    RW((base) + 0x00, n "_CR0", "serial", DP_IMPL_EVENT), \
    RW((base) + 0x04, n "_CR1", "serial", DP_IMPL_EVENT), \
    RW((base) + 0x08, n "_DR", "serial", DP_IMPL_EVENT), \
    RW((base) + 0x0c, n "_SR", "serial", DP_IMPL_EVENT), \
    RW((base) + 0x10, n "_CPSR", "serial", 0), \
    RW((base) + 0x14, n "_IMSC", "interrupt", DP_IMPL_IRQ), \
    RW((base) + 0x18, n "_RIS", "interrupt", DP_IMPL_IRQ), \
    RW((base) + 0x1c, n "_MIS", "interrupt", DP_IMPL_IRQ), \
    RW((base) + 0x20, n "_ICR", "interrupt", DP_IMPL_IRQ), \
    RW((base) + 0x24, n "_DMACR", "serial", DP_IMPL_DMA_SRC)

static const DpIoReg pokitto_io[] = {
    R(0x40008000, "USART0_RBR_THR_DLL", "serial"),
    RW(0x40008004, "USART0_IER_DLM", "serial", DP_IMPL_EVENT),
    RW(0x40008008, "USART0_IIR_FCR", "interrupt", DP_IMPL_IRQ),
    RW(0x4000800c, "USART0_LCR", "serial", DP_IMPL_EVENT),
    RW(0x40008010, "USART0_MCR", "serial", DP_IMPL_EVENT),
    RW(0x40008014, "USART0_LSR", "serial", DP_IMPL_EVENT),
    R(0x40008018, "USART0_MSR", "serial"),
    RW(0x4000801c, "USART0_SCR", "serial", 0),
    RW(0x40008020, "USART0_ACR", "serial", 0),
    RW(0x40008024, "USART0_ICR", "interrupt", DP_IMPL_IRQ),
    RW(0x40008028, "USART0_FDR", "serial", 0),
    PK_CT(0x40014000, "CT32B0"),
    PK_CT(0x40018000, "CT32B1"),
    RW(0x4001c000, "ADC_CR", "analog", DP_IMPL_EVENT),
    RW(0x4001c004, "ADC_CR1", "analog", DP_IMPL_EVENT),
    RW(0x4001c008, "ADC_DR0", "analog", DP_IMPL_EVENT),
    RW(0x4001c00c, "ADC_DR1", "analog", DP_IMPL_EVENT),
    RW(0x4001c010, "ADC_DR2", "analog", 0),
    RW(0x4001c014, "ADC_DR3", "analog", 0),
    RW(0x4001c018, "ADC_DR4", "analog", 0),
    RW(0x4001c01c, "ADC_DR5", "analog", 0),
    RW(0x4001c020, "ADC_DR6", "analog", 0),
    RW(0x4001c024, "ADC_DR7", "analog", 0),
    RW(0x4001c030, "ADC_STAT", "analog", DP_IMPL_EVENT),
    RW(0x4001c034, "ADC_INTEN", "interrupt", DP_IMPL_IRQ),
    RW(0x4001c040, "ADC_DAT8", "analog", DP_IMPL_EVENT),
    RW(0x4001c044, "ADC_DAT9", "analog", DP_IMPL_EVENT),
    RW(0x40024000, "RTC_CTRL", "timer", DP_IMPL_EVENT),
    RW(0x40024004, "RTC_MATCH", "timer", DP_IMPL_EVENT),
    RW(0x40024008, "RTC_COUNT", "timer", DP_IMPL_EVENT),
    RW(0x4002400c, "RTC_WAKE", "timer", DP_IMPL_EVENT),
    PK_SSP(0x40040000, "SSP0"),
    RW(0x40044000, "IOCON_PIO0_0", "gpio", DP_IMPL_MODELLED),
    RW(0x40044004, "IOCON_PIO0_1", "gpio", DP_IMPL_MODELLED),
    RW(0x40044008, "IOCON_PIO0_2", "gpio", DP_IMPL_MODELLED),
    RW(0x4004400c, "IOCON_PIO0_3", "gpio", DP_IMPL_MODELLED),
    RW(0x40044010, "IOCON_PIO0_4", "gpio", DP_IMPL_MODELLED),
    RW(0x40044014, "IOCON_PIO0_5", "gpio", DP_IMPL_MODELLED),
    RW(0x40044018, "IOCON_PIO0_6", "gpio", DP_IMPL_MODELLED),
    RW(0x4004401c, "IOCON_PIO0_7", "gpio", DP_IMPL_MODELLED),
    RW(0x40044020, "IOCON_PIO0_8", "gpio", DP_IMPL_MODELLED),
    RW(0x40044024, "IOCON_PIO0_9", "gpio", DP_IMPL_MODELLED),
    RW(0x40044040, "IOCON_PIO1_0", "gpio", DP_IMPL_MODELLED),
    RW(0x40044044, "IOCON_PIO1_1", "gpio", DP_IMPL_MODELLED),
    RW(0x40044048, "IOCON_PIO1_2", "gpio", DP_IMPL_MODELLED),
    RW(0x4004404c, "IOCON_PIO1_3", "gpio", DP_IMPL_MODELLED),
    RW(0x40044050, "IOCON_PIO1_4", "gpio", DP_IMPL_MODELLED),
    RW(0x40044054, "IOCON_PIO1_5", "gpio", DP_IMPL_MODELLED),
    RW(0x40044058, "IOCON_PIO1_6", "gpio", DP_IMPL_MODELLED),
    RW(0x4004405c, "IOCON_PIO1_7", "gpio", DP_IMPL_MODELLED),
    RW(0x40044060, "IOCON_PIO1_8", "gpio", DP_IMPL_MODELLED),
    RW(0x40044064, "IOCON_PIO1_9", "gpio", DP_IMPL_MODELLED),
    RW(0x40044080, "IOCON_PIO1_10", "gpio", DP_IMPL_MODELLED),
    RW(0x40048000, "SYSCON_SYSMEMREMAP", "sys", DP_IMPL_MODELLED),
    RW(0x40048004, "SYSCON_PRESETCTRL", "sys", DP_IMPL_MODELLED),
    RW(0x40048008, "SYSCON_SYSPLLCTRL", "sys", DP_IMPL_EVENT),
    R(0x4004800c, "SYSCON_SYSPLLSTAT", "sys"),
    RW(0x40048040, "SYSCON_SYSPLLCLKSEL", "sys", DP_IMPL_EVENT),
    RW(0x40048044, "SYSCON_SYSPLLCLKUEN", "sys", DP_IMPL_EVENT),
    RW(0x40048048, "SYSCON_MAINCLKSEL", "sys", DP_IMPL_EVENT),
    RW(0x4004804c, "SYSCON_MAINCLKUEN", "sys", DP_IMPL_EVENT),
    RW(0x40048070, "SYSCON_SYSAHBCLKDIV", "sys", DP_IMPL_EVENT),
    RW(0x40048080, "SYSCON_SYSAHBCLKCTRL", "sys", DP_IMPL_EVENT),
    RW(0x40048094, "SYSCON_PINTSEL0_3", "input", DP_IMPL_EVENT),
    PK_SSP(0x40058000, "SSP1"),
    RW(0x5000c000, "SCT0_CONFIG", "timer", DP_IMPL_EVENT),
    RW(0x5000e000, "SCT1_CONFIG", "timer", DP_IMPL_EVENT),
    RW(0xa0000000, "GPIO_PIN_BYTE0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0001000, "GPIO_PIN_WORD0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002000, "GPIO_DIR0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002004, "GPIO_DIR1", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002008, "GPIO_DIR2", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002080, "GPIO_MASK0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002084, "GPIO_MASK1", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002088, "GPIO_MASK2", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002100, "GPIO_PIN0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002104, "GPIO_PIN1", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002108, "GPIO_PIN2", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002200, "GPIO_SET0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002280, "GPIO_CLR0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0002300, "GPIO_TOGGLE0", "gpio", DP_IMPL_MODELLED),
    RW(0xa0004000, "GPIO_ISEL", "interrupt", DP_IMPL_IRQ),
    RW(0xa0004010, "GPIO_IENR", "interrupt", DP_IMPL_IRQ),
    RW(0xa0004020, "GPIO_IENF", "interrupt", DP_IMPL_IRQ),
    RW(0xa0004040, "GPIO_IST", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e010, "SYST_CSR", "timer", DP_IMPL_EVENT | DP_IMPL_IRQ),
    RW(0xe000e014, "SYST_RVR", "timer", DP_IMPL_EVENT),
    RW(0xe000e018, "SYST_CVR", "timer", DP_IMPL_EVENT),
    RW(0xe000e100, "NVIC_ISER", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e180, "NVIC_ICER", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e200, "NVIC_ISPR", "interrupt", DP_IMPL_IRQ),
    RW(0xe000e280, "NVIC_ICPR", "interrupt", DP_IMPL_IRQ),
    R(0xe000ed00, "CPUID", "sys"),
    RW(0xe000ed04, "ICSR", "interrupt", DP_IMPL_IRQ),
    RW(0xe000ed08, "VTOR", "sys", DP_IMPL_MODELLED),
    RW(0xe000ed0c, "AIRCR", "sys", DP_IMPL_MODELLED),
    RW(0xe000ed20, "SHPR3", "interrupt", DP_IMPL_IRQ),
};

#undef R
#undef RW
#undef PK_CT
#undef PK_SSP

static int meta_find(uint32_t a) {
    for (size_t i = 0; i < sizeof meta_io / sizeof meta_io[0]; ++i)
        if (a >= meta_io[i].lo && a <= meta_io[i].hi) return (int)i;
    return -1;
}
static int pokitto_find(uint32_t a) {
    for (size_t i = 0; i < sizeof pokitto_io / sizeof pokitto_io[0]; ++i)
        if (a >= pokitto_io[i].lo && a <= pokitto_io[i].hi) return (int)i;
    return -1;
}

static const DpIrq meta_irqs[] = {
    { 6, 0, "DMAC" }, { 15, 0, "SysTick" }, { 19, 0, "TC4" }, { 20, 0, "TC5" },
    { 14, 0, "PendSV" }, { 13, 0, "SERCOM4" },
};
static const DpIrq pokitto_irqs[] = {
    { 15, 0, "SysTick" }, { 14, 0, "PendSV" }, { 18, 0, "CT32B0" }, { 19, 0, "CT32B1" },
    { 21, 0, "USART0" }, { 20, 0, "SSP0" }, { 14, 0, "SSP1" },
};

const DpPlatform *dp_platform_meta(void) {
    static DpPlatform p;
    if (p.name) return &p;
    p.name = "Gamebuino META (SAMD21G18 Cortex-M0+)";
    p.io_regs = meta_io;
    p.io_reg_count = (int)(sizeof meta_io / sizeof meta_io[0]);
    p.irqs = meta_irqs;
    p.irq_count = (int)(sizeof meta_irqs / sizeof meta_irqs[0]);
    p.find = meta_find;
    return &p;
}
const DpPlatform *dp_platform_pokitto(void) {
    static DpPlatform p;
    if (p.name) return &p;
    p.name = "Pokitto (LPC11U68 Cortex-M0+)";
    p.io_regs = pokitto_io;
    p.io_reg_count = (int)(sizeof pokitto_io / sizeof pokitto_io[0]);
    p.irqs = pokitto_irqs;
    p.irq_count = (int)(sizeof pokitto_irqs / sizeof pokitto_irqs[0]);
    p.find = pokitto_find;
    return &p;
}
