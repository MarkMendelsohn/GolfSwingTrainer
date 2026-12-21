#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/sys/printk.h>

#define CARRIER_FREQ_HZ  500000U
#define PERIOD_NS        (1000000000U / CARRIER_FREQ_HZ)
#define PULSE_NS         (PERIOD_NS / 2U)

#define GAP_US           0U
#define REPEAT_MS        1000U

static const struct device *pwm =
    DEVICE_DT_GET(DT_NODELABEL(pwm0));

static int carrier_set(bool enabled)
{
    return pwm_set(pwm, 0, PERIOD_NS,
                   enabled ? PULSE_NS : 0,
                   PWM_POLARITY_NORMAL);
}

int main(void)
{
    int ret;
    uint32_t gap_count = 0;

    printk("\nGolf Swing Trainer TX V0.3\n");
    printk("Carrier: %u Hz\n", CARRIER_FREQ_HZ);
    printk("Gap duration: %u us (nominal)\n", GAP_US);

    if (!device_is_ready(pwm)) {
        printk("PWM device not ready\n");
        return -1;
    }

    ret = carrier_set(true);

    if (ret != 0) {
        printk("PWM configuration failed: %d\n", ret);
        return ret;
    }

    while (1) {
        k_msleep(REPEAT_MS);

        ret = carrier_set(false);

        if (ret != 0) {
            printk("Carrier stop failed: %d\n", ret);
            return ret;
        }

        k_busy_wait(GAP_US);

        ret = carrier_set(true);

        if (ret != 0) {
            printk("Carrier restart failed: %d\n", ret);
            return ret;
        }

        printk("Gap #%u generated\n", ++gap_count);
    }

    return 0;
}
