obj-m += zerodev.o
KDIR ?= $(HOME)/WSL2-Linux-Kernel

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) LOCALVERSION= modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean