// SPDX-License-Identifier: GPL-2.0-only
/* Emulated MMIO platform device; no real NVIDIA registers are accessed. */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/completion.h>
#include <linux/workqueue.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/interrupt.h>
#include <linux/ktime.h>
#include <linux/version.h>
#include "pm_model.h"

struct gpupm {
	struct pm_model hw;
	struct mutex transaction; /* Serializes commands, sysfs and removal. */
	spinlock_t regs_lock;	  /* Protects model against asynchronous worker/IRQ. */
	struct completion done;
	struct delayed_work tick;
	bool stopping;
	u64 transitions, timeouts, lost_irqs, last_ns;
};
static struct platform_device *emu_device;
static int pm_errno(int code)
{
	switch (code) {
	case PM_OK:
		return 0;
	case PM_EBUSY:
		return -EBUSY;
	case PM_EPOWER:
		return -ERANGE;
	case PM_EHOT:
		return -EAGAIN;
	case PM_EIO:
		return -EIO;
	case PM_ETIMEOUT:
		return -ETIMEDOUT;
	default:
		return -EINVAL;
	}
}
/* Software IRQ delivery, called after releasing regs_lock. A real backend
 * would register this handler with request_irq() and use readl()/writel(). */
static irqreturn_t gpupm_irq(int irq, void *data)
{
	struct gpupm *p = data;
	unsigned long flags;
	bool pending;
	(void)irq;
	spin_lock_irqsave(&p->regs_lock, flags);
	pending = pm_irq_pending(&p->hw);
	if (pending)
		pm_write(&p->hw, PM_IRQ_STATUS, 3);
	spin_unlock_irqrestore(&p->regs_lock, flags);
	if (!pending)
		return IRQ_NONE;
	complete(&p->done);
	return IRQ_HANDLED;
}
static void gpupm_tick(struct work_struct *work)
{
	struct gpupm *p = container_of(to_delayed_work(work), struct gpupm, tick);
	unsigned long flags;
	bool busy;
	spin_lock_irqsave(&p->regs_lock, flags);
	pm_tick(&p->hw);
	busy = pm_read(&p->hw, PM_STATUS) & PM_BUSY;
	spin_unlock_irqrestore(&p->regs_lock, flags);
	gpupm_irq(0, p);
	if (busy)
		schedule_delayed_work(&p->tick, msecs_to_jiffies(1));
}
/* transaction held; old worker is drained before completion is reinitialized. */
static int transition(struct gpupm *p, u32 target)
{
	unsigned long flags, completed;
	u32 status;
	u64 start;
	int ret;
	cancel_delayed_work_sync(&p->tick);
	reinit_completion(&p->done);
	spin_lock_irqsave(&p->regs_lock, flags);
	ret = pm_write(&p->hw, PM_TARGET, target);
	if (!ret)
		ret = pm_write(&p->hw, PM_COMMAND, PM_START);
	spin_unlock_irqrestore(&p->regs_lock, flags);
	if (ret)
		return pm_errno(ret);
	start = ktime_get_ns();
	schedule_delayed_work(&p->tick, msecs_to_jiffies(1));
	completed = wait_for_completion_timeout(&p->done, msecs_to_jiffies(100));
	/* Even a timeout cannot let an old worker complete a future transaction. */
	cancel_delayed_work_sync(&p->tick);
	spin_lock_irqsave(&p->regs_lock, flags);
	status = pm_read(&p->hw, PM_STATUS);
	if (status & PM_BUSY) {
		pm_write(&p->hw, PM_COMMAND, PM_ABORT);
		p->timeouts++;
		ret = -ETIMEDOUT;
	} else if (status & PM_FAILED) {
		ret = pm_errno(pm_read(&p->hw, PM_ERROR));
	} else if (status & PM_DONE) {
		if (!completed)
			p->lost_irqs++;
		p->transitions++;
		ret = 0;
	} else
		ret = -EIO;
	pm_write(&p->hw, PM_IRQ_STATUS, 3);
	spin_unlock_irqrestore(&p->regs_lock, flags);
	p->last_ns = ktime_get_ns() - start;
	return ret;
}
static ssize_t status_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct gpupm *p = dev_get_drvdata(dev);
	ssize_t n;
	unsigned long flags;
	(void)attr;
	mutex_lock(&p->transaction);
	spin_lock_irqsave(&p->regs_lock, flags);
	n = sysfs_emit(
	    buf,
	    "pstate=%u target=%u limit_w=%u temp_mc=%u status=%u error=%u mhz=%u mv=%u sequence=%u "
	    "transitions=%llu timeouts=%llu lost_irqs=%llu last_ns=%llu\n",
	    pm_read(&p->hw, PM_CURRENT), pm_read(&p->hw, PM_TARGET), pm_read(&p->hw, PM_LIMIT),
	    pm_read(&p->hw, PM_TEMP), pm_read(&p->hw, PM_STATUS), pm_read(&p->hw, PM_ERROR),
	    pm_read(&p->hw, PM_FREQ), pm_read(&p->hw, PM_VOLT), pm_read(&p->hw, PM_SEQUENCE),
	    p->transitions, p->timeouts, p->lost_irqs, p->last_ns);
	spin_unlock_irqrestore(&p->regs_lock, flags);
	mutex_unlock(&p->transaction);
	return n;
}
static ssize_t set_register(struct device *dev, const char *buf, size_t count, u32 reg)
{
	struct gpupm *p = dev_get_drvdata(dev);
	unsigned long flags;
	u32 value;
	int ret = kstrtou32(buf, 10, &value);
	if (ret)
		return ret;
	mutex_lock(&p->transaction);
	if (p->stopping) {
		ret = -ENODEV;
		goto out;
	}
	if (reg == PM_TARGET)
		ret = transition(p, value);
	else {
		spin_lock_irqsave(&p->regs_lock, flags);
		ret = pm_errno(pm_write(&p->hw, reg, value));
		spin_unlock_irqrestore(&p->regs_lock, flags);
	}
out:
	mutex_unlock(&p->transaction);
	return ret ? ret : count;
}
#define PM_ATTR(name, reg)                                                                         \
	static ssize_t name##_store(struct device *dev, struct device_attribute *a,                \
				    const char *buf, size_t n)                                     \
	{                                                                                          \
		(void)a;                                                                           \
		return set_register(dev, buf, n, reg);                                             \
	}                                                                                          \
	static DEVICE_ATTR_WO(name)
PM_ATTR(pstate, PM_TARGET);
PM_ATTR(power_limit, PM_LIMIT);
PM_ATTR(temperature, PM_TEMP);
PM_ATTR(fault, PM_FAULT);
static DEVICE_ATTR_RO(status);
static struct attribute *gpupm_attrs[] = {&dev_attr_status.attr,      &dev_attr_pstate.attr,
					  &dev_attr_power_limit.attr, &dev_attr_temperature.attr,
					  &dev_attr_fault.attr,	      NULL};
ATTRIBUTE_GROUPS(gpupm);
static int gpupm_probe(struct platform_device *pdev)
{
	struct gpupm *p = devm_kzalloc(&pdev->dev, sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;
	mutex_init(&p->transaction);
	spin_lock_init(&p->regs_lock);
	init_completion(&p->done);
	INIT_DELAYED_WORK(&p->tick, gpupm_tick);
	pm_init(&p->hw);
	platform_set_drvdata(pdev, p);
	dev_info(&pdev->dev, "synthetic MMIO v1 controller ready (software IRQ)\n");
	return 0;
}
static void gpupm_remove_impl(struct platform_device *pdev)
{
	struct gpupm *p = platform_get_drvdata(pdev);
	/* Driver core removes dev_groups and drains sysfs callbacks before remove. */
	mutex_lock(&p->transaction);
	p->stopping = true;
	cancel_delayed_work_sync(&p->tick);
	pm_write(&p->hw, PM_COMMAND, PM_ABORT);
	mutex_unlock(&p->transaction);
}
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 11, 0)
static int gpupm_remove(struct platform_device *pdev)
{
	gpupm_remove_impl(pdev);
	return 0;
}
#else
static void gpupm_remove(struct platform_device *pdev)
{
	gpupm_remove_impl(pdev);
}
#endif
static struct platform_driver gpupm_driver = {
    .probe = gpupm_probe,
    .remove = gpupm_remove,
    .driver = {.name = "gpupm-emu", .dev_groups = gpupm_groups},
};
static int __init gpupm_init(void)
{
	int ret = platform_driver_register(&gpupm_driver);
	if (ret)
		return ret;
	emu_device = platform_device_register_simple("gpupm-emu", -1, NULL, 0);
	if (IS_ERR(emu_device)) {
		ret = PTR_ERR(emu_device);
		platform_driver_unregister(&gpupm_driver);
		return ret;
	}
	return 0;
}
static void __exit gpupm_exit(void)
{
	platform_device_unregister(emu_device);
	platform_driver_unregister(&gpupm_driver);
}
module_init(gpupm_init);
module_exit(gpupm_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("GPU power-management portfolio: synthetic MMIO platform controller");
MODULE_AUTHOR("gpupm-lab contributors");
