# kernel-truth

A Claude Code skill for work that touches the Linux kernel: kernel code, modules, BPF, and userspace that depends on kernel features (iproute2, netlink, cgroups, namespaces, io_uring, procfs, sysfs).

Coding agents often get kernel facts wrong: which version added an interface, what a hook returns, what the verifier accepts. They also rarely test, because testing seems to need root or another kernel. The skill makes the agent check each claim in the kernel source at the versions that matter, and test on those kernels in a VM. Three scripts do the slow parts: `kt-src` reads kernel source at any version, `kt-kernel` fetches a kernel image with its config and modules, and `kt-vm` runs a command as root on that kernel in QEMU, as an ordinary user.

The skill hands separable work to three agents: claim checkers that read source at given versions, a tester that runs tests on given kernels and reports, and a reviewer that didn't write the code. While the skill is active, a hook runs every Agent call in the foreground, so reports aren't lost; it allows those calls without a permission prompt. A Stop hook holds back the final answer once when a turn edited project files but the notes the skill keeps in `.kernel-truth/` lack the claims list or a saved VM run, or no reviewer was started.

## Install

As a Claude Code plugin:

```
claude plugin marketplace add ramos-99/kernel-truth
claude plugin install kernel-truth@kernel-truth
```

On Claude Code 2.1.275 or later, `/plugin install kernel-truth --marketplace ramos-99/kernel-truth` does both in one step. To try it from a clone for one session: `claude --plugin-dir path/to/kernel-truth`.

Needs curl, and for VM tests `qemu-system-x86_64`, cpio, e2fsprogs and a C compiler with a static libc (x86_64 guests only). Nothing needs root.

MIT licensed.

Not released yet. Evaluation: [kernel-truth-eval](https://github.com/ramos-99/kernel-truth-eval).
