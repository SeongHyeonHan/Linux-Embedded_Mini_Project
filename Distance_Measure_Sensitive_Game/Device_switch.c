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
#include <linux/platform_device.h>
#include <linux/version.h>
#include <linux/mod_devicetable.h>
#include <linux/property.h>
#include <linux/jiffies.h>
#include "my_ioctl.h"

#define CONF_DT 1
#define CONF_REQUEST_MEM_REGION_EN 0

static unsigned int device_major = 120;
static unsigned int device_minor_start = 3;
static unsigned int device_minor_count = 2;
static dev_t devt;
static struct cdev *my_cdev;
static DECLARE_WAIT_QUEUE_HEAD(my_startqueue);

#define RP1_PERI_BASE 0x1f00000000UL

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

#define GPIO_BASE 569
#define GPIO_START_KEY 26
#define GPIO_MEASURE_KEY 19
#define DEVICE_NAME "my_switch"

static resource_size_t io_phy_base;
static resource_size_t io_phy_size;
static resource_size_t rio_phy_base;
static resource_size_t rio_phy_size;
static resource_size_t pads_phy_base;
static resource_size_t pads_phy_size;

static int irq_Start;
static int irq_Measure;
static int irq_start_key;
static int irq_measure_key;
static int my_start_flag;
static int my_measure_flag;

static int irq_start_flag = 1;
static int irq_measure_flag = 1;

static unsigned long start_jiffies = 0;
static unsigned long end_jiffies = 0;

static void key_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_START_KEY))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_START_KEY)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_MEASURE_KEY))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_MEASURE_KEY)));
}

static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	int sec = 0;
	int minor_num = iminor(filp->f_path.dentry->d_inode);

	switch (cmd)
	{
	case MY_IOCTL_CMD_IRQ_START_ENABLE:
		printk("Device_switch: MY_IOCTL_CMD_IRQ_START_ENABLE\n");
		if (irq_start_flag == 0)
		{
			enable_irq(irq_start_key);
			irq_start_flag = 1;
		}
		return ret;
	case MY_IOCTL_CMD_IRQ_START_DISABLE:
		printk("Device_switch: MY_IOCTL_CMD_IRQ_START_DISABLE\n");
		if (irq_start_flag == 1)
		{
			disable_irq(irq_start_key);
			irq_start_flag = 0;
		}
		return ret;
	case MY_IOCTL_CMD_IRQ_MEASURE_ENABLE:
		printk("Device_switch: MY_IOCTL_CMD_IRQ_MEASURE_ENABLE\n");
		if (irq_measure_flag == 0)
		{
			enable_irq(irq_measure_key);
			irq_measure_flag = 1;
		}
		return ret;
	case MY_IOCTL_CMD_IRQ_MEASURE_DISABLE:
		printk("Device_switch: MY_IOCTL_CMD_IRQ_MEASURE_DISABLE\n");
		if (irq_measure_flag == 1)
		{
			disable_irq(irq_measure_key);
			irq_measure_flag = 0;
		}
		return ret;
	}

	if (minor_num == 3)
	{
		switch (cmd)
		{
		case MY_IOCTL_CMD_START_SWITCH:
			printk("Device_switch: Waiting Key Event !!!\n");
			my_start_flag = 0;
			if (wait_event_interruptible(my_startqueue, my_start_flag != 0))
			{
				printk("MY_IOCTL_CMD_START_SWITCH: Interrupted\n");
				return -ERESTARTSYS;
			}
			printk("Device_switch: Key Event OK !!!\n");
			my_start_flag = 0;
			break;
		default:
			printk("Device_switch: unknown command\n");
			ret = -EINVAL;
			break;
		}
	}
	else if (minor_num == 4)
	{
		switch (cmd)
		{
		case MY_IOCTL_CMD_MEASURE_SWITCH:
			if (my_measure_flag == 0)
			{
				if (filp->f_flags & O_NONBLOCK)
				{
					return -EAGAIN;
				}
			}
			ret = 1;
			my_measure_flag = 0;
			break;
		case MY_IOCTL_CMD_SET_START_TIME:
			start_jiffies = jiffies;
			break;
		case MY_IOCTL_CMD_SET_END_TIME:
			end_jiffies = jiffies;
			break;
		case MY_IOCTL_CMD_GET_TAKE_TIME:
			sec = (end_jiffies - start_jiffies) / HZ;
			if (copy_to_user((int __user *)arg, &sec, sizeof(int)))
			{
				printk("Error %d\n", -EFAULT);
				return -EFAULT;
			}
			break;
		default:
			printk("Device_switch: unknown command\n");
			ret = -EINVAL;
			break;
		}
	}
	return ret;
}

static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t rlen = 0;
	return rlen;
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t wlen = 0;
	return wlen;
}

static int device_open(struct inode *inode, struct file *filp)
{
	printk("Device_switch: device_open (minor = %d)\n", iminor(inode));
	// Measure Switch가 미리 눌렸을 경우 flag를 0으로 만들어서 동작 방지
	if (iminor(inode) == 4)
		my_measure_flag = 0; 
	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{
	printk("Device_switch: device_release\n");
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

irqreturn_t key_start_isr(int irq, void *dev_id)
{
	my_start_flag = 1;
	wake_up_interruptible(&my_startqueue);
	printk("key_start_Interrupte: %s():", __FUNCTION__);
	return IRQ_HANDLED;
}

irqreturn_t key_measure_isr(int irq, void *dev_id)
{
	my_measure_flag = 1;
	printk("key_measure_isr: %s():", __FUNCTION__);
	return IRQ_HANDLED;
}

static const struct of_device_id my_pdev_of_match[] = {
	{
		.compatible = "my-switch",
	},
	{},
};
MODULE_DEVICE_TABLE(of, my_pdev_of_match);

static int driver_probe(struct platform_device *pdev)
{
	int ret;
	struct resource *res;

	printk("Device_switch: device_init\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "my_device");
	if (ret < 0)
	{
		printk("Device_switch: can't get major %d\n", device_major);
		goto err0;
	}

	my_cdev = cdev_alloc();
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;
	ret = cdev_add(my_cdev, devt, device_minor_count);
	if (ret)
	{
		printk("Device_switch: can't add device %d\n", devt);
		goto err1;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res)
	{
		printk("Device_switch: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	io_phy_base = res->start;
	io_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (!res)
	{
		printk("Device_switch: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	rio_phy_base = res->start;
	rio_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	if (!res)
	{
		printk("Device_switch: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	pads_phy_base = res->start;
	pads_phy_size = res->end - res->start;

	irq_Start = platform_get_irq(pdev, 0);
	if (irq_Start <= 0)
	{
		printk("Device_switch: can't find IRQ\n");
		ret = -ENODEV;
		goto err9;
	}
	irq_Measure = platform_get_irq(pdev, 1);
	if (irq_Measure <= 0)
	{
		printk("Device_switch: can't find IRQ\n");
		ret = -ENODEV;
		goto err9;
	}

	io_base = (unsigned long)ioremap(io_phy_base, io_phy_size);
	if (io_base == 0)
	{
		printk("Device_switch: ioremap error\n");
		ret = -EIO;
		goto err5;
	}

	rio_base = (unsigned long)ioremap(rio_phy_base, rio_phy_size);
	if (rio_base == 0)
	{
		printk("Device_switch: ioremap error\n");
		ret = -EIO;
		goto err6;
	}

	pads_base = (unsigned long)ioremap(pads_phy_base, pads_phy_size);
	if (pads_base == 0)
	{
		printk("Device_switch: ioremap error\n");
		ret = -EIO;
		goto err7;
	}

	key_interrupt_init();
	irq_start_key = irq_Start;
	if (request_irq(irq_start_key, key_start_isr, 0, "key_start_int", NULL))
	{
		printk("start key: IRQ %d is not free\n", irq_start_key);
		ret = -EIO;
		goto err8;
	}
	irq_measure_key = irq_Measure;
	if (request_irq(irq_measure_key, key_measure_isr, 0, "key_measure_int", NULL))
	{
		printk("measure key: IRQ %d is not free\n", irq_measure_key);
		ret = -EIO;
		goto err8;
	}
	printk("start key: IRQ %d is enabled\n", irq_start_key);
	printk("measure key: IRQ %d is enabled\n", irq_measure_key);
	my_start_flag = 0;
	my_measure_flag = 0;

	return 0;
err8:
	iounmap((void *)pads_base);
err7:
	iounmap((void *)rio_base);
err6:
	iounmap((void *)io_base);
err5:

err9:
	cdev_del(my_cdev);
err1:
	unregister_chrdev_region(devt, device_minor_count);
err0:
	return ret;
}

static int driver_remove(struct platform_device *pdev)
{
	printk("driver_remove: device_exit\n");

	free_irq(irq_start_key, NULL);
	free_irq(irq_measure_key, NULL);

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
	printk("Device_switch: platform_device_init\n");
	ret = platform_driver_register(&my_platform_driver);
	if (ret)
	{
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}
	return ret;
}

static void __exit platform_device_exit(void)
{
	printk("Device_switch: platform_device_exit\n");
	platform_driver_unregister(&my_platform_driver);
}

module_init(platform_device_init);
module_exit(platform_device_exit);

MODULE_LICENSE("GPL");
