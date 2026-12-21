#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_ppi.h>
#include <hal/nrf_timer.h>

#define RX_PIN          4
#define GPIOTE_CHANNEL  0
#define PPI_CHANNEL     0

static void carrier_counter_init(void)
{
    /* Disable PPI channel during configuration */
    NRF_PPI->CHENCLR = (1UL << PPI_CHANNEL);

    /* Configure P0.04 as input */
    NRF_P0->PIN_CNF[RX_PIN] =
        (GPIO_PIN_CNF_DIR_Input << GPIO_PIN_CNF_DIR_Pos) |
        (GPIO_PIN_CNF_INPUT_Connect << GPIO_PIN_CNF_INPUT_Pos) |
        (GPIO_PIN_CNF_PULL_Pulldown << GPIO_PIN_CNF_PULL_Pos);

    /* Configure TIMER1 as a 32-bit hardware counter */
    NRF_TIMER1->TASKS_STOP = 1;
    NRF_TIMER1->MODE = TIMER_MODE_MODE_Counter;
    NRF_TIMER1->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER1->TASKS_CLEAR = 1;

    /* Generate a GPIOTE event on every rising edge */
    NRF_GPIOTE->CONFIG[GPIOTE_CHANNEL] =
        (GPIOTE_CONFIG_MODE_Event << GPIOTE_CONFIG_MODE_Pos) |
        (RX_PIN << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_LoToHi <<
         GPIOTE_CONFIG_POLARITY_Pos);

    NRF_GPIOTE->EVENTS_IN[GPIOTE_CHANNEL] = 0;

    /* Connect GPIOTE event directly to TIMER1 COUNT */
    NRF_PPI->CH[PPI_CHANNEL].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_CHANNEL];

    NRF_PPI->CH[PPI_CHANNEL].TEP =
        (uint32_t)&NRF_TIMER1->TASKS_COUNT;

    /* Start counter and enable hardware event routing */
    NRF_TIMER1->TASKS_START = 1;
    NRF_PPI->CHENSET = (1UL << PPI_CHANNEL);
}

static uint32_t carrier_count(void)
{
    NRF_TIMER1->TASKS_CAPTURE[0] = 1;
    return NRF_TIMER1->CC[0];
}

int main(void)
{
    uint32_t previous;
    uint32_t current;
    uint32_t pulses;

    printk("\nGolf Swing Trainer RX V0.1\n");
    printk("Hardware carrier frequency counter\n");
    printk("Input: P0.04\n\n");

    carrier_counter_init();

    previous = carrier_count();

    while (1) {
        k_sleep(K_SECONDS(1));

        current = carrier_count();
        pulses = current - previous;
        previous = current;

        printk("Carrier: %u Hz (approx)\n", pulses);
    }

    return 0;
}