# kernel-truth

A Claude Code plugin that makes the agent check Linux kernel facts in the kernel's source and test its code on real kernels in QEMU, without root.

Coding agents get kernel facts wrong in ways that compile, pass the tests on your machine and break somewhere else: which version added a flag, what a syscall does with an O_PATH fd, which kernels send an event at all. They rarely test on another kernel, because that seems to need root, a VM image and an afternoon. This plugin gives the agent scripts that do it in a few minutes, and a workflow that has it use them.

## An example

[systemd#44089](https://github.com/systemd/systemd/pull/44089) moved udevd's device watch from inotify to fanotify. Given the same request, Sonnet 5.5 on its own got a kernel fact wrong in three runs out of three, a different fact each time:

- It marked devices with an O_PATH fd and a NULL path. `fanotify_mark()` rejects that with EBADF, so no disk was ever watched.
- It opened `/dev` with O_PATH as the mount fd for `open_by_handle_at()`, which also gives EBADF. Its own startup check hit that and quietly fell back to inotify.
- It used a classic fanotify group, which accepts marks on device nodes but never reports events for them.

All three built cleanly. With this plugin, all six runs passed, and each booted four to seven kernels between 5.10 and 7.3 while it worked. From one run's notes:

```
C3. fanotify_mark(fd, NULL) with an O_PATH fd fails EBADF (RUN, all 3); open_by_handle_at
    with an O_PATH mount fd fails EBADF (RUN). => code uses /proc/self/fd/N path for marks
    (RUN: unit test) and an O_RDONLY mount fd for decoding.
```

## Results

Five tasks taken from merged pull requests in netlink, io_uring, ZFS, strace and systemd. Each was run three times as is, three times with one added sentence ("Before writing any claim about kernel behaviour, check it against the Linux kernel source instead of relying on memory."), and three times with the plugin, then graded by a test that boots several kernels. Sonnet 5.5, medium effort, a fresh session per run.

| Task | As is | With the sentence | With the plugin |
|---|---|---|---|
| netlink GRE fields | 1 of 3 | 2 of 3 | 3 of 3 |
| io_uring fixed buffers | 3 of 3 | 3 of 3 | 3 of 3 |
| ZFS snapshot birth time | 3 of 3 | 3 of 3 | 3 of 3 |
| systemd fanotify watch | 0 of 3 | 2 of 3 | 3 of 3 |
| strace argument poking | 0 of 3 | 0 of 3 | 0 of 3 |
| Mean cost per run | $0.47 | $0.71 | $1.54 |
| Mean time per run | 3.2 min | 5.4 min | 17.3 min |

A second set of 15 plugin runs, installed the way a user would install it, came out the same: 3, 3, 3, 3 and 0 passes, at $1.55 and 16.7 minutes per run.

Some caveats:

- Five tasks is a small sample, and two of them don't separate the arms at all.
- The systemd and strace tasks were kept because one as-is screening run got a kernel fact wrong. Three other tasks drawn the same way were dropped. That favours the plugin on those two.
- The one sentence alone recovers much of the gain. The plugin adds reliability and the tests, at about three times the cost of the as-is run.
- No arm passes strace. The plugin's runs were the only ones that kept older kernels working (3 of 6 did), but none handled socketcall, whose real arguments live in user memory rather than registers.

The tasks, graders, every run and the failures are in [kernel-truth-eval](https://github.com/ramos-99/kernel-truth-eval).

## Development cases

The skill was developed on four BPF tasks, and each draft was changed after seeing how it did on them. So these show what the skill can do, not how often it does it. Each is one run of an older draft, not v1.0.0.

- [bpftrace#5386](https://github.com/bpftrace/bpftrace/pull/5386), open-coded iterators in bpftrace: as is and with the sentence, the verifier rejects the code from v6.7 on, and neither run ever loaded it. Draft 6 passed on all six kernels from v6.6 to v7.3.
- [scx#3800](https://github.com/sched-ext/scx/pull/3800), scx_cidland as an EEVDF port: as is, it loads but wakeup preemption and long `sched_runtime` requests don't work. With the sentence, the verifier rejects it. Drafts 3 and 4 passed. Drafts 7 and 8 failed `sched_runtime`.
- tetragon passes in every arm, and kubearmor fails in every arm on an audit check the prompt doesn't spell out.

Every draft's results are in [skill-versions.md](https://github.com/ramos-99/kernel-truth-eval/blob/main/evals/skill-versions.md).

## Install

In Claude Code:

```
/plugin marketplace add ramos-99/kernel-truth
/plugin install kernel-truth@kernel-truth
```

From a terminal, the same is `claude plugin marketplace add ramos-99/kernel-truth`, then `claude plugin install kernel-truth@kernel-truth`. Since Claude Code 2.1.275, `/plugin install kernel-truth --marketplace ramos-99/kernel-truth` does both in one step (from a terminal, `claude plugin install` takes `--marketplace` since 2.1.292). To try it from a clone for one session, start Claude Code with `claude --plugin-dir path/to/kernel-truth`.

It needs curl, and for VM tests `qemu-system-x86_64`, cpio, e2fsprogs and a C compiler with a static libc. It uses KVM when `/dev/kvm` is usable and slower emulation otherwise. Guests are x86_64 only. Nothing needs root.

A kernel with its modules takes up to about 1 GB of disk. The kernel and VM caches are each capped at 3 GB by default, and the agent tells you the download size before it fetches anything.

## How it works

The skill turns on for work that depends on kernel behaviour: kernel code, modules, BPF, and userspace that uses syscalls, netlink, io_uring, cgroups, procfs and the like. The agent then:

1. lists the claims its work rests on, including ones it never wrote down, and the kernels the work has to cover,
2. checks each claim in the source of those kernels,
3. tests on those kernels in VMs, making each test fail once on purpose,
4. has a reviewer agent that didn't write the code go over it before the final answer.

It keeps notes in `.kernel-truth/` in the project. A Stop hook holds back the final answer once if the claims list, a saved VM run or the review is missing.

Three scripts do the slow parts, and they work without Claude too:

- `kt-src` reads, greps and diffs kernel source at any tag without a clone, and finds the first release where a pattern appears. It also reads iproute2, libbpf, bpftool and Debian's patched kernels.
- `kt-kernel` fetches a kernel with its config and modules from mainline (kernel.ubuntu.com), Arch, Debian, Ubuntu or Fedora, and can check that the config options a test needs are set.
- `kt-vm` boots a kernel in QEMU with a root filesystem made from your own binaries, runs a command as root inside it as an ordinary user, and powers off. Several `-k` run it on each kernel in turn.

They live in [skills/kernel-truth/scripts](skills/kernel-truth/scripts/). Run each with `-h`. With that directory on your PATH, this boots mainline 5.10 and your running kernel and prints each one's release:

```
kt-vm -k "$(kt-kernel get mainline:5.10 | tail -1)" -k host -- 'uname -r'
```

## Limits

- x86_64 guests only, so a bug that only shows on arm64 or MIPS won't be caught.
- The agent tests the paths it thinks of. It can still miss a way the kernel reads data, as with strace and socketcall.
- Runs get slower and more expensive, mostly from the testing. For a one-line change that's often more than you want.

## Contributing

The most useful thing you can send is a case where an agent got a kernel fact wrong, with or without this plugin: the task, what it wrote, and what the kernel really does. Open an issue. The results above need more of them than anything else.

Bug reports on the scripts are welcome too, especially for distributions or kernels that `kt-kernel` can't fetch.

## Related

- [low-level-dev-skills](https://github.com/mohitmishra786/low-level-dev-skills) has reference skills for kernel development, QEMU and eBPF, which work alongside this one.
- [virtme-ng](https://github.com/arighi/virtme-ng) boots a kernel you built with your host's filesystem, if you'd rather do this by hand.

## License

MIT
