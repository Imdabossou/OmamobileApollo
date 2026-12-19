// SPDX-License-Identifier: MIT
/*
 * omamobile-fp-bridge-apollo: fingerprint bridge for the Xiaomi Mi 10T Pro
 * (apollo, SM8250): FPC's capacitive sensor in the power key, read by FPC's
 * trusted app "fpcapo" through FPC's HAL, vendor/lib64/hw/fingerprint.fpc.so.
 *
 * That HAL is an AOSP legacy fingerprint module (HMI, fingerprint_device_t),
 * so this drives it the way Android's fingerprint@2.1 service did, inside
 * the Android chroot (omamobile-fp-chroot-apollo), and serves the line
 * protocol of libfprint's omamobile_udfps driver and omamobile-fp-ctl:
 *
 *   -> ENROLL | AUTH | LIST | DELETE <id> | CANCEL | RESETLOCKOUT | STATUS
 *   <- READY 0 0 0                          on connect: no sensor on screen
 *      FINGER NEEDED
 *      ACQUIRED <code> <vendor>
 *      PROGRESS <id> <remaining>
 *      ENROLLED <id> | MATCH <id> | NOMATCH | LIST [<id>...] | DELETED <id>
 *      LOCKOUT <ms> | ERROR <code> | OK
 *
 * Enrolling needs an auth token for the HAL's challenge. Android gets it
 * from Gatekeeper for the lock screen password; Qualcomm's Gatekeeper on
 * this phone is a HIDL service only, so for now the bridge sends an
 * unsigned token (--hat unsigned, the default) and logs what FPC's app
 * says. Whether that app checks the token's HMAC is the first thing the
 * phone answers (device/apollo/NOTES.md).
 *
 * Based on omamobile-fp-bridge-r8q.c (Omamobile, MIT); no touch screen, no
 * panel illumination: the sensor is in the power key.
 */

#include "../bionic-min.h"

/* --- bionic start-up (no crtbegin needed) --- */

typedef struct {
	void (**preinit_array)(void);
	void (**init_array)(void);
	void (**fini_array)(void);
	size_t preinit_array_count;
	size_t init_array_count;
	size_t fini_array_count;
} structors_array_t;

extern void __libc_init(void *raw_args, void (*onexit)(void),
			int (*slingshot)(int, char **, char **),
			structors_array_t const *const structors)
	__attribute__((noreturn));
int main(int argc, char **argv, char **envp);

static const structors_array_t structors;

__attribute__((used, noreturn)) void omamobile_start_main(void *raw_args)
{
	__libc_init(raw_args, NULL, main, &structors);
}

__asm__(".text\n"
	".global _start\n"
	".type _start, %function\n"
	"_start:\n"
	"	mov x0, sp\n"
	"	b omamobile_start_main\n");

/* --- AOSP <hardware/hardware.h> and <hardware/fingerprint.h> --- */

typedef struct __attribute__((__packed__)) {
	uint8_t version;
	uint64_t challenge;
	uint64_t user_id;
	uint64_t authenticator_id;
	uint32_t authenticator_type;	/* network order */
	uint64_t timestamp;		/* network order */
	uint8_t hmac[32];
} hw_auth_token_t;

#define HW_AUTH_PASSWORD	1U

typedef struct {
	uint32_t gid;
	uint32_t fid;
} fingerprint_finger_id_t;

enum {
	FP_MSG_ERROR = -1,
	FP_MSG_ACQUIRED = 1,
	FP_MSG_ENROLLING = 3,
	FP_MSG_REMOVED = 4,
	FP_MSG_AUTHENTICATED = 5,
	FP_MSG_ENUMERATED = 6,
};

enum {
	FP_ERR_HW_UNAVAILABLE = 1,
	FP_ERR_UNABLE_TO_PROCESS = 2,
	FP_ERR_TIMEOUT = 3,
	FP_ERR_NO_SPACE = 4,
	FP_ERR_CANCELED = 5,
	FP_ERR_UNABLE_TO_REMOVE = 6,
	FP_ERR_LOCKOUT = 7,
	FP_ERR_LOCKOUT_PERMANENT = 9,
};

typedef struct {
	int32_t type;
	union {
		int32_t error;
		struct {
			int32_t acquired_info;
		} acquired;
		struct {
			fingerprint_finger_id_t finger;
			uint32_t samples_remaining;
			uint64_t msg;
		} enroll;
		struct {
			fingerprint_finger_id_t finger;
			uint32_t remaining_templates;
		} enumerated;
		struct {
			fingerprint_finger_id_t finger;
			uint32_t remaining_templates;
		} removed;
		struct {
			fingerprint_finger_id_t finger;
			hw_auth_token_t hat;
		} authenticated;
	} data;
} fingerprint_msg_t;

typedef void (*fp_notify_t)(const fingerprint_msg_t *msg);

struct hw_module_t;
struct hw_device_t;

struct hw_module_methods_t {
	int (*open)(const struct hw_module_t *module, const char *id,
		    struct hw_device_t **device);
};

struct hw_module_t {
	uint32_t tag;
	uint16_t module_api_version;
	uint16_t hal_api_version;
	const char *id;
	const char *name;
	const char *author;
	struct hw_module_methods_t *methods;
	void *dso;
	uint64_t reserved[32 - 7];
};

struct hw_device_t {
	uint32_t tag;
	uint32_t version;
	struct hw_module_t *module;
	uint64_t reserved[12];
	int (*close)(struct hw_device_t *device);
};

struct fingerprint_device_t {
	struct hw_device_t common;
	fp_notify_t notify;
	int (*set_notify)(struct fingerprint_device_t *dev, fp_notify_t notify);
	uint64_t (*pre_enroll)(struct fingerprint_device_t *dev);
	int (*enroll)(struct fingerprint_device_t *dev,
		      const hw_auth_token_t *hat, uint32_t gid,
		      uint32_t timeout_sec);
	int (*post_enroll)(struct fingerprint_device_t *dev);
	uint64_t (*get_authenticator_id)(struct fingerprint_device_t *dev);
	int (*cancel)(struct fingerprint_device_t *dev);
	int (*enumerate)(struct fingerprint_device_t *dev);
	int (*remove)(struct fingerprint_device_t *dev, uint32_t gid,
		      uint32_t fid);
	int (*set_active_group)(struct fingerprint_device_t *dev, uint32_t gid,
				const char *store_path);
	int (*authenticate)(struct fingerprint_device_t *dev,
			    uint64_t operation_id, uint32_t gid);
	void *reserved[4];
};

#define HARDWARE_MODULE_TAG	0x48574d54U	/* "HWMT" */
#define HARDWARE_DEVICE_TAG	0x48574454U	/* "HWDT" */

/* --- configuration --- */

static const char *hal_path = "/vendor/lib64/hw/fingerprint.fpc.so";
static const char *socket_path = "/dev/socket/omamobile-fp/bridge.sock";
/* Where Android's FingerprintService keeps user 0's prints */
static const char *store_path = "/data/vendor_de/0/fpdata";
static uint32_t enroll_timeout_s = 60;

static struct fingerprint_device_t *fp;
static volatile int stop_flag;

static void on_signal(int sig)
{
	(void)sig;
	stop_flag = 1;
}

static void say(const char *fmt, ...)
{
	char line[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	(void)!write(STDERR_FILENO, line, (size_t)n);
}

static int64_t now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* --- HAL callback -> main loop, through a pipe (the HAL's own threads) --- */

struct hal_event {
	int32_t type;
	int32_t a;
	uint32_t fid;
	uint32_t rem;
};

static int ev_pipe[2] = { -1, -1 };

static void hal_notify_cb(const fingerprint_msg_t *msg)
{
	struct hal_event ev;

	if (!msg)
		return;
	memset(&ev, 0, sizeof(ev));
	ev.type = msg->type;
	switch (msg->type) {
	case FP_MSG_ERROR:
		ev.a = msg->data.error;
		break;
	case FP_MSG_ACQUIRED:
		ev.a = msg->data.acquired.acquired_info;
		break;
	case FP_MSG_ENROLLING:
		ev.fid = msg->data.enroll.finger.fid;
		ev.rem = msg->data.enroll.samples_remaining;
		break;
	case FP_MSG_REMOVED:
		ev.fid = msg->data.removed.finger.fid;
		ev.rem = msg->data.removed.remaining_templates;
		break;
	case FP_MSG_AUTHENTICATED:
		ev.fid = msg->data.authenticated.finger.fid;
		break;
	case FP_MSG_ENUMERATED:
		ev.fid = msg->data.enumerated.finger.fid;
		ev.rem = msg->data.enumerated.remaining_templates;
		break;
	default:
		break;
	}
	(void)!write(ev_pipe[1], &ev, sizeof(ev));
}

static bool load_hal(void)
{
	struct hw_module_t *hmi;
	struct hw_device_t *dev = NULL;
	void *dl;
	int rc;

	dl = dlopen(hal_path, RTLD_NOW);
	if (!dl) {
		say("dlopen(%s) failed: %s", hal_path, dlerror());
		return false;
	}
	hmi = (struct hw_module_t *)dlsym(dl, "HMI");
	if (!hmi || hmi->tag != HARDWARE_MODULE_TAG || !hmi->methods ||
	    !hmi->methods->open) {
		say("%s: no fingerprint module (HMI)", hal_path);
		return false;
	}
	say("HAL: %s by %s, module API %#x", hmi->name ? hmi->name : "?",
	    hmi->author ? hmi->author : "?", hmi->module_api_version);
	rc = hmi->methods->open(hmi, "fingerprint", &dev);
	if (rc || !dev || dev->tag != HARDWARE_DEVICE_TAG) {
		say("HAL open failed: %d", rc);
		return false;
	}
	fp = (struct fingerprint_device_t *)dev;
	rc = fp->set_notify(fp, hal_notify_cb);
	if (rc) {
		say("HAL set_notify failed: %d", rc);
		return false;
	}
	rc = fp->set_active_group(fp, 0, store_path);
	say("HAL open; set_active_group(0, %s) = %d, authenticator id %#llx",
	    store_path, rc, (unsigned long long)fp->get_authenticator_id(fp));
	return rc == 0;
}

/* --- client socket --- */

enum op_kind { OP_IDLE, OP_ENROLL, OP_AUTH, OP_LIST, OP_DELETE };

static enum op_kind cur_op = OP_IDLE;
/* the HAL's "canceled" for an operation the bridge dropped itself */
static bool swallow_canceled;
static int client_fd = -1;
static uint32_t list_ids[16];
static int list_count;

static void reply(const char *fmt, ...)
{
	char line[512];
	va_list ap;
	int n;

	if (client_fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	if (write(client_fd, line, (size_t)n) < 0) {
		close(client_fd);
		client_fd = -1;
	}
}

static void cancel_op(void)
{
	if (cur_op == OP_IDLE)
		return;
	fp->cancel(fp);
	if (cur_op == OP_ENROLL)
		fp->post_enroll(fp);
	cur_op = OP_IDLE;
	swallow_canceled = true;
}

static void handle_hal_event(const struct hal_event *ev)
{
	switch (ev->type) {
	case FP_MSG_ACQUIRED: {
		/* AcquiredInfo: the HAL's codes count from 0, the protocol's from 1 */
		int code = ev->a >= 1000 ? 7 : ev->a + 1;
		int vendor = ev->a >= 1000 ? ev->a - 1000 : 0;

		reply("ACQUIRED %d %d", code, vendor);
		break;
	}
	case FP_MSG_ENROLLING:
		if (ev->rem == 0) {
			fp->post_enroll(fp);
			cur_op = OP_IDLE;
			reply("ENROLLED %u", ev->fid);
		} else {
			reply("PROGRESS %u %u", ev->fid, ev->rem);
		}
		break;
	case FP_MSG_AUTHENTICATED:
		if (ev->fid == 0) {
			reply("NOMATCH");	/* the HAL keeps listening */
		} else {
			cur_op = OP_IDLE;
			reply("MATCH %u", ev->fid);
		}
		break;
	case FP_MSG_ENUMERATED:
		if (ev->fid != 0 && list_count < 16)
			list_ids[list_count++] = ev->fid;
		if (ev->rem == 0) {
			char out[256];
			int pos = snprintf(out, sizeof(out), "LIST");
			int i;

			for (i = 0; i < list_count && pos < (int)sizeof(out) - 16; i++)
				pos += snprintf(out + pos, sizeof(out) - (size_t)pos,
						" %u", list_ids[i]);
			cur_op = OP_IDLE;
			reply("%s", out);
		}
		break;
	case FP_MSG_REMOVED:
		if (ev->rem == 0) {
			cur_op = OP_IDLE;
			reply("DELETED %u", ev->fid);
		}
		break;
	case FP_MSG_ERROR:
		if (ev->a == FP_ERR_CANCELED && swallow_canceled) {
			swallow_canceled = false;
			break;
		}
		if (cur_op == OP_ENROLL)
			fp->post_enroll(fp);
		cur_op = OP_IDLE;
		if (ev->a == FP_ERR_LOCKOUT)
			reply("LOCKOUT 30000");
		else if (ev->a == FP_ERR_LOCKOUT_PERMANENT)
			reply("LOCKOUT -1");
		else
			reply("ERROR %d", ev->a >= 1000 ? FP_ERR_UNABLE_TO_PROCESS : ev->a);
		if (ev->a >= 1000)
			say("HAL vendor error %d", ev->a - 1000);
		break;
	default:
		say("HAL event type=%d a=%d fid=%u rem=%u",
		    ev->type, ev->a, ev->fid, ev->rem);
		break;
	}
}

/* An auth token for the enrollment challenge. See the header. */
static void make_hat(uint64_t challenge, hw_auth_token_t *hat)
{
	memset(hat, 0, sizeof(*hat));
	hat->version = 0;
	hat->challenge = challenge;
	hat->user_id = 0;
	hat->authenticator_id = 0;
	hat->authenticator_type = __builtin_bswap32(HW_AUTH_PASSWORD);
	hat->timestamp = __builtin_bswap64((uint64_t)now_ms());
}

static void handle_command(char *line)
{
	while (*line == ' ' || *line == '\t')
		line++;
	if (!*line)
		return;

	if (!strcmp(line, "STATUS") || !strcmp(line, "RESETLOCKOUT")) {
		reply("OK");
		return;
	}
	if (!strcmp(line, "CANCEL")) {
		if (cur_op == OP_IDLE) {
			reply("ERROR %d", FP_ERR_CANCELED);
			return;
		}
		/* The HAL answers with ERROR 5 (canceled), for the client */
		swallow_canceled = false;
		fp->cancel(fp);
		return;
	}
	if (cur_op != OP_IDLE) {
		reply("ERROR %d", FP_ERR_UNABLE_TO_PROCESS);
		return;
	}
	if (!strcmp(line, "LIST")) {
		list_count = 0;
		cur_op = OP_LIST;
		if (fp->enumerate(fp) != 0) {
			cur_op = OP_IDLE;
			reply("ERROR %d", FP_ERR_HW_UNAVAILABLE);
		}
		return;
	}
	if (!strncmp(line, "DELETE ", 7)) {
		char *end;
		long fid = strtol(line + 7, &end, 10);

		if (end == line + 7 || *end || fid <= 0) {
			reply("ERROR %d", FP_ERR_UNABLE_TO_REMOVE);
			return;
		}
		cur_op = OP_DELETE;
		if (fp->remove(fp, 0, (uint32_t)fid) != 0) {
			cur_op = OP_IDLE;
			reply("ERROR %d", FP_ERR_UNABLE_TO_REMOVE);
		}
		return;
	}
	if (!strcmp(line, "AUTH")) {
		cur_op = OP_AUTH;
		if (fp->authenticate(fp, 0, 0) != 0) {
			cur_op = OP_IDLE;
			reply("ERROR %d", FP_ERR_HW_UNAVAILABLE);
			return;
		}
		reply("FINGER NEEDED");
		return;
	}
	if (!strcmp(line, "ENROLL")) {
		hw_auth_token_t hat;
		uint64_t challenge = fp->pre_enroll(fp);
		int rc;

		make_hat(challenge, &hat);
		cur_op = OP_ENROLL;
		rc = fp->enroll(fp, &hat, 0, enroll_timeout_s);
		if (rc != 0) {
			say("HAL enroll = %d (challenge %#llx, unsigned token)", rc,
			    (unsigned long long)challenge);
			fp->post_enroll(fp);
			cur_op = OP_IDLE;
			reply("ERROR %d", FP_ERR_HW_UNAVAILABLE);
			return;
		}
		reply("FINGER NEEDED");
		return;
	}
	reply("ERROR %d", FP_ERR_UNABLE_TO_PROCESS);
}

/* Open the HAL, list the prints, close: the read-only first test. */
static int run_probe(void)
{
	struct pollfd pfd = { .fd = ev_pipe[0], .events = POLLIN };
	int64_t deadline;
	int rc;

	rc = fp->enumerate(fp);
	say("probe: enumerate() = %d", rc);
	deadline = now_ms() + 3000;
	while (rc == 0 && now_ms() < deadline) {
		int left = (int)(deadline - now_ms());
		struct hal_event ev;

		if (poll(&pfd, 1, left > 0 ? left : 0) <= 0)
			continue;
		if (read(ev_pipe[0], &ev, sizeof(ev)) != (ssize_t)sizeof(ev))
			continue;
		say("probe: event type=%d a=%d fid=%u rem=%u",
		    ev.type, ev.a, ev.fid, ev.rem);
		if ((ev.type == FP_MSG_ENUMERATED && ev.rem == 0) ||
		    ev.type == FP_MSG_ERROR)
			break;
	}
	rc = fp->common.close(&fp->common);
	say("probe: close() = %d", rc);
	return 0;
}

int main(int argc, char **argv, char **envp)
{
	bool probe_mode = false;
	struct sockaddr_un addr;
	char cbuf[512];
	size_t clen = 0;
	int srv_fd, i;

	(void)envp;
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--probe"))
			probe_mode = true;
		else if (!strcmp(argv[i], "--socket") && i + 1 < argc)
			socket_path = argv[++i];
		else if (!strcmp(argv[i], "--store") && i + 1 < argc)
			store_path = argv[++i];
		else if (!strcmp(argv[i], "--hal") && i + 1 < argc)
			hal_path = argv[++i];
		else if (!strcmp(argv[i], "--enroll-timeout") && i + 1 < argc)
			enroll_timeout_s = (uint32_t)atoi(argv[++i]);
		else {
			say("usage: %s [--probe] [--socket P] [--store DIR] [--hal SO] [--enroll-timeout S]",
			    argv[0]);
			return 2;
		}
	}

	signal(SIGPIPE, SIG_IGN);
	signal(SIGTERM, on_signal);
	signal(SIGINT, on_signal);

	if (pipe2(ev_pipe, O_CLOEXEC | O_NONBLOCK) < 0) {
		say("pipe2 failed: errno=%d", errno);
		return 1;
	}
	if (!load_hal())
		return 1;
	if (probe_mode)
		return run_probe();

	srv_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (srv_fd < 0) {
		say("socket failed: errno=%d", errno);
		return 1;
	}
	unlink(socket_path);
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", socket_path);
	if (bind(srv_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
	    listen(srv_fd, 4) < 0) {
		say("bind/listen %s failed: errno=%d", socket_path, errno);
		return 1;
	}
	chmod(socket_path, 0600);
	say("apollo bridge: listening on %s", socket_path);

	while (!stop_flag) {
		struct pollfd pfds[3];
		int nfds = 2, idx_cli = -1;

		pfds[0].fd = ev_pipe[0];
		pfds[0].events = POLLIN;
		pfds[1].fd = srv_fd;
		pfds[1].events = POLLIN;
		if (client_fd >= 0) {
			idx_cli = nfds++;
			pfds[idx_cli].fd = client_fd;
			pfds[idx_cli].events = POLLIN;
		}
		if (poll(pfds, (unsigned long)nfds, -1) < 0) {
			if (errno == EINTR)
				continue;
			break;
		}

		if (pfds[0].revents & POLLIN) {
			struct hal_event ev;

			while (read(ev_pipe[0], &ev, sizeof(ev)) == (ssize_t)sizeof(ev))
				handle_hal_event(&ev);
		}

		if (pfds[1].revents & POLLIN) {
			int nfd = accept4(srv_fd, NULL, NULL,
					  SOCK_NONBLOCK | SOCK_CLOEXEC);

			if (nfd >= 0) {
				/* A new client replaces the old one and its operation */
				if (client_fd >= 0)
					close(client_fd);
				cancel_op();
				client_fd = nfd;
				clen = 0;
				reply("READY 0 0 0");
			}
		}

		if (idx_cli >= 0 && client_fd >= 0 &&
		    (pfds[idx_cli].revents & (POLLIN | POLLHUP | POLLERR))) {
			ssize_t n = read(client_fd, cbuf + clen, sizeof(cbuf) - 1 - clen);

			if (n <= 0) {
				close(client_fd);
				client_fd = -1;
				clen = 0;
				cancel_op();
			} else {
				char *nl;

				clen += (size_t)n;
				cbuf[clen] = '\0';
				while ((nl = strchr(cbuf, '\n'))) {
					size_t consumed = (size_t)(nl - cbuf) + 1;

					*nl = '\0';
					if (nl > cbuf && nl[-1] == '\r')
						nl[-1] = '\0';
					handle_command(cbuf);
					clen -= consumed;
					memmove(cbuf, nl + 1, clen + 1);
				}
				if (clen >= sizeof(cbuf) - 1)
					clen = 0;
			}
		}
	}

	cancel_op();
	fp->common.close(&fp->common);
	if (client_fd >= 0)
		close(client_fd);
	close(srv_fd);
	unlink(socket_path);
	return 0;
}
