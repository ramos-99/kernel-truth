# Sources

## Check a claim

- Follow each claim to the deciding code, through wrappers, callbacks, configuration branches and architecture overrides. For return values, read every path that sets them, including those taken when a feature is missing or fails, and what still follows them. For context and locking, read the callers.
- Read it at the oldest and the newest target. Matching ends do not show that the middle matches: look for changes in between with `kt-src diff` or `kt-src first`, and note each check, limit or interface that appeared, changed or was relaxed inside the range, with the release on each side.
- A point release can differ from the .0 release of its series in interfaces as well as fixes. "Works on X.Y" needs the X.Y.Z it was checked on.
- For a distribution kernel, read what the distribution ships and the oldest package it shipped. Both can differ from upstream.
- For a claim made by a library or tool, read the version the project uses.

## kt-src

`kt-src` caches what it fetches, so checking a claim at two versions takes seconds. The first output line names the repository, the ref and the URL; cite that.

```
kt-src grep v5.15 'IORING_OP_READV' include/uapi/linux/io_uring.h
kt-src cat v6.6.163 net/sched/sch_netem.c
kt-src diff v5.15 v6.12 net/sched/sch_netem.c
kt-src first 'PATTERN' PATH
kt-src first -s 6.6 'PATTERN' PATH
kt-src -r iproute2 grep v6.1.0 'netem' tc/q_netem.c
kt-src -r debian tags 6.1
```

`first` bisects release tags and assumes the change happened once; it says so in its output, and it prints the tag before the answer, which with the answer gives the two kernels to test on either side of the change. `-v` finds where a pattern disappears, which is also how a file move shows up. `-s X.Y` searches the stable releases of one series, for backports.

The exit code separates "not there" from "couldn't ask": 1 no match, 3 not present at that ref, 4 unknown ref, 5 network or server failure. Never read 5 as absence.

Debian's source at sources.debian.org can lag the newest package: check `kt-src -r debian tags X.Y` and, if the shipped version is missing, read the nearest and say which one you read.

## Local

- An existing kernel clone: confirm that it has the target's tag and read at that tag.
- For the running kernel's configuration, `/proc/config.gz` depends on the kernel's options, and `/boot/config-$(uname -r)` doesn't exist on every distribution.
- Installed headers, and `/sys/kernel/btf/vmlinux` for types and signatures as built. Both show declarations, not behaviour.

## History

For commit history, blame, or "which commit changed this", use a clone. `git clone --bare --filter=blob:none https://github.com/torvalds/linux.git` took about 2 GB and 2 minutes on one machine, and fetches file contents on demand; without `--bare` the checkout fetches every file, and git.kernel.org ignores the filter. For one version without history, `git clone --depth 1 --no-checkout --branch vX.Y URL` took 244 MB; read with `git show TAG:PATH`.

First release with a commit: `git tag --contains COMMIT | grep -E '^v[0-9]+\.[0-9]+$' | sort -V | head -1`. Without `sort -V` the order is alphabetical. `git describe COMMIT` names the nearest earlier tag, which does not contain it.

Stable branches, which the mainline repository lacks, carry backports as separate commits that cite the original hash. In the full clone, `git fetch --filter=blob:none https://github.com/gregkh/linux.git linux-X.Y.y:linux-X.Y.y`, then `git log linux-X.Y.y --grep=HASH`, and `git tag --contains` on the backport for the stable release.

## Distributions

Distributions patch and backport, and the version number doesn't show it.

- Debian: `kt-src -r debian`, files with Debian's patches applied.
- Ubuntu: versions per series from `kt-src -r ubuntu:SERIES tags`. git.launchpad.net answers 403 to plain file requests, so clone the tag of the package: `git clone --depth 1 --no-checkout --branch TAG https://git.launchpad.net/~ubuntu-kernel/ubuntu/+source/linux/+git/SERIES`. Hardware-enablement kernels are separate source packages.
- Fedora: dist-git has the spec, the patches and a `sources` file with the tarball's hash, but no kernel C files, and the branch head can be ahead of what shipped. Spec: `https://src.fedoraproject.org/rpms/kernel/raw/BRANCH/f/kernel.spec`. Tarball: `https://src.fedoraproject.org/repo/pkgs/rpms/kernel/FILE/sha512/HASH/FILE`.
- CentOS Stream: tags at `https://gitlab.com/redhat/centos-stream/src/kernel/centos-stream-9/-/tags?format=atom`, files at `https://gitlab.com/redhat/centos-stream/src/kernel/centos-stream-9/-/raw/TAG/PATH`. centos-stream-10 exists too.
- Arch: `https://gitlab.archlinux.org/archlinux/packaging/packages/linux` names an upstream tag plus a patch file released at github.com/archlinux/linux. Read upstream at that tag and check the patch.

If the distribution's source can't be reached, upstream at the same version is a lead. Say that the shipped source was not read.

## Libraries and tools

Error texts often come from libraries and tools and not from the kernel. Read their own repository at the release the project uses: `kt-src -r libbpf`, `-r bpftool`, `-r iproute2`, or `-r` with a GitHub or cgit URL.

## Without kt-src

If `kt-src` can't run, fetch single files with curl:

- `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/PATH?h=REF`, where REF is a tag or `linux-X.Y.y`. Add `/` after a directory for a listing.
- `https://raw.githubusercontent.com/torvalds/linux/vX.Y/PATH`, or `gregkh/linux` for stable tags. It answers 429 after a few dozen requests.

git.kernel.org answers plain curl; with a browser User-Agent it can return a bot-check page with status 200. Check that each fetched file starts like the expected file and has a plausible size before reading anything into it, or into a search that finds nothing. With no network, use the local sources and leave the rest unchecked.
