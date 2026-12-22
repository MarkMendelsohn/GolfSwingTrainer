#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_ppi.h>
#include <hal/nrf_timer.h>

#include <hal/nrf_clock.h>

#define TX_PIN              3
#define GPIOTE_CHANNEL      0

#define PPI_CARRIER         0
#define PPI_GAP_START       1
#define PPI_GAP_END         2
#define PPI_GROUP           0

#define TIMER_FREQ_HZ       16000000U
#define CARRIER_FREQ_HZ     500000U

#define TICKS_PER_US        16U

#define HALF_PERIOD_TICKS \
    (TIMER_FREQ_HZ / (2U * CARRIER_FREQ_HZ))

#define GAP_US 				1000U
#define REPEAT_US           1000000U

#define TX_LOWER_PIN      	11 
#define GPIOTE_LOWER       1
#define PPI_LOWER_CARRIER  3

static void carrier_init(void)
{
    NRF_PPI->CHENCLR =
        (1UL << PPI_CARRIER) |
        (1UL << PPI_GAP_START) |
        (1UL << PPI_GAP_END);

    nrf_gpio_cfg_output(TX_PIN);
    nrf_gpio_pin_clear(TX_PIN);

    /* GPIOTE hardware output. */
    NRF_GPIOTE->CONFIG[GPIOTE_CHANNEL] =
        (GPIOTE_CONFIG_MODE_Task
            << GPIOTE_CONFIG_MODE_Pos) |
        (TX_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_Toggle
            << GPIOTE_CONFIG_POLARITY_Pos) |
        (GPIOTE_CONFIG_OUTINIT_Low
            << GPIOTE_CONFIG_OUTINIT_Pos);

    /* TIMER1: continuous carrier timebase. */
    NRF_TIMER1->TASKS_STOP = 1;
    NRF_TIMER1->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER1->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER1->PRESCALER = 0;
    NRF_TIMER1->TASKS_CLEAR = 1;

    NRF_TIMER1->CC[0] = HALF_PERIOD_TICKS;
    NRF_TIMER1->EVENTS_COMPARE[0] = 0;

    NRF_TIMER1->SHORTS =
        TIMER_SHORTS_COMPARE0_CLEAR_Msk;

    /* PPI: carrier timer to GPIO toggle. */
    NRF_PPI->CH[PPI_CARRIER].EEP =
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_CARRIER].TEP =
        (uint32_t)&NRF_GPIOTE->TASKS_OUT[GPIOTE_CHANNEL];

    /* Place carrier PPI channel in group 0. */
	NRF_PPI->CHG[PPI_GROUP] =
    (1UL << PPI_CARRIER) |
    (1UL << PPI_LOWER_CARRIER);
}

static void gap_timer_init(void)
{
    /* TIMER2: periodic interruption generator. */
    NRF_TIMER2->TASKS_STOP = 1;
    NRF_TIMER2->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER2->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER2->PRESCALER = 0;
    NRF_TIMER2->TASKS_CLEAR = 1;

    /* Start interruption halfway through cycle. */
    NRF_TIMER2->CC[0] =
        (REPEAT_US / 2U) * TICKS_PER_US;

    /* End interruption GAP_US later. */
    NRF_TIMER2->CC[1] =
        NRF_TIMER2->CC[0] +
        (GAP_US * TICKS_PER_US);

    /* Repeat once per second. */
    NRF_TIMER2->CC[2] =
        REPEAT_US * TICKS_PER_US;

    NRF_TIMER2->EVENTS_COMPARE[0] = 0;
    NRF_TIMER2->EVENTS_COMPARE[1] = 0;
    NRF_TIMER2->EVENTS_COMPARE[2] = 0;

    NRF_TIMER2->SHORTS =
        TIMER_SHORTS_COMPARE2_CLEAR_Msk;

    /* Gap start: disable carrier PPI group. */
    NRF_PPI->CH[PPI_GAP_START].EEP =
        (uint32_t)&NRF_TIMER2->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_GAP_START].TEP =
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_GROUP].DIS;

    /* Gap end: enable carrier PPI group. */
    NRF_PPI->CH[PPI_GAP_END].EEP =
        (uint32_t)&NRF_TIMER2->EVENTS_COMPARE[1];

    NRF_PPI->CH[PPI_GAP_END].TEP =
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_GROUP].EN;
}

static void hfclk_init(void)
{
    NRF_CLOCK->EVENTS_HFCLKSTARTED = 0;
    NRF_CLOCK->TASKS_HFCLKSTART = 1;

    while (NRF_CLOCK->EVENTS_HFCLKSTARTED == 0)
    {
    }

    printk("HFCLKSTAT: 0x%08x\n",
           (unsigned int)NRF_CLOCK->HFCLKSTAT);
}

static void lower_carrier_init(void)
{
    NRF_PPI->CHENCLR = (1UL << PPI_LOWER_CARRIER);

    nrf_gpio_cfg_output(TX_LOWER_PIN);
    nrf_gpio_pin_clear(TX_LOWER_PIN);

    NRF_GPIOTE->CONFIG[GPIOTE_LOWER] =
        (GPIOTE_CONFIG_MODE_Task
            << GPIOTE_CONFIG_MODE_Pos) |
        (TX_LOWER_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_Toggle
            << GPIOTE_CONFIG_POLARITY_Pos) |
        (GPIOTE_CONFIG_OUTINIT_Low
            << GPIOTE_CONFIG_OUTINIT_Pos);

    NRF_PPI->CH[PPI_LOWER_CARRIER].EEP =
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_LOWER_CARRIER].TEP =
        (uint32_t)&NRF_GPIOTE->TASKS_OUT[GPIOTE_LOWER];

    NRF_PPI->CHENSET = (1UL << PPI_LOWER_CARRIER);
}

int main(void)
{
	hfclk_init();

    printk("\nGolf Swing Trainer TX V0.5\n");
    printk("Hardware-controlled carrier interruptions\n");
    printk("Carrier: %u Hz\n", CARRIER_FREQ_HZ);
    printk("Programmed gap: %u us\n", GAP_US);
    printk("Repeat interval: %u us\n", REPEAT_US);

    carrier_init();
	lower_carrier_init();
    gap_timer_init();

    NRF_PPI->CHENSET =
        (1UL << PPI_CARRIER) |
        (1UL << PPI_GAP_START) |
        (1UL << PPI_GAP_END);

    NRF_TIMER1->TASKS_START = 1;
    NRF_TIMER2->TASKS_START = 1;

    printk("Hardware interruption generator running\n");

    while (1) {
        k_sleep(K_SECONDS(1));
    }

    return 0;
}
