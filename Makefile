CC = clang
LD = lld-link
CFLAGS = --target=x86_64-unknown-windows -ffreestanding -fno-stack-protector -fshort-wchar \
	-mno-red-zone -fno-builtin -O2 -Wall -Wextra -Werror
LDFLAGS = /subsystem:efi_application /entry:efi_main /nodefaultlib

all: BOOTX64.EFI

BOOTX64.EFI: t5max-ram-unlock.c
	$(CC) $(CFLAGS) -c $< -o t5max-ram-unlock.o
	$(LD) $(LDFLAGS) /out:$@ t5max-ram-unlock.o

mock.efi: t5max-ram-unlock.c
	$(CC) $(CFLAGS) -DMOCK '-DMOCK_KEYS="3Y_1Y_2YQ"' -c $< -o mock.o
	$(LD) $(LDFLAGS) /out:$@ mock.o

mock: mock.efi

clean:
	rm -f *.o BOOTX64.EFI mock.efi

.PHONY: all mock clean
