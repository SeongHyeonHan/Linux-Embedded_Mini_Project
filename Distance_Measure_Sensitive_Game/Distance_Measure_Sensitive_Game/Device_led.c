#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/ioport.h>
#include <asm/io.h>
#include <linux/interrupt.h>
#include <linux/gpio.h>
#include <linux/timer.h>
#include <linux/jiffies.h>
#include <linux/wait.h>
#include <linux/platform_device.h>
#include <linux/version.h>
#include <linux/mod_devicetable.h>
#include <linux/property.h>
#include "my_ioctl.h"

#define MAX_BUF 26

#define CONF_DT 1
#define CONF_REQUEST_MEM_REGION_EN 0

static unsigned int device_major = 120;
static unsigned int device_minor_start = 0;
static unsigned int device_minor_count = 3;
static dev_t devt;
static struct cdev *my_cdev;
static DECLARE_WAIT_QUEUE_HEAD(my_startqueue);

#define RP1_PERI_BASE 0x1f00000000UL
#define LED_GREEN_GPIO 21
#define LED_RED_GPIO 20
#define LED_YELLOW_GPIO 16
#define GPIO_BASE 569
#define DEVICE_NAME "my_led"

/* IO_BANK0 */
#define IO_PHY_BASE (RP1_PERI_BASE + 0xd0000)
#define IO_PHY_SIZE 0x100
#define IO_GPIOn_CTRL(n) (0x004 + (n) * 8)

/* SYS_RIO0 */
#define RIO_PHY_BASE (RP1_PERI_BASE + 0xe0000)
#define RIO_PHY_SIZE 0x4000
#define RIO_SET_OUT 0x2000
#define RIO_SET_OE 0x2004
#define RIO_CLR_OUT 0x3000
#define RIO_CLR_OE 0x3004

/* PADS_BANK0 */
#define PADS_PHY_BASE (RP1_PERI_BASE + 0xf0000)
#define PADS_PHY_SIZE 0x100
#define PADS_GPIOn(n) (0x04 + (n) * 4)

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;

static resource_size_t io_phy_base;
static resource_size_t io_phy_size;
static resource_size_t rio_phy_base;
static resource_size_t rio_phy_size;
static resource_size_t pads_phy_base;
static resource_size_t pads_phy_size;

static int led_green_status;
static int led_red_status;
static int led_yellow_status;

#define LED_TIMER_LIMIT (30 * HZ)
static void led_timer_handler(struct timer_list *timer);
DEFINE_TIMER(led_timer, led_timer_handler);
DECLARE_WAIT_QUEUE_HEAD(led_timer_waitqueue);
static unsigned long led_timer_start; // 시작 시점 jiffies
static int led_timer_done;			  // 30초 경과 플래그
static int led_yellow_state;		  // Yellow LED 상태

static void led_init(void)
{
	iowrite32((0x1 << LED_GREEN_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << LED_GREEN_GPIO), (void *)(rio_base + RIO_SET_OE));

	iowrite32((0x1 << LED_RED_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << LED_RED_GPIO), (void *)(rio_base + RIO_SET_OE));

	iowrite32((0x1 << LED_YELLOW_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << LED_YELLOW_GPIO), (void *)(rio_base + RIO_SET_OE));

	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(LED_GREEN_GPIO))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(LED_GREEN_GPIO)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(LED_GREEN_GPIO))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(LED_GREEN_GPIO)));

	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(LED_RED_GPIO))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(LED_RED_GPIO)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(LED_RED_GPIO))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(LED_RED_GPIO)));

	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(LED_YELLOW_GPIO))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(LED_YELLOW_GPIO)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(LED_YELLOW_GPIO))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(LED_YELLOW_GPIO)));
}

static void led_green_on(void)
{
	iowrite32((0x1 << LED_GREEN_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

static void led_green_off(void)
{
	iowrite32((0x1 << LED_GREEN_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

static void led_red_on(void)
{
	iowrite32((0x1 << LED_RED_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

static void led_red_off(void)
{
	iowrite32((0x1 << LED_RED_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

static void led_yellow_on(void)
{
	iowrite32((0x1 << LED_YELLOW_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

static void led_yellow_off(void)
{
	iowrite32((0x1 << LED_YELLOW_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

static void led_all_on(void)
{
	iowrite32((0x1 << LED_GREEN_GPIO), (void *)(rio_base + RIO_SET_OUT));
	iowrite32((0x1 << LED_RED_GPIO), (void *)(rio_base + RIO_SET_OUT));
	iowrite32((0x1 << LED_YELLOW_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

static void led_all_off(void)
{
	iowrite32((0x1 << LED_GREEN_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << LED_RED_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << LED_YELLOW_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	int i;
	int minor_num = iminor(filp->f_path.dentry->d_inode);
	printk("Device_led: ioctl (minor = %d)\n", minor_num);
	if (minor_num == 0)
	{
		switch (cmd)
		{
		case MY_IOCTL_CMD_WAIT_LED:
			printk("Device_led: MY_IOCTL_CMD_WAIT_LED\n");
			led_all_on();
			break;
		case MY_IOCTL_CMD_START_LED:
			printk("Device_led: MY_IOCTL_CMD_START_LED\n");
			for (i = 0; i < 5; i++)
			{
				led_all_on();
				msleep(500);
				led_all_off();
				msleep(500);
			}
			break;
		default:
			printk("Device_led: unknown command\n");
			ret = -EINVAL;
			break;
		}
	}
	else if (minor_num == 1)
	{
		switch (cmd)
		{
		case MY_IOCTL_CMD_GREEN_LED_ON:
			printk("Device_led: MY_IOCTL_CMD_GREEN_LED_ON\n");
			led_green_on();
			break;
		case MY_IOCTL_CMD_RED_LED_ON:
			printk("Device_led: MY_IOCTL_CMD_RED_LED_ON\n");
			led_red_on();
			break;
		case MY_IOCTL_CMD_YELLOW_LED_ON:
			printk("Device_led: MY_IOCTL_CMD_YELLOW_LED_ON\n");
			led_yellow_on();
			break;
		case MY_IOCTL_CMD_GREEN_LED_OFF:
			printk("Device_led: MY_IOCTL_CMD_GREEN_LED_OFF\n");
			led_green_off();
			break;
		case MY_IOCTL_CMD_RED_LED_OFF:
			printk("Device_led: MY_IOCTL_CMD_RED_LED_OFF\n");
			led_red_off();
			break;
		case MY_IOCTL_CMD_YELLOW_LED_OFF:
			printk("Device_led: MY_IOCTL_CMD_YELLOW_LED_OFF\n");
			led_yellow_off();
			break;
		default:
			printk("Device_led: unknown command\n");
			ret = -EINVAL;
			break;
		}
	}
	else if (minor_num == 2)
	{
		switch (cmd)
		{
		case MY_IOCTL_CMD_TIMER_START:
			printk("MY_IOCTL_CMD_TIMER_START: Timer Start Execute\n");
			led_yellow_on();
			led_timer_done = 0;
			led_yellow_state = 1;
			led_timer_start = jiffies;
			led_timer.expires = jiffies + 2 * HZ;
			add_timer(&led_timer);
			if (wait_event_interruptible(led_timer_waitqueue, led_timer_done != 0))
			{
				printk("MY_IOCTL_CMD_TIMER_START: interrupted\n");
				ret = -ERESTARTSYS;
			}
			timer_delete_sync(&led_timer);
			led_yellow_off();
			break;
		default:
			printk("Device_led: unknown command\n");
			ret = -EINVAL;
			break;
		}
	}
	return ret;
}

static void led_timer_handler(struct timer_list *timer)
{
	unsigned long elapsed = jiffies - led_timer_start;
	unsigned long interval;

	if (elapsed >= LED_TIMER_LIMIT)
	{
		led_yellow_off();
		led_timer_done = 1;
		wake_up_interruptible(&led_timer_waitqueue);
		return;
	}

	led_yellow_state ^= 1;
	if (led_yellow_state)
		led_yellow_on();
	else
		led_yellow_off();

	if (elapsed < 10 * HZ)
		interval = 2 * HZ; // 0~10초: 2초
	else if (elapsed < 20 * HZ)
		interval = HZ; // 10~20초: 1초
	else
		interval = HZ / 2; // 20~30초: 0.5초
	mod_timer(timer, jiffies + interval);
}

static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t rlen = 0;
	rlen = MAX_BUF;
	return rlen;
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t wlen = 0;
	return wlen;
}

static int device_open(struct inode *inode, struct file *filp)
{
	printk("Device_led: device_open (minor = %d)\n", iminor(inode));
	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{
	printk("Device_led: device_release\n");
	return 0;
}

static const struct file_operations my_fops = {
	.owner = THIS_MODULE,
	.open = device_open,
	.release = device_release,
	.read = device_read,
	.write = device_write,
	.unlocked_ioctl = device_ioctl,
};

static const struct of_device_id my_pdev_of_match[] = {
	{
		.compatible = "my-led",
	},
	{},
};
MODULE_DEVICE_TABLE(of, my_pdev_of_match);

static int driver_probe(struct platform_device *pdev)
{
	int ret;
	struct resource *res;

	printk("Device_led: device_init\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "my_device");
	if (ret < 0)
	{
		printk("Device_led: can't get major %d\n", device_major);
		goto err0;
	}

	my_cdev = cdev_alloc();
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;
	ret = cdev_add(my_cdev, devt, device_minor_count);
	if (ret)
	{
		printk("Device_led: can't add device %d\n", devt);
		goto err1;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res)
	{
		printk("Device_led: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	io_phy_base = res->start;
	io_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (!res)
	{
		printk("Device_led: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	rio_phy_base = res->start;
	rio_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	if (!res)
	{
		printk("Device_led: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	pads_phy_base = res->start;
	pads_phy_size = res->end - res->start;

	struct device *dev = &pdev->dev;
	// 각 LED Status Read
	if (device_property_read_u32(dev, "led_green_status", &led_green_status))
	{
		goto err1;
	}
	if (device_property_read_u32(dev, "led_red_status", &led_red_status))
	{
		goto err1;
	}
	if (device_property_read_u32(dev, "led_yellow_status", &led_yellow_status))
	{
		goto err1;
	}
	io_base = (unsigned long)ioremap(io_phy_base, io_phy_size);
	if (io_base == 0)
	{
		printk("Device_led: ioremap error\n");
		ret = -EIO;
		goto err6;
	}

	rio_base = (unsigned long)ioremap(rio_phy_base, rio_phy_size);
	if (rio_base == 0)
	{
		printk("Device_led: ioremap error\n");
		ret = -EIO;
		goto err7;
	}

	pads_base = (unsigned long)ioremap(pads_phy_base, pads_phy_size);
	if (pads_base == 0)
	{
		printk("Device_led: ioremap error\n");
		ret = -EIO;
		goto err8;
	}

	led_init();
	return 0;

err8:
	iounmap((void *)pads_base);
err7:
	iounmap((void *)rio_base);
err6:
	iounmap((void *)io_base);

err9:
	cdev_del(my_cdev);
err1:
	unregister_chrdev_region(devt, device_minor_count);
err0:
	return ret;
}

static int driver_remove(struct platform_device *pdev)
{
	printk("Device_led: device_exit\n");
	del_timer_sync(&led_timer);
	iounmap((void *)pads_base);
	iounmap((void *)rio_base);
	iounmap((void *)io_base);
	cdev_del(my_cdev);
	unregister_chrdev_region(devt, device_minor_count);
	return 0;
}

static int driver_suspend(struct platform_device *pdev, pm_message_t pm)
{
	return 0;
}

static int driver_resume(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver my_platform_driver = {
	.probe = driver_probe,
	.remove = driver_remove,
	.suspend = driver_suspend,
	.resume = driver_resume,
	.driver = {
		.name = DEVICE_NAME,
		.owner = THIS_MODULE,
		.of_match_table = my_pdev_of_match,
	},
};

static int __init platform_device_init(void)
{
	int ret;
	printk("Device_led: platform_device_init\n");
	ret = platform_driver_register(&my_platform_driver);
	if (ret)
	{
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}
	return ret;
}

static void __exit platform_device_exit(void)
{
	printk("Device_led: platform_device_exit\n");
	platform_driver_unregister(&my_platform_driver);
}

module_init(platform_device_init);
module_exit(platform_device_exit);

MODULE_LICENSE("GPL");
