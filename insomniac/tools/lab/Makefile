# Lab modules for the device. Build the kernel first, then:
#   make KSRC=/path/to/this/repo KOUT=/path/to/its/build/output
KSRC ?= ../../..
KOUT ?= $(KSRC)/out
ifneq ($(KERNELRELEASE),)
obj-m := insomniac_fw.o insomniac_ram.o
else
all clean:
	$(MAKE) -C $(realpath $(KSRC)) O=$(realpath $(KOUT)) M=$(CURDIR) ARCH=arm64 CC=clang LD=ld.lld \
		CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- \
		$(if $(filter clean,$@),clean,modules)
endif
