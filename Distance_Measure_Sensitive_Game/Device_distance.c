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
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/spinlock.h>
#include <linux/jiffies.h>
#include <linux/ktime.h>
#include "my_ioctl.h"

#define MAX_BUF 26

static unsigned int device_major = 120;
static unsigned int device_minor_start = 5;
static unsigned int device_minor_count = 1;
static dev_t devt;
static struct cdev *my_cdev;

#define RP1_PERI_BASE		0x1f00000000UL
#define TRIG_GPIO		27

/* IO_BANK0 */
#define IO_PHY_BASE		(RP1_PERI_BASE + 0xd0000)
#define IO_PHY_SIZE		0x100
#define IO_GPIOn_CTRL(n)	(0x004 + (n) * 8)

/* SYS_RIO0 */
#define RIO_PHY_BASE		(RP1_PERI_BASE + 0xe0000)
#define RIO_PHY_SIZE		0x4000
#define RIO_SET_OUT		0x2000
#define RIO_SET_OE		0x2004
#define RIO_CLR_OUT		0x3000
#define RIO_CLR_OE		0x3004

/* PADS_BANK0 */
#define PADS_PHY_BASE		(RP1_PERI_BASE + 0xf0000)
#define PADS_PHY_SIZE		0x100
#define PADS_GPIOn(n)		(0x04 + (n) * 4)

#define CONF_REQUEST_MEM_REGION_EN 0
#define DEVICE_NAME "my_hcsr04"

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;

#define GPIO_BASE 569
#define GPIO_ECHO 22
int irq_key;

static resource_size_t io_phy_base;
static resource_size_t io_phy_size;
static resource_size_t rio_phy_base;
static resource_size_t rio_phy_size;
static resource_size_t pads_phy_base;
static resource_size_t pads_phy_size;
static int irq;

#include <linux/sched.h>
#include <linux/wait.h>
static DECLARE_WAIT_QUEUE_HEAD(my_waitqueue);
static int my_flag;
static int isr_count;
static int dist_us;

#define MEASURE_PERIOD		(HZ / 10)	// 0.1초 간격
#define ECHO_TIMEOUT_MS		80			// HC-SR04 echo falling Timeout 설정 => 해당 부분이 없을 시 영원히 지속 될 가능성 존재

static void measure_timer_handler(struct timer_list *timer);
DEFINE_TIMER(measure_timer, measure_timer_handler);

static struct workqueue_struct *my_workqueue;	// local workqueue
static void measure_work_handler(struct work_struct *work);
DECLARE_WORK(measure_work, measure_work_handler);

static spinlock_t dist_lock;					// work 핸들러와 ioctl이 공유하는 my_flag, isr_count, dist_us, dist_latest_us를 보호
static int dist_latest_us;						// 최종 측정 값

static void hcsr04_init(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(TRIG_GPIO))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(TRIG_GPIO)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(TRIG_GPIO))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(TRIG_GPIO)));
}

static void hcsr04_trig_high(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

static void hcsr04_trig_low(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

static void hcsr04_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_ECHO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_ECHO)));
}

// work 핸들러 (프로세스 문맥): 거리 1회 측정.
// 잠들 수 있으므로 echo를 기다리는 일은 타이머 핸들러가 아니라 여기서 한다.
static void measure_work_handler(struct work_struct *work)
{
	unsigned long flags;

	spin_lock_irqsave(&dist_lock, flags);
	my_flag = 0;
	isr_count = 0;
	spin_unlock_irqrestore(&dist_lock, flags);

	// 10us 이상 트리거 신호를 high로 유지한 후 low로 전환
	hcsr04_trig_high();
	udelay(10);
	hcsr04_trig_low();

	// ISR이 falling edge에서 my_flag를 1로 만들 때까지 대기. 0이면 시간 초과(echo 없음)
	// Sensor가 실제로 Echo 수신 되는 시간이 존재, 무한정 대기 제거
	if (!wait_event_timeout(my_waitqueue, my_flag != 0, msecs_to_jiffies(ECHO_TIMEOUT_MS)))
	{
		dist_latest_us = -1;
		return;
	}
	// 초음파 센서로 인해 발생하는 인터럽트에서 dist_us 값을 보호하기 위해 사용
	spin_lock_irqsave(&dist_lock, flags);
	dist_latest_us = dist_us;
	spin_unlock_irqrestore(&dist_lock, flags);
}

// 타이머 핸들러 (인터럽트 문맥): work item을 local workqueue에 넣고 0.1초 뒤로 다시 예약
static void measure_timer_handler(struct timer_list *timer)
{
	queue_work(my_workqueue, &measure_work);
	mod_timer(timer, jiffies + MEASURE_PERIOD);
}

irqreturn_t hcsr04_isr(int irq, void *dev_id)
{
	static ktime_t first, second;
	spin_lock(&dist_lock);
    // 인터럽트 발생 시 isr_count를 1 증가시킴
	++isr_count;
    // isr_count를 보고 rising edge인지 falling edge인지 판단하고, 측정 시작/종료 및 거리 계산 수행 (구현 필요)
    // 참고: ktime_get() 함수를 사용하여 현재 시간을 가져올 수 있음
    // 참고: my_flag를 1로 설정하고 wake_up_interruptible(&my_waitqueue);를 호출하여 대기 중인 프로세스를 깨움
    if(isr_count % 2 == 1) {
        first = ktime_get() / 1000;
    } else {
        second = ktime_get() / 1000;
        dist_us = second - first;
        my_flag = 1;
		
		// work 핸들러가 wait_event_timeout()(uninterruptible)으로 자므로 wake_up()으로 깨운다
		wake_up(&my_waitqueue);
	}
	spin_unlock(&dist_lock);
	return IRQ_HANDLED;
}

static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	int main_us;
	int log_us;
	unsigned long flags;
	switch(cmd) {
		case MY_IOCTL_CMD_GET_DIST_MAIN:
			printk("Device_distance: MY_IOCTL_CMD_GET_DIST\n");
			spin_lock_irqsave(&dist_lock, flags);
			main_us = dist_latest_us;
			spin_unlock_irqrestore(&dist_lock, flags);
			if(copy_to_user((int __user *)arg, &main_us, sizeof(int))){
				printk("Error %d\n", -EFAULT);
				return -EFAULT;
			}
			break;
		case MY_IOCTL_CMD_GET_DIST_LOG:
			log_us = dist_latest_us;
			if(copy_to_user((int __user *)arg, &log_us, sizeof(int))){
				printk("Error %d\n", -EFAULT);
				return -EFAULT;
			}
			break;
		default:
			printk("Device_distance: unknown command\n");
			ret = -EINVAL;
			break;
	}
	return ret;
}

static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	printk("Device_distance: device_read (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	return 0;
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	printk("Device_distance: device_write (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	return 0;
}

static int device_open(struct inode *inode, struct file *filp)
{
	printk("Device_distance: device_open (minor = %d)\n", iminor(inode));
	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{
	printk("Device_distance: device_release\n");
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

static const struct of_device_id my_hcsr04_of_match[] = {
	{ .compatible = "my-hcsr04", },
	{ },
};
MODULE_DEVICE_TABLE(of, my_hcsr04_of_match);

static int driver_probe(struct platform_device *pdev)
{
	int ret;
	struct resource *res;

	printk("Device_distance: device_init\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "my_device");
	if(ret < 0) {
		printk("Device_distance: can't get major %d\n", device_major);
		goto err0;
	}

	my_cdev = cdev_alloc();
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;
	ret = cdev_add(my_cdev, devt, device_minor_count);
	if(ret) {
		printk("Device_distance: can't add device %d\n", devt);
		goto err1;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		printk("Device_distance: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	io_phy_base = res->start;
	io_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (!res) {
		printk("Device_distance: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	rio_phy_base = res->start;
	rio_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	if (!res) {
		printk("Device_distance: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	pads_phy_base = res->start;
	pads_phy_size = res->end - res->start;

	irq = platform_get_irq(pdev, 0);
	if (irq <= 0) {
		printk("Device_distance: can't find IRQ\n");
		ret = -ENODEV;
		goto err9;
	}

#if CONF_REQUEST_MEM_REGION_EN
	io_mem = request_mem_region(io_phy_base, io_phy_size, "io");
	if (io_mem == NULL) {
		printk("Device_distance: failed to get memory region\n");
		ret = -EIO;
		goto err2;
	}

	rio_mem = request_mem_region(rio_phy_base, rio_phy_size, "rio");
	if (rio_mem == NULL) {
		printk("Device_distance: failed to get memory region\n");
		ret = -EIO;
		goto err3;
	}

	pads_mem = request_mem_region(pads_phy_base, pads_phy_size, "pads");
	if (pads_mem == NULL) {
		printk("Device_distance: failed to get memory region\n");
		ret = -EIO;
		goto err4;
	}
#endif

	io_base = (unsigned long)ioremap(io_phy_base, io_phy_size);
	if (io_base == 0) {
		printk("Device_distance: ioremap error\n");
		ret = -EIO;
		goto err5;
	}

	rio_base = (unsigned long)ioremap(rio_phy_base, rio_phy_size);
	if (rio_base == 0) {
		printk("Device_distance: ioremap error\n");
		ret = -EIO;
		goto err6;
	}

	pads_base = (unsigned long)ioremap(pads_phy_base, pads_phy_size);
	if (pads_base == 0) {
		printk("Device_distance: ioremap error\n");
		ret = -EIO;
		goto err7;
	}

	hcsr04_init();
	hcsr04_interrupt_init();

	// spinlock, local workqueue, 커널 타이머 초기화
	spin_lock_init(&dist_lock);
	my_workqueue = create_singlethread_workqueue("my_dist_wq");
	if (my_workqueue == NULL) {
		printk("Device_distance: can't create workqueue\n");
		ret = -ENOMEM;
		goto err8;
	}

	irq_key = irq;
	if(request_irq(irq_key, hcsr04_isr, 0, "hcsr04_int", NULL)) {
		printk("Device_distance: IRQ %d is not free\n", irq_key);
		ret = -EIO;
		goto err10;
	}
	printk("Device_distance: IRQ %d is enabled\n", irq_key);

	// 커널 타이머 추가
	// 이후 타이머 구간에서 mod_timer를 활용해 재시작
	measure_timer.expires = jiffies + MEASURE_PERIOD;
	add_timer(&measure_timer);
	return 0;
err10:
	destroy_workqueue(my_workqueue);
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
	printk("Device_distance: device_exit\n");

	/* 순서: 타이머 정지(스스로 다시 예약하므로 _sync) → 실행 중인 work 종료 대기 → 큐 제거 → IRQ 해제 */
	del_timer_sync(&measure_timer);
	cancel_work_sync(&measure_work);
	destroy_workqueue(my_workqueue);
	free_irq(irq_key, NULL);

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
	.probe          = driver_probe,
	.remove         = driver_remove,
	.suspend        = driver_suspend,
	.resume         = driver_resume,
	.driver         = {
		.name   = DEVICE_NAME,
		.owner  = THIS_MODULE,
		.of_match_table = my_hcsr04_of_match,
	},
};

static int __init platform_device_init(void)
{
	int ret;

	printk("Device_distance: platform_device_init\n");

	ret = platform_driver_register(&my_platform_driver);
	if(ret) {
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}

	return ret;
}

static void __exit platform_device_exit(void)
{
	printk("Device_distance: platform_device_exit\n");

	platform_driver_unregister(&my_platform_driver);
}

module_init(platform_device_init);
module_exit(platform_device_exit);

MODULE_LICENSE("GPL");
