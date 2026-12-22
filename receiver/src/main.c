#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_gpio.h>
#include <hal/nrf_gpiote.h>
#include <hal/nrf_ppi.h>
#include <hal/nrf_timer.h>

#include <hal/nrf_clock.h>

#include <zephyr/irq.h>
#include <hal/nrf_egu.h>

#define RX_PIN             4
#define GPIOTE_CHANNEL     0
#define PPI_EDGE_CHANNEL   0
#define PPI_GAP_CHANNEL    1

#define TIMER_FREQ_HZ      16000000U
#define GAP_THRESHOLD_US   8U
#define GAP_THRESHOLD_TICKS \
    ((TIMER_FREQ_HZ / 1000000U) * GAP_THRESHOLD_US)

#define PPI_TIMESTAMP_CHANNEL 2
#define TIMESTAMP_FREQ_HZ 16000000U

#define PPI_RESTORE_CHANNEL 3
#define PPI_RESTORE_GROUP 0

#define RX_LOWER_PIN      12 
#define GPIOTE_LOWER       1

#define PPI_LOWER_EDGE       4
#define PPI_LOWER_TIMESTAMP  5
#define PPI_LOWER_RESTORE    6
#define PPI_LOWER_GROUP      1

#define BEAM_EGU          NRF_EGU3
#define BEAM_EGU_IRQ      SWI3_EGU3_IRQn

#define EGU_UPPER_EVENT   0
#define EGU_LOWER_EVENT   1

#define PPI_UPPER_EGU  7
#define PPI_LOWER_EGU  8

#define BEAM_UPPER 0U
#define BEAM_LOWER 1U
#define EVENT_BUFFER_SIZE 32U

typedef struct
{
    uint32_t start_ticks;
    uint32_t end_ticks;
    uint32_t beam;
} beam_event_t;

K_MSGQ_DEFINE(beam_event_queue,
              sizeof(beam_event_t),
              EVENT_BUFFER_SIZE,
              4);

static volatile uint32_t dropped_events;

static volatile uint32_t upper_irq_count;
static volatile uint32_t lower_irq_count;

static void timestamp_init(void)
{
    NRF_PPI->CHENCLR = (1UL << PPI_TIMESTAMP_CHANNEL);

    NRF_TIMER3->TASKS_STOP = 1;
    NRF_TIMER3->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER3->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER3->PRESCALER = 0;
    NRF_TIMER3->SHORTS = 0;
    NRF_TIMER3->TASKS_CLEAR = 1;

    NRF_PPI->CH[PPI_TIMESTAMP_CHANNEL].EEP =
        (uint32_t)&NRF_TIMER1->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_TIMESTAMP_CHANNEL].TEP =
        (uint32_t)&NRF_TIMER3->TASKS_CAPTURE[0];

    NRF_TIMER3->TASKS_START = 1;

    NRF_PPI->CHENSET = (1UL << PPI_TIMESTAMP_CHANNEL);
}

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

static void restoration_init(void)
{
    NRF_PPI->CHENCLR = (1UL << PPI_RESTORE_CHANNEL);

    NRF_PPI->CH[PPI_RESTORE_CHANNEL].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_CHANNEL];

    NRF_PPI->CH[PPI_RESTORE_CHANNEL].TEP =
        (uint32_t)&NRF_TIMER3->TASKS_CAPTURE[1];

    NRF_PPI->FORK[PPI_RESTORE_CHANNEL].TEP =
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_RESTORE_GROUP].DIS;

    NRF_PPI->CHG[PPI_RESTORE_GROUP] =
        (1UL << PPI_RESTORE_CHANNEL);

    NRF_PPI->FORK[PPI_TIMESTAMP_CHANNEL].TEP =
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_RESTORE_GROUP].EN;
}

static bool restoration_pending(void)
{
    return (NRF_PPI->CHEN &
            (1UL << PPI_RESTORE_CHANNEL)) != 0;
}

static void lower_detector_init(void)
{
    NRF_PPI->CHENCLR =
        (1UL << PPI_LOWER_EDGE) |
        (1UL << PPI_LOWER_TIMESTAMP) |
        (1UL << PPI_LOWER_RESTORE);

    nrf_gpio_cfg_input(RX_LOWER_PIN,
                       NRF_GPIO_PIN_PULLDOWN);

    NRF_GPIOTE->CONFIG[GPIOTE_LOWER] =
        (GPIOTE_CONFIG_MODE_Event
            << GPIOTE_CONFIG_MODE_Pos) |
        (RX_LOWER_PIN
            << GPIOTE_CONFIG_PSEL_Pos) |
        (GPIOTE_CONFIG_POLARITY_LoToHi
            << GPIOTE_CONFIG_POLARITY_Pos);

    NRF_GPIOTE->EVENTS_IN[GPIOTE_LOWER] = 0;

    /* Missing-pulse watchdog */

    NRF_TIMER4->TASKS_STOP = 1;
    NRF_TIMER4->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER4->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER4->PRESCALER = 0;
    NRF_TIMER4->SHORTS = 0;
    NRF_TIMER4->TASKS_CLEAR = 1;
    NRF_TIMER4->CC[0] = GAP_THRESHOLD_TICKS;
    NRF_TIMER4->EVENTS_COMPARE[0] = 0;

    /* Incoming carrier resets watchdog */

    NRF_PPI->CH[PPI_LOWER_EDGE].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_LOWER];

    NRF_PPI->CH[PPI_LOWER_EDGE].TEP =
        (uint32_t)&NRF_TIMER4->TASKS_CLEAR;

    /* Missing carrier captures interruption time */

    NRF_PPI->CH[PPI_LOWER_TIMESTAMP].EEP =
        (uint32_t)&NRF_TIMER4->EVENTS_COMPARE[0];

    NRF_PPI->CH[PPI_LOWER_TIMESTAMP].TEP =
        (uint32_t)&NRF_TIMER3->TASKS_CAPTURE[2];

    NRF_PPI->FORK[PPI_LOWER_TIMESTAMP].TEP =
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_LOWER_GROUP].EN;

    /* First returning edge captures restoration time */

    NRF_PPI->CH[PPI_LOWER_RESTORE].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_LOWER];

    NRF_PPI->CH[PPI_LOWER_RESTORE].TEP =
        (uint32_t)&NRF_TIMER3->TASKS_CAPTURE[3];

    NRF_PPI->FORK[PPI_LOWER_RESTORE].TEP =
        (uint32_t)&NRF_PPI->TASKS_CHG[PPI_LOWER_GROUP].DIS;

    NRF_PPI->CHG[PPI_LOWER_GROUP] =
        (1UL << PPI_LOWER_RESTORE);

    NRF_PPI->CHENSET =
        (1UL << PPI_LOWER_EDGE) |
        (1UL << PPI_LOWER_TIMESTAMP);

    NRF_TIMER4->TASKS_START = 1;
}

static void beam_event_store(uint32_t beam,
                             uint32_t start,
                             uint32_t end)
{
    beam_event_t event = {
        .start_ticks = start,
        .end_ticks = end,
        .beam = beam
    };

    if (k_msgq_put(&beam_event_queue,
                   &event, K_NO_WAIT) != 0)
    {
        dropped_events++;
    }
}

static void beam_egu_isr(const void *arg)
{
    ARG_UNUSED(arg);

    if (BEAM_EGU->EVENTS_TRIGGERED[EGU_UPPER_EVENT])
    {
        BEAM_EGU->EVENTS_TRIGGERED[EGU_UPPER_EVENT] = 0;

        beam_event_store(
            BEAM_UPPER,
            NRF_TIMER3->CC[0],
            NRF_TIMER3->CC[1]);

        upper_irq_count++;
    }

    if (BEAM_EGU->EVENTS_TRIGGERED[EGU_LOWER_EVENT])
    {
        BEAM_EGU->EVENTS_TRIGGERED[EGU_LOWER_EVENT] = 0;

        beam_event_store(
            BEAM_LOWER,
            NRF_TIMER3->CC[2],
            NRF_TIMER3->CC[3]);

        lower_irq_count++;
    }
}

static void beam_egu_init(void)
{
    BEAM_EGU->INTENCLR = 0xFFFFFFFFUL;

    BEAM_EGU->EVENTS_TRIGGERED[EGU_UPPER_EVENT] = 0;
    BEAM_EGU->EVENTS_TRIGGERED[EGU_LOWER_EVENT] = 0;

    IRQ_CONNECT(BEAM_EGU_IRQ, 3,
                beam_egu_isr, NULL, 0);

    BEAM_EGU->INTENSET =
        (1UL << EGU_UPPER_EVENT) |
        (1UL << EGU_LOWER_EVENT);

    irq_enable(BEAM_EGU_IRQ);
}

static void beam_egu_ppi_init(void)
{
    NRF_PPI->CHENCLR =
        (1UL << PPI_UPPER_EGU) |
        (1UL << PPI_LOWER_EGU);

    /* Upper beam restoration */

    NRF_PPI->CH[PPI_UPPER_EGU].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_CHANNEL];

    NRF_PPI->CH[PPI_UPPER_EGU].TEP =
        (uint32_t)&BEAM_EGU->TASKS_TRIGGER[EGU_UPPER_EVENT];

    NRF_PPI->CHG[PPI_RESTORE_GROUP] =
        (1UL << PPI_RESTORE_CHANNEL) |
        (1UL << PPI_UPPER_EGU);

    /* Lower beam restoration */

    NRF_PPI->CH[PPI_LOWER_EGU].EEP =
        (uint32_t)&NRF_GPIOTE->EVENTS_IN[GPIOTE_LOWER];

    NRF_PPI->CH[PPI_LOWER_EGU].TEP =
        (uint32_t)&BEAM_EGU->TASKS_TRIGGER[EGU_LOWER_EVENT];

    NRF_PPI->CHG[PPI_LOWER_GROUP] =
        (1UL << PPI_LOWER_RESTORE) |
        (1UL << PPI_LOWER_EGU);
}

int main(void)
{
	hfclk_init();

    printk("\nGolf Swing Trainer RX V0.2\n");
    printk("Hardware missing-pulse detector\n");
    printk("Input: P0.04\n");
    printk("Gap threshold: %u us\n", GAP_THRESHOLD_US);
    printk("Compare ticks: %u\n\n", GAP_THRESHOLD_TICKS);

	timestamp_init();
	restoration_init();
	beam_egu_init();
	lower_detector_init();
	beam_egu_ppi_init();
	gap_detector_init();

	BEAM_EGU->TASKS_TRIGGER[EGU_UPPER_EVENT] = 1;
	BEAM_EGU->TASKS_TRIGGER[EGU_LOWER_EVENT] = 1;

	k_msleep(10);

	printk("EGU test: Upper=%u, Lower=%u\n",
      upper_irq_count, lower_irq_count);

	beam_event_t event;

	while (1)
	{
	    if (k_msgq_get(&beam_event_queue,
	                   &event, K_FOREVER) == 0)
	    {
	        uint32_t duration =
	            event.end_ticks - event.start_ticks;
	
	        printk("%s: Start=%u, End=%u, "
	               "Duration=%u ticks, Dropped=%u\n",
	               event.beam == BEAM_UPPER ?
	                   "UPPER" : "LOWER",
	               event.start_ticks,
	               event.end_ticks,
	               duration,
	               dropped_events);
	    }
	}

    return 0;
}
