obj-m := Device_led.o Device_switch.o Device_distance.o Device_buzzer.o

KERNELDIR := /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)
CC := aarch64-linux-gnu-gcc

default:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules
	$(CC) -Wall -o GameofDistance App_MainGame.c
	$(CC) -Wall -o Log_Distance App_logDistance.c

clean:
	rm -f *.o *.ko *.mod *.mod.c modules.order Module.symvers
	rm -f .*.*.cmd .*.*.*.cmd
	rm -rf .tmp_versions
	rm -f GameofDistance Log_Distance dist.log
