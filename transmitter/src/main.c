#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_ppi.h>
#include <hal/nrf_timer.h>

#define TX_PIN           3
#define GPIOTE_CHANNEL   0
#define PPI_CHANNEL      0

#define TIMER_FREQ_HZ    16000000U
#define CARRIER_FREQ_HZ  500000U

#define HALF_PERIOD_TICKS \
    (TIMER_FREQ_HZ / (2U * CARRIER_FREQ_HZ))

static void carrier_init(void)
{
    /* Disable PPI during configuration. */
    NRF_PPI->CHENCLR = (1UL << PPI_CHANNEL);

    /* Configure transmitter output. */
    nrf_gpio_cfg_output(TX_PIN);
    nrf_gpio_pin_clear(TX_PIN);

    /* Configure GPIOTE hardware toggle task. */
    NRF_GPIOTE->CONFIG[GPIOTE_CHANNEL] =
        (GPIOTE_CONFIG_MODE_Task
            << GPIOTE_CONFIG_MODE_Pos) |
        (TX_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_Toggle
            << GPIOTE_CONFIG_POLARITY_Pos) |
        (GPIOTE_CONFIG_OUTINIT_Low
            << GPIOTE_CONFIG_OUTINIT_Pos);

    /* Configure TIMER1. */
    NRF_TIMER1->TASKS_STOP = 1;
    NRF_TIMER1->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER1->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER1->PRESCALER = 0;
    NRF_TIMER1->TASKS_CLEAR = 1;

    NRF_TIMER1->CC[0] = HALF_PERIOD_TICKS;
    NRF_TIMER1->EVENTS_COMPARE[0] = 0;

    /* Automatically clear timer on compare. */
    NRF_TIMER1->SHORTS =
        TIMER_SHORTS_COMPARE0_CLEAR_Msk;

    /* Route timer compare event to GPIOTE toggle. */
    NRF_PPI->CH[PPI_CHANNEL].EEP =
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_CHANNEL].TEP =
        (uint32_t)&NRF_GPIOTE->TASKS_OUT[GPIOTE_CHANNEL];

    /* Enable PPI and start carrier. */
    NRF_PPI->CHENSET = (1UL << PPI_CHANNEL);
    NRF_TIMER1->TASKS_START = 1;
}

int main(void)
{
    printk("\nGolf Swing Trainer TX V0.4\n");
    printk("Hardware TIMER/PPI/GPIOTE carrier\n");
    printk("Output: P0.03\n");
    printk("Carrier: %u Hz\n", CARRIER_FREQ_HZ);
    printk("Half-period ticks: %u\n", HALF_PERIOD_TICKS);

    carrier_init();

    printk("Hardware carrier running\n");

    while (1) {
        k_sleep(K_SECONDS(1));
    }

    return 0;
}
