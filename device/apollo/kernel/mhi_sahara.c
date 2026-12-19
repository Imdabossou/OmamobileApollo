// SPDX-License-Identifier: GPL-2.0-only
/*
 * Sahara image loader for flashless PCIe modems (SDX55M on SM8250 phones).
 * Serves the images the modem SBL requests over the MHI "SAHARA" channel from
 * /lib/firmware or, for per-device data (EFS, DDR training), from a block
 * device or a file at an absolute path, and collects memory-debug crash dumps via devcoredump.
 * Protocol handling adapted from drivers/accel/qaic/sahara.c.
 */

#include <linux/blkdev.h>
#include <linux/devcoredump.h>
#include <linux/firmware.h>
#include <linux/kernel_read_file.h>
#include <linux/fs.h>
#include <linux/limits.h>
#include <linux/mhi.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/overflow.h>
#include <linux/sizes.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/vmalloc.h>
#include <linux/workqueue.h>

#define SAHARA_HELLO_CMD		0x1
#define SAHARA_HELLO_RESP_CMD		0x2
#define SAHARA_READ_DATA_CMD		0x3
#define SAHARA_END_OF_IMAGE_CMD		0x4
#define SAHARA_DONE_CMD			0x5
#define SAHARA_DONE_RESP_CMD		0x6
#define SAHARA_RESET_CMD		0x7
#define SAHARA_RESET_RESP_CMD		0x8
#define SAHARA_MEM_DEBUG_CMD		0x9
#define SAHARA_MEM_READ_CMD		0xa
#define SAHARA_CMD_READY_CMD		0xb
#define SAHARA_SWITCH_MODE_CMD		0xc
#define SAHARA_MEM_DEBUG64_CMD		0x10
#define SAHARA_MEM_READ64_CMD		0x11
#define SAHARA_READ_DATA64_CMD		0x12

#define SAHARA_PACKET_MAX_SIZE		0xffffU /* MHI_MAX_MTU */
#define SAHARA_TRANSFER_MAX_SIZE	0x100000
#define SAHARA_READ_MAX_SIZE		0xfff0U
#define SAHARA_NUM_TX_BUF		DIV_ROUND_UP(SAHARA_TRANSFER_MAX_SIZE,\
							SAHARA_PACKET_MAX_SIZE)
#define SAHARA_IMAGE_ID_NONE		U32_MAX
#define SAHARA_MAX_IMAGE_ID		128

#define SAHARA_VERSION			2
#define SAHARA_SUCCESS			0
#define SAHARA_TABLE_ENTRY_STR_LEN	20

#define SAHARA_MODE_IMAGE_TX_PENDING	0x0
#define SAHARA_MODE_IMAGE_TX_COMPLETE	0x1
#define SAHARA_MODE_MEMORY_DEBUG	0x2
#define SAHARA_MODE_COMMAND		0x3

#define SAHARA_HELLO_LENGTH		0x30
#define SAHARA_READ_DATA_LENGTH		0x14
#define SAHARA_READ_DATA64_LENGTH	0x20
#define SAHARA_END_OF_IMAGE_LENGTH	0x10
#define SAHARA_DONE_LENGTH		0x8
#define SAHARA_CMD_READY_LENGTH		0x8
#define SAHARA_SWITCH_MODE_LENGTH	0xc
#define SAHARA_RESET_LENGTH		0x8
#define SAHARA_MEM_DEBUG64_LENGTH	0x18
#define SAHARA_MEM_READ64_LENGTH	0x18

struct sahara_packet {
	__le32 cmd;
	__le32 length;

	union {
		struct {
			__le32 version;
			__le32 version_compat;
			__le32 max_length;
			__le32 mode;
		} hello;
		struct {
			__le32 version;
			__le32 version_compat;
			__le32 status;
			__le32 mode;
		} hello_resp;
		struct {
			__le32 image;
			__le32 offset;
			__le32 length;
		} read_data;
		struct {
			__le64 image;
			__le64 offset;
			__le64 length;
		} read_data64;
		struct {
			__le32 image;
			__le32 status;
		} end_of_image;
		struct {
			__le32 mode;
		} switch_mode;
		struct {
			__le64 table_address;
			__le64 table_length;
		} memory_debug64;
		struct {
			__le64 memory_address;
			__le64 memory_length;
		} memory_read64;
	};
};

struct sahara_debug_table_entry64 {
	__le64	type;
	__le64	address;
	__le64	length;
	char	description[SAHARA_TABLE_ENTRY_STR_LEN];
	char	filename[SAHARA_TABLE_ENTRY_STR_LEN];
};

struct sahara_dump_table_entry {
	u64	type;
	u64	address;
	u64	length;
	char	description[SAHARA_TABLE_ENTRY_STR_LEN];
	char	filename[SAHARA_TABLE_ENTRY_STR_LEN];
};

#define SAHARA_DUMP_V1_MAGIC 0x1234567890abcdef
#define SAHARA_DUMP_V1_VER   1
struct sahara_memory_dump_meta_v1 {
	u64	magic;
	u64	version;
	u64	dump_size;
	u64	table_size;
};

struct sahara_context {
	struct sahara_packet		*tx[SAHARA_NUM_TX_BUF];
	struct sahara_packet		*rx;
	struct work_struct		fw_work;
	struct work_struct		dump_work;
	struct mhi_device		*mhi_dev;
	const char			*image_table[SAHARA_MAX_IMAGE_ID];
	const char			*image_table_default[SAHARA_MAX_IMAGE_ID];
	char				*image_param;
	struct delayed_work		retry_work;
	u32				pending_image_id;
	u64				pending_offset;
	u64				pending_length;
	u32				active_image_id;
	const struct firmware		*firmware;
	struct firmware			bdev_image;
	bool				image_from_bdev;
	u64				dump_table_address;
	u64				dump_table_length;
	size_t				rx_size;
	size_t				rx_size_requested;
	void				*mem_dump;
	size_t				mem_dump_sz;
	struct sahara_dump_table_entry	*dump_image;
	u64				dump_image_offset;
	void				*mem_dump_freespace;
	u64				dump_images_left;
	u64				read_data_offset;
	u64				read_data_length;
	spinlock_t			read_data_lock;
	bool				is_mem_dump_mode;
};

/* Kickstart (ks) default ids that have a matching file on the SDX55M modem partition */
static const struct {
	u32 id;
	const char *name;
} sdx55m_default_images[] = {
	{ 6,  "qcom/sdx55m/apps.mbn" },
	{ 8,  "qcom/sdx55m/qdsp6sw.mbn" },
	{ 23, "qcom/sdx55m/aop.mbn" },
	{ 32, "qcom/sdx55m/tz.mbn" },
	{ 33, "qcom/sdx55m/hyp.mbn" },
	{ 38, "qcom/sdx55m/xbl_cfg.elf" },
	{ 40, "qcom/sdx55m/apdp.mbn" },
	{ 41, "qcom/sdx55m/devcfg.mbn" },
	{ 42, "qcom/sdx55m/sec.elf" },
	{ 16, "qcom/sdx55m/efs1.bin" },
	{ 17, "qcom/sdx55m/efs2.bin" },
	{ 20, "qcom/sdx55m/efs3.bin" },
	{ 21, "qcom/sdx55m/sbl1.mbn" },
	{ 25, "qcom/sdx55m/tz.mbn" },
	{ 29, "qcom/sdx55m/acdb.mbn" },
	{ 34, "qcom/sdx55m/mdmddr.mbn" },
};

/*
 * "id:path,id:path" overrides, paths relative to /lib/firmware, or absolute
 * paths, block devices or files (e.g. a copy of mdm1m9kefs1), read whole
 */
static bool noreset;
module_param(noreset, bool, 0644);
MODULE_PARM_DESC(noreset, "do not send the sahara RESET once all images are transferred");

static char *images;
module_param(images, charp, 0644);
MODULE_PARM_DESC(images, "extra sahara image mappings: id:path[,id:path...]; an absolute path is read at request time (block device or file)");

static void sahara_build_table(struct sahara_context *context)
{
	struct device *dev = &context->mhi_dev->dev;
	char *str, *tok, *sep;
	unsigned int id;
	int i;

	for (i = 0; i < ARRAY_SIZE(sdx55m_default_images); i++) {
		context->image_table[sdx55m_default_images[i].id] =
			sdx55m_default_images[i].name;
		context->image_table_default[sdx55m_default_images[i].id] =
			sdx55m_default_images[i].name;
	}

	if (!images)
		return;

	for (i = 0; i < SAHARA_MAX_IMAGE_ID; i++)
		if (context->image_table[i] != context->image_table_default[i]) {
			kfree(context->image_table[i]);
			context->image_table[i] = NULL;
		}
	kfree(context->image_param);
	context->image_param = str = kstrdup(images, GFP_KERNEL);
	if (!str)
		return;
	while ((tok = strsep(&str, ",")) != NULL) {
		tok = strim(tok);
		sep = strchr(tok, ':');
		if (!sep) {
			dev_warn(dev, "bad image mapping '%s'\n", tok);
			continue;
		}
		*sep = '\0';
		if (kstrtouint(tok, 10, &id) || id >= SAHARA_MAX_IMAGE_ID) {
			dev_warn(dev, "bad image id '%s'\n", tok);
			continue;
		}
		context->image_table[id] = kstrdup(sep + 1, GFP_KERNEL);
		dev_info(dev, "image %u -> %s\n", id, sep + 1);
	}
}

/*
 * Per-device images (EFS, DDR training data) live in partitions, or in
 * copies of them that the modem's EFS sync keeps current; read them at
 * request time so every modem (re)start boots the current contents, as
 * Android's ks does.
 */
static int sahara_read_bdev(struct sahara_context *context, const char *path)
{
	struct file *bdev_file;
	loff_t size, pos = 0;
	ssize_t n;
	void *buf;
	int ret = 0;

	bdev_file = bdev_file_open_by_path(path, BLK_OPEN_READ, NULL, NULL);
	if (IS_ERR(bdev_file)) {
		/*
		 * Not a block device: a file, e.g. a copy of the EFS on userdata
		 * that the EFS sync keeps current, so the NV partitions are never
		 * written. Read the same way, whole, at request time.
		 */
		ssize_t len;

		buf = NULL;
		len = kernel_read_file_from_path_initns(path, 0, &buf, SZ_64M, NULL,
						 READING_FIRMWARE);
		if (len < 0)
			return len;
		if (!len) {
			vfree(buf);
			return -EINVAL;
		}
		context->bdev_image.data = buf;
		context->bdev_image.size = len;
		context->firmware = &context->bdev_image;
		context->image_from_bdev = true;
		return 0;
	}

	size = bdev_nr_bytes(file_bdev(bdev_file));
	if (!size || size > SZ_64M) {
		ret = -EFBIG;
		goto out;
	}

	buf = vmalloc(size);
	if (!buf) {
		ret = -ENOMEM;
		goto out;
	}

	while (pos < size) {
		n = kernel_read(bdev_file, buf + pos, size - pos, &pos);
		if (n <= 0) {
			ret = n ? n : -EIO;
			vfree(buf);
			goto out;
		}
	}

	context->bdev_image.data = buf;
	context->bdev_image.size = size;
	context->firmware = &context->bdev_image;
	context->image_from_bdev = true;
out:
	fput(bdev_file);
	return ret;
}

static int sahara_find_image(struct sahara_context *context, u32 image_id)
{
	int ret;

	if (image_id == context->active_image_id)
		return 0;

	if (context->active_image_id != SAHARA_IMAGE_ID_NONE) {
		dev_err(&context->mhi_dev->dev, "image id %d is not valid as %d is active\n",
			image_id, context->active_image_id);
		return -EINVAL;
	}

	if (image_id >= SAHARA_MAX_IMAGE_ID || !context->image_table[image_id]) {
		dev_err(&context->mhi_dev->dev, "request for unknown image: %d\n", image_id);
		return -EINVAL;
	}

	if (context->image_table[image_id][0] == '/')
		ret = sahara_read_bdev(context, context->image_table[image_id]);
	else
		ret = firmware_request_nowarn(&context->firmware,
					      context->image_table[image_id],
					      &context->mhi_dev->dev);
	if (ret) {
		dev_err(&context->mhi_dev->dev, "request for image id %d / file %s failed %d\n",
			image_id, context->image_table[image_id], ret);
		return ret;
	}

	dev_info(&context->mhi_dev->dev, "serving image %d: %s (%zu bytes)\n",
		 image_id, context->image_table[image_id], context->firmware->size);
	context->active_image_id = image_id;

	return 0;
}

static void sahara_release_image(struct sahara_context *context)
{
	if (context->active_image_id != SAHARA_IMAGE_ID_NONE) {
		if (context->image_from_bdev)
			vfree(context->bdev_image.data);
		else
			release_firmware(context->firmware);
	}
	context->image_from_bdev = false;
	context->active_image_id = SAHARA_IMAGE_ID_NONE;
}

static void sahara_send_reset(struct sahara_context *context)
{
	int ret;

	context->is_mem_dump_mode = false;
	context->read_data_offset = 0;
	context->read_data_length = 0;

	context->tx[0]->cmd = cpu_to_le32(SAHARA_RESET_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_RESET_LENGTH);

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_RESET_LENGTH, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to send reset response %d\n", ret);
}

static void sahara_hello(struct sahara_context *context)
{
	int ret;

	dev_info(&context->mhi_dev->dev,
		 "HELLO: version %d compat %d max_length %d mode %d\n",
		 le32_to_cpu(context->rx->hello.version),
		 le32_to_cpu(context->rx->hello.version_compat),
		 le32_to_cpu(context->rx->hello.max_length),
		 le32_to_cpu(context->rx->hello.mode));

	if (le32_to_cpu(context->rx->length) != SAHARA_HELLO_LENGTH) {
		dev_err(&context->mhi_dev->dev, "Malformed hello packet - length %d\n",
			le32_to_cpu(context->rx->length));
		return;
	}

	if (le32_to_cpu(context->rx->hello.mode) != SAHARA_MODE_IMAGE_TX_PENDING &&
	    le32_to_cpu(context->rx->hello.mode) != SAHARA_MODE_IMAGE_TX_COMPLETE &&
	    le32_to_cpu(context->rx->hello.mode) != SAHARA_MODE_MEMORY_DEBUG &&
	    le32_to_cpu(context->rx->hello.mode) != SAHARA_MODE_COMMAND) {
		dev_err(&context->mhi_dev->dev, "Unsupported hello packet - mode %d\n",
			le32_to_cpu(context->rx->hello.mode));
		return;
	}

	context->tx[0]->cmd = cpu_to_le32(SAHARA_HELLO_RESP_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_HELLO_LENGTH);
	context->tx[0]->hello_resp.version = cpu_to_le32(SAHARA_VERSION);
	context->tx[0]->hello_resp.version_compat = cpu_to_le32(SAHARA_VERSION);
	context->tx[0]->hello_resp.status = cpu_to_le32(SAHARA_SUCCESS);
	/* like kickstart: keep transferring unless the target wants debug/command mode */
	if (le32_to_cpu(context->rx->hello.mode) == SAHARA_MODE_MEMORY_DEBUG ||
	    le32_to_cpu(context->rx->hello.mode) == SAHARA_MODE_COMMAND)
		context->tx[0]->hello_resp.mode = context->rx->hello.mode;
	else
		context->tx[0]->hello_resp.mode = cpu_to_le32(SAHARA_MODE_IMAGE_TX_PENDING);

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_HELLO_LENGTH, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to send hello response %d\n", ret);
}

/*
 * Streams the requested range as independent transport-MTU transfers; the SBL
 * asks for whole images (84 MB for the modem DSP) in one READ_DATA. Returns 0
 * when nothing was left to send.
 */
static int read_data_helper(struct sahara_context *context, int buf_index)
{
	u64 offset;
	u32 pkt_data_len;
	int ret;

	/* reserve, copy and queue under one lock: the stream must stay in order */
	spin_lock_bh(&context->read_data_lock);
	pkt_data_len = min_t(u64, context->read_data_length, SAHARA_PACKET_MAX_SIZE);
	if (!pkt_data_len) {
		spin_unlock_bh(&context->read_data_lock);
		return 0;
	}
	offset = context->read_data_offset;
	memcpy(context->tx[buf_index], &context->firmware->data[offset], pkt_data_len);
	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE,
			    context->tx[buf_index], pkt_data_len, MHI_EOT);
	if (!ret) {
		context->read_data_offset += pkt_data_len;
		context->read_data_length -= pkt_data_len;
	}
	spin_unlock_bh(&context->read_data_lock);

	if (ret) {
		dev_err(&context->mhi_dev->dev, "Unable to send read_data response %d\n", ret);
		return ret;
	}

	return pkt_data_len;
}

static void sahara_serve(struct sahara_context *context, u32 image_id,
			 u64 data_offset, u64 data_len);

static void sahara_read_data(struct sahara_context *context)
{
	u64 data_offset, data_len;
	u32 image_id;

	if (le32_to_cpu(context->rx->cmd) == SAHARA_READ_DATA64_CMD) {
		if (le32_to_cpu(context->rx->length) != SAHARA_READ_DATA64_LENGTH) {
			dev_err(&context->mhi_dev->dev, "Malformed read_data64 packet - length %d\n",
				le32_to_cpu(context->rx->length));
			return;
		}
		image_id = le64_to_cpu(context->rx->read_data64.image);
		data_offset = le64_to_cpu(context->rx->read_data64.offset);
		data_len = le64_to_cpu(context->rx->read_data64.length);
	} else {
		if (le32_to_cpu(context->rx->length) != SAHARA_READ_DATA_LENGTH) {
			dev_err(&context->mhi_dev->dev, "Malformed read_data packet - length %d\n",
				le32_to_cpu(context->rx->length));
			return;
		}
		image_id = le32_to_cpu(context->rx->read_data.image);
		data_offset = le32_to_cpu(context->rx->read_data.offset);
		data_len = le32_to_cpu(context->rx->read_data.length);
	}

	dev_dbg(&context->mhi_dev->dev, "READ_DATA image %d offset %llu length %llu\n",
		image_id, data_offset, data_len);

	sahara_serve(context, image_id, data_offset, data_len);
}

static void sahara_serve(struct sahara_context *context, u32 image_id,
			 u64 data_offset, u64 data_len)
{
	int ret;
	int i;

	ret = sahara_find_image(context, image_id);
	if (ret) {
		dev_warn(&context->mhi_dev->dev,
			 "image %u pending: map it with /sys/module/mhi_sahara/parameters/images\n",
			 image_id);
		context->pending_image_id = image_id;
		context->pending_offset = data_offset;
		context->pending_length = data_len;
		schedule_delayed_work(&context->retry_work, HZ);
		return;
	}

	if (data_offset >= context->firmware->size ||
	    data_offset + data_len > context->firmware->size) {
		dev_err(&context->mhi_dev->dev, "read_data offset %llu len %llu exceeds file size %zu\n",
			data_offset, data_len, context->firmware->size);
		return;
	}

	spin_lock_bh(&context->read_data_lock);
	context->read_data_offset = data_offset;
	context->read_data_length = data_len;
	spin_unlock_bh(&context->read_data_lock);

	for (i = 0; i < SAHARA_NUM_TX_BUF; ++i) {
		ret = read_data_helper(context, i);
		if (ret <= 0)
			break;
	}
}

static void sahara_retry_work(struct work_struct *work)
{
	struct sahara_context *context = container_of(work, struct sahara_context,
						      retry_work.work);

	if (!images || (context->image_param && !strcmp(images, context->image_param)) ||
	    (sahara_build_table(context), !context->image_table[context->pending_image_id])) {
		schedule_delayed_work(&context->retry_work, HZ);
		return;
	}
	dev_info(&context->mhi_dev->dev, "retrying pending image %u\n",
		 context->pending_image_id);
	sahara_serve(context, context->pending_image_id, context->pending_offset,
		     context->pending_length);
}

static void sahara_end_of_image(struct sahara_context *context)
{
	int ret;

	dev_info(&context->mhi_dev->dev, "END_OF_IMAGE image %d status %d\n",
		 le32_to_cpu(context->rx->end_of_image.image),
		 le32_to_cpu(context->rx->end_of_image.status));

	if (le32_to_cpu(context->rx->length) != SAHARA_END_OF_IMAGE_LENGTH) {
		dev_err(&context->mhi_dev->dev, "Malformed end_of_image packet - length %d\n",
			le32_to_cpu(context->rx->length));
		return;
	}

	if (context->active_image_id != SAHARA_IMAGE_ID_NONE &&
	    le32_to_cpu(context->rx->end_of_image.image) != context->active_image_id) {
		dev_err(&context->mhi_dev->dev, "Malformed end_of_image packet - image %d is not the active image\n",
			le32_to_cpu(context->rx->end_of_image.image));
		return;
	}

	sahara_release_image(context);

	if (le32_to_cpu(context->rx->end_of_image.status))
		return;

	context->tx[0]->cmd = cpu_to_le32(SAHARA_DONE_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_DONE_LENGTH);

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_DONE_LENGTH, MHI_EOT);
	if (ret)
		dev_dbg(&context->mhi_dev->dev, "Unable to send done response %d\n", ret);
}

/* Command mode: nothing to execute (kickstart without -c), go back to image transfer */
static void sahara_cmd_ready(struct sahara_context *context)
{
	int ret;

	dev_info(&context->mhi_dev->dev, "CMD_READY: switching back to image transfer\n");

	context->tx[0]->cmd = cpu_to_le32(SAHARA_SWITCH_MODE_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_SWITCH_MODE_LENGTH);
	context->tx[0]->switch_mode.mode = cpu_to_le32(SAHARA_MODE_IMAGE_TX_PENDING);

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_SWITCH_MODE_LENGTH, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to send switch mode %d\n", ret);
}

static void sahara_memory_debug64(struct sahara_context *context)
{
	int ret;

	dev_info(&context->mhi_dev->dev,
		 "MEMORY DEBUG64: table_address %#llx table_length %#llx\n",
		 le64_to_cpu(context->rx->memory_debug64.table_address),
		 le64_to_cpu(context->rx->memory_debug64.table_length));

	if (le32_to_cpu(context->rx->length) != SAHARA_MEM_DEBUG64_LENGTH) {
		dev_err(&context->mhi_dev->dev, "Malformed memory debug64 packet - length %d\n",
			le32_to_cpu(context->rx->length));
		return;
	}

	context->dump_table_address = le64_to_cpu(context->rx->memory_debug64.table_address);
	context->dump_table_length = le64_to_cpu(context->rx->memory_debug64.table_length);

	if (context->dump_table_length % sizeof(struct sahara_debug_table_entry64) != 0 ||
	    !context->dump_table_length) {
		dev_err(&context->mhi_dev->dev, "Malformed memory debug64 packet - table length %lld\n",
			context->dump_table_length);
		return;
	}

	context->is_mem_dump_mode = true;

	if (context->dump_table_length > SAHARA_PACKET_MAX_SIZE) {
		dev_err(&context->mhi_dev->dev, "Memory dump table length %lld exceeds supported size. Discarding dump\n",
			context->dump_table_length);
		sahara_send_reset(context);
		return;
	}

	context->tx[0]->cmd = cpu_to_le32(SAHARA_MEM_READ64_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_MEM_READ64_LENGTH);
	context->tx[0]->memory_read64.memory_address = cpu_to_le64(context->dump_table_address);
	context->tx[0]->memory_read64.memory_length = cpu_to_le64(context->dump_table_length);

	context->rx_size_requested = context->dump_table_length;

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_MEM_READ64_LENGTH, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to send read for dump table %d\n", ret);
}

static void sahara_processing(struct work_struct *work)
{
	struct sahara_context *context = container_of(work, struct sahara_context, fw_work);
	int ret;

	switch (le32_to_cpu(context->rx->cmd)) {
	case SAHARA_HELLO_CMD:
		sahara_hello(context);
		break;
	case SAHARA_READ_DATA_CMD:
	case SAHARA_READ_DATA64_CMD:
		sahara_read_data(context);
		break;
	case SAHARA_END_OF_IMAGE_CMD:
		sahara_end_of_image(context);
		break;
	case SAHARA_DONE_RESP_CMD:
		dev_info(&context->mhi_dev->dev, "DONE_RESP: image transfer %s\n",
			 le32_to_cpu(context->rx->hello_resp.version) ? "complete" : "pending");
		/* all images delivered: kickstart sends RESET so the target boots them */
		if (le32_to_cpu(context->rx->hello_resp.version) && !noreset) {
			dev_info(&context->mhi_dev->dev, "sending RESET to start the loaded images\n");
			sahara_send_reset(context);
		}
		break;
	case SAHARA_RESET_RESP_CMD:
		dev_info(&context->mhi_dev->dev, "RESET_RESP\n");
		break;
	case SAHARA_MEM_DEBUG64_CMD:
		sahara_memory_debug64(context);
		break;
	case SAHARA_CMD_READY_CMD:
		sahara_cmd_ready(context);
		break;
	default:
		dev_err(&context->mhi_dev->dev, "Unknown command %d\n",
			le32_to_cpu(context->rx->cmd));
		break;
	}

	ret = mhi_queue_buf(context->mhi_dev, DMA_FROM_DEVICE, context->rx,
			    SAHARA_PACKET_MAX_SIZE, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to requeue rx buf %d\n", ret);
}

static void sahara_parse_dump_table(struct sahara_context *context)
{
	struct sahara_dump_table_entry *image_out_table;
	struct sahara_debug_table_entry64 *dev_table;
	struct sahara_memory_dump_meta_v1 *dump_meta;
	u64 table_nents;
	u64 dump_length;
	u64 mul_bytes;
	int ret;
	u64 i;

	table_nents = context->dump_table_length / sizeof(*dev_table);
	context->dump_images_left = table_nents;
	dump_length = 0;

	dev_table = (struct sahara_debug_table_entry64 *)(context->rx);
	for (i = 0; i < table_nents; ++i) {
		dev_table[i].description[SAHARA_TABLE_ENTRY_STR_LEN - 1] = 0;
		dev_table[i].filename[SAHARA_TABLE_ENTRY_STR_LEN - 1] = 0;

		if (check_add_overflow(dump_length,
				       le64_to_cpu(dev_table[i].length),
				       &dump_length)) {
			sahara_send_reset(context);
			return;
		}

		dev_info(&context->mhi_dev->dev,
			 "dump entry %lld type %lld address %#llx length %#llx \"%s\" \"%s\"\n",
			 i, le64_to_cpu(dev_table[i].type),
			 le64_to_cpu(dev_table[i].address),
			 le64_to_cpu(dev_table[i].length),
			 dev_table[i].description, dev_table[i].filename);
	}

	if (check_add_overflow(dump_length, (u64)sizeof(*dump_meta), &dump_length) ||
	    check_mul_overflow((u64)sizeof(*image_out_table), table_nents, &mul_bytes) ||
	    check_add_overflow(dump_length, mul_bytes, &dump_length)) {
		sahara_send_reset(context);
		return;
	}

	context->mem_dump_sz = dump_length;
	context->mem_dump = vzalloc(dump_length);
	if (!context->mem_dump) {
		sahara_send_reset(context);
		return;
	}

	dump_meta = context->mem_dump;
	dump_meta->magic = SAHARA_DUMP_V1_MAGIC;
	dump_meta->version = SAHARA_DUMP_V1_VER;
	dump_meta->dump_size = dump_length;
	dump_meta->table_size = context->dump_table_length;

	image_out_table = context->mem_dump + sizeof(*dump_meta);
	for (i = 0; i < table_nents; ++i) {
		image_out_table[i].type = le64_to_cpu(dev_table[i].type);
		image_out_table[i].address = le64_to_cpu(dev_table[i].address);
		image_out_table[i].length = le64_to_cpu(dev_table[i].length);
		strscpy(image_out_table[i].description, dev_table[i].description,
			SAHARA_TABLE_ENTRY_STR_LEN);
		strscpy(image_out_table[i].filename, dev_table[i].filename,
			SAHARA_TABLE_ENTRY_STR_LEN);
	}

	context->mem_dump_freespace = &image_out_table[i];
	context->dump_table_length = 0;

	context->dump_image = &image_out_table[0];
	dump_length = min_t(u64, context->dump_image->length, SAHARA_READ_MAX_SIZE);
	if (dump_length == SAHARA_END_OF_IMAGE_LENGTH)
		dump_length = SAHARA_END_OF_IMAGE_LENGTH / 2;

	context->dump_image_offset = dump_length;

	context->tx[0]->cmd = cpu_to_le32(SAHARA_MEM_READ64_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_MEM_READ64_LENGTH);
	context->tx[0]->memory_read64.memory_address = cpu_to_le64(context->dump_image->address);
	context->tx[0]->memory_read64.memory_length = cpu_to_le64(dump_length);

	context->rx_size_requested = dump_length;

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_MEM_READ64_LENGTH, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to send read for dump content %d\n", ret);
}

static void sahara_parse_dump_image(struct sahara_context *context)
{
	u64 dump_length;
	int ret;

	memcpy(context->mem_dump_freespace, context->rx, context->rx_size);
	context->mem_dump_freespace += context->rx_size;

	if (context->dump_image_offset >= context->dump_image->length) {
		context->dump_image++;
		context->dump_images_left--;
		context->dump_image_offset = 0;

		if (!context->dump_images_left) {
			dev_coredumpv(context->mhi_dev->mhi_cntrl->cntrl_dev,
				      context->mem_dump,
				      context->mem_dump_sz,
				      GFP_KERNEL);
			context->mem_dump = NULL;
			sahara_send_reset(context);
			return;
		}
	}

	dump_length = context->dump_image->length - context->dump_image_offset;
	dump_length = min_t(u64, dump_length, SAHARA_READ_MAX_SIZE);
	if (dump_length == SAHARA_END_OF_IMAGE_LENGTH)
		dump_length = SAHARA_END_OF_IMAGE_LENGTH / 2;

	context->tx[0]->cmd = cpu_to_le32(SAHARA_MEM_READ64_CMD);
	context->tx[0]->length = cpu_to_le32(SAHARA_MEM_READ64_LENGTH);
	context->tx[0]->memory_read64.memory_address =
		cpu_to_le64(context->dump_image->address + context->dump_image_offset);
	context->tx[0]->memory_read64.memory_length = cpu_to_le64(dump_length);

	context->dump_image_offset += dump_length;
	context->rx_size_requested = dump_length;

	ret = mhi_queue_buf(context->mhi_dev, DMA_TO_DEVICE, context->tx[0],
			    SAHARA_MEM_READ64_LENGTH, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev,
			"Unable to send read for dump content %d\n", ret);
}

static void sahara_dump_processing(struct work_struct *work)
{
	struct sahara_context *context = container_of(work, struct sahara_context, dump_work);
	int ret;

	if (context->rx_size != context->rx_size_requested &&
	    context->rx_size != SAHARA_END_OF_IMAGE_LENGTH) {
		dev_err(&context->mhi_dev->dev,
			"Unexpected response to read_data. Expected size: %#zx got: %#zx\n",
			context->rx_size_requested,
			context->rx_size);
		goto error;
	}

	if (context->rx_size == SAHARA_END_OF_IMAGE_LENGTH &&
	    le32_to_cpu(context->rx->cmd) == SAHARA_END_OF_IMAGE_CMD) {
		dev_err(&context->mhi_dev->dev,
			"Unexpected EOI response to read_data. Status: %d\n",
			le32_to_cpu(context->rx->end_of_image.status));
		goto error;
	}

	if (context->rx_size == SAHARA_END_OF_IMAGE_LENGTH &&
	    le32_to_cpu(context->rx->cmd) != SAHARA_END_OF_IMAGE_CMD) {
		dev_err(&context->mhi_dev->dev,
			"Invalid EOI response to read_data. CMD: %d\n",
			le32_to_cpu(context->rx->cmd));
		goto error;
	}

	if (context->dump_table_length)
		sahara_parse_dump_table(context);
	else
		sahara_parse_dump_image(context);

	ret = mhi_queue_buf(context->mhi_dev, DMA_FROM_DEVICE, context->rx,
			    SAHARA_PACKET_MAX_SIZE, MHI_EOT);
	if (ret)
		dev_err(&context->mhi_dev->dev, "Unable to requeue rx buf %d\n", ret);

	return;

error:
	vfree(context->mem_dump);
	context->mem_dump = NULL;
	sahara_send_reset(context);
}

static int sahara_mhi_probe(struct mhi_device *mhi_dev, const struct mhi_device_id *id)
{
	struct sahara_context *context;
	int ret;
	int i;

	context = devm_kzalloc(&mhi_dev->dev, sizeof(*context), GFP_KERNEL);
	if (!context)
		return -ENOMEM;

	context->rx = devm_kzalloc(&mhi_dev->dev, SAHARA_PACKET_MAX_SIZE, GFP_KERNEL);
	if (!context->rx)
		return -ENOMEM;

	for (i = 0; i < SAHARA_NUM_TX_BUF; ++i) {
		context->tx[i] = devm_kzalloc(&mhi_dev->dev,
					      SAHARA_PACKET_MAX_SIZE,
					      GFP_KERNEL);
		if (!context->tx[i])
			return -ENOMEM;
	}

	context->mhi_dev = mhi_dev;
	INIT_WORK(&context->fw_work, sahara_processing);
	INIT_WORK(&context->dump_work, sahara_dump_processing);
	INIT_DELAYED_WORK(&context->retry_work, sahara_retry_work);
	spin_lock_init(&context->read_data_lock);
	context->active_image_id = SAHARA_IMAGE_ID_NONE;
	dev_set_drvdata(&mhi_dev->dev, context);

	sahara_build_table(context);

	ret = mhi_prepare_for_transfer(mhi_dev);
	if (ret)
		return ret;

	ret = mhi_queue_buf(mhi_dev, DMA_FROM_DEVICE, context->rx, SAHARA_PACKET_MAX_SIZE, MHI_EOT);
	if (ret) {
		mhi_unprepare_from_transfer(mhi_dev);
		return ret;
	}

	dev_info(&mhi_dev->dev, "sahara ready on %s\n", mhi_dev->mhi_cntrl->name);
	return 0;
}

static void sahara_mhi_remove(struct mhi_device *mhi_dev)
{
	struct sahara_context *context = dev_get_drvdata(&mhi_dev->dev);

	cancel_work_sync(&context->fw_work);
	cancel_work_sync(&context->dump_work);
	cancel_delayed_work_sync(&context->retry_work);
	vfree(context->mem_dump);
	sahara_release_image(context);
	mhi_unprepare_from_transfer(mhi_dev);
}

static void sahara_mhi_ul_xfer_cb(struct mhi_device *mhi_dev, struct mhi_result *mhi_result)
{
	struct sahara_context *context = dev_get_drvdata(&mhi_dev->dev);
	int i;

	if (mhi_result->transaction_status)
		return;

	/* refill the buffer that just completed while the request is not fully served */
	for (i = 0; i < SAHARA_NUM_TX_BUF; ++i)
		if (mhi_result->buf_addr == context->tx[i]) {
			read_data_helper(context, i);
			return;
		}
}

static void sahara_mhi_dl_xfer_cb(struct mhi_device *mhi_dev, struct mhi_result *mhi_result)
{
	struct sahara_context *context = dev_get_drvdata(&mhi_dev->dev);

	if (!mhi_result->transaction_status) {
		context->rx_size = mhi_result->bytes_xferd;
		if (context->is_mem_dump_mode)
			schedule_work(&context->dump_work);
		else
			schedule_work(&context->fw_work);
	}
}

static const struct mhi_device_id sahara_mhi_match_table[] = {
	{ .chan = "SAHARA", },
	{},
};
MODULE_DEVICE_TABLE(mhi, sahara_mhi_match_table);

static struct mhi_driver sahara_mhi_driver = {
	.id_table = sahara_mhi_match_table,
	.remove = sahara_mhi_remove,
	.probe = sahara_mhi_probe,
	.ul_xfer_cb = sahara_mhi_ul_xfer_cb,
	.dl_xfer_cb = sahara_mhi_dl_xfer_cb,
	.driver = {
		.name = "mhi_sahara",
	},
};
module_mhi_driver(sahara_mhi_driver);

MODULE_DESCRIPTION("MHI Sahara image loader for flashless modems");
MODULE_LICENSE("GPL");
