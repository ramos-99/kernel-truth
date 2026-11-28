---
name: kernel-truth
description: Checks claims about Linux kernel behaviour and versions in the source of the targeted kernels, and tests code on those kernels in a virtual machine without root. Use before any work whose correctness depends on how the Linux kernel behaves, even if the user never asks for checking. Covers writing, changing, reviewing or debugging kernel code, patches, modules, drivers, eBPF/BPF programs, tracing and perf tools, and userspace code or tools that rely on kernel features such as system calls, ioctls, netlink, iproute2, ethtool, io_uring, procfs, sysfs, sysctls, cgroups, namespaces, seccomp or capabilities. Also covers docs, comments, tests, error and commit messages that describe kernel behaviour, questions about how the kernel does something or which version has a feature, and supporting several kernel versions or distributions.
---

# Kernel truth

These instructions hold for the whole task, including the final message.

A claim is anything stated or assumed about how the kernel, or a tool that talks to it, behaves, in prose or built into code. Unwritten claims count: constants, units, return values, ordering and timing, locking context, defaults, and which versions have a feature. So do claims made by the user, the project and its libraries.

A target is a kernel version, configuration or context the work has to cover.

Evidence is the source of a target, read at the code that decides the behaviour, or the output of a test run on a target. Memory, names, comments, documentation and commit messages are leads. Follow them to evidence.

State a claim no more broadly than its evidence. Give its limits when there are any.

## Scripts

The skill has three scripts in its `scripts/` directory. When the skill loads, Claude Code shows its base directory; call the scripts by full path from there, for example `BASE/scripts/kt-src`, since shell variables may not last between commands. Run each with `-h` before first use.

- `kt-src` reads, greps and diffs kernel source (or iproute2, libbpf, bpftool, Debian's patched kernel, any GitHub or cgit repository) at any tag, and finds the first release where a pattern appears. See [references/sources.md](references/sources.md).
- `kt-kernel` fetches a mainline, Arch, Debian, Ubuntu or Fedora kernel with its config and modules, and checks with `--need` that the options and BTF functions a test needs are there.
- `kt-vm` boots a kernel in QEMU and runs a command as root inside it, as an ordinary user. It always returns, with a status line. See [references/testing.md](references/testing.md).

Testing in a virtual machine needs no root and no change to the host. Run `kt-vm` before writing that something can't be tested.

## Size the work

For a short question, read the deciding code in the version asked about and answer with that version. If no version is given, choose one, name it, and look for recent changes. If the answer covers a range, read its oldest member too. Skip the checklist. Steps 7 and 8 still apply, in a sentence or two.

For anything that changes files, copy the checklist and work through the steps. Fit the depth to what a false claim would cost. If an item can't be met or doesn't apply, write the reason beside it.

```
- [ ] Targets listed, each with where it comes from (file, user, or assumption)
- [ ] Claims list kept, including assumptions in code, tests and test setup
- [ ] Each claim checked at the oldest and newest target (version + file + function), or marked unchecked
- [ ] Code, docs and draft final message finished before testing
- [ ] Unchanged project run once on the target
- [ ] Saved output for each behaviour claimed, with the kernel it ran on, and of the test failing when it is broken
- [ ] Examples in the request run as written; no requested test weakened
- [ ] Each failure reproduced with the smallest check and its cause found
- [ ] Full suite run after the last edit, every run with a time limit
- [ ] Review pass over every changed file and the draft message that changed nothing
- [ ] Final message separates run, read, and unchecked
```

## Steps

1. Understand the task and project. Read the code concerned, its callers, build files, CI, packaging, tests and stated requirements. Note the user's restrictions. List the targets: versions, distributions, architectures, configurations, privileges and calling contexts. Where the project is silent, choose targets that fit it and say so. Ask only if the answer would change the work.

2. Start the claims list. Put in every claim the work rests on, those that would change the design if false first. Include the assumptions in the code being changed, its tests and their setup: a flag assumed to exist, a procfs file assumed to be there, an error code a test expects. Add to the list whenever you write or rely on a new claim.

3. Check each claim in source at the oldest and the newest target, with `kt-src`; see [references/sources.md](references/sources.md).
   - Follow each claim to the deciding code, through wrappers, callbacks, configuration branches and architecture overrides. For return values, read every path that sets them. For context and locking, read the callers.
   - Matching ends do not show that the middle matches. Look for changes in between with `kt-src diff` or `kt-src first`.
   - A point release can differ from the .0 release of its series in interfaces as well as fixes. "Works on X.Y" needs the X.Y.Z it was checked on.
   - For a distribution kernel, read what the distribution ships and the oldest package it shipped. Both can differ from upstream.
   - For a claim made by a library or tool, read the version the project uses.
   - Write beside each claim what you read: version, file and function, or "unchecked".

4. Deliver first. Finish the code, the docs, the tests and a draft of the final message before testing, so that problems are found together in one pass. Where targets differ, handle the difference or narrow what is supported. Write each claim with its limits.

5. Test on the targets, oldest first, then newest. Read [references/testing.md](references/testing.md) first.
   - Compiling is not a test, and neither is being accepted by the kernel. Exercise each behaviour claimed and check the result.
   - Give every run a time limit. `kt-vm` prints output only when the guest exits, so keep its `-t` well below your own tool timeout.
   - Run the unchanged project once on the target before chasing a failure, to learn whether it is new.
   - For each documented effect of an option or parameter, decide beforehand what would be observably different with and without it, and measure that over the range of values it accepts.
   - Test features together the way a user would combine them, and the cases where a claim would break: limits, error paths, concurrency, missing features, other contexts. Examples in the user's request are part of the spec: run them as written.
   - Make each test fail once by breaking what it checks. A test that cannot fail is no evidence.

6. When something fails or contradicts a belief, find the cause before changing anything to make it pass. Reproduce it with the smallest check that still fails, such as only loading the program or one behaviour, and iterate on that. A load failure on one kernel may come from how that kernel was built, so check its config and BTF (`kt-kernel get --need`) before blaming the work or the kernel. Never weaken or remove a test of behaviour the user asked for to make it pass. Recheck the other claims that rested on the same belief. Run the full suite at the end.

7. Review. Reread everything you wrote: code, comments, docs, test names, error messages, commit messages and the draft final message. For each claim, point to its entry in the claims list. If it has no evidence, or is broader than it, get evidence, narrow the claim, or delete it. Rerun the tests affected by any edit. Repeat until a full pass changes nothing.

8. Report. Separate what you ran (on which kernel, with what result), what you only read in source (which versions), and what you couldn't check or explain and why. Mark each unchecked claim as unchecked. State verified results plainly. Put doubt only on what is unchecked.
