# Testing

## Choose a method

First note what the user forbids (sudo, changes on the machine, network). Then take the first that fits:

1. The running kernel is the target and what the test needs is permitted: test directly.
2. Otherwise run it in a virtual machine with `kt-vm`. It uses KVM when `/dev/kvm` is readable and writable, else TCG, which is slower and makes timing results no evidence.
3. Something `kt-vm -h` lists under "Needs" is missing, or the host isn't x86_64: see "Without the scripts" below, and ask the user before installing anything. A CI job or remote machine the user offers also works.
4. None of these: leave the behaviour untested and report it as read in source or unchecked.

Containers and user namespaces share the host's kernel, so they can't test another version. Run `kt-vm -k host -t 30 -- 'uname -r; id -u'`, which takes seconds, before deciding that testing is impossible.

## Get a kernel

```
kt-kernel get mainline:6.6 --plan
kt-kernel get mainline:6.6 --need CONFIG_NET_SCH_NETEM,CONFIG_DEBUG_INFO_BTF
kt-kernel get debian:bookworm
kt-kernel get ubuntu:noble
```

With modules the directory is three to six times the size of its packages, which are kept too; `--no-modules` keeps it to a few tens of MB.

Put the config options and BTF functions the program needs in `--need`. Exit 5 means one is missing; `DIR/info` has the details, including the image's compiler and pahole version. Builders differ in configuration and toolchain, so a program can fail on one builder's image of a version and work on another's. Try another builder or a distribution's package before building from source, which is slow and makes the configuration yours.

Use the distribution's own kernel for a distribution target, and mainline for upstream versions.

`CONFIG_X=m` doesn't prove the module file is there, since distributions split modules over several packages. Check with `find DIR/modules -name 'NAME.ko*'`; if it is missing, pass all the package files, including the one that has it, to `kt-kernel get` as `PATH,PATH,...`.

## Disk

`kt-kernel` and `kt-vm` each keep their cache under `~/.cache/kernel-truth` below 3 GB by removing the least recently used entries, so a kernel fetched early may be fetched again. Ask the user before raising the limits, and leave `clean` to the user.

## Build

Time the first build and plan the rebuilds from it: a dozen rounds of a few minutes each is most of an hour.

- Build only what the next check needs, not every target and test binary. CMake: `cmake --build DIR --target NAME`. Make or Ninja: name the target. Cargo: `-p PKG` or `--bin NAME`. Kernel tree: `make dir/` or `make dir/file.ko`. External module: `make -C KDIR M=$PWD`.
- After an edit, compile only the files it touched before a full build. Kernel tree: `make dir/file.o`; external module: `make -C KDIR M=$PWD file.o`. CMake with Makefiles: `make path/file.o` in the matching build directory (`make help` lists them); with Ninja: `ninja CMakeFiles/TARGET.dir/path/file.c.o` (`ninja -t targets all` lists them). Rust: `cargo check`, which skips code generation, so a few errors only show in `cargo build`.
- Collect related edits and rebuild once, not after each.
- `make` runs one job unless given `-j N`; Ninja and Cargo run about one per CPU. Large builds, links most of all, can need more memory than that leaves: watch the available column of `free -m` during the first build and lower `-j` if it nears zero.
- A compiler cache such as ccache makes recompiling unchanged files cheap: prefix the compiler with `ccache`, or in CMake set `CMAKE_C_COMPILER_LAUNCHER=ccache`. Its cache defaults to 5 GiB, so ask first when disk is short.

## Run a test

```
kt-vm -k DIR -t 60 -d /path/to/build -- './run-tests --filter netem'
kt-vm -k DIR -t 30 -M sch_netem -- 'tc qdisc add dev lo root netem delay 10ms && tc qdisc show dev lo'
kt-vm -k DIR1 -k DIR2 -k DIR3 -t 60 -d /path/to/build -- './run-tests 2>&1'
```

- `-M` loads a module and its dependencies. `modprobe` inside the command needs the modules tree, which `kt-vm` mounts from a disk image; if `kt-vm -v` notes "mount modules disk", use `-M` instead.
- Stdout and stderr come back separately. Add `2>&1` inside the command when order matters.
- `-b NAME` adds a program the guest lacks (bpftool, perf, python3); python and perl get their standard library, other packages need `-d`. Host files outside system directories that the command names by absolute path are copied in, up to 32 MiB in all.
- The guest has no network. Fetch what the test needs on the host first.
- The guest has no `/boot/config-RELEASE`. A program that reads the kernel config, on a kernel without `/proc/config.gz`, needs the kernel directory's `config` passed in with `-d` and copied there first.
- Build out-of-tree modules against the headers of the exact build the guest runs.
- Run the program the project really builds, with its own loader, where possible.

The output ends with a status line, `KT-EXIT n`, `KT-TIMEOUT`, `KT-PANIC`, `KT-HANG` or `KT-BOOTFAIL`, then `KT-LOG` with the path of the full kernel log. A missing result line from the test is not a pass. Read the kernel log for warnings and for what the kernel said about a load failure.

## Time limits

Every test run has a time limit. Wrap anything that can wait (a daemon, a network test, a reader) in `timeout` inside the guest as well.

`kt-vm` prints a kernel's output only when its guest exits. The host waits for the boot (at most 60 seconds with KVM, 300 with TCG), then `-t`, then up to 10 more seconds, so allow your tool timeout `-t` plus 90 seconds per kernel with KVM, or plus 6 minutes with TCG, summed over all `-k`. Claude Code's Bash tool waits at most 10 minutes in the foreground; split longer runs.

A command that hangs shows only as `KT-TIMEOUT`. Print a line before and after each step so the output shows where it stopped.

## Iterate

Run the reference first and save its output: the unchanged project, or the kernel's own implementation of what the work replaces. A failure there too is not new; say so and don't spend the task on it unless it is the task. Test each part with one short run on one kernel as soon as it builds, and run every kernel once the parts work.

When something fails, find the cause before changing anything to make it pass. Reproduce it with the smallest check that still fails (one behaviour, one kernel) and iterate on that, not on the full suite. A load failure on one kernel may come from how it was built, so check its config and BTF (`kt-kernel get --need`) before blaming the work or the kernel. Never weaken or remove a test of behaviour the user asked for. Run the tests most likely to fail first. Run the full suite on every target after the last edit, and keep the tests, with their output in `.kernel-truth/runs/`.

After three rounds of fixes that don't converge, or when a time limit the user gave is reached, stop and report what is open, with the smallest failing check and what it shows.

## Memory

Run one VM at a time, and set `-m` lower when the host is busy. Keep downloads, builds and images on disk: `/tmp` is often in RAM.

## Without the scripts

Without `kt-kernel`, take an installed `/usr/lib/modules/*/vmlinuz` or `/boot/vmlinuz-*`, or a package: Ubuntu's mainline builds at `https://kernel.ubuntu.com/mainline/vX.Y/` (`amd64/linux-image-unsigned`, and `linux-modules` for modules and config), or the distribution's archive. Unpack a .deb with `ar x FILE.deb && tar -xf data.tar*`.

Without `kt-vm`, make a directory with a static test program as `init` (it mounts what it needs, prints `uname -r`, runs the test, then calls `sync()` and `reboot(RB_POWER_OFF)`) and empty `proc`, `sys` and `dev`. Pack and boot:

```
(cd root && find . -print0 | cpio --null -H newc -o --quiet) > test.cpio
timeout 120 qemu-system-x86_64 -accel kvm -cpu host -m 1024 -smp 2 -nographic -no-reboot \
  -kernel VMLINUZ -initrd test.cpio -append 'console=ttyS0 panic=-1' </dev/null
```

Without `/dev/kvm`, use `-accel tcg` and leave out `-cpu host`. On another architecture use its `qemu-system-ARCH`, console and kernel. Boot text can share a line with the first output, so don't anchor searches of it at line starts.
