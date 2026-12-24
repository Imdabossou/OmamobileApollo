// SPDX-License-Identifier: GPL-2.0-only
/*
 * qseecom-user: Qualcomm's /dev/qseecom user interface on mainline.
 *
 * Vendor userspace (libQSEEComAPI.so, qseecomd and the HALs built on them)
 * talks to the secure world's trusted apps through /dev/qseecom: it loads
 * an app from its split image, gives it a shared buffer, sends it commands
 * and serves "listeners", the storage the secure world asks the normal world
 * for (RPMB, files). This is that interface, with the ioctl ABI of
 * Qualcomm's include/uapi/linux/qseecom.h, written for mainline's SCM and
 * dma-buf code: buffers come from a dma-buf heap (the chroot's libion maps
 * ION onto one) and must be physically contiguous.
 *
 * What it leaves out, and why:
 *  - cmnlib and cmnlib64: the bootloader loads both when the secure app
 *    region is set up by it (qcom,appsbl-qseecom-support), so no region
 *    notification and no library loading here;
 *  - reentrancy: every secure call is serialised, and a call blocked on a
 *    busy listener waits for it, then continues (CONTINUE_BLOCKED_REQUEST);
 *  - RPMB key provisioning and erase, key management, QTEEC sessions and
 *    external ELF loading: refused. The first two can't be undone.
 *
 * Only on a device tree node "qcom,qseecom" that carries
 * qcom,appsbl-qseecom-support.
 */

#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/elf.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/firmware/qcom/qcom_tzmem.h>
#include <linux/fs.h>
#include <linux/iosys-map.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/unaligned.h>
#include <linux/wait.h>

#include "qcom_scm.h"

/* include/uapi/linux/qseecom.h */
#define MAX_ION_FD		4
#define MAX_APP_NAME_SIZE	64

struct qseecom_register_listener_req {
	u32 listener_id;
	s32 ifd_data_fd;
	void __user *virt_sb_base;
	u32 sb_size;
};

struct qseecom_send_cmd_req {
	void __user *cmd_req_buf;
	unsigned int cmd_req_len;
	void __user *resp_buf;
	unsigned int resp_len;
};

struct qseecom_ion_fd_info {
	s32 fd;
	u32 cmd_buf_offset;
};

struct qseecom_send_modfd_cmd_req {
	void __user *cmd_req_buf;
	unsigned int cmd_req_len;
	void __user *resp_buf;
	unsigned int resp_len;
	struct qseecom_ion_fd_info ifd_data[MAX_ION_FD];
};

struct qseecom_load_img_req {
	u32 mdt_len;
	u32 img_len;
	s32 ifd_data_fd;
	char img_name[MAX_APP_NAME_SIZE];
	u32 app_arch;
	u32 app_id;
};

struct qseecom_set_sb_mem_param_req {
	s32 ifd_data_fd;
	void __user *virt_sb_base;
	u32 sb_len;
};

struct qseecom_qseos_version_req {
	unsigned int qseos_version;
};

struct qseecom_qseos_app_load_query {
	char app_name[MAX_APP_NAME_SIZE];
	u32 app_id;
	u32 app_arch;
};

struct qseecom_send_svc_cmd_req {
	u32 cmd_id;
	void __user *cmd_req_buf;
	unsigned int cmd_req_len;
	void __user *resp_buf;
	unsigned int resp_len;
};

struct qseecom_send_modfd_listener_resp {
	void __user *resp_buf_ptr;
	unsigned int resp_len;
	struct qseecom_ion_fd_info ifd_data[MAX_ION_FD];
};

#define QSEECOM_IOC_MAGIC	0x97
#define QSEECOM_IOCTL_REGISTER_LISTENER_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 1, struct qseecom_register_listener_req)
#define QSEECOM_IOCTL_UNREGISTER_LISTENER_REQ	_IO(QSEECOM_IOC_MAGIC, 2)
#define QSEECOM_IOCTL_SEND_CMD_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 3, struct qseecom_send_cmd_req)
#define QSEECOM_IOCTL_SEND_MODFD_CMD_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 4, struct qseecom_send_modfd_cmd_req)
#define QSEECOM_IOCTL_RECEIVE_REQ		_IO(QSEECOM_IOC_MAGIC, 5)
#define QSEECOM_IOCTL_SEND_RESP_REQ		_IO(QSEECOM_IOC_MAGIC, 6)
#define QSEECOM_IOCTL_LOAD_APP_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 7, struct qseecom_load_img_req)
#define QSEECOM_IOCTL_SET_MEM_PARAM_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 8, struct qseecom_set_sb_mem_param_req)
#define QSEECOM_IOCTL_UNLOAD_APP_REQ		_IO(QSEECOM_IOC_MAGIC, 9)
#define QSEECOM_IOCTL_GET_QSEOS_VERSION_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 10, struct qseecom_qseos_version_req)
#define QSEECOM_IOCTL_PERF_ENABLE_REQ		_IO(QSEECOM_IOC_MAGIC, 11)
#define QSEECOM_IOCTL_PERF_DISABLE_REQ		_IO(QSEECOM_IOC_MAGIC, 12)
#define QSEECOM_IOCTL_APP_LOADED_QUERY_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 15, struct qseecom_qseos_app_load_query)
#define QSEECOM_IOCTL_SEND_CMD_SERVICE_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 16, struct qseecom_send_svc_cmd_req)
#define QSEECOM_IOCTL_SEND_MODFD_RESP \
	_IOWR(QSEECOM_IOC_MAGIC, 21, struct qseecom_send_modfd_listener_resp)
#define QSEECOM_IOCTL_SET_BUS_SCALING_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 23, int)
#define QSEECOM_IOCTL_SEND_MODFD_CMD_64_REQ \
	_IOWR(QSEECOM_IOC_MAGIC, 35, struct qseecom_send_modfd_cmd_req)
#define QSEECOM_IOCTL_SEND_MODFD_RESP_64 \
	_IOWR(QSEECOM_IOC_MAGIC, 36, struct qseecom_send_modfd_listener_resp)

/* The secure world's side: include/soc/qcom/qseecomi.h */
#define OWNER_SIP		2
#define OWNER_TZ_APPS		48
#define OWNER_QSEE_OS		50
#define SVC_APP_ID_PLACEHOLDER	0
#define SVC_APP_MGR		1
#define SVC_LISTENER		2
#define SVC_RPMB		4
#define SVC_INFO		6

#define CMD_APP_START		0x01	/* SVC_APP_MGR */
#define CMD_APP_SHUTDOWN	0x02
#define CMD_APP_LOOKUP		0x03
#define CMD_LISTENER_REGISTER	0x01	/* SVC_LISTENER */
#define CMD_LISTENER_DEREGISTER	0x02
#define CMD_LISTENER_RESPONSE	0x03
#define CMD_CONTINUE_BLOCKED	0x04
#define CMD_LISTENER_RESPONSE_WL 0x05
#define CMD_APP_SEND		0x01	/* OWNER_TZ_APPS */
#define CMD_APP_SEND_WL		0x06
#define CMD_RPMB_CHECK_PROV	0x03	/* SVC_RPMB */
#define CMD_INFO_FEATURE	0x03	/* SVC_INFO */

#define RESULT_SUCCESS		0
#define RESULT_INCOMPLETE	1
#define RESULT_BLOCKED		2
#define RESULT_FAILURE		0xffffffffULL
#define RESP_APP_ID		0xee01
#define RESP_LISTENER_ID	0xee02

/* Service command ids userspace may send (QSEOS_*): only the status query */
#define QSEOS_RPMB_PROVISION_KEY_COMMAND	0x0f
#define QSEOS_RPMB_ERASE_COMMAND		0x10
#define QSEOS_RPMB_CHECK_PROV_STATUS_COMMAND	0x1b

#define FEATURE_QSEE		10
#define FEATURE_WHITELIST	15
#define WHITELIST_1_0_0		(1 << 22)

/* The table that names extra buffers a command may touch (whitelist) */
struct qsu_sglist_info {
	u32 index_and_flags;
	u32 size_or_count;
};
#define SGLIST_TABLE_SIZE	(sizeof(struct qsu_sglist_info) * MAX_ION_FD)
#define SGLIST_INDEX(contig, off) \
	((u32)(((contig) ? BIT(31) : 0) | ((off) & 0x3fffffff)))

#define PHYS_4G			(1ULL << 32)

/* A physically contiguous dma-buf, mapped for the secure world */
struct qsu_buf {
	struct dma_buf *dmabuf;
	struct dma_buf_attachment *attach;
	struct sg_table *sgt;
	phys_addr_t phys;
	size_t len;
	struct iosys_map map;
	u64 bridge;
};

struct qsu_app {
	struct list_head list;
	u32 id;
	u32 arch;
	unsigned int refs;
	bool ours;		/* loaded here, so unloaded here */
	char name[MAX_APP_NAME_SIZE];
};

struct qsu_listener {
	struct list_head list;
	u32 id;
	struct qsu_buf sb;
	unsigned long user_sb;
	u32 sb_len;
	struct qsu_sglist_info *table;	/* qcom_tzmem */
	wait_queue_head_t rcv_wq;
	bool rcv_req;
	bool send_resp;
	bool in_use;
	bool abort;
};

enum qsu_type { QSU_NONE, QSU_APP, QSU_LISTENER, QSU_SERVICE };

struct qsu_client {
	struct mutex lock;		/* one ioctl at a time per open file */
	enum qsu_type type;
	struct qsu_app *app;
	struct qsu_buf sb;
	unsigned long user_sb;
	u32 sb_len;
	struct qsu_sglist_info *table;	/* qcom_tzmem */
	struct qsu_listener *lsnr;
};

static struct {
	struct device *dev;
	struct qcom_tzmem_pool *pool;
	u32 version;
	bool whitelist;
	struct mutex app_lock;		/* every secure call but a listener's own */
	struct mutex lsnr_lock;		/* the listener list and its flags */
	struct list_head apps;		/* under app_lock */
	struct list_head lsnrs;		/* under lsnr_lock */
	wait_queue_head_t resp_wq;	/* listener responses, listener freed */
} qsu;

/* One SCM call into the secure world. */
static int qsu_call(u32 owner, u32 svc, u32 cmd, u32 arginfo,
		    const u64 *args, unsigned int nargs, u64 res[3])
{
	int ret = qcom_scm_qseecom_raw_call(owner, svc, cmd, arginfo,
					    args, nargs, res);
	unsigned int i;

	/* QSEE's result, type and data are 32-bit (Qualcomm's driver keeps u32) */
	for (i = 0; i < 3; i++)
		res[i] = lower_32_bits(res[i]);
	dev_dbg(qsu.dev, "call %u/%u/%u: %d result %llx type %llx data %llx\n",
		owner, svc, cmd, ret, res[0], res[1], res[2]);
	return ret;
}

static void qsu_buf_put(struct qsu_buf *b)
{
	if (!b->dmabuf)
		return;
	if (b->bridge)
		qcom_tzmem_shm_bridge_delete(b->bridge);
	if (!iosys_map_is_null(&b->map))
		dma_buf_vunmap_unlocked(b->dmabuf, &b->map);
	if (b->sgt)
		dma_buf_unmap_attachment_unlocked(b->attach, b->sgt,
						  DMA_BIDIRECTIONAL);
	if (b->attach)
		dma_buf_detach(b->dmabuf, b->attach);
	dma_buf_put(b->dmabuf);
	memset(b, 0, sizeof(*b));
}

/*
 * Map a dma-buf fd for the secure world: it must be one physically
 * contiguous run. @vmap also maps it for the kernel, for patching addresses
 * into it.
 */
static int qsu_buf_get(int fd, struct qsu_buf *b, bool vmap)
{
	struct scatterlist *sg;
	phys_addr_t next;
	unsigned int i;
	int ret;

	memset(b, 0, sizeof(*b));
	if (fd < 0)
		return -EINVAL;
	b->dmabuf = dma_buf_get(fd);
	if (IS_ERR(b->dmabuf)) {
		ret = PTR_ERR(b->dmabuf);
		b->dmabuf = NULL;
		return ret;
	}
	b->attach = dma_buf_attach(b->dmabuf, qsu.dev);
	if (IS_ERR(b->attach)) {
		ret = PTR_ERR(b->attach);
		b->attach = NULL;
		goto err;
	}
	b->sgt = dma_buf_map_attachment_unlocked(b->attach, DMA_BIDIRECTIONAL);
	if (IS_ERR(b->sgt)) {
		ret = PTR_ERR(b->sgt);
		b->sgt = NULL;
		goto err;
	}
	b->phys = sg_phys(b->sgt->sgl);
	next = b->phys;
	for_each_sgtable_sg(b->sgt, sg, i) {
		if (sg_phys(sg) != next) {
			dev_err(qsu.dev, "dma-buf %d is not contiguous\n", fd);
			ret = -EINVAL;
			goto err;
		}
		next += sg->length;
	}
	b->len = next - b->phys;
	if (vmap) {
		ret = dma_buf_vmap_unlocked(b->dmabuf, &b->map);
		if (ret)
			goto err;
		if (b->map.is_iomem) {
			ret = -EINVAL;
			goto err;
		}
	}
	ret = qcom_tzmem_shm_bridge_create(b->phys, PAGE_ALIGN(b->len),
					   &b->bridge);
	if (ret)
		goto err;
	return 0;
err:
	qsu_buf_put(b);
	return ret;
}

/* Before a secure call reads the buffer, and after it wrote it. */
static void qsu_buf_to_tz(struct qsu_buf *b)
{
	if (b->sgt)
		dma_sync_sgtable_for_device(qsu.dev, b->sgt, DMA_BIDIRECTIONAL);
}

static void qsu_buf_from_tz(struct qsu_buf *b)
{
	if (b->sgt)
		dma_sync_sgtable_for_cpu(qsu.dev, b->sgt, DMA_BIDIRECTIONAL);
}

/* A user pointer inside a shared buffer, as the secure world's address. */
static int qsu_uptr(unsigned long base, u32 len, phys_addr_t phys,
		    const void __user *p, u32 n, u64 *out)
{
	unsigned long u = (unsigned long)p;

	if (u < base || n > len || u - base > len - n)
		return -EINVAL;
	*out = phys + (u - base);
	return 0;
}

static struct qsu_listener *qsu_find_lsnr(u32 id)
{
	struct qsu_listener *l;

	lockdep_assert_held(&qsu.lsnr_lock);
	list_for_each_entry(l, &qsu.lsnrs, list)
		if (l->id == id)
			return l;
	return NULL;
}

/*
 * The secure world answered INCOMPLETE (it needs a listener) or BLOCKED (the
 * listener it needs is busy): serve that until it answers something else.
 * Called with app_lock held; the listener's own ioctls don't take it.
 */
static int qsu_serve(u64 res[3])
{
	struct qsu_listener *l;
	u64 args[4];
	u32 id;
	int ret;

	for (;;) {
		if (res[0] == RESULT_BLOCKED) {
			/* res[2]: the busy listener; res[1]: the session */
			id = res[2];
			mutex_lock(&qsu.lsnr_lock);
			l = qsu_find_lsnr(id);
			mutex_unlock(&qsu.lsnr_lock);
			if (!l)
				return -ENODATA;
			wait_event(qsu.resp_wq, !READ_ONCE(l->in_use) ||
					READ_ONCE(l->abort));
			args[0] = res[1];
			ret = qsu_call(OWNER_QSEE_OS, SVC_LISTENER,
				       CMD_CONTINUE_BLOCKED,
				       QCOM_SCM_ARGS(1), args, 1, res);
			if (ret)
				return ret;
			continue;
		}
		if (res[0] != RESULT_INCOMPLETE)
			break;

		id = res[2];
		mutex_lock(&qsu.lsnr_lock);
		l = qsu_find_lsnr(id);
		if (l && !l->abort) {
			qsu_buf_from_tz(&l->sb);
			l->in_use = true;
			l->send_resp = false;
			l->rcv_req = true;
			wake_up_interruptible(&l->rcv_wq);
		}
		mutex_unlock(&qsu.lsnr_lock);

		if (l) {
			/*
			 * The secure world waits for this answer whatever
			 * happens to the caller, so no signal ends the wait;
			 * the listener going away does.
			 */
			wait_event(qsu.resp_wq, READ_ONCE(l->send_resp) ||
					READ_ONCE(l->abort));
		} else {
			dev_err(qsu.dev, "no listener %u\n", id);
		}

		mutex_lock(&qsu.lsnr_lock);
		args[0] = id;
		args[1] = (l && !l->abort) ? RESULT_SUCCESS : RESULT_FAILURE;
		if (l)
			qsu_buf_to_tz(&l->sb);
		if (qsu.whitelist && l) {
			args[2] = qcom_tzmem_to_phys(l->table);
			args[3] = SGLIST_TABLE_SIZE;
			ret = qsu_call(OWNER_QSEE_OS, SVC_LISTENER,
				       CMD_LISTENER_RESPONSE_WL,
				       QCOM_SCM_ARGS(4, QCOM_SCM_VAL,
						     QCOM_SCM_VAL, QCOM_SCM_RW,
						     QCOM_SCM_VAL),
				       args, 4, res);
		} else {
			ret = qsu_call(OWNER_QSEE_OS, SVC_LISTENER,
				       CMD_LISTENER_RESPONSE, QCOM_SCM_ARGS(2),
				       args, 2, res);
		}
		if (l) {
			memset(l->table, 0, SGLIST_TABLE_SIZE);
			l->in_use = false;
			l->send_resp = false;
		}
		mutex_unlock(&qsu.lsnr_lock);
		wake_up_all(&qsu.resp_wq);
		if (ret)
			return ret;
		if (!l)
			return -ENODATA;
	}
	return res[0] == RESULT_SUCCESS ? 0 : -EIO;
}

/* Look an app up in the secure world: 0 and *id = 0 when it isn't loaded. */
static int qsu_lookup(const char *name, u32 *id)
{
	size_t n = strnlen(name, MAX_APP_NAME_SIZE - 1);
	char *buf __free(qcom_tzmem) = NULL;
	u64 args[2], res[3];
	int ret;

	*id = 0;
	buf = qcom_tzmem_alloc(qsu.pool, MAX_APP_NAME_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	memset(buf, 0, MAX_APP_NAME_SIZE);
	memcpy(buf, name, n);
	args[0] = qcom_tzmem_to_phys(buf);
	args[1] = n;
	ret = qsu_call(OWNER_QSEE_OS, SVC_APP_MGR, CMD_APP_LOOKUP,
		       QCOM_SCM_ARGS(2, QCOM_SCM_RW, QCOM_SCM_VAL),
		       args, 2, res);
	if (ret)
		return ret;
	if (res[0] == RESULT_FAILURE)
		return 0;
	if (res[0] != RESULT_SUCCESS || res[1] != RESP_APP_ID)
		return -EIO;
	*id = res[2];
	return 0;
}

static struct qsu_app *qsu_find_app(u32 id)
{
	struct qsu_app *a;

	lockdep_assert_held(&qsu.app_lock);
	list_for_each_entry(a, &qsu.apps, list)
		if (a->id == id)
			return a;
	return NULL;
}

/* Count a reference to app @id, adding it to the list if it is new. */
static struct qsu_app *qsu_ref_app(u32 id, const char *name, u32 arch,
				   bool ours)
{
	struct qsu_app *a = qsu_find_app(id);

	if (a) {
		if (a->refs == UINT_MAX)
			return ERR_PTR(-EOVERFLOW);
		a->refs++;
		return a;
	}
	a = kzalloc(sizeof(*a), GFP_KERNEL);
	if (!a)
		return ERR_PTR(-ENOMEM);
	a->id = id;
	a->arch = arch;
	a->refs = 1;
	a->ours = ours;
	strscpy(a->name, name, sizeof(a->name));
	list_add_tail(&a->list, &qsu.apps);
	return a;
}

/* Drop a reference; the last one unloads an app this driver loaded. */
static void qsu_unref_app(struct qsu_app *a)
{
	u64 args[1], res[3];
	int ret;

	lockdep_assert_held(&qsu.app_lock);
	if (--a->refs)
		return;
	if (a->ours) {
		args[0] = a->id;
		ret = qsu_call(OWNER_QSEE_OS, SVC_APP_MGR, CMD_APP_SHUTDOWN,
			       QCOM_SCM_ARGS(1), args, 1, res);
		if (!ret)
			ret = qsu_serve(res);
		if (ret)
			dev_warn(qsu.dev, "unloading %s: %d\n", a->name, ret);
	}
	list_del(&a->list);
	kfree(a);
}

static int qsu_bind_app(struct qsu_client *c, struct qsu_app *a)
{
	if (c->type != QSU_NONE)
		return -EBUSY;
	c->type = QSU_APP;
	c->app = a;
	return 0;
}

static long qsu_load_app(struct qsu_client *c, void __user *argp)
{
	struct qseecom_load_img_req req;
	struct qsu_buf img;
	struct qsu_app *a;
	u64 args[3], res[3];
	u32 id;
	int ret;

	if (copy_from_user(&req, argp, sizeof(req)))
		return -EFAULT;
	req.img_name[MAX_APP_NAME_SIZE - 1] = '\0';
	if (req.app_arch != ELFCLASS64 && req.app_arch != ELFCLASS32)
		return -EINVAL;
	if (c->type != QSU_NONE)
		return -EBUSY;

	mutex_lock(&qsu.app_lock);
	ret = qsu_lookup(req.img_name, &id);
	if (ret)
		goto out;
	if (id) {
		a = qsu_ref_app(id, req.img_name, req.app_arch, false);
		if (IS_ERR(a)) {
			ret = PTR_ERR(a);
			goto out;
		}
		goto bind;
	}

	ret = qsu_buf_get(req.ifd_data_fd, &img, false);
	if (ret)
		goto out;
	if (!req.mdt_len || req.mdt_len > img.len || req.img_len > img.len ||
	    (req.app_arch == ELFCLASS32 && img.phys + img.len > PHYS_4G)) {
		qsu_buf_put(&img);
		ret = -EINVAL;
		goto out;
	}
	qsu_buf_to_tz(&img);
	args[0] = req.mdt_len;
	args[1] = req.img_len;
	args[2] = img.phys;
	ret = qsu_call(OWNER_QSEE_OS, SVC_APP_MGR, CMD_APP_START,
		       QCOM_SCM_ARGS(3), args, 3, res);
	if (!ret && (res[0] == RESULT_INCOMPLETE || res[0] == RESULT_BLOCKED)) {
		ret = qsu_serve(res);
		if (ret && res[1] == RESP_APP_ID && res[2]) {
			/* The secure world made the app: take it back out */
			args[0] = res[2];
			qsu_call(OWNER_QSEE_OS, SVC_APP_MGR, CMD_APP_SHUTDOWN,
				 QCOM_SCM_ARGS(1), args, 1, res);
		}
	} else if (!ret && res[0] != RESULT_SUCCESS) {
		ret = -EIO;
	}
	qsu_buf_put(&img);
	if (ret) {
		dev_err(qsu.dev, "loading %s: %d\n", req.img_name, ret);
		goto out;
	}
	if (res[1] != RESP_APP_ID || !res[2]) {
		dev_err(qsu.dev, "loading %s: no app id\n", req.img_name);
		ret = -EIO;
		goto out;
	}
	id = res[2];
	a = qsu_ref_app(id, req.img_name, req.app_arch, true);
	if (IS_ERR(a)) {
		ret = PTR_ERR(a);
		goto out;
	}
	dev_info(qsu.dev, "loaded %s as app %u\n", req.img_name, id);
bind:
	ret = qsu_bind_app(c, a);
	if (!ret) {
		req.app_id = a->id;
		if (copy_to_user(argp, &req, sizeof(req))) {
			c->type = QSU_NONE;
			c->app = NULL;
			ret = -EFAULT;
		}
	}
	if (ret)
		qsu_unref_app(a);
out:
	mutex_unlock(&qsu.app_lock);
	return ret;
}

/* -EEXIST, and the client bound to it, when the app is already loaded. */
static long qsu_query_app(struct qsu_client *c, void __user *argp)
{
	struct qseecom_qseos_app_load_query q;
	struct qsu_app *a;
	u32 id;
	int ret;

	if (copy_from_user(&q, argp, sizeof(q)))
		return -EFAULT;
	q.app_name[MAX_APP_NAME_SIZE - 1] = '\0';
	if (c->type != QSU_NONE)
		return -EBUSY;

	mutex_lock(&qsu.app_lock);
	ret = qsu_lookup(q.app_name, &id);
	if (ret || !id)
		goto out;
	a = qsu_ref_app(id, q.app_name, 0, false);
	if (IS_ERR(a)) {
		ret = PTR_ERR(a);
		goto out;
	}
	ret = qsu_bind_app(c, a);
	if (ret) {
		qsu_unref_app(a);
		goto out;
	}
	q.app_id = a->id;
	q.app_arch = a->arch;
	if (copy_to_user(argp, &q, sizeof(q)))
		ret = -EFAULT;
	else
		ret = -EEXIST;
out:
	mutex_unlock(&qsu.app_lock);
	return ret;
}

static long qsu_unload_app(struct qsu_client *c)
{
	if (c->type != QSU_APP)
		return -EINVAL;
	mutex_lock(&qsu.app_lock);
	qsu_unref_app(c->app);
	mutex_unlock(&qsu.app_lock);
	c->app = NULL;
	c->type = QSU_NONE;
	return 0;
}

static long qsu_set_mem(struct qsu_client *c, void __user *argp)
{
	struct qseecom_set_sb_mem_param_req req;
	int ret;

	if (copy_from_user(&req, argp, sizeof(req)))
		return -EFAULT;
	if (!req.virt_sb_base || !req.sb_len ||
	    !access_ok(req.virt_sb_base, req.sb_len))
		return -EINVAL;
	if (c->sb.dmabuf)
		return -EBUSY;
	ret = qsu_buf_get(req.ifd_data_fd, &c->sb, true);
	if (ret)
		return ret;
	if (req.sb_len > c->sb.len) {
		qsu_buf_put(&c->sb);
		return -EINVAL;
	}
	c->user_sb = (unsigned long)req.virt_sb_base;
	c->sb_len = req.sb_len;
	return 0;
}

/*
 * Write the secure-world address of each extra dma-buf into the command (a
 * u32, or a u64 for the _64 ioctls) and name it in the whitelist table.
 * @field_base: the kernel mapping of the buffer the offsets count from.
 */
static int qsu_patch_fds(const struct qseecom_ion_fd_info *ifd,
			 void *field_base, size_t room, size_t base_off,
			 bool wide, bool app32, struct qsu_sglist_info *table)
{
	size_t w = wide ? sizeof(u64) : sizeof(u32);
	struct qsu_buf b;
	unsigned int i;
	int ret;

	for (i = 0; i < MAX_ION_FD; i++) {
		if (ifd[i].fd <= 0)
			continue;
		if (ifd[i].cmd_buf_offset > room || room - ifd[i].cmd_buf_offset < w)
			return -EINVAL;
		ret = qsu_buf_get(ifd[i].fd, &b, false);
		if (ret)
			return ret;
		if ((!wide || app32) && b.phys + b.len > PHYS_4G) {
			qsu_buf_put(&b);
			return -EFAULT;
		}
		qsu_buf_to_tz(&b);
		if (wide)
			put_unaligned((u64)b.phys,
				      (u64 *)(field_base + ifd[i].cmd_buf_offset));
		else
			put_unaligned((u32)b.phys,
				      (u32 *)(field_base + ifd[i].cmd_buf_offset));
		table[i].index_and_flags =
			SGLIST_INDEX(true, base_off + ifd[i].cmd_buf_offset);
		table[i].size_or_count = b.len;
		/*
		 * The address stays valid after the put: the caller holds the
		 * fd, so the buffer outlives this command.
		 */
		qsu_buf_put(&b);
	}
	return 0;
}

static long qsu_send(struct qsu_client *c, void __user *argp, bool modfd,
		     bool wide)
{
	struct qseecom_send_modfd_cmd_req req = {};
	size_t sz = modfd ? sizeof(req) : sizeof(struct qseecom_send_cmd_req);
	u64 req_pa, rsp_pa, args[7], res[3];
	size_t off = 0;
	int ret;

	if (copy_from_user(&req, argp, sz))
		return -EFAULT;
	if (c->type != QSU_APP || !c->sb.dmabuf)
		return -EINVAL;
	if (!req.cmd_req_len || req.cmd_req_len > c->sb_len ||
	    req.resp_len > c->sb_len - req.cmd_req_len)
		return -EINVAL;
	ret = qsu_uptr(c->user_sb, c->sb_len, c->sb.phys, req.cmd_req_buf,
		       req.cmd_req_len, &req_pa);
	if (ret)
		return ret;
	ret = qsu_uptr(c->user_sb, c->sb_len, c->sb.phys, req.resp_buf,
		       req.resp_len, &rsp_pa);
	if (ret)
		return ret;
	if (c->app->arch == ELFCLASS32 &&
	    (req_pa + req.cmd_req_len > PHYS_4G ||
	     rsp_pa + req.resp_len > PHYS_4G))
		return -EFAULT;

	mutex_lock(&qsu.app_lock);
	memset(c->table, 0, SGLIST_TABLE_SIZE);
	if (modfd) {
		off = (unsigned long)req.cmd_req_buf - c->user_sb;
		ret = qsu_patch_fds(req.ifd_data, c->sb.map.vaddr + off,
				    req.cmd_req_len, 0, wide,
				    c->app->arch == ELFCLASS32, c->table);
		if (ret)
			goto unpatch;
	}
	qsu_buf_to_tz(&c->sb);
	args[0] = c->app->id;
	args[1] = req_pa;
	args[2] = req.cmd_req_len;
	args[3] = rsp_pa;
	args[4] = req.resp_len;
	if (qsu.whitelist) {
		args[5] = qcom_tzmem_to_phys(c->table);
		args[6] = SGLIST_TABLE_SIZE;
		ret = qsu_call(OWNER_TZ_APPS, SVC_APP_ID_PLACEHOLDER,
			       CMD_APP_SEND_WL,
			       QCOM_SCM_ARGS(7, QCOM_SCM_VAL, QCOM_SCM_RW,
					     QCOM_SCM_VAL, QCOM_SCM_RW,
					     QCOM_SCM_VAL, QCOM_SCM_RW,
					     QCOM_SCM_VAL),
			       args, 7, res);
	} else {
		ret = qsu_call(OWNER_TZ_APPS, SVC_APP_ID_PLACEHOLDER,
			       CMD_APP_SEND,
			       QCOM_SCM_ARGS(5, QCOM_SCM_VAL, QCOM_SCM_RW,
					     QCOM_SCM_VAL, QCOM_SCM_RW,
					     QCOM_SCM_VAL),
			       args, 5, res);
	}
	if (!ret)
		ret = qsu_serve(res);
	qsu_buf_from_tz(&c->sb);
unpatch:
	if (modfd) {
		/* Take the addresses back out, as Qualcomm's driver does */
		size_t w = wide ? sizeof(u64) : sizeof(u32);
		unsigned int i;

		for (i = 0; i < MAX_ION_FD; i++)
			if (req.ifd_data[i].fd > 0 &&
			    req.ifd_data[i].cmd_buf_offset <= req.cmd_req_len &&
			    req.cmd_req_len - req.ifd_data[i].cmd_buf_offset >= w)
				memset(c->sb.map.vaddr + off +
				       req.ifd_data[i].cmd_buf_offset, 0, w);
		qsu_buf_to_tz(&c->sb);
	}
	memset(c->table, 0, SGLIST_TABLE_SIZE);
	mutex_unlock(&qsu.app_lock);
	return ret;
}

/*
 * Called with app_lock held. The size is the whole buffer's, not what the
 * listener uses of it: the secure world refuses one that isn't whole pages.
 */
static int qsu_tz_register(struct qsu_listener *l)
{
	u64 args[3] = { l->id, l->sb.phys, l->sb.len }, res[3];
	int ret;

	ret = qsu_call(OWNER_QSEE_OS, SVC_LISTENER, CMD_LISTENER_REGISTER,
		       QCOM_SCM_ARGS(3, QCOM_SCM_VAL, QCOM_SCM_RW,
				     QCOM_SCM_VAL),
		       args, 3, res);
	if (!ret && res[0] == RESULT_SUCCESS)
		return 0;
	dev_warn(qsu.dev, "registering listener %u: %d/%llx/%llx/%llx\n",
		 l->id, ret, ret ? 0 : res[0], ret ? 0 : res[1],
		 ret ? 0 : res[2]);
	return ret ?: -EPERM;
}

static long qsu_register_listener(struct qsu_client *c, void __user *argp)
{
	struct qseecom_register_listener_req req;
	struct qsu_listener *l;
	int ret;

	if (copy_from_user(&req, argp, sizeof(req)))
		return -EFAULT;
	if (c->type != QSU_NONE)
		return -EBUSY;
	if (!req.virt_sb_base || !req.sb_size ||
	    !access_ok(req.virt_sb_base, req.sb_size))
		return -EINVAL;

	l = kzalloc(sizeof(*l), GFP_KERNEL);
	if (!l)
		return -ENOMEM;
	l->table = qcom_tzmem_alloc(qsu.pool, SGLIST_TABLE_SIZE, GFP_KERNEL);
	if (!l->table) {
		kfree(l);
		return -ENOMEM;
	}
	memset(l->table, 0, SGLIST_TABLE_SIZE);
	init_waitqueue_head(&l->rcv_wq);
	l->id = req.listener_id;
	ret = qsu_buf_get(req.ifd_data_fd, &l->sb, true);
	if (ret)
		goto err_free;
	if (req.sb_size > l->sb.len) {
		ret = -EINVAL;
		goto err_put;
	}
	l->user_sb = (unsigned long)req.virt_sb_base;
	l->sb_len = req.sb_size;

	mutex_lock(&qsu.app_lock);
	mutex_lock(&qsu.lsnr_lock);
	if (qsu_find_lsnr(l->id)) {
		mutex_unlock(&qsu.lsnr_lock);
		mutex_unlock(&qsu.app_lock);
		ret = -EBUSY;
		goto err_put;
	}
	mutex_unlock(&qsu.lsnr_lock);
	ret = qsu_tz_register(l);
	if (!ret) {
		mutex_lock(&qsu.lsnr_lock);
		list_add_tail(&l->list, &qsu.lsnrs);
		mutex_unlock(&qsu.lsnr_lock);
		c->type = QSU_LISTENER;
		c->lsnr = l;
	}
	mutex_unlock(&qsu.app_lock);
	if (ret)
		goto err_put;
	dev_info(qsu.dev, "listener %u registered\n", l->id);
	return 0;
err_put:
	qsu_buf_put(&l->sb);
err_free:
	qcom_tzmem_free(l->table);
	kfree(l);
	return ret;
}

static void qsu_drop_listener(struct qsu_client *c)
{
	struct qsu_listener *l = c->lsnr;
	u64 args[1], res[3];
	int ret;

	/* Fail whatever waits on it, then tell the secure world */
	mutex_lock(&qsu.lsnr_lock);
	l->abort = true;
	mutex_unlock(&qsu.lsnr_lock);
	wake_up_all(&qsu.resp_wq);
	wake_up_all(&l->rcv_wq);

	mutex_lock(&qsu.app_lock);
	args[0] = l->id;
	ret = qsu_call(OWNER_QSEE_OS, SVC_LISTENER, CMD_LISTENER_DEREGISTER,
		       QCOM_SCM_ARGS(1), args, 1, res);
	if (ret || res[0] != RESULT_SUCCESS)
		dev_warn(qsu.dev, "deregistering listener %u: %d/%llx\n",
			 l->id, ret, res[0]);
	mutex_lock(&qsu.lsnr_lock);
	list_del(&l->list);
	mutex_unlock(&qsu.lsnr_lock);
	mutex_unlock(&qsu.app_lock);

	qsu_buf_put(&l->sb);
	qcom_tzmem_free(l->table);
	kfree(l);
	c->lsnr = NULL;
	c->type = QSU_NONE;
}

static long qsu_receive(struct qsu_client *c)
{
	struct qsu_listener *l = c->lsnr;
	int ret;

	if (c->type != QSU_LISTENER)
		return -ENODATA;
	ret = wait_event_interruptible(l->rcv_wq,
				       READ_ONCE(l->rcv_req) ||
				       READ_ONCE(l->abort));
	if (ret)
		return ret;
	mutex_lock(&qsu.lsnr_lock);
	if (l->abort)
		ret = -ENODEV;
	l->rcv_req = false;
	mutex_unlock(&qsu.lsnr_lock);
	return ret;
}

static long qsu_respond(struct qsu_client *c, void __user *argp, bool modfd,
			bool wide)
{
	struct qseecom_send_modfd_listener_resp r;
	struct qsu_listener *l = c->lsnr;
	size_t off;
	int ret = 0;

	if (c->type != QSU_LISTENER)
		return -EINVAL;
	if (modfd) {
		if (copy_from_user(&r, argp, sizeof(r)))
			return -EFAULT;
		off = (unsigned long)r.resp_buf_ptr - l->user_sb;
		if ((unsigned long)r.resp_buf_ptr < l->user_sb ||
		    off > l->sb_len || r.resp_len > l->sb_len - off)
			return -EINVAL;
	}
	mutex_lock(&qsu.lsnr_lock);
	if (!l->in_use) {
		ret = -EINVAL;
	} else if (modfd) {
		ret = qsu_patch_fds(r.ifd_data, l->sb.map.vaddr + off,
				    r.resp_len, off, wide, false, l->table);
	}
	if (!ret)
		l->send_resp = true;
	mutex_unlock(&qsu.lsnr_lock);
	wake_up_all(&qsu.resp_wq);
	return ret;
}

/* RPMB: only the provisioning status. Provisioning and erase are refused. */
static long qsu_service(struct qsu_client *c, void __user *argp)
{
	struct qseecom_send_svc_cmd_req req;
	u64 res[3];
	int ret;

	if (copy_from_user(&req, argp, sizeof(req)))
		return -EFAULT;
	if (req.cmd_id != QSEOS_RPMB_CHECK_PROV_STATUS_COMMAND) {
		dev_warn(qsu.dev, "refused service command %#x\n", req.cmd_id);
		return -EPERM;
	}
	if (c->type != QSU_NONE && c->type != QSU_SERVICE)
		return -EBUSY;
	if (!req.resp_buf || req.resp_len < sizeof(u32))
		return -EINVAL;
	c->type = QSU_SERVICE;
	mutex_lock(&qsu.app_lock);
	ret = qsu_call(OWNER_QSEE_OS, SVC_RPMB, CMD_RPMB_CHECK_PROV, 0,
		       NULL, 0, res);
	if (!ret && res[0] == RESULT_INCOMPLETE) {
		qsu_serve(res);
		/* As Qualcomm's driver: the status is the final result */
		if (put_user((u32)res[0], (u32 __user *)req.resp_buf))
			ret = -EFAULT;
	} else if (!ret && res[0] != RESULT_SUCCESS) {
		ret = -EINVAL;
	}
	mutex_unlock(&qsu.app_lock);
	return ret;
}

static long qsu_do_ioctl(struct qsu_client *c, unsigned int cmd,
			 void __user *argp);

/*
 * Serialised per open file: a client's type, app, shared buffer and listener
 * change only here. A listener blocked in RECEIVE holds its own file's lock,
 * which nothing but that file's other ioctls wants.
 */
static long qsu_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct qsu_client *c = file->private_data;
	void __user *argp = (void __user *)arg;
	long ret;

	if (mutex_lock_interruptible(&c->lock))
		return -ERESTARTSYS;
	ret = qsu_do_ioctl(c, cmd, argp);
	mutex_unlock(&c->lock);
	return ret;
}

static long qsu_do_ioctl(struct qsu_client *c, unsigned int cmd,
			 void __user *argp)
{
	struct qseecom_qseos_version_req v;

	switch (cmd) {
	case QSEECOM_IOCTL_REGISTER_LISTENER_REQ:
		return qsu_register_listener(c, argp);
	case QSEECOM_IOCTL_UNREGISTER_LISTENER_REQ:
		if (c->type != QSU_LISTENER)
			return -EINVAL;
		qsu_drop_listener(c);
		return 0;
	case QSEECOM_IOCTL_SEND_CMD_REQ:
		return qsu_send(c, argp, false, false);
	case QSEECOM_IOCTL_SEND_MODFD_CMD_REQ:
		return qsu_send(c, argp, true, false);
	case QSEECOM_IOCTL_SEND_MODFD_CMD_64_REQ:
		return qsu_send(c, argp, true, true);
	case QSEECOM_IOCTL_RECEIVE_REQ:
		return qsu_receive(c);
	case QSEECOM_IOCTL_SEND_RESP_REQ:
		return qsu_respond(c, NULL, false, false);
	case QSEECOM_IOCTL_SEND_MODFD_RESP:
		return qsu_respond(c, argp, true, false);
	case QSEECOM_IOCTL_SEND_MODFD_RESP_64:
		return qsu_respond(c, argp, true, true);
	case QSEECOM_IOCTL_LOAD_APP_REQ:
		return qsu_load_app(c, argp);
	case QSEECOM_IOCTL_SET_MEM_PARAM_REQ:
		return qsu_set_mem(c, argp);
	case QSEECOM_IOCTL_UNLOAD_APP_REQ:
		return qsu_unload_app(c);
	case QSEECOM_IOCTL_APP_LOADED_QUERY_REQ:
		return qsu_query_app(c, argp);
	case QSEECOM_IOCTL_GET_QSEOS_VERSION_REQ:
		v.qseos_version = qsu.version;
		return copy_to_user(argp, &v, sizeof(v)) ? -EFAULT : 0;
	case QSEECOM_IOCTL_SEND_CMD_SERVICE_REQ:
		return qsu_service(c, argp);
	case QSEECOM_IOCTL_PERF_ENABLE_REQ:
	case QSEECOM_IOCTL_PERF_DISABLE_REQ:
	case QSEECOM_IOCTL_SET_BUS_SCALING_REQ:
		return 0;	/* no crypto clocks to vote for here */
	default:
		dev_dbg(qsu.dev, "unsupported ioctl %#x\n", cmd);
		return -ENOTTY;
	}
}

static int qsu_open(struct inode *inode, struct file *file)
{
	struct qsu_client *c = kzalloc(sizeof(*c), GFP_KERNEL);

	if (!c)
		return -ENOMEM;
	c->table = qcom_tzmem_alloc(qsu.pool, SGLIST_TABLE_SIZE, GFP_KERNEL);
	if (!c->table) {
		kfree(c);
		return -ENOMEM;
	}
	memset(c->table, 0, SGLIST_TABLE_SIZE);
	mutex_init(&c->lock);
	file->private_data = c;
	return 0;
}

static int qsu_release(struct inode *inode, struct file *file)
{
	struct qsu_client *c = file->private_data;

	if (c->type == QSU_LISTENER)
		qsu_drop_listener(c);
	if (c->type == QSU_APP) {
		mutex_lock(&qsu.app_lock);
		qsu_unref_app(c->app);
		mutex_unlock(&qsu.app_lock);
	}
	qsu_buf_put(&c->sb);
	qcom_tzmem_free(c->table);
	mutex_destroy(&c->lock);
	kfree(c);
	return 0;
}

static const struct file_operations qsu_fops = {
	.owner = THIS_MODULE,
	.open = qsu_open,
	.release = qsu_release,
	.unlocked_ioctl = qsu_ioctl,	/* 64-bit userspace only */
};

static struct miscdevice qsu_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "qseecom",
	.fops = &qsu_fops,
	.mode = 0600,
};

static int qsu_feature(u32 id, u64 *version)
{
	u64 args[1] = { id }, res[3] = {};
	int ret;

	ret = qsu_call(OWNER_SIP, SVC_INFO, CMD_INFO_FEATURE,
		       QCOM_SCM_ARGS(1), args, 1, res);
	*version = res[0];
	return ret;
}

static int qsu_probe(struct platform_device *pdev)
{
	struct qcom_tzmem_pool_config pool = {
		.policy = QCOM_TZMEM_POLICY_ON_DEMAND,
		.initial_size = SZ_16K,
		.max_size = SZ_1M,
	};
	struct device *dev = &pdev->dev;
	u64 ver;
	int ret;

	if (!of_property_read_bool(dev->of_node, "qcom,appsbl-qseecom-support"))
		return dev_err_probe(dev, -ENODEV,
			"the bootloader didn't set up the secure app region\n");
	if (!qcom_scm_is_available())
		return -EPROBE_DEFER;
	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(64));
	if (ret)
		return ret;

	qsu.dev = dev;
	mutex_init(&qsu.app_lock);
	mutex_init(&qsu.lsnr_lock);
	INIT_LIST_HEAD(&qsu.apps);
	INIT_LIST_HEAD(&qsu.lsnrs);
	init_waitqueue_head(&qsu.resp_wq);
	qsu.pool = devm_qcom_tzmem_pool_new(dev, &pool);
	if (IS_ERR(qsu.pool))
		return PTR_ERR(qsu.pool);

	ret = qsu_feature(FEATURE_QSEE, &ver);
	if (ret)
		return dev_err_probe(dev, ret, "no QSEE version\n");
	qsu.version = ver;
	qsu.whitelist = !qsu_feature(FEATURE_WHITELIST, &ver) &&
			ver >= WHITELIST_1_0_0;

	ret = misc_register(&qsu_misc);
	if (ret)
		return ret;
	dev_info(dev, "QSEE version %#x, whitelist %s\n", qsu.version,
		 qsu.whitelist ? "yes" : "no");
	return 0;
}

static void qsu_remove(struct platform_device *pdev)
{
	misc_deregister(&qsu_misc);
}

static const struct of_device_id qsu_of_match[] = {
	{ .compatible = "qcom,qseecom" },
	{ }
};
MODULE_DEVICE_TABLE(of, qsu_of_match);

static struct platform_driver qsu_driver = {
	.probe = qsu_probe,
	.remove = qsu_remove,
	.driver = {
		.name = "qseecom-user",
		.of_match_table = qsu_of_match,
		.suppress_bind_attrs = true,
	},
};
module_platform_driver(qsu_driver);

MODULE_DESCRIPTION("Qualcomm /dev/qseecom user interface");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS("DMA_BUF");
