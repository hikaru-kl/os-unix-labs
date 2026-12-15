KDIR := $(HOME)/WSL2-Linux-Kernel

obj-m += zerodev.o

all:
	make -C $(KDIR) M=$(PWD) modules
clean:
	make -C $(KDIR) M=$(PWD) clean
