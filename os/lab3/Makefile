obj-m += tsulab.o

KDIR := /home/hikaru/wsl-kernel

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
