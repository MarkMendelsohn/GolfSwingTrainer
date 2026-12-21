#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_ppi.h>
#include <hal/nrf_timer.h>

#define RX_PIN             4
#define GPIOTE_CHANNEL     0
#define PPI_EDGE_CHANNEL   0
#define PPI_GAP_CHANNEL    1

#define TIMER_FREQ_HZ      16000000U
#define GAP_THRESHOLD_US   8U
#define GAP_THRESHOLD_TICKS \
    ((TIMER_FREQ_HZ / 1000000U) * GAP_THRESHOLD_US)

static void gap_detector_init(void)
{
    /* Disable PPI channels during configuration. */
    NRF_PPI->CHENCLR =
        (1UL << PPI_EDGE_CHANNEL) |
        (1UL << PPI_GAP_CHANNEL);

    /* Configure carrier input. */
    nrf_gpio_cfg_input(RX_PIN, NRF_GPIO_PIN_PULLDOWN);

    /* Configure GPIOTE for rising edges. */
    NRF_GPIOTE->CONFIG[GPIOTE_CHANNEL] =
        (GPIOTE_CONFIG_MODE_Event
            << GPIOTE_CONFIG_MODE_Pos) |
        (RX_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_LoToHi
            << GPIOTE_CONFIG_POLARITY_Pos);

    NRF_GPIOTE->EVENTS_IN[GPIOTE_CHANNEL] = 0;

    /* TIMER1: missing-pulse watchdog. */
    NRF_TIMER1->TASKS_STOP = 1;
    NRF_TIMER1->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER1->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER1->PRESCALER = 0;
    NRF_TIMER1->SHORTS = 0;
    NRF_TIMER1->TASKS_CLEAR = 1;
    NRF_TIMER1->CC[0] = GAP_THRESHOLD_TICKS;
    NRF_TIMER1->EVENTS_COMPARE[0] = 0;

    /* TIMER2: hardware gap counter. */
    NRF_TIMER2->TASKS_STOP = 1;
    NRF_TIMER2->MODE = TIMER_MODE_MODE_Counter;
    NRF_TIMER2->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER2->SHORTS = 0;
    NRF_TIMER2->TASKS_CLEAR = 1;

    /* PPI 0: every rising edge clears TIMER1. */
    NRF_PPI->CH[PPI_EDGE_CHANNEL].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_CHANNEL];

    NRF_PPI->CH[PPI_EDGE_CHANNEL].TEP =
        (uint32_t)&NRF_TIMER1->TASKS_CLEAR;

    /* PPI 1: timeout increments TIMER2. */
    NRF_PPI->CH[PPI_GAP_CHANNEL].EEP =
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_GAP_CHANNEL].TEP =
        (uint32_t)&NRF_TIMER2->TASKS_COUNT;

    NRF_TIMER2->TASKS_START = 1;

    NRF_PPI->CHENSET =
        (1UL << PPI_EDGE_CHANNEL) |
        (1UL << PPI_GAP_CHANNEL);

    NRF_TIMER1->TASKS_START = 1;
}

static uint32_t gap_count(void)
{
    NRF_TIMER2->TASKS_CAPTURE[0] = 1;
    return NRF_TIMER2->CC[0];
}

int main(void)
{
    uint32_t previous = 0;
    uint32_t current;

    printk("\nGolf Swing Trainer RX V0.2\n");
    printk("Hardware missing-pulse detector\n");
    printk("Input: P0.04\n");
    printk("Gap threshold: %u us\n", GAP_THRESHOLD_US);
    printk("Compare ticks: %u\n\n", GAP_THRESHOLD_TICKS);

    gap_detector_init();

    while (1) {
        k_msleep(100);

        current = gap_count();

        if (current != previous) {
            printk("Gap detected! Total: %u, New: %u\n",
                   current, current - previous);

            previous = current;
        }
    }

    return 0;
}
