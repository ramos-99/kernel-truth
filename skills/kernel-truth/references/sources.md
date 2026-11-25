# Sources

Take the first source that can answer the question for the target. If it is missing, go to the next.

## Local

- An existing kernel clone: confirm that it has the target's tag and read at that tag.
- `uname -r` for the running kernel. For its configuration, `/proc/config.gz` depends on the kernel's options, and `/boot/config-$(uname -r)` doesn't exist on every distribution.
- Installed headers, and `/sys/kernel/btf/vmlinux` for types and signatures as built. Both show declarations, not behaviour.

## Single files

For a few files at a known version:

- Release: `https://raw.githubusercontent.com/torvalds/linux/vX.Y/PATH`
- Stable release: `https://raw.githubusercontent.com/gregkh/linux/vX.Y.Z/PATH`
- Both: `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/PATH?h=REF`, where REF is a tag or `linux-X.Y.y`
- A directory listing at a tag: `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/DIR/?h=TAG`. Files move between versions and a missing path gives 404, so list the directory at that tag.
- A commit by hash: `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/patch/?id=HASH`

raw.githubusercontent.com answers 429 after a few dozen requests. Then use the git.kernel.org URLs, or make a clone.

git.kernel.org and Fedora's dist-git answer plain curl. With a browser User-Agent they return a bot-check page with status 200. elixir.bootlin.com does the same, but serves HTML pages of several MB, not files: use it only for reading by people or following references. lore.kernel.org refused plain curl.

Check that each fetched file starts like the expected file and has a plausible size before reading anything into it, or into a search that finds nothing.

## Trees and history

Sizes and times are from one machine.

- A whole version: `git clone --depth 1 --no-checkout --branch vX.Y URL` took 244 MB and a bit over a minute. Read with `git show TAG:PATH`. With a worktree, for searching everything, it takes 1.8 GB. Add versions with `git fetch --depth 1 origin tag vX.Y`. A shallow clone has no history, so log and blame say nothing there.
- When something changed: `git clone --bare --filter=blob:none https://github.com/torvalds/linux.git` took about 2 GB and 2 minutes, keeps full history and fetches file contents on demand. Without `--bare` the checkout then fetches every file. git.kernel.org ignores the filter.
- Without the space or time for either, fetch the file at each tag, grep it, and narrow down the version where it differs.
- With no network, use the local sources and leave the rest unchecked.

First release with a commit: `git tag --contains COMMIT | grep -E '^v[0-9]+\.[0-9]+$' | sort -V | head -1`. Unsorted output is alphabetical and gives the wrong release. `git describe COMMIT` names the nearest earlier tag, which does not contain it.

Stable branches carry backports as separate commits that cite the original hash. The mainline repository has no stable branches. In the full clone, `git fetch --filter=blob:none https://github.com/gregkh/linux.git linux-X.Y.y:linux-X.Y.y`, then `git log linux-X.Y.y --grep=HASH`, and `git tag --contains` on the backport for the stable release. To see whether a stable series changed something, compare the file at several X.Y.Z tags too.

## Distributions

Distributions patch and backport, and the version number doesn't show it. For a distribution target, read the source of what it ships now and of the oldest package it shipped:

- Ubuntu: `https://api.launchpad.net/devel/ubuntu/+archive/primary?ws.op=getPublishedSources&source_name=linux&exact_match=true&status=Published&distro_series=/ubuntu/SERIES` gives the release and updates versions; the pocket field says which. Series names are at `https://api.launchpad.net/devel/ubuntu/series`. Hardware-enablement kernels are separate source packages. A file: `https://git.launchpad.net/~ubuntu-kernel/ubuntu/+source/linux/+git/SERIES/plain/PATH?h=TAG`, with a tag per shipped build, `Ubuntu-VERSION-ABI.UPLOAD`. The default branch can lag what is shipped, so use the tag of the package. Packages are under `https://archive.ubuntu.com/ubuntu/pool/main/l/linux/`.
- Debian: versions at `https://sources.debian.org/api/src/linux/`, files with Debian's patches at `https://sources.debian.org/data/main/l/linux/VERSION/PATH`.
- Fedora: dist-git has the spec, the patches and a `sources` file with the tarball's hash, but no kernel C files, and the branch head can be ahead of what shipped. Spec: `https://src.fedoraproject.org/rpms/kernel/raw/BRANCH/f/kernel.spec`. Tarball: `https://src.fedoraproject.org/repo/pkgs/rpms/kernel/FILE/sha512/HASH/FILE`.
- CentOS Stream: tags at `https://gitlab.com/redhat/centos-stream/src/kernel/centos-stream-9/-/tags?format=atom`, files at `https://gitlab.com/redhat/centos-stream/src/kernel/centos-stream-9/-/raw/TAG/PATH`. centos-stream-10 exists too.
- Arch: `https://gitlab.archlinux.org/archlinux/packaging/packages/linux` names an upstream tag plus a patch file released at github.com/archlinux/linux. Read upstream at that tag and check the patch. Old packages: `https://archive.archlinux.org/packages/l/linux/`.

If the distribution's source can't be reached, upstream at the same version is a lead. Say that the shipped source was not read.

## Libraries and tools

Libraries and tools make kernel claims too, and error texts often come from them and not from the kernel. Read their own repository at the release the project uses, for example `https://raw.githubusercontent.com/OWNER/REPO/TAG/PATH`.
