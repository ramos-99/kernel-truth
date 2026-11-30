/* kt-init: PID 1 for kt-vm guests. Built static by kt-vm on first use.
 *
 * Reads its job from /kt in the initramfs:
 *   conf   key=value lines: timeout, cwd, hostname, root (ram|disk), data (0|1),
 *          mods (0|1), modprobe (guest path of modprobe), grace
 *   argv   the command, NUL-separated
 *   env    VAR=VAL entries, NUL-separated
 *   boot   modules to load before anything else (one path per line)
 *   load   modules asked for with -M (one path per line)
 *   ddirs  NUL-separated paths of the -d dirs; on the data disk each is at the same path
 *   links  "path target" lines: symlinks to make (/bin -> usr/bin and the like)
 *   etc/   files to put in /etc unless the root already has them
 *   f/     files to copy to / (at the same paths) once file systems are mounted
 * Writes the command's stdout and stderr to the ports kt.out and kt.err
 * (virtio-serial) or to ttyS1 and ttyS2, and status lines to kt.ctl or ttyS3:
 *   START <uptime>, NOTE <text>, ERR <text>, RUN <uptime>,
 *   EXIT <code> <uptime> or TIMEOUT <uptime>.
 * Then it resets the machine; QEMU runs with -no-reboot, so it exits.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static int kmsg = -1, ctl = -1, out = -1, err = -1, logp = -1;
static char notes[8192];
static size_t notes_len;
static int sigpipe[2] = { -1, -1 };

static double uptime(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_BOOTTIME, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void writeall(int fd, const char *p, size_t n)
{
	while (n > 0) {
		ssize_t w = write(fd, p, n);
		if (w < 0) {
			if (errno == EINTR || errno == EAGAIN)
				continue;
			return;
		}
		p += w;
		n -= (size_t)w;
	}
}

/* A status line for the host. Kept in a buffer until the control channel is open. */
static void say(const char *fmt, ...)
{
	char buf[1024];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(buf) - 2)
		n = sizeof(buf) - 2;
	buf[n++] = '\n';
	if (kmsg >= 0) {
		char k[1100];
		int m = snprintf(k, sizeof(k), "kt-init: %.*s", n, buf);
		if (m > 0)
			writeall(kmsg, k, (size_t)m < sizeof(k) ? (size_t)m : sizeof(k) - 1);
	}
	if (ctl >= 0)
		writeall(ctl, buf, (size_t)n);
	else if (notes_len + (size_t)n < sizeof(notes)) {
		memcpy(notes + notes_len, buf, (size_t)n);
		notes_len += (size_t)n;
	}
}

static char *slurp(const char *path, size_t *len)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	size_t cap = 4096, n = 0;
	char *b;

	if (fd < 0)
		return NULL;
	b = malloc(cap + 1);
	for (;;) {
		ssize_t r;
		if (n == cap)
			b = realloc(b, (cap *= 2) + 1);
		r = read(fd, b + n, cap - n);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			break;
		n += (size_t)r;
	}
	close(fd);
	b[n] = 0;
	if (len)
		*len = n;
	return b;
}

/* Split a buffer on sep into a NULL-terminated vector (empty items dropped). */
static char **split(char *b, size_t len, char sep)
{
	size_t cnt = 0, i;
	char **v, *p;

	for (i = 0; i < len; i++)
		if (b[i] == sep)
			cnt++;
	v = calloc(cnt + 2, sizeof(*v));
	cnt = 0;
	p = b;
	for (i = 0; i <= len; i++) {
		if (i == len || b[i] == sep) {
			b[i] = 0;
			if (*p)
				v[cnt++] = p;
			p = b + i + 1;
		}
	}
	return v;
}

static char *conf;
static const char *cget(const char *key, const char *def)
{
	size_t kl = strlen(key);
	char *p = conf;

	while (p && *p) {
		char *e = strchr(p, '\n');
		if (!strncmp(p, key, kl) && p[kl] == '=') {
			static char val[4096];
			size_t n = e ? (size_t)(e - p - kl - 1) : strlen(p + kl + 1);
			if (n >= sizeof(val))
				n = sizeof(val) - 1;
			memcpy(val, p + kl + 1, n);
			val[n] = 0;
			return strdup(val);
		}
		p = e ? e + 1 : NULL;
	}
	return def;
}

static void mkdirs(const char *path, mode_t mode)
{
	char buf[4096];
	size_t i, n = strlen(path);

	if (n >= sizeof(buf))
		return;
	memcpy(buf, path, n + 1);
	for (i = 1; i <= n; i++) {
		if (buf[i] == '/' || buf[i] == 0) {
			char c = buf[i];
			buf[i] = 0;
			mkdir(buf, mode);
			buf[i] = c;
		}
	}
}

static char failed_mounts[1024];

static int mnt(const char *src, const char *dst, const char *type, unsigned long fl, const char *data)
{
	mkdir(dst, 0755);
	if (mount(src, dst, type, fl, data) == 0 || errno == EBUSY)
		return 0;
	if (strlen(failed_mounts) + strlen(type) + 40 < sizeof(failed_mounts)) {
		char t[128];
		snprintf(t, sizeof(t), "%s%s(%s)", failed_mounts[0] ? " " : "", type, strerror(errno));
		strcat(failed_mounts, t);
	}
	return -1;
}

/* /kt/links: "path target" lines; make each symlink unless the path exists. */
/* 1 if PATH has no entries besides . and .. (or can't be opened) */
static int dir_empty(const char *path)
{
	DIR *d = opendir(path);
	struct dirent *e;
	int empty = 1;

	if (!d)
		return 1;
	while ((e = readdir(d)))
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
			empty = 0;
			break;
		}
	closedir(d);
	return empty;
}

static void make_links(void)
{
	size_t len;
	char *b = slurp("/kt/links", &len), **v;
	int i;

	if (!b)
		return;
	v = split(b, len, '\n');
	for (i = 0; v[i]; i++) {
		char *t = strchr(v[i], ' ');
		struct stat st;
		if (!t)
			continue;
		*t++ = 0;
		{
			char *s = strrchr(v[i], '/');
			if (s && s != v[i]) {
				*s = 0;
				mkdirs(v[i], 0755);
				*s = '/';
			}
		}
		if (lstat(v[i], &st) != 0 && symlink(t, v[i]) != 0)
			say("NOTE symlink %s: %s", v[i], strerror(errno));
	}
}

/* Copy the files in /kt/etc to /etc unless they exist there. */
static void seed_etc(void)
{
	DIR *d = opendir("/kt/etc");
	struct dirent *e;

	if (!d)
		return;
	while ((e = readdir(d))) {
		char src[512], dst[512], *b;
		size_t len;
		struct stat st;
		if (e->d_name[0] == '.')
			continue;
		snprintf(src, sizeof(src), "/kt/etc/%s", e->d_name);
		snprintf(dst, sizeof(dst), "/etc/%s", e->d_name);
		if (lstat(dst, &st) == 0 || !(b = slurp(src, &len)))
			continue;
		{
			int fd = open(dst, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
			if (fd >= 0) {
				writeall(fd, b, len);
				close(fd);
			}
		}
		free(b);
	}
	closedir(d);
}

/* Copy the tree at src to dst (files, directories, symlinks), replacing
 * files that exist. Errors become notes. */
static void copy_tree(const char *src, const char *dst)
{
	struct stat st;

	if (lstat(src, &st) != 0)
		return;
	if (S_ISDIR(st.st_mode)) {
		DIR *d;
		struct dirent *e;
		if (mkdir(dst, st.st_mode & 07777) != 0 && errno != EEXIST) {
			say("NOTE copy %s: %s", dst, strerror(errno));
			return;
		}
		if (!(d = opendir(src)))
			return;
		while ((e = readdir(d))) {
			char s[4096], t[4096];
			if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
				continue;
			if (snprintf(s, sizeof(s), "%s/%s", src, e->d_name) >= (int)sizeof(s) ||
			    snprintf(t, sizeof(t), "%s/%s", dst, e->d_name) >= (int)sizeof(t))
				continue;
			copy_tree(s, t);
		}
		closedir(d);
	} else if (S_ISLNK(st.st_mode)) {
		char l[4096];
		ssize_t n = readlink(src, l, sizeof(l) - 1);
		if (n > 0) {
			l[n] = 0;
			unlink(dst);
			if (symlink(l, dst) != 0)
				say("NOTE copy %s: %s", dst, strerror(errno));
		}
	} else if (S_ISREG(st.st_mode)) {
		char buf[65536];
		ssize_t r;
		int in = open(src, O_RDONLY | O_CLOEXEC), out;
		if (in < 0)
			return;
		unlink(dst);
		out = open(dst, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 07777);
		if (out < 0) {
			say("NOTE copy %s: %s", dst, strerror(errno));
			close(in);
			return;
		}
		while ((r = read(in, buf, sizeof(buf))) > 0)
			writeall(out, buf, (size_t)r);
		fchmod(out, st.st_mode & 07777);
		close(out);
		close(in);
	}
}

static int finit(int fd)
{
	return (int)syscall(SYS_finit_module, fd, "", 0);
}

/* Load a list of module files; retry the ones that fail until nothing changes,
 * so the order of dependencies doesn't matter. */
static void load_mods(const char *list, int report)
{
	size_t len;
	char *b = slurp(list, &len), **v;
	int n = 0, i, *fds, *done, progress = 1;

	if (!b)
		return;
	v = split(b, len, '\n');
	while (v[n])
		n++;
	fds = calloc((size_t)n + 1, sizeof(int));
	done = calloc((size_t)n + 1, sizeof(int));
	for (i = 0; i < n; i++)
		fds[i] = open(v[i], O_RDONLY | O_CLOEXEC);
	while (progress) {
		progress = 0;
		for (i = 0; i < n; i++) {
			if (done[i] || fds[i] < 0)
				continue;
			if (finit(fds[i]) == 0 || errno == EEXIST) {
				done[i] = 1;
				progress = 1;
			}
		}
	}
	for (i = 0; i < n; i++) {
		if (!done[i]) {
			int e = fds[i] < 0 ? errno : (finit(fds[i]) == 0 ? 0 : errno);
			const char *name = strrchr(v[i], '/');
			if (e == 0 || e == EEXIST)
				continue;
			name = name ? name + 1 : v[i];
			if (strchr(name, '-'))
				name = strchr(name, '-') + 1;
			if (report)
				say("ERR module %s: %s (see the kernel log)", name, strerror(e));
			else
				say("NOTE boot module %s: %s", name, strerror(e));
		}
		if (fds[i] >= 0)
			close(fds[i]);
	}
}

/* Find /dev/vdX whose virtio serial is `want`. Waits up to `secs` seconds. */
static int find_disk(const char *want, char *dev, size_t devlen, double secs)
{
	double end = uptime() + secs;
	char c;

	do {
		for (c = 'a'; c <= 'z'; c++) {
			char p[64], *s;
			snprintf(p, sizeof(p), "/sys/block/vd%c/serial", c);
			s = slurp(p, NULL);
			if (s) {
				int ok = !strncmp(s, want, strlen(want));
				free(s);
				if (ok) {
					snprintf(dev, devlen, "/dev/vd%c", c);
					return 0;
				}
			}
		}
		usleep(20000);
	} while (uptime() < end);
	return -1;
}

static int open_port(const char *name)
{
	char p[300];
	int i;

	for (i = 0; i < 64; i++) {
		char *s;
		snprintf(p, sizeof(p), "/sys/class/virtio-ports/vport0p%d/name", i);
		s = slurp(p, NULL);
		if (!s)
			continue;
		if (!strncmp(s, name, strlen(name)) && (s[strlen(name)] == '\n' || !s[strlen(name)])) {
			free(s);
			snprintf(p, sizeof(p), "/dev/vport0p%d", i);
			return open(p, O_WRONLY | O_CLOEXEC | O_NOCTTY);
		}
		free(s);
	}
	return -1;
}

static int open_serial(const char *path)
{
	struct termios t;
	int fd = open(path, O_WRONLY | O_CLOEXEC | O_NOCTTY);

	if (fd < 0)
		return -1;
	if (tcgetattr(fd, &t) == 0) {
		cfmakeraw(&t);
		cfsetospeed(&t, B115200);
		tcsetattr(fd, TCSANOW, &t);
	}
	return fd;
}

static int serial_mode;

static void open_channels(void)
{
	struct stat st;
	double end = uptime() + 3;

	if (stat("/sys/bus/virtio/drivers/virtio_console", &st) == 0) {
		do {
			ctl = open_port("kt.ctl");
			if (ctl >= 0)
				break;
			usleep(10000);
		} while (uptime() < end);
	}
	if (ctl >= 0) {
		out = open_port("kt.out");
		logp = open_port("kt.log");
		err = open_port("kt.err");
	}
	if (ctl < 0 || out < 0 || err < 0) {
		if (ctl >= 0)
			close(ctl);
		if (out >= 0)
			close(out);
		if (err >= 0)
			close(err);
		serial_mode = 1;
		ctl = open_serial("/dev/ttyS3");
		out = open_serial("/dev/ttyS1");
		err = open_serial("/dev/ttyS2");
	}
	if (ctl >= 0 && notes_len) {
		writeall(ctl, notes, notes_len);
		notes_len = 0;
	}
}

/* Copy the whole kernel log to the kt.log port, so the host gets all of it
 * without a slow verbose serial console. */
static void dump_kmsg(void)
{
	char rec[8192], line[8400];
	int fd;

	if (logp < 0 || (fd = open("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0)
		return;
	for (;;) {
		ssize_t r = read(fd, rec, sizeof(rec) - 1);
		char *semi, *msg, *nlp;
		unsigned long long us = 0;
		int n;
		if (r < 0 && errno == EPIPE)
			continue;
		if (r <= 0)
			break;
		rec[r] = 0;
		semi = strchr(rec, ';');
		if (!semi)
			continue;
		sscanf(rec, "%*[^,],%*[^,],%llu", &us);
		msg = semi + 1;
		nlp = strchr(msg, '\n');
		if (nlp)
			*nlp = 0;
		n = snprintf(line, sizeof(line), "[%5llu.%06llu] %s\n", us / 1000000, us % 1000000, msg);
		if (n > 0)
			writeall(logp, line, (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1);
	}
	close(fd);
}

static void finish(void)
{
	dump_kmsg();
	if (serial_mode) {
		if (out >= 0)
			tcdrain(out);
		if (err >= 0)
			tcdrain(err);
		if (ctl >= 0)
			tcdrain(ctl);
	}
	reboot(RB_AUTOBOOT);
	for (;;)
		pause();
}

static void lo_up(void)
{
	struct ifreq ifr;
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

	if (s < 0)
		s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (s < 0) {
		say("NOTE lo: no socket: %s", strerror(errno));
		return;
	}
	memset(&ifr, 0, sizeof(ifr));
	strcpy(ifr.ifr_name, "lo");
	if (ioctl(s, SIOCGIFFLAGS, &ifr) == 0) {
		ifr.ifr_flags |= IFF_UP | IFF_RUNNING;
		if (ioctl(s, SIOCSIFFLAGS, &ifr) != 0)
			say("NOTE lo up: %s", strerror(errno));
	} else
		say("NOTE lo: %s", strerror(errno));
	close(s);
}

static void on_chld(int sig)
{
	int e = errno;
	(void)sig;
	if (write(sigpipe[1], "c", 1) < 0) {
	}
	errno = e;
}

static void put(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd >= 0) {
		writeall(fd, text, strlen(text));
		close(fd);
	}
}

/* Copy what is available on fd to dst. Returns 0 on EOF or error. */
static int pump(int fd, int dst)
{
	char buf[65536];
	ssize_t r = read(fd, buf, sizeof(buf));

	if (r < 0 && (errno == EINTR || errno == EAGAIN))
		return 1;
	if (r <= 0)
		return 0;
	if (dst >= 0)
		writeall(dst, buf, (size_t)r);
	return 1;
}

int main(void)
{
	size_t len;
	char *b, **argv, **env, **ddirs = NULL, dev[64];
	const char *cwd, *mp;
	struct utsname u;
	int timeout, grace, pout[2], perr[2], st = 0, i, have_mods;
	int status_known = 0, timed_out = 0;
	pid_t pid;
	double deadline, killat = 0, hardstop = 0;

	mkdir("/dev", 0755);
	mkdir("/proc", 0555);
	mkdir("/sys", 0555);
	mount("devtmpfs", "/dev", "devtmpfs", MS_NOSUID, "mode=0755");
	mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	kmsg = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
	i = open("/dev/console", O_RDWR | O_NOCTTY);
	if (i >= 0) {
		dup2(i, 0);
		dup2(i, 1);
		dup2(i, 2);
		if (i > 2)
			close(i);
	}

	conf = slurp("/kt/conf", NULL);
	if (!conf) {
		say("ERR no /kt/conf in the initramfs");
		finish();
	}
	load_mods("/kt/boot", 0);
	open_channels();
	if (ctl < 0)
		say("NOTE no control channel (no virtio-serial ports and no ttyS3)");
	say("START %.3f %s", uptime(), serial_mode ? "serial" : "virtio");

	timeout = atoi(cget("timeout", "60"));
	grace = atoi(cget("grace", "2"));
	cwd = cget("cwd", "/");
	b = slurp("/kt/argv", &len);
	argv = b ? split(b, len, 0) : NULL;
	b = slurp("/kt/env", &len);
	env = b ? split(b, len, 0) : calloc(1, sizeof(char *));
	b = slurp("/kt/ddirs", &len);
	if (b)
		ddirs = split(b, len, 0);
	if (!argv || !argv[0]) {
		say("ERR no command");
		say("EXIT 2 %.3f", uptime());
		finish();
	}
	if (!strcmp(cget("root", "ram"), "disk")) {
		if (find_disk("ktsys", dev, sizeof(dev), 5) < 0) {
			say("ERR root disk not found (does the kernel have virtio_blk and virtio_pci?)");
			finish();
		}
		mkdir("/newroot", 0755);
		if (mount(dev, "/newroot", "ext4", 0, NULL) != 0) {
			say("ERR mount root disk %s: %s (does the kernel have ext4?)", dev, strerror(errno));
			finish();
		}
		/* Keep /kt reachable after the switch. */
		mkdir("/newroot/kt", 0755);
		mount("/kt", "/newroot/kt", NULL, MS_BIND, NULL);
		mkdir("/newroot/dev", 0755);
		mkdir("/newroot/proc", 0555);
		mkdir("/newroot/sys", 0555);
		mount("/dev", "/newroot/dev", NULL, MS_MOVE, NULL);
		mount("/proc", "/newroot/proc", NULL, MS_MOVE, NULL);
		mount("/sys", "/newroot/sys", NULL, MS_MOVE, NULL);
		if (chdir("/newroot") != 0 || mount(".", "/", NULL, MS_MOVE, NULL) != 0 ||
		    chroot(".") != 0 || chdir("/") != 0) {
			say("ERR switch root: %s", strerror(errno));
			finish();
		}
	}

	make_links();
	seed_etc();
	/* A -d directory under /tmp is already in the image: don't hide it. */
	if (dir_empty("/tmp"))
		mnt("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777");
	else {
		mkdir("/tmp", 01777);
		chmod("/tmp", 01777);
	}
	mnt("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755");
	mnt("devpts", "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, "gid=5,mode=620,ptmxmode=0666");
	mnt("tmpfs", "/dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777");
	mnt("mqueue", "/dev/mqueue", "mqueue", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mnt("debugfs", "/sys/kernel/debug", "debugfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mnt("tracefs", "/sys/kernel/tracing", "tracefs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mnt("bpf", "/sys/fs/bpf", "bpf", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0700");
	mnt("cgroup2", "/sys/fs/cgroup", "cgroup2", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mnt("securityfs", "/sys/kernel/security", "securityfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mnt("configfs", "/sys/kernel/config", "configfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	if (failed_mounts[0])
		say("NOTE mounts failed: %s", failed_mounts);
	unlink("/dev/fd");
	symlink("/proc/self/fd", "/dev/fd");
	symlink("/proc/self/fd/0", "/dev/stdin");
	symlink("/proc/self/fd/1", "/dev/stdout");
	symlink("/proc/self/fd/2", "/dev/stderr");
	symlink("/proc/kcore", "/dev/core");
	mkdir("/root", 0700);
	mkdir("/var", 0755);
	mkdir("/var/tmp", 01777);
	chmod("/var/tmp", 01777);
	mkdir("/etc", 0755);

	{
		const char *h = cget("hostname", "kt-vm");
		if (sethostname(h, strlen(h)) != 0)
			say("NOTE sethostname: %s", strerror(errno));
	}
	lo_up();

	if (!strcmp(cget("data", "0"), "1")) {
		if (find_disk("ktdata", dev, sizeof(dev), 5) < 0)
			say("ERR data disk not found");
		else {
			mkdir("/run/kt-data", 0755);
			if (mount(dev, "/run/kt-data", "ext4", 0, NULL) != 0)
				say("ERR mount data disk: %s", strerror(errno));
			else
				for (i = 0; ddirs && ddirs[i]; i++) {
					char src[4200];
					snprintf(src, sizeof(src), "/run/kt-data%s", ddirs[i]);
					mkdirs(ddirs[i], 0755);
					if (mount(src, ddirs[i], NULL, MS_BIND, NULL) != 0)
						say("ERR bind %s: %s", ddirs[i], strerror(errno));
				}
		}
	}

	/* Files the command names, from the host (kt-vm puts them in /kt/f). */
	{
		DIR *d = opendir("/kt/f");
		struct dirent *e;
		if (d) {
			while ((e = readdir(d))) {
				char s[512], t[512];
				if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
					continue;
				snprintf(s, sizeof(s), "/kt/f/%s", e->d_name);
				snprintf(t, sizeof(t), "/%s", e->d_name);
				copy_tree(s, t);
			}
			closedir(d);
		}
	}

	uname(&u);
	have_mods =!strcmp(cget("mods", "0"), "1");
	if (have_mods) {
		char p[512];
		snprintf(p, sizeof(p), "/lib/modules/%s", u.release);
		if (find_disk("ktmods", dev, sizeof(dev), 5) < 0)
			say("NOTE modules disk not found");
		else {
			mkdirs(p, 0755);
			if (mount(dev, p, "ext4", MS_RDONLY, NULL) != 0)
				say("NOTE mount modules disk: %s", strerror(errno));
		}
	}
	mp = cget("modprobe", "");
	if (*mp)
		put("/proc/sys/kernel/modprobe", mp);
	load_mods("/kt/load", 1);
	umount2("/kt", MNT_DETACH);

	if (pipe2(pout, O_CLOEXEC) || pipe2(perr, O_CLOEXEC) || pipe2(sigpipe, O_CLOEXEC | O_NONBLOCK)) {
		say("ERR pipe: %s", strerror(errno));
		finish();
	}
	signal(SIGPIPE, SIG_IGN);
	{
		struct sigaction sa;
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = on_chld;
		sa.sa_flags = SA_NOCLDSTOP;
		sigaction(SIGCHLD, &sa, NULL);
	}

	say("RUN %.3f", uptime());
	pid = fork();
	if (pid == 0) {
		int nul = open("/dev/null", O_RDONLY);
		signal(SIGPIPE, SIG_DFL);
		signal(SIGCHLD, SIG_DFL);
		setsid();
		dup2(nul, 0);
		dup2(pout[1], 1);
		dup2(perr[1], 2);
		environ = env;
		if (chdir(cwd) != 0) {
			dprintf(2, "kt-vm: cd %s: %s\n", cwd, strerror(errno));
			_exit(127);
		}
		execvp(argv[0], argv);
		dprintf(2, "kt-vm: %s: %s\n", argv[0], strerror(errno));
		_exit(errno == ENOENT ? 127 : 126);
	}
	close(pout[1]);
	close(perr[1]);
	fcntl(pout[0], F_SETFL, O_NONBLOCK);
	fcntl(perr[0], F_SETFL, O_NONBLOCK);
	if (pid < 0) {
		say("ERR fork: %s", strerror(errno));
		finish();
	}

	deadline = uptime() + timeout;
	{
		int oo = 1, eo = 1;
		struct pollfd pf[3];
		for (;;) {
			double now = uptime(), wake;
			int n = 0, to;
			pid_t w;

			while ((w = waitpid(-1, &i, WNOHANG)) > 0)
				if (w == pid) {
					st = i;
					status_known = 1;
				}
			if (status_known && !hardstop) {
				/* The command is done: kill what it left behind, then drain. */
				kill(-1, SIGKILL);
				hardstop = now + 1;
			}
			if (!status_known && !killat && now >= deadline) {
				timed_out = 1;
				kill(-pid, SIGTERM);
				kill(pid, SIGTERM);
				killat = now + grace;
			}
			if (!status_known && killat && now >= killat && !hardstop) {
				kill(-1, SIGKILL);
				hardstop = now + 2;
			}
			if (hardstop && ((!oo && !eo && status_known) || now >= hardstop))
				break;
			wake = hardstop ? hardstop : killat ? killat : deadline;
			to = (int)((wake - now) * 1000) + 1;
			if (to < 1)
				to = 1;
			if (oo) {
				pf[n].fd = pout[0];
				pf[n++].events = POLLIN;
			}
			if (eo) {
				pf[n].fd = perr[0];
				pf[n++].events = POLLIN;
			}
			pf[n].fd = sigpipe[0];
			pf[n++].events = POLLIN;
			if (poll(pf, (nfds_t)n, to) <= 0)
				continue;
			for (i = 0; i < n; i++) {
				if (!(pf[i].revents & (POLLIN | POLLHUP | POLLERR)))
					continue;
				if (pf[i].fd == pout[0])
					oo = pump(pout[0], out);
				else if (pf[i].fd == perr[0])
					eo = pump(perr[0], err);
				else {
					char c[64];
					while (read(sigpipe[0], c, sizeof(c)) > 0) {
					}
				}
			}
		}
	}
	if (timed_out)
		say("TIMEOUT %.3f", uptime());
	else if (status_known)
		say("EXIT %d %.3f", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st), uptime());
	else
		say("TIMEOUT %.3f", uptime());
	finish();
	return 0;
}
