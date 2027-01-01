// SPDX-License-Identifier: MIT
// Takes the grain out of one photo, on the GPU.
//
// Standard input: "CLN1", then width, height and strength as little-endian
// u32, then the RGB pixels. Standard output: "CLN1", a zero, and the pixels.
// systemd starts it for each connection to /run/photo-clean.sock.
#include <ncnn/gpu.h>
#include <ncnn/net.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

static constexpr uint32_t MAGIC = 0x314e4c43;
static constexpr uint32_t MAX_SIDE = 8192, MAX_PIXELS = 16000000, MAX_STRENGTH = 75;
// The network sees 12 pixels of its own (24 of the photo) to each side.
static constexpr int MARGIN = 12;
static constexpr int LAYERS = 12;
// The longest that the GPU worked in one go, in milliseconds.
static int longest;

static int ms(std::chrono::steady_clock::duration d)
{
	return int(std::chrono::duration_cast<std::chrono::milliseconds>(d).count());
}

static bool get(void *p, size_t n)
{
	for (char *c = static_cast<char *>(p); n;) {
		ssize_t r = read(STDIN_FILENO, c, n);
		if (r <= 0)
			return false;
		c += r, n -= r;
	}
	return true;
}

static bool put(int fd, const void *p, size_t n)
{
	for (const char *c = static_cast<const char *>(p); n;) {
		ssize_t r = write(fd, c, n);
		if (r <= 0)
			return false;
		c += r, n -= r;
	}
	return true;
}

static int number(const char *name, int otherwise)
{
	const char *v = getenv(name);
	return v ? atoi(v) : otherwise;
}

// One layer at a time: a GPU driver takes long work in one go for a hang and
// resets the GPU (msm after half a second), and the screen has to wait for it.
static bool run(const ncnn::Net &net, const ncnn::Mat &in, ncnn::Mat &result)
{
	const ncnn::VulkanDevice *gpu = net.vulkan_device();
	ncnn::Extractor ex = net.create_extractor();
	ex.set_blob_vkallocator(net.opt.blob_vkallocator);
	ex.set_workspace_vkallocator(net.opt.workspace_vkallocator);
	ex.set_staging_vkallocator(net.opt.staging_vkallocator);
	if (ex.input("b0", in))
		return false;
	for (int i = 1; i <= LAYERS; i++) {
		const std::string name = "b" + std::to_string(i);
		const auto start = std::chrono::steady_clock::now();
		if (i == LAYERS) {
			if (ex.extract(name.c_str(), result))
				return false;
		} else {
			ncnn::VkCompute cmd(gpu);
			ncnn::VkMat mat;
			if (ex.extract(name.c_str(), mat, cmd) || cmd.submit_and_wait())
				return false;
		}
		longest = std::max(longest, ms(std::chrono::steady_clock::now() - start));
	}
	return true;
}

int main(int argc, char **argv)
{
	// The libraries may print; the answer goes out alone.
	int out = dup(STDOUT_FILENO);
	dup2(STDERR_FILENO, STDOUT_FILENO);

	uint32_t head[4];
	if (out < 0 || !get(head, sizeof(head)) || head[0] != MAGIC || head[1] % 2 || head[2] % 2 ||
	    head[1] < 64 || head[2] < 64 || head[1] > MAX_SIDE || head[2] > MAX_SIDE ||
	    head[1] * head[2] > MAX_PIXELS || !head[3] || head[3] > MAX_STRENGTH) {
		fprintf(stderr, "photo-clean: not a request\n");
		return 2;
	}
	const int width = head[1], height = head[2];
	std::vector<uint8_t> photo(size_t(width) * height * 3);
	if (!get(photo.data(), photo.size())) {
		fprintf(stderr, "photo-clean: the photo is too short\n");
		return 2;
	}
	const auto start = std::chrono::steady_clock::now();

	const std::string dir = argc > 1 ? argv[1] : "/usr/share/photo-clean";
	ncnn::create_gpu_instance();
	const int gpu = number("PHOTO_CLEAN_GPU", ncnn::get_default_gpu_index());
	ncnn::Net net;
	if (gpu < 0 || gpu >= ncnn::get_gpu_count() || ncnn::get_gpu_info(gpu).type() == 3) {
		fprintf(stderr, "photo-clean: no GPU\n");
		return 1;
	}
	net.opt.use_vulkan_compute = true;
	// The larger Winograd blocks save multiplications but not memory traffic: an
	// Adreno 650 takes 2.3 times as long with them, and a hang's time without any.
	net.opt.use_winograd63_convolution = false;
	net.opt.use_winograd43_convolution = false;
	net.opt.num_threads = 2;
	net.set_vulkan_device(gpu);
	const ncnn::VulkanDevice *device = ncnn::get_gpu_device(gpu);
	net.opt.blob_vkallocator = net.opt.workspace_vkallocator = device->acquire_blob_allocator();
	net.opt.staging_vkallocator = device->acquire_staging_allocator();
	if (net.load_param((dir + "/ffdnet.param").c_str()) ||
	    net.load_model((dir + "/ffdnet.bin").c_str())) {
		fprintf(stderr, "photo-clean: no network in %s\n", dir.c_str());
		return 1;
	}
	const auto loaded = std::chrono::steady_clock::now();

	// In pieces, so that the GPU gets to draw the screen in between.
	const int w = width / 2, h = height / 2, piece = number("PHOTO_CLEAN_PIECE", 256);
	const int pw = std::min(piece, w), ph = std::min(piece, h);
	std::vector<uint8_t> clean(photo.size());
	int pieces = 0;
	for (int ty = 0;; ty += ph - 2 * MARGIN) {
		const int y0 = std::min(ty, h - ph);
		for (int tx = 0;; tx += pw - 2 * MARGIN) {
			const int x0 = std::min(tx, w - pw);
			auto at = [&](int x, int y, int k, int c) {
				return (size_t((y0 + y) * 2 + k / 2) * width + (x0 + x) * 2 + k % 2) * 3 + c;
			};
			ncnn::Mat in(pw, ph, 13), result;
			for (int c = 0; c < 3; c++)
				for (int k = 0; k < 4; k++)
					for (int y = 0; y < ph; y++) {
						float *row = in.channel(c * 4 + k).row(y);
						for (int x = 0; x < pw; x++)
							row[x] = photo[at(x, y, k, c)] / 255.f;
					}
			in.channel(12).fill(head[3] / 255.f);
			if (!run(net, in, result) || result.c != 12 || result.w != pw || result.h != ph) {
				fprintf(stderr, "photo-clean: the GPU failed at piece %d\n", pieces);
				return 1;
			}
			const int l = x0 ? MARGIN : 0, r = x0 + pw < w ? pw - MARGIN : pw;
			const int t = y0 ? MARGIN : 0, b = y0 + ph < h ? ph - MARGIN : ph;
			for (int c = 0; c < 3; c++)
				for (int k = 0; k < 4; k++)
					for (int y = t; y < b; y++) {
						const float *row = result.channel(c * 4 + k).row(y);
						for (int x = l; x < r; x++) {
							// A NaN fails both comparisons and becomes 0.
							const float v = row[x] * 255.f + .5f;
							clean[at(x, y, k, c)] = v >= 255.f ? 255 : v > 0.f ? uint8_t(v) : 0;
						}
					}
			pieces++;
			if (x0 == w - pw)
				break;
		}
		if (y0 == h - ph)
			break;
	}
	const auto done = std::chrono::steady_clock::now();
	const uint32_t answer[2] = { MAGIC, 0 };
	if (!put(out, answer, sizeof(answer)) || !put(out, clean.data(), clean.size()))
		return 1;
	close(out);
	fprintf(stderr, "photo-clean: %dx%d, strength %u, %d pieces in %d ms, at most %d ms in one go, after %d ms to get ready, on %s\n",
		width, height, head[3], pieces, ms(done - loaded), longest, ms(loaded - start),
		ncnn::get_gpu_info(gpu).device_name());
	ncnn::VkAllocator *blobs = net.opt.blob_vkallocator, *staging = net.opt.staging_vkallocator;
	net.clear();
	device->reclaim_blob_allocator(blobs);
	device->reclaim_staging_allocator(staging);
	ncnn::destroy_gpu_instance();
	return 0;
}
