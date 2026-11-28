# Sources

## kt-src

`kt-src` fetches files at a tag, branch or commit and caches them, so checking a claim at two versions costs a few seconds. The first output line names the repository, the ref and the URL; cite that.

```
kt-src grep v5.15 'BPF_PROG_TYPE_SYSCALL' include/uapi/linux/bpf.h
kt-src cat v6.6.163 kernel/bpf/helpers.c
kt-src ls v6.12 net/sched/
kt-src diff v5.15 v6.12 net/sched/sch_netem.c
kt-src first 'bpf_task_acquire' kernel/bpf/helpers.c
kt-src first -s 6.6 'PATTERN' PATH
kt-src tags 6.6
kt-src -r iproute2 grep v6.1.0 'netem' tc/q_netem.c
kt-src -r debian tags 6.1
kt-src -r https://git.kernel.org/pub/scm/network/ethtool/ethtool.git tags
```

Use it per claim: grep or read the deciding code at the oldest target and at the newest, then `diff` the two, or `first` to find where it changed. `first` bisects release tags and assumes the change happened once; it says so in its output. `-v` finds where a pattern disappears, which is also how a file move shows up. `-s X.Y` searches the stable releases of one series, for backports.

The exit code separates "not there" from "couldn't ask": 1 no match, 3 not present at that ref, 4 unknown ref, 5 network or server failure. Never read 5 as absence.

Debian's source at sources.debian.org can lag the newest package: check `kt-src -r debian tags X.Y` and, if the shipped version is missing, read the nearest and say which one you read. Ubuntu trees give tags only (`-r ubuntu:SERIES tags`); for files, clone the tag as `kt-src` suggests.

## Local

- An existing kernel clone: confirm that it has the target's tag and read at that tag.
- `uname -r` for the running kernel. For its configuration, `/proc/config.gz` depends on the kernel's options, and `/boot/config-$(uname -r)` doesn't exist on every distribution.
- Installed headers, and `/sys/kernel/btf/vmlinux` for types and signatures as built. Both show declarations, not behaviour.

## History

`kt-src` reads files at tags. For commit history, blame, or "which commit changed this", use a clone. Sizes and times are from one machine.

- `git clone --bare --filter=blob:none https://github.com/torvalds/linux.git` took about 2 GB and 2 minutes, keeps full history and fetches file contents on demand. Without `--bare` the checkout then fetches every file. git.kernel.org ignores the filter.
- One version only: `git clone --depth 1 --no-checkout --branch vX.Y URL` took 244 MB and a bit over a minute. Read with `git show TAG:PATH`. A shallow clone has no history.

First release with a commit: `git tag --contains COMMIT | grep -E '^v[0-9]+\.[0-9]+$' | sort -V | head -1`. Unsorted output is alphabetical and gives the wrong release. `git describe COMMIT` names the nearest earlier tag, which does not contain it.

Stable branches carry backports as separate commits that cite the original hash. The mainline repository has no stable branches. In the full clone, `git fetch --filter=blob:none https://github.com/gregkh/linux.git linux-X.Y.y:linux-X.Y.y`, then `git log linux-X.Y.y --grep=HASH`, and `git tag --contains` on the backport for the stable release.

## Distributions

Distributions patch and backport, and the version number doesn't show it. For a distribution target, read the source of what it ships now and of the oldest package it shipped.

- Debian: `kt-src -r debian`, files with Debian's patches applied.
- Ubuntu: versions per series from `kt-src -r ubuntu:SERIES tags` or `https://api.launchpad.net/devel/ubuntu/+archive/primary?ws.op=getPublishedSources&source_name=linux&exact_match=true&status=Published&distro_series=/ubuntu/SERIES`. git.launchpad.net answers 403 to plain file requests, so clone the tag of the package: `git clone --depth 1 --no-checkout --branch TAG https://git.launchpad.net/~ubuntu-kernel/ubuntu/+source/linux/+git/SERIES`. Hardware-enablement kernels are separate source packages.
- Fedora: dist-git has the spec, the patches and a `sources` file with the tarball's hash, but no kernel C files, and the branch head can be ahead of what shipped. Spec: `https://src.fedoraproject.org/rpms/kernel/raw/BRANCH/f/kernel.spec`. Tarball: `https://src.fedoraproject.org/repo/pkgs/rpms/kernel/FILE/sha512/HASH/FILE`.
- CentOS Stream: tags at `https://gitlab.com/redhat/centos-stream/src/kernel/centos-stream-9/-/tags?format=atom`, files at `https://gitlab.com/redhat/centos-stream/src/kernel/centos-stream-9/-/raw/TAG/PATH`. centos-stream-10 exists too.
- Arch: `https://gitlab.archlinux.org/archlinux/packaging/packages/linux` names an upstream tag plus a patch file released at github.com/archlinux/linux. Read upstream at that tag and check the patch.

If the distribution's source can't be reached, upstream at the same version is a lead. Say that the shipped source was not read.

## Libraries and tools

Libraries and tools make kernel claims too, and error texts often come from them and not from the kernel. Read their own repository at the release the project uses: `kt-src -r libbpf`, `-r bpftool`, `-r iproute2`, or `-r` with a GitHub or cgit URL.

## Without kt-src

If `kt-src` can't run, fetch single files with curl:

- `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/PATH?h=REF`, where REF is a tag or `linux-X.Y.y`. Add `/` after a directory for a listing.
- `https://raw.githubusercontent.com/torvalds/linux/vX.Y/PATH`, or `gregkh/linux` for stable tags. It answers 429 after a few dozen requests.

git.kernel.org answers plain curl; with a browser User-Agent it can return a bot-check page with status 200. elixir.bootlin.com is for reading by people. Check that each fetched file starts like the expected file and has a plausible size before reading anything into it, or into a search that finds nothing. With no network, use the local sources and leave the rest unchecked.
