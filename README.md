# t5max-ram-unlock

Raises the memory speed limit of the Minisforum T5 Max-388 from 6400 MT/s to 7500 or 8000 MT/s.

The T5 Max-388 was first announced with LPDDR5X-8000 but ships capped at 6400 MT/s, even though its memory chips report a rated speed of 8533 MT/s. The cap is a single setting in Minisforum's base AMD memory configuration (the APCB, stored in the BIOS flash): `MemBusFrequencyLimit` = 3200 MHz. Raising the memory speed in the hidden AMD CBS menus, for example with Smokeless_UMAF, has no effect, because that limit still applies.

This is a small UEFI app that adds an override for that limit through the BIOS's own AMD APCB service, the same path the BIOS uses when you save settings. It does not patch or reflash the BIOS.

> [!WARNING]
> If your memory fails to train at the higher speed, the machine may not boot. The BIOS can't run to undo the change, so recovery may require an SPI flash programmer and a backup of your flash. Use at your own risk.

## Requirements

- Minisforum T5 Max-388 with BIOS 1.03. The tool checks the code of the BIOS functions it calls and refuses to run on anything else.
- Secure Boot disabled, since the app is unsigned.
- A USB stick formatted as FAT32.

## Usage

1. Back up your BIOS flash (see below).
2. Download `BOOTX64.EFI` from the [releases page](https://github.com/danslo/t5max-ram-unlock/releases) and copy it to `EFI/BOOT/BOOTX64.EFI` on the stick.
3. Boot the stick via Boot Override in the BIOS. Don't change or save any BIOS settings.
4. The tool shows the current limit, for example `3200 MHz = DDR6400, priority level 6 (Minisforum base config)`.
5. Press `1` for 7500, `3` for 8000 or `2` for 6400, then `Y` to confirm. Check that every step reports `OK` and the read-back shows the new value, then press `R` to reboot.
6. Remove the stick. The first boot retrains the memory and can show a black screen for several minutes.

Try 7500 first and move to 8000 once 7500 has proven stable.

To check the result from Linux:

```sh
sudo dmidecode -t 17 | grep 'Configured Memory Speed'
```

## Undo

Saving any setting in the BIOS setup removes the override and puts the limit back at 6400. Your other settings are kept. Option `2` in the tool also sets it back to 6400. A BIOS update removes it as well.

This also means you have to run the tool again after saving any change in the BIOS.

## Backing up the flash

The SPI controller isn't accessible from the OS on this machine, but the full 32 MB flash is mapped at physical address `0xFD00000000`. From Linux:

```sh
sudo python3 -c '
import mmap, os
fd = os.open("/dev/mem", os.O_RDONLY | os.O_SYNC)
m = mmap.mmap(fd, 0x2000000, mmap.MAP_SHARED, mmap.PROT_READ, offset=0xFD00000000)
open("flash-backup.bin", "wb").write(m[:])
'
```

Run it twice and check that both files have the same hash. Keep the backup off the machine. It contains data specific to your unit, so don't share it.

## How it works

- The APCB stores memory settings as tokens at several priority levels. When the memory is trained, the entry at the highest priority wins. Minisforum's base config sets `MemBusFrequencyLimit` (token `0x34970A3C`) to 3200 at level 6. Settings from the CBS menu are stored at level 3, which has a higher priority.
- The tool locates AMD's APCB DXE protocol (GUID `7189E04E-6284-4953-A543-A31F89A1A7BF`, version 3), takes its mutex, sets the token at level 3 with `SetToken32` and flushes the writable APCB to the SPI flash. It only writes 3200, 3750 or 4000.
- Before writing, it checks that the protocol's functions match the code in BIOS 1.03 byte for byte, and that no entry with a higher priority would override the write.
- The BIOS rebuilds the level 3 entries from the CBS menu whenever you save in setup, which is why a BIOS save removes the override.
- The board's memory tables already contain settings for 6400, 7500, 8000 and 8533 MT/s. The tool only lifts the cap and doesn't touch timings.

Tested on one unit, where both 7500 and 8000 train and boot.

## Building

Requires clang and lld:

```sh
make
```

On NixOS:

```sh
nix shell nixpkgs#llvmPackages.clang-unwrapped nixpkgs#lld nixpkgs#gnumake -c make
```

`make mock` builds a test version that installs a fake APCB service and replays a fixed key sequence, for trying the tool in QEMU with OVMF without real hardware.

## Credits

Token names come from Oxide Computer's [amd-apcb](https://github.com/oxidecomputer/amd-apcb) crate.
