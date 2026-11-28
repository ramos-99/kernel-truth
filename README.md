# kernel-truth

A Claude Code skill for work that touches the Linux kernel: kernel code, modules, BPF, and userspace that depends on kernel features (iproute2, netlink, cgroups, namespaces, io_uring, procfs, sysfs).

Coding agents often get kernel facts wrong: which version added an interface, what a hook returns, what the verifier accepts. They also rarely test, because testing seems to need root or another kernel. The skill makes the agent check each claim in the kernel source at the versions that matter, and test on those kernels in a VM. Three scripts do the slow parts: `kt-src` reads kernel source at any version, `kt-kernel` fetches a kernel image with its config and modules, and `kt-vm` runs a command as root on that kernel in QEMU, as an ordinary user.

Not released yet. Evaluation: [kernel-truth-eval](https://github.com/ramos-99/kernel-truth-eval).
