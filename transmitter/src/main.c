#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/sys/printk.h>

#define CARRIER_FREQ_HZ  500000U
#define PERIOD_NS        (1000000000U / CARRIER_FREQ_HZ)
#define PULSE_NS         (PERIOD_NS / 2U)

int main(void)
{
    const struct device *pwm = DEVICE_DT_GET(DT_NODELABEL(pwm0));
    int ret;

    printk("Golf Swing Trainer TX V0.2 - Hardware PWM\n");

    if (!device_is_ready(pwm)) {
        printk("PWM device not ready\n");
        return -1;
    }

    ret = pwm_set(pwm, 0, PERIOD_NS, PULSE_NS,
                  PWM_POLARITY_NORMAL);

    if (ret != 0) {
        printk("PWM configuration failed: %d\n", ret);
        return ret;
    }

    printk("Carrier frequency: %u Hz\n", CARRIER_FREQ_HZ);
    printk("Period: %u ns\n", PERIOD_NS);
    printk("Pulse width: %u ns\n", PULSE_NS);

    while (1) {
        k_sleep(K_SECONDS(1));
    }

    return 0;
}