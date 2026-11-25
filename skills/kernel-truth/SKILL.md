---
name: kernel-truth
description: Checks claims about Linux kernel behaviour against the source of the targeted kernel versions and tests code on those kernels. Use before any work whose correctness depends on how the Linux kernel behaves, even if the user never asks for checking. Covers writing, changing, reviewing or debugging kernel code, patches, modules, drivers, eBPF/BPF programs, tracing and perf tools, and userspace code that relies on system calls, ioctls, netlink, io_uring, procfs, sysfs, sysctls, cgroups, namespaces, seccomp or capabilities. Also covers docs, README text, code comments, tests, error messages and commit messages that describe kernel behaviour, questions about how the kernel does something (scheduling, memory, filesystems, networking, locking, security, tracing, devices), which kernel version has a feature, and supporting several kernel versions or distributions.
---

# Kernel truth

These instructions hold for the whole task, including the final message.

A claim is anything stated or assumed about how the kernel behaves, in prose or built into code. Unwritten claims count: constants, units, return values, ordering and timing, locking context, defaults, and which versions have a feature. So do claims made by the user, the project and its libraries.

A target is a kernel version, configuration or context the work has to cover.

Evidence is the source of a target, read at the code that decides the behaviour, or the output of a test run on a target. Memory, names, comments, documentation and commit messages are leads. Follow them to evidence.

State a claim no more broadly than its evidence. Give its limits when there are any.

## Size the work

For a short question, read the deciding code in the version asked about (references/sources.md says where to get it) and answer with that version. If no version is given, choose one, name it, and look for recent changes. If the answer covers a range, read its oldest member too. Skip the checklist. Steps 7 and 8 still apply, in a sentence or two.

For anything that changes files, copy the checklist and work through the steps. Fit the depth to what a false claim would cost. If an item can't be met or doesn't apply, write the reason beside it.

```
- [ ] Targets listed, each with where it comes from (file, user, or assumption)
- [ ] Claims listed, each with version (X.Y.Z or package) + file + function, test output, or "unchecked"
- [ ] Oldest and newest target read for each claim, including the oldest package shipped; changes in between searched, result noted
- [ ] For each documented effect: the observable difference decided before testing
- [ ] Saved test output for each behaviour claimed, showing the kernel it ran on, oldest supported version first
- [ ] Saved output of the test failing when the behaviour is broken or absent
- [ ] Features tested in combination; examples in the request and docs run as written
- [ ] Each failure or surprise: cause isolated, claims on the same belief rechecked
- [ ] Review pass over every changed file and the draft message that changed nothing
- [ ] Test output newer than the last edit to what it tests
- [ ] Final message separates run, read, and unchecked
```

## Steps

1. Understand the task and project. Read the code concerned, its callers, build files, CI, packaging, tests and stated requirements. Note the user's restrictions. List the targets: versions, distributions, architectures, configurations, privileges and calling contexts. Where the project is silent, choose targets that fit it and say so. Ask only if the answer would change the work.

2. List the claims the work rests on. Start with those that would change the design if false.

3. Gather evidence. Read [references/sources.md](references/sources.md) first.
   - Follow each claim to the deciding code, through wrappers, callbacks, configuration branches and architecture overrides. For return values, read every path that sets them. For context and locking, read the callers.
   - A claim about a range needs its oldest member read, not only the current one. Read the newest too, then look for changes in between. Matching ends do not show that the middle matches.
   - A point release can differ from the .0 release of its series in interfaces as well as fixes. "Works on X.Y" needs the X.Y.Z it was checked on.
   - For a distribution kernel, read what the distribution ships and the oldest package it shipped. Both can differ from upstream and from the branch easiest to find.
   - For a claim made by a library or tool, read the version the project uses.

4. Do the work. Where targets differ, handle the difference or narrow what is supported. Write each claim together with its limits.

5. Test on a target. Read [references/testing.md](references/testing.md) before choosing a method or deciding that testing is impossible.
   - Compiling is not a test, and neither is being accepted by the kernel. Exercise each behaviour claimed and check the result.
   - For each documented effect of an option or parameter, decide beforehand what would be observably different with and without it. Measure that, over the whole range of values it accepts, and compare with a reference whose behaviour is known.
   - Test features together the way a user would combine them, with the result used afterwards. Run the examples in the request and the docs as written.
   - Include the cases where a claim would break: limits, error paths, concurrency, missing features, other contexts.
   - Make the test fail once by breaking what it checks. A test that cannot fail is no evidence.
   - Test the oldest version the work claims to support first, then the newest, when you can run them.
   - If the obvious method is unavailable, look for what else the environment offers, within the user's restrictions.

6. When something fails or contradicts a belief, find the cause before changing anything to make it pass. Isolate it: reduce to the smallest case that still fails, and observe the intermediate state where the expected and actual behaviour part. A load or build failure on one kernel may come from how that kernel was built, so check the interface and options the work needs on that kernel before calling it the work's fault or the kernel's. Then list the other claims that rested on the belief and recheck each one.

7. Review. Reread everything you wrote: code, comments, docs, test names, error messages, commit messages and the draft final message. For each claim, point to its evidence. If there is none, or the claim is broader than it, get evidence, narrow the claim, or delete it. Rerun the tests affected by any edit. Repeat until a full pass changes nothing.

8. Report. Separate what you ran (on which kernel, with what result), what you only read in source (which versions), and what you couldn't check or explain and why. State verified results plainly. Put doubt only on what is unchecked.
