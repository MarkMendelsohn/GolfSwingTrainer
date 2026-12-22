#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_ppi.h>
#include <hal/nrf_timer.h>
#include <hal/nrf_clock.h>

/* GPIO assignments */

#define TX_UPPER_PIN         3
#define TX_LOWER_PIN         11

#define GPIOTE_UPPER         0
#define GPIOTE_LOWER         1

/* PPI channel assignments */

#define PPI_UPPER_CARRIER    0
#define PPI_UPPER_START1     1
#define PPI_UPPER_END1       2
#define PPI_LOWER_CARRIER    3
#define PPI_LOWER_START1     4
#define PPI_LOWER_END1       5
#define PPI_UPPER_START2     6
#define PPI_UPPER_END2       7
#define PPI_LOWER_START2     8
#define PPI_LOWER_END2       9
#define PPI_CYCLE_RESET      10
#define PPI_SYNC_START       11

#define PPI_UPPER_GROUP      0
#define PPI_LOWER_GROUP      1

#define PPI_USED_MASK        0x00000FFFUL

/* Timing configuration */

#define TIMER_FREQ_HZ        16000000U
#define CARRIER_FREQ_HZ      500000U
#define TICKS_PER_US         16U

#define HALF_PERIOD_TICKS \
    (TIMER_FREQ_HZ / (2U * CARRIER_FREQ_HZ))

#define GAP_US               1000U
#define REPEAT_US            1000000U

#define SWING_BASE_US        500000U

#define T1_US (SWING_BASE_US)
#define T2_US (SWING_BASE_US + 20000U)
#define T3_US (SWING_BASE_US + 40000U)
#define T4_US (SWING_BASE_US + 60000U)

#define US_TO_TICKS(us) ((us) * TICKS_PER_US)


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


static void ppi_connect(uint32_t channel,
                        uint32_t event,
                        uint32_t task)
{
    NRF_PPI->CH[channel].EEP = event;
    NRF_PPI->CH[channel].TEP = task;
    NRF_PPI->FORK[channel].TEP = 0;
}


static void carrier_init(void)
{
    NRF_PPI->CHENCLR = PPI_USED_MASK;

    nrf_gpio_cfg_output(TX_UPPER_PIN);
    nrf_gpio_cfg_output(TX_LOWER_PIN);

    nrf_gpio_pin_clear(TX_UPPER_PIN);
    nrf_gpio_pin_clear(TX_LOWER_PIN);

    NRF_GPIOTE->CONFIG[GPIOTE_UPPER] =
        (GPIOTE_CONFIG_MODE_Task
            << GPIOTE_CONFIG_MODE_Pos) |
        (TX_UPPER_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_Toggle
            << GPIOTE_CONFIG_POLARITY_Pos) |
        (GPIOTE_CONFIG_OUTINIT_Low
            << GPIOTE_CONFIG_OUTINIT_Pos);

    NRF_GPIOTE->CONFIG[GPIOTE_LOWER] =
        (GPIOTE_CONFIG_MODE_Task
            << GPIOTE_CONFIG_MODE_Pos) |
        (TX_LOWER_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_Toggle
            << GPIOTE_CONFIG_POLARITY_Pos) |
        (GPIOTE_CONFIG_OUTINIT_Low
            << GPIOTE_CONFIG_OUTINIT_Pos);

    /* TIMER1: shared carrier generator */

    NRF_TIMER1->TASKS_STOP = 1;
    NRF_TIMER1->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER1->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER1->PRESCALER = 0;
    NRF_TIMER1->TASKS_CLEAR = 1;

    NRF_TIMER1->CC[0] = HALF_PERIOD_TICKS;
    NRF_TIMER1->EVENTS_COMPARE[0] = 0;

    NRF_TIMER1->SHORTS =
        TIMER_SHORTS_COMPARE0_CLEAR_Msk;

    ppi_connect(
        PPI_UPPER_CARRIER,
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0],
        (uint32_t)&NRF_GPIOTE->TASKS_OUT[GPIOTE_UPPER]);

    ppi_connect(
        PPI_LOWER_CARRIER,
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0],
        (uint32_t)&NRF_GPIOTE->TASKS_OUT[GPIOTE_LOWER]);

    NRF_PPI->CHG[PPI_UPPER_GROUP] =
        (1UL << PPI_UPPER_CARRIER);

    NRF_PPI->CHG[PPI_LOWER_GROUP] =
        (1UL << PPI_LOWER_CARRIER);
}


static void upper_scheduler_init(void)
{
    /* TIMER2: upper beam interruptions */

    NRF_TIMER2->TASKS_STOP = 1;
    NRF_TIMER2->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER2->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER2->PRESCALER = 0;
    NRF_TIMER2->TASKS_CLEAR = 1;
    NRF_TIMER2->SHORTS = 0;

    NRF_TIMER2->CC[0] = US_TO_TICKS(T1_US);
    NRF_TIMER2->CC[1] = US_TO_TICKS(T1_US + GAP_US);

    NRF_TIMER2->CC[2] = US_TO_TICKS(T4_US);
    NRF_TIMER2->CC[3] = US_TO_TICKS(T4_US + GAP_US);

    for (int i = 0; i < 4; i++)
    {
        NRF_TIMER2->EVENTS_COMPARE[i] = 0;
    }

    ppi_connect(
        PPI_UPPER_START1,
        (uint32_t)&NRF_TIMER2->EVENTS_COMPARE[0],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_UPPER_GROUP].DIS);

    ppi_connect(
        PPI_UPPER_END1,
        (uint32_t)&NRF_TIMER2->EVENTS_COMPARE[1],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_UPPER_GROUP].EN);

    ppi_connect(
        PPI_UPPER_START2,
        (uint32_t)&NRF_TIMER2->EVENTS_COMPARE[2],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_UPPER_GROUP].DIS);

    ppi_connect(
        PPI_UPPER_END2,
        (uint32_t)&NRF_TIMER2->EVENTS_COMPARE[3],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_UPPER_GROUP].EN);
}


static void lower_scheduler_init(void)
{
    /* TIMER3: lower beam and master cycle */

    NRF_TIMER3->TASKS_STOP = 1;
    NRF_TIMER3->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER3->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER3->PRESCALER = 0;
    NRF_TIMER3->TASKS_CLEAR = 1;

    NRF_TIMER3->CC[0] = US_TO_TICKS(T2_US);
    NRF_TIMER3->CC[1] = US_TO_TICKS(T2_US + GAP_US);

    NRF_TIMER3->CC[2] = US_TO_TICKS(T3_US);
    NRF_TIMER3->CC[3] = US_TO_TICKS(T3_US + GAP_US);

    NRF_TIMER3->CC[4] = US_TO_TICKS(REPEAT_US);

    for (int i = 0; i < 5; i++)
    {
        NRF_TIMER3->EVENTS_COMPARE[i] = 0;
    }

    NRF_TIMER3->SHORTS =
        TIMER_SHORTS_COMPARE4_CLEAR_Msk;

    ppi_connect(
        PPI_LOWER_START1,
        (uint32_t)&NRF_TIMER3->EVENTS_COMPARE[0],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_LOWER_GROUP].DIS);

    ppi_connect(
        PPI_LOWER_END1,
        (uint32_t)&NRF_TIMER3->EVENTS_COMPARE[1],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_LOWER_GROUP].EN);

    ppi_connect(
        PPI_LOWER_START2,
        (uint32_t)&NRF_TIMER3->EVENTS_COMPARE[2],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_LOWER_GROUP].DIS);

    ppi_connect(
        PPI_LOWER_END2,
        (uint32_t)&NRF_TIMER3->EVENTS_COMPARE[3],
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_LOWER_GROUP].EN);

    /* Synchronize TIMER2 at every master cycle */

    ppi_connect(
        PPI_CYCLE_RESET,
        (uint32_t)&NRF_TIMER3->EVENTS_COMPARE[4],
        (uint32_t)&NRF_TIMER2->TASKS_CLEAR);
}


static void scheduler_start(void)
{
    /*
     * Use TIMER1's first compare event to start
     * both scheduling timers together.
     */

    ppi_connect(
        PPI_SYNC_START,
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0],
        (uint32_t)&NRF_TIMER2->TASKS_START);

    NRF_PPI->FORK[PPI_SYNC_START].TEP =
        (uint32_t)&NRF_TIMER3->TASKS_START;

    NRF_PPI->CHENSET = PPI_USED_MASK;

    NRF_TIMER1->TASKS_START = 1;

    /*
     * Allow both scheduling timers to start,
     * then disconnect the synchronization channel.
     */

    k_busy_wait(100);

    NRF_PPI->CHENCLR =
        (1UL << PPI_SYNC_START);
}


int main(void)
{
    hfclk_init();

    printk("\nGolf Swing Trainer TX V0.11\n");
    printk("Hardware golf swing simulator\n");
    printk("Carrier: %u Hz\n", CARRIER_FREQ_HZ);
    printk("Gap duration: %u us\n", GAP_US);
    printk("Repeat interval: %u us\n\n", REPEAT_US);

    printk("T1 UPPER: %u us\n", T1_US);
    printk("T2 LOWER: %u us\n", T2_US);
    printk("T3 LOWER: %u us\n", T3_US);
    printk("T4 UPPER: %u us\n", T4_US);

    carrier_init();
    upper_scheduler_init();
    lower_scheduler_init();
    scheduler_start();

    printk("\nHardware swing simulator running\n");

    while (1)
    {
        k_sleep(K_SECONDS(1));
    }

    return 0;
}
