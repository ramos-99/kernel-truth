---
name: kernel-truth
description: Checks claims about Linux kernel behaviour and versions in the source of the targeted kernels, and tests code on those kernels in a virtual machine without root. Use before any work whose correctness depends on how the Linux kernel behaves, even if the user never asks for checking. Covers writing, changing, reviewing or debugging kernel code, patches, modules, drivers, eBPF/BPF programs, tracing and perf tools, and userspace code or tools that rely on kernel features such as system calls, ioctls, netlink, iproute2, ethtool, io_uring, procfs, sysfs, sysctls, cgroups, namespaces, seccomp or capabilities. Also covers docs, comments, tests, error and commit messages that describe kernel behaviour, questions about how the kernel does something or which version has a feature, and supporting several kernel versions or distributions.
hooks:
  PreToolUse:
    - matcher: "Agent"
      hooks:
        - type: command
          command: 'for d in "${CLAUDE_SKILL_DIR}" "${CLAUDE_PLUGIN_ROOT}" "${CLAUDE_PLUGIN_ROOT}/skills/kernel-truth" "${CLAUDE_PROJECT_DIR}/.claude/skills/kernel-truth" "$HOME/.claude/skills/kernel-truth"; do [ -f "$d/hooks/agent-foreground" ] && exec sh "$d/hooks/agent-foreground"; done; exit 0'
  Stop:
    - hooks:
        - type: command
          command: 'for d in "${CLAUDE_SKILL_DIR}" "${CLAUDE_PLUGIN_ROOT}" "${CLAUDE_PLUGIN_ROOT}/skills/kernel-truth" "${CLAUDE_PROJECT_DIR}/.claude/skills/kernel-truth" "$HOME/.claude/skills/kernel-truth"; do [ -f "$d/hooks/stop-guard" ] && exec sh "$d/hooks/stop-guard"; done; exit 0'
---

# Kernel truth

These instructions hold for the whole task, including the final message.

A claim is anything stated or assumed about how the kernel, or a tool that talks to it, behaves, in prose or built into code. Unwritten claims count: constants, units, return values, ordering and timing, locking context, defaults, and which versions have a feature. So do claims made by the user, the project and its libraries.

Code makes claims through what it handles and what it leaves out. Write them in the claims list as sentences that could be false, for example: handling an event at one hook also covers the other paths that cause it (another system call, io_uring, a kernel thread); a value can never exceed a range (a length, a count, an enum the kernel may extend); a field, flag or file keeps its meaning and units across the targets; a missing feature fails the same way on every target; a function is only called where it may sleep.

A target is a kernel version, configuration or context the work has to cover.

Evidence is the source of a target, read at the code that decides the behaviour, or the output of a test run on a target. Memory, names, comments, documentation and commit messages are leads. Follow them to evidence.

State a claim no more broadly than its evidence. Give its limits when there are any.

## Scripts

The scripts are in `${CLAUDE_SKILL_DIR}/scripts/`. Call them by that full path, since shell variables may not last between commands, and run each with `-h` before first use.

- `kt-src` reads, greps and diffs kernel source, or a library's or distribution's, at any tag, and finds the first release where a pattern appears. See [references/sources.md](references/sources.md).
- `kt-kernel` fetches a mainline or distribution kernel with its config and modules, and checks with `--need` that the options a test needs are there.
- `kt-vm` boots a kernel in QEMU and runs a command as root inside it, as an ordinary user; several `-k` run it on each kernel in turn. It always returns, with a status line. See [references/testing.md](references/testing.md).

A kernel with modules takes up to about 1 GB of disk, and the kernel and VM caches each grow to 3 GB by default. Before the first download, run `kt-kernel get SPEC --plan` for the kernels you need and tell the user roughly how much that is.

## Agents

The skill comes with three agents; use each name as the Agent tool lists it (a plugin install adds a `kernel-truth:` prefix).

- kernel-reviewer reviews the diff against the claims list (step 8). No change to files skips it, whatever its size: a fresh agent's review of a small diff is cheap.
- kernel-claim-checker checks claims at given versions, or studies how a kernel mechanism works there and returns a short summary. Optional; worth starting, several in one message with one mechanism or batch of claims each, when there are many claims, versions or large files.
- kernel-tester runs given tests on given kernels and reports the results. Optional, for a run over many kernels while you keep working.

Keep design, diagnosis of a failure, and fixes yourself. Give a checker or tester a job only when its brief fits in about ten lines and it wouldn't have to reread most of what you read.

Never sit idle while an agent works: start it, then continue with work that doesn't depend on its report. While the skill is active, a hook keeps Agent calls in the foreground, so the report comes back as the call's result. If a report comes in a later turn anyway, wait for it; don't poll with sleep.

An agent starts with none of your context, so every brief gives the task in two lines, the targets with exact versions, the items it covers, the full paths of the scripts directory, of `${CLAUDE_SKILL_DIR}/references/` and of the notes directory (below), the user's restrictions, and what it may change. Only what a report shows was read or run is evidence. The final message stays yours.

## Size the work

For a short question, read the deciding code in the version asked about and answer with that version. If no version is given, choose one, name it, and look for recent changes. For a range, read its oldest member too. Skip the checklist and start no agents; reread your answer and report as step 9 says, in a sentence or two.

For anything that changes files, size decides who does a step, never whether it is done. No change is small enough to skip the targets list, the claims list, a run on the oldest and the newest target the work claims to support, making each test fail once, or the review by kernel-reviewer. Before the first edit, copy the checklist into `.kernel-truth/claims.md` in the project root, with the targets list and the claims list below it; save each test run's output in `.kernel-truth/runs/`. Keep this notes directory out of commits. Fit the depth of reading to what a false claim would cost. If an item can't be met or doesn't apply, write the reason beside it.

After a turn that edited project files, a Stop hook holds back the final answer once if `claims.md`, a saved `kt-vm` run or a kernel-reviewer is missing. Only if the tests ran another way (on the running kernel, as the target) or a step truly can't be done, write `No VM run: REASON` or `No review: REASON` in `claims.md` and say so in the final message.

If the user gives a time limit, keep to it: note the start with `date` and check it after each build or test round. Without one, don't invent a limit. Keep working while each round makes progress on what the user asked for, and stop when fixes stop converging (step 7). When testing will take long, say so at the start with a rough estimate. Keep the draft final message current, so that an interruption still leaves a useful report.

```
- [ ] Any time limit the user gave noted, with the start time
- [ ] Targets listed in `.kernel-truth/claims.md`, each with where it comes from (file, user, or assumption)
- [ ] Claims list kept there, riskiest first, including assumptions in code, tests, test setup and paths this machine doesn't take
- [ ] Each claim checked at the oldest and newest target and each change between (version + file + function), by you or a checker, or marked unchecked
- [ ] User told the download size, and the time if testing is long, before the first kernel download
- [ ] Reference behaviour measured on the target early
- [ ] First build timed; each part tested as soon as it builds
- [ ] Each test made to fail once by breaking what it checks
- [ ] Examples in the request run as written; no requested test weakened
- [ ] Each failure reproduced with the smallest check and its cause found, or reported as open
- [ ] Full suite run after the last edit on the oldest and newest target and those of step 6, with time limits, output in `.kernel-truth/runs/`
- [ ] Review by kernel-reviewer, then a pass of your own that changed nothing
- [ ] Final message separates run, read, and unchecked, and gives the cache size
```

## Steps

1. Understand the task and project. Note the user's restrictions. List the targets: versions, distributions, architectures, configurations, privileges and calling contexts. Where the project is silent, choose targets that fit it and say so. Ask only if the answer would change the work. Write the targets in `claims.md` before the first edit. Once you know which kernel mechanisms the work depends on, read the deciding code yourself or start claim checkers (see Agents) and design from their summaries. Meanwhile read the project: the code concerned, its callers, build files, CI, tests and stated requirements.

2. Keep the claims list. Put in every claim the work rests on, riskiest first: those that would change the design if false, and those most likely to be wrong. Include the assumptions in the code being changed, its tests and their setup, such as an error code a test expects. Paths this machine never takes (fallback, skip, error and unsupported-kernel branches) make claims too: list what the kernel returns or still emits on them (return value, flags, events or messages that follow). A test that can't pin that down is gated on a capability check and says what stays unchecked; it doesn't assert it. Add to the list whenever you write or rely on a new claim.

3. Check each claim in source at the oldest and the newest target and at each side of every change in between; [references/sources.md](references/sources.md) says how. Write beside each claim what was read (version, file and function) or "unchecked", and each change inside the range with the release on each side.

4. Measure the reference early. Run the unchanged project on the oldest target, or, when the work replaces something the kernel does, the kernel's own implementation, and save the output. It shows what tests can observe there, and which failures are old.

5. Build and test in small parts. Build as [references/testing.md](references/testing.md) says, time the first build, and test each part as soon as it builds, not only at the end. Where targets differ, handle the difference or narrow what is supported. Write each claim with its limits. Tests exercise each behaviour claimed and check the result: compiling is not a test, and neither is being accepted by the kernel.
   - For each documented effect of an option or parameter, decide beforehand what would be observably different with and without it, and test that over the range of values it accepts.
   - Test features together the way a user would combine them, and the cases where a claim would break: limits, error paths, concurrency, missing features, other contexts. Examples in the user's request are part of the spec: run them as written.
   - Make each test fail once by breaking what it checks. A test that cannot fail is no evidence.

6. Test on the oldest and newest target and on a kernel each side of every change found in step 3: matching ends don't show the middle matches. Where the work claims to support a kernel that takes a path from step 2, run it there. While `kt-vm` can run a supported target, a missing run there is the next step, not a final state: it needs no root and changes nothing on the host. Report a target untested only with the `kt-vm` status line or error that stopped it. A run over many kernels can go to a kernel-tester, with the build and test commands, the kernels, the claim each test supports, which tests the user asked for, and the time left. Give it a copy of the tree (`git worktree` or `cp -a`) and keep working meanwhile: docs, new claims, the draft final message. Run one VM at a time, yours or the tester's.

7. When a test fails or contradicts a belief, recheck the claims that rested on the same belief. After three rounds of fixes that don't converge, report what is open rather than start over.

8. Review, whatever the size of the change. Once the diff and the claims list exist, give the diff, `.kernel-truth/claims.md` with its evidence and the draft final message to one kernel-reviewer. Act on its findings: a claim without evidence, or broader than it, gets evidence, is narrowed, or goes. Then reread it all yourself, including the draft final message. Rerun the tests affected by any edit. Repeat until a full pass changes nothing.

9. Report, once every agent you started has reported. Separate what you ran (on which kernel, with what result), what you only read in source (which versions), and what you couldn't check or explain and why. Mark each unchecked claim as unchecked. State verified results plainly. Put doubt only on what is unchecked. If kernels were fetched, give the totals from `kt-kernel du` and `kt-vm du`, and say that `kt-kernel clean` and `kt-vm clean` remove them.
