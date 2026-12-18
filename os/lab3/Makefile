obj-m += tsulab.o
KDIR ?= $(HOME)/WSL2-Linux-Kernel
PWD := $(CURDIR)

all:
	make -C $(KDIR) M=$(PWD) modules

clean:
	make -C $(KDIR) M=$(PWD) clean
