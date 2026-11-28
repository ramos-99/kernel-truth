# Testing

## Choose a method

First note what the user forbids (sudo, changes on the machine, network). Then take the first that fits:

1. The running kernel is the target and what the test needs is permitted: test directly.
2. Otherwise run it in a virtual machine with `kt-vm`. It needs `qemu-system-x86_64`, `cpio`, `mke2fs`, `ldd` and a C compiler with a static libc, but no root, and it gives root inside on a chosen kernel without touching the host. It uses KVM when `/dev/kvm` is readable and writable, else TCG, which is slower and makes timing results no evidence.
3. Something `kt-vm` needs is missing, or the host isn't x86_64: see "Without the scripts" below. If nothing present replaces the missing tool, ask the user before installing anything. A CI job or a remote machine the user offers is another option.
4. None of these: leave the behaviour untested and report it as read in source or unchecked.

Containers and user namespaces share the host's kernel. They can't test another version and give limited privileges.

Run `kt-vm -k host -t 30 -- 'uname -r; id -u'` before deciding that testing is impossible. It takes a few seconds.

## Get a kernel

```
kt-kernel list mainline 6.6
kt-kernel get mainline:6.6 --need CONFIG_BPF_SYSCALL,CONFIG_DEBUG_INFO_BTF,kfunc:bpf_task_acquire
kt-kernel get debian:bookworm
kt-kernel get ubuntu:noble
kt-kernel info DIR
```

The last line `get` prints is the kernel directory to pass to `kt-vm -k`. A first download is one to a few hundred MB; `--plan` shows the sizes, `--no-modules` saves space.

Before choosing an image, list the config options, kfuncs and BTF functions the program needs and put them in `--need`. Exit 5 means one is missing; `DIR/info` has the details, including the compiler and pahole version the image was built with. Mainline and distribution builds differ in configuration and toolchain, and an image's toolchain can make a program fail on it while the same version from another builder works. For example, BTF made by an old pahole can lack the kfunc tags or prototypes a BPF loader needs. Try another builder or a distribution's package before building from source, which is slow and makes the configuration yours.

Use the distribution's own kernel for a distribution target, and mainline for upstream versions. A spec such as `ubuntu:noble` is resolved to a version once and then reused; `--refresh` resolves it again, to pick up a newer package.

`CONFIG_X=m` in the config doesn't prove the module file is there, since distributions split modules over several packages. Check with `find DIR/modules -name 'NAME.ko*'`; if it is missing, download the package that has it and pass all the package files to `kt-kernel get` as `PATH,PATH,...`.

## Run a test

```
kt-vm -k DIR -t 60 -d /path/to/build -- './run-tests --filter netem'
kt-vm -k DIR -t 30 -M sch_netem -b bpftool -- 'tc qdisc add dev lo root netem delay 10ms && tc qdisc show dev lo'
```

- `-d DIR` copies a directory into the guest at the same path and starts the command there, with the libraries its executables need. `-b` adds a program from the host. Changes in the guest are discarded.
- `-M` loads a module and its dependencies before the command. `modprobe` inside the command needs the modules tree, which `kt-vm` mounts from a disk image. If it can't be mounted, `kt-vm -v` notes "mount modules disk"; load modules with `-M` instead.
- The guest has no network. Fetch what the test needs on the host first.
- The guest has no `/boot/config-RELEASE`. A program that reads the kernel config, on a kernel without `/proc/config.gz`, needs it copied there: pass the kernel directory's `config` in with `-d` and copy it at the start of the command.
- Out-of-tree modules have to be built against the headers of the exact build the guest runs.
- Where possible, run the program the project really builds, with the project's own loader.

The output is the command's stdout and stderr, then a status line: `KT-EXIT n`, `KT-TIMEOUT`, `KT-PANIC`, `KT-HANG` or `KT-BOOTFAIL`, followed by `KT-LOG` with the path of the full kernel log. A missing result line from the test is not a pass. Read the kernel log for warnings and for what the kernel said about a load failure.

## Time limits

Every test run has a time limit. Wrap anything that can wait (a daemon, a network test, a reader) in `timeout` inside the guest as well.

`kt-vm` prints nothing until the guest exits. With `-t SEC` the command is killed after SEC seconds, but the host waits for the boot, then SEC, then up to 10 more seconds; with KVM it gives up on a boot after 60 seconds, with TCG after 300. So leave your tool timeout at least 90 seconds above `-t` with KVM, and 6 minutes with TCG. Split a long suite into several runs instead of raising `-t` past that.

A command that hangs shows only as `KT-TIMEOUT`. Print a line before and after each step so the output shows where it stopped.

## Iterate

Before chasing a failure, run the unchanged project once on the same kernel and save the output. A failure that is there too is not new; say so and don't spend the task on it unless it is the task.

When something fails, reproduce it with the smallest check: only load the program, only one behaviour, only one kernel. Iterate on that, then run the full suite on every target at the end, after the last edit. Keep the test and its output so it can be rerun.

Never weaken or remove a test of behaviour the user asked for so that it passes. Examples in the request are part of the spec.

## Memory

Run one VM at a time. `kt-vm` sizes guest memory to the image, at most 2048 MiB and half the host's available memory; set `-m` lower when the host is busy. Size build parallelism to free memory, not to the CPU count: check the available column of `free -m`, and allow about 1.5 to 2 GB per C++ or Rust compile job. Keep downloads, builds and images on disk: `/tmp` is often in RAM. A 15 GB machine was run out of memory by parallel VMs and lost everything in `/tmp`.

## Without the scripts

Without `kt-kernel`, take an installed `/boot/vmlinuz-*` or `/usr/lib/modules/*/vmlinuz`, or a package: Ubuntu's mainline builds at `https://kernel.ubuntu.com/mainline/vX.Y/`, in `amd64/` for newer versions (`linux-image-unsigned` for the image, `linux-modules` for modules and config), or the distribution's archive. Unpack a .deb with `ar x FILE.deb && tar -xf data.tar*`; no installation is needed.

Without `kt-vm`, build an initramfs by hand. Make a directory with a static test program as `init` and empty `proc`, `sys` and `dev`. The init mounts proc, sysfs and devtmpfs and whatever else the test needs, prints `uname -r`, runs the test, then calls `sync()` and `reboot(RB_POWER_OFF)`. A dynamic program needs every library `ldd` lists, and the loader, at the same paths. Pack and boot:

```
(cd root && find . -print0 | cpio --null -H newc -o --quiet) > test.cpio
timeout 120 qemu-system-x86_64 -accel kvm -cpu host -m 1024 -smp 2 -nographic -no-reboot \
  -kernel VMLINUZ -initrd test.cpio -append 'console=ttyS0 panic=-1' </dev/null
```

Without `/dev/kvm`, use `-accel tcg` and leave out `-cpu host`. On another architecture use its `qemu-system-ARCH`, its console device and a kernel for it. Read results from the serial output; boot text can share a line with the first output, so don't anchor a search at the start of a line.
