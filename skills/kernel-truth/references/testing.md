# Testing

## Choose a method

First note what the user forbids (sudo, changes on the machine, network). Then look at what exists:

- `command -v` for `qemu-system-ARCH`, `vng` (virtme-ng), `gcc` or `clang`, `cpio`, `busybox`
- whether `/dev/kvm` is readable and writable
- which kernel images are readable
- free memory and disk space. Keep downloads, builds and images on disk: `/tmp` is often in RAM.

Then take the first that fits:

1. The running kernel is the target, and what the test needs is permitted: test directly.
2. QEMU or vng exists: run a virtual machine as an ordinary user. It gives root inside, on a chosen kernel, without touching the host.
3. QEMU, a compiler or `cpio` is missing and nothing present replaces it: ask the user before installing anything. A CI job or a remote machine the user offers is another option.
4. None of these: leave the behaviour untested and report it as read in source or unchecked.

Containers and user namespaces share the host's kernel. They can't test another version and give limited privileges.

## Run a virtual machine

QEMU with KVM, about 1 second from boot to power-off with a custom init:

```
qemu-system-x86_64 -accel kvm -cpu host -m 1024 -smp 4 -nographic -no-reboot -kernel VMLINUZ -initrd test.cpio -append 'console=ttyS0 panic=-1' </dev/null
```

Without `/dev/kvm`, use `-accel tcg` and leave out `-cpu host`; about 4 seconds. Timing-sensitive results under tcg are not evidence.

The command is for x86_64. Wrap it in `timeout`, and allow for a large program that takes much longer to start than the boot. Add `rdinit=/NAME` to the `-append` string to pick another init.

Run one VM at a time, and size `-m`, `-smp` and build parallelism to leave the host room. A 15 GB machine was run out of memory by parallel VMs and lost everything in `/tmp`.

## Build the initramfs

Make a directory `root` with the test program as `init` and empty `proc`, `sys` and `dev`, and pack it:

```
(cd root && find . -print0 | cpio --null -H newc -o --quiet) > test.cpio
```

A minimal init, built with `gcc -static` and tested both from an initramfs and from a disk image:

```c
#include <stdio.h>
#include <unistd.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/utsname.h>
int main(void)
{
	struct utsname u;
	mount("proc", "/proc", "proc", 0, 0);
	mount("sysfs", "/sys", "sysfs", 0, 0);
	mount("devtmpfs", "/dev", "devtmpfs", 0, 0);
	uname(&u);
	printf("KERNEL %s\n", u.release);
	/* run the test here */
	printf("TEST DONE\n");
	fflush(NULL);
	sync();
	reboot(RB_POWER_OFF);
}
```

- Mount whatever else the test needs (tracefs, debugfs, bpffs, cgroup2, securityfs). Any other init also prints the kernel's release and ends with the power-off.
- A dynamic program needs each library `ldd` lists copied with `cp -L` to the same path, and the loader. "Failed to execute /init (error -2)" means a missing loader or library. Programs that open `/dev/fd` need `ln -s /proc/self/fd /dev/fd`. A shell init needs every command it calls copied too.
- A hang shows up only as a timeout. Print a line before and after each step, and don't wait on a daemon the init started.
- Read results from the serial output. Boot text can share a line with the first output, so don't anchor a search at the start of a line. A missing result is not a pass.

For large payloads (hundreds of MB of libraries), use a disk image in place of the initramfs. `mke2fs -q -t ext4 -d DIR root.img SIZE` needs no root. Replace `-initrd` with `-drive file=root.img,format=raw,if=virtio,snapshot=on` and add `root=/dev/vda rw init=/init` to the `-append` string. `virtio_blk` and `ext4` must be built in. Arch kernels and Ubuntu mainline 6.6 and 6.12 build them in; for another image, check its config first.

## Get a kernel

Before choosing an image, find which interfaces and options the program needs and check that the image has them: the config, and type information and function prototypes, for instance through `bpftool btf dump file /sys/kernel/btf/vmlinux format c` in the guest. Mainline and distribution builds differ in configuration and toolchain, and the toolchain an image was built with can make a program fail on it while the same version from another builder works. For example, BTF made by an old pahole can lack prototypes a BPF loader needs. Try another builder or a distribution's package before building from source.

1. Installed: `/boot/vmlinuz-*` or `/usr/lib/modules/*/vmlinuz`, sometimes unreadable without root.
2. Distribution target: the kernel package from the distribution's package archive. Debian's signed images are under `linux-signed-amd64`. Arch packages (`.pkg.tar.zst`) hold `usr/lib/modules/RELEASE/vmlinuz`.
3. Upstream target: Ubuntu's mainline builds at `https://kernel.ubuntu.com/mainline/vX.Y/`, in `amd64/` for newer versions. Download the `linux-image-unsigned` ... `generic` .deb; the file is `boot/vmlinuz-VERSION-generic`.
4. Building from source is the last choice: it is slow, and the configuration is then yours.

To extract a .deb, `bsdtar -xf FILE.deb` gives control.tar and data.tar, so a second `bsdtar -xf data.tar*` is needed. `ar x FILE.deb && tar -xf data.tar* ./boot` also works. No installation is needed.

The config of an Ubuntu mainline build is `boot/config-*` in the `linux-modules` package, not in the image package; Debian's is in the image package. A program that reads the kernel config needs it at `/boot/config-RELEASE` in the guest if `/proc/config.gz` is missing.

Features built as modules need the modules of the exact build ("disagrees about version of symbol" otherwise), for Ubuntu mainline from `linux-modules`. They are often compressed (`.ko.zst`, `.ko.xz`): decompress on the host and load them in the init in dependency order, with `finit_module` or with `insmod` if copied.

## What to run

Where possible, run the program the project really builds, with the project's own loader. Keep the test and its output so that it can be rerun after the final edit.
