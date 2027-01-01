// SPDX-License-Identifier: MIT
// Takes the grain out of one raw photo.
//
// Standard input: "CLR1", the sensor's model (24 bytes, zeros after it), then
// little-endian: u32 width and height of the sensor's picture, u32 where its
// red samples sit (column, plus 2 for the second row), f32 analog gain, f32
// black level, and the 10-bit samples as u16, each 2x2 block's four together
// ((0,0), (1,0), (0,1), (1,1)). Standard output: "CLR1", a u32 (0, or 1 for a
// sensor without measurements), and the samples the same way, times 16.
// systemd starts it for each connection to /run/photo-clean-raw.sock.
//
// The network is PMRID (Megvii, 2020), run by ncnn on the processor. It was
// taught one sensor's grain, and a sensor whose grain is known can be brought
// to that: the file "sensors" has what was measured. Where a second cleaner for
// very dark photos answers on a local socket, its result is used there.
#include <ncnn/cpu.h>
#include <ncnn/net.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <vector>

static constexpr uint32_t MAGIC = 0x31524c43; // CLR1
static constexpr uint32_t MAX_SIDE = 8192, MAX_PIXELS = 16000000;
static constexpr float WHITE = 1023;
static constexpr int THREADS = 4;

struct Head {
	uint32_t magic;
	char sensor[24];
	uint32_t width, height, red;
	float gain, black;
};
static_assert(sizeof(Head) == 48);

// The grain of a sample x above black: its variance is k x + v.
struct Noise {
	float k, v;

	// Evens the grain out: after it, its spread is 1 at any brightness.
	float even(float x) const
	{
		return 2 / k * std::sqrt(std::max(k * x + .375f * k * k + v, 0.f));
	}
	// Back, for a value without grain.
	float undo(float y) const
	{
		return k * (y * y / 4 - .375f) - v / k;
	}
	// Back, for an average (Makitalo and Foi's exact unbiased inverse).
	float back(float y) const
	{
		y = std::max(y, 2 * std::sqrt(.375f));
		const float s = std::sqrt(1.5f);
		return k * (y * y / 4 + s / 4 / y - 11.f / 8 / (y * y) + 5.f / 8 * s / (y * y * y) -
			    1.f / 8 - v / (k * k));
	}
};

using Clock = std::chrono::steady_clock;
static int ms(Clock::time_point since)
{
	return int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - since).count());
}

static bool get(int fd, void *p, size_t n)
{
	for (char *c = static_cast<char *>(p); n;) {
		const ssize_t r = read(fd, c, n);
		if (r <= 0)
			return false;
		c += r, n -= r;
	}
	return true;
}

static bool put(int fd, const void *p, size_t n)
{
	for (const char *c = static_cast<const char *>(p); n;) {
		const ssize_t r = write(fd, c, n);
		if (r <= 0)
			return false;
		c += r, n -= r;
	}
	return true;
}

// A line of "sensors": model, width of the mode, k per gain, v without gain,
// v per gain squared.
static bool measured(const std::string &file, const Head &h, Noise &noise)
{
	std::ifstream in(file);
	for (std::string line; std::getline(in, line);) {
		std::istringstream s(line);
		std::string model;
		uint32_t width;
		float k, v0, v2;
		if (s >> model >> width >> k >> v0 >> v2 && model == h.sensor && width == h.width) {
			noise = { k * h.gain, v0 + v2 * h.gain * h.gain };
			return true;
		}
	}
	return false;
}

// A picture of 2x2 blocks as four planes.
struct Planes {
	int w, h;
	std::vector<float> c[4];
	Planes(int w, int h) : w(w), h(h)
	{
		for (auto &p : c)
			p.resize(size_t(w) * h);
	}
};

static int mirrored(int i, int n)
{
	if (i < 0)
		i = -i;
	return i < n ? i : 2 * (n - 1) - i;
}

// Stuck pixels stand alone: far above all eight of their color around them, and
// above the four others right beside them, which light would have reached too.
// They become the average of the eight. Returns how many there were.
static int unstick(Planes &p, Noise n, const uint32_t from[4])
{
	static constexpr float SPREADS = 4;
	int which[4]; // plane of each place in a block
	for (int c = 0; c < 4; c++)
		which[from[c]] = c;
	const Planes was = p;
	int found = 0;
	#pragma omp parallel for num_threads(THREADS) reduction(+ : found)
	for (int j = 0; j < p.h; j++)
		for (int i = 0; i < p.w; i++)
			for (int at = 0; at < 4; at++) {
				const auto &same = was.c[which[at]];
				const float x = same[size_t(j) * p.w + i];
				if (x < SPREADS * std::sqrt(n.v))
					continue;
				float high = -1e9f, sum = 0;
				for (int dj = -1; dj <= 1; dj++)
					for (int di = -1; di <= 1; di++)
						if (dj || di) {
							const float v = same[size_t(mirrored(j + dj, p.h)) * p.w +
									     mirrored(i + di, p.w)];
							high = std::max(high, v), sum += v;
						}
				const float level = std::max(high, 0.f);
				if (x - high <= std::max(SPREADS * std::sqrt(n.k * level + n.v), level))
					continue;
				// Beside it: in its own block, and in the next one on its side.
				const auto &across = was.c[which[at ^ 1]], &along = was.c[which[at ^ 2]];
				const int ni = std::clamp(i + (at & 1 ? 1 : -1), 0, p.w - 1);
				const int nj = std::clamp(j + (at & 2 ? 1 : -1), 0, p.h - 1);
				const float beside = std::max({ across[size_t(j) * p.w + i], across[size_t(j) * p.w + ni],
								along[size_t(j) * p.w + i], along[size_t(nj) * p.w + i] });
				if (beside >= x / 2)
					continue;
				p.c[which[at]][size_t(j) * p.w + i] = sum / 8;
				found++;
			}
	return found;
}

// PMRID's own sensor and its grain at the sensitivity (ISO 1600) it works at.
static constexpr float ISO = 1600;
static constexpr float PK = .0005995267f * ISO + .00868861f;
static constexpr float PV = 7.11772e-7f * ISO * ISO + 6.514934e-4f * ISO + .11492713f;
static constexpr float PWHITE = 959, PSCALE = 256;
static constexpr int STEP = 32;

// Twice, the second time on the photo turned by half a turn: the average of the
// two answers has fewer of the network's own mistakes.
static bool pmrid(const std::string &dir, const Planes &in, Noise n, Planes &out)
{
	// Scaled by a and shifted by b, the grain is that of PMRID's sensor.
	const float a = PK / n.k, b = (n.v / (n.k * n.k) - PV / (PK * PK)) * PK;
	const int w = (in.w + STEP - 1) / STEP * STEP, h = (in.h + STEP - 1) / STEP * STEP;
	const int left = (w - in.w) / 2, top = (h - in.h) / 2;
	ncnn::set_cpu_powersave(2); // the fast cores
	ncnn::Net net;
	net.opt.num_threads = std::min(THREADS, ncnn::get_big_cpu_count());
	net.opt.lightmode = true;
	if (net.load_param((dir + "/pmrid.param").c_str()) || net.load_model((dir + "/pmrid.bin").c_str()))
		return false;
	for (const bool turned : { false, true }) {
		ncnn::Mat x(w, h, 4), y;
		for (int c = 0; c < 4; c++)
			for (int j = 0; j < h; j++) {
				const float *from = in.c[c].data() + size_t(mirrored(j - top, in.h)) * in.w;
				float *to = x.channel(c).row(turned ? h - 1 - j : j);
				for (int i = 0; i < w; i++)
					to[turned ? w - 1 - i : i] =
						(from[mirrored(i - left, in.w)] * a + b) * (PSCALE / PWHITE);
			}
		ncnn::Extractor ex = net.create_extractor();
		if (ex.input("b0", x) || ex.extract("out", y) || y.w != w || y.h != h || y.c != 4)
			return false;
		for (int c = 0; c < 4; c++)
			for (int j = 0; j < in.h; j++) {
				const int row = j + top;
				const float *from = y.channel(c).row(turned ? h - 1 - row : row);
				float *to = out.c[c].data() + size_t(j) * in.w;
				for (int i = 0; i < in.w; i++) {
					const int at = i + left;
					to[i] += (from[turned ? w - 1 - at : at] * (PWHITE / PSCALE) - b) / a / 2;
				}
			}
	}
	return true;
}

// The averages over (2 r + 1)^2, with less at the edges.
static void blur(std::vector<float> &p, int w, int h, int r)
{
	std::vector<float> line(std::max(w, h));
	auto pass = [&](float *v, int n, size_t step) {
		for (int i = 0; i < n; i++)
			line[i] = v[i * step];
		double sum = 0;
		for (int i = 0; i < std::min(r, n); i++)
			sum += line[i];
		for (int i = 0; i < n; i++) {
			if (i + r < n)
				sum += line[i + r];
			if (i - r - 1 >= 0)
				sum -= line[i - r - 1];
			v[i * step] = float(sum / (std::min(i + r, n - 1) - std::max(i - r, 0) + 1));
		}
	};
	for (int j = 0; j < h; j++)
		pass(p.data() + size_t(j) * w, w, 1);
	for (int i = 0; i < w; i++)
		pass(p.data() + i, h, w);
}

// What is left of the grain shows as soft blotches of color. Where the colors,
// each against the green beside it, vary less than that around a place, they
// become the average there.
static void calm(Planes &p, Noise n)
{
	static constexpr int AROUND = 6;
	static constexpr float LEFT = .12f; // of the grain, measured
	const size_t size = p.c[0].size();
	for (auto &c : p.c)
		for (float &x : c)
			x = n.even(x);
	std::vector<float> green(size), diff[3];
	for (size_t i = 0; i < size; i++)
		green[i] = (p.c[1][i] + p.c[2][i]) / 2;
	#pragma omp parallel for num_threads(3)
	for (int k = 0; k < 3; k++) {
		auto &d = diff[k];
		d.resize(size);
		for (size_t i = 0; i < size; i++)
			d[i] = k == 0 ? p.c[0][i] - green[i] : k == 1 ? p.c[3][i] - green[i] : p.c[1][i] - p.c[2][i];
		std::vector<float> mean = d, var(size);
		for (int times = 0; times < 2; times++)
			blur(mean, p.w, p.h, AROUND);
		for (size_t i = 0; i < size; i++)
			var[i] = (d[i] - mean[i]) * (d[i] - mean[i]);
		for (int times = 0; times < 2; times++)
			blur(var, p.w, p.h, AROUND);
		for (size_t i = 0; i < size; i++)
			d[i] = mean[i] + (d[i] - mean[i]) * std::max(var[i] - LEFT * LEFT, 0.f) / (var[i] + 1e-9f);
	}
	for (size_t i = 0; i < size; i++) {
		p.c[0][i] = n.undo(green[i] + diff[0][i]);
		p.c[3][i] = n.undo(green[i] + diff[1][i]);
		p.c[1][i] = n.undo(green[i] + diff[2][i] / 2);
		p.c[2][i] = n.undo(green[i] - diff[2][i] / 2);
	}
}

// The second cleaner: a network for even grain (YOND's), made ready for a few
// strengths of it, on pieces of SIDE x SIDE blocks in 8 bits. "levels" lists
// them: strength in 255ths of the range, then the lowest and highest value of
// the input and of the answer, which is what to add to the input.
//
// Asked with "YND1", the strength and the number of pieces; the answer is
// "YND1", 0 and as many pieces. Each place of the photo is sent both ways round,
// as above.
struct Level {
	uint32_t strength;
	float in0, in1, out0, out1;
};

struct Dark {
	static constexpr uint32_t ASK = 0x31444e59;
	static constexpr int SIDE = 256, MARGIN = 32;
	// The photo counts as very dark below this many of the sensor's steps of
	// light on average; then this much of its result is taken, the rest from
	// the first cleaner. Both measured, as the best on photos of known truth.
	static constexpr float DARK = 12, SHARE = .67f;
	const Planes &in;
	Noise n;
	float zero = 0, range = 0, top = 0;
	Level level = {};
	std::vector<std::pair<int, int>> places;
	std::vector<uint8_t> tiles;
	bool ok = false;
	std::string why;

	Dark(const Planes &in, Noise n) : in(in), n(n) {}

	// The strength for this photo; false if it isn't dark enough.
	bool choose(const std::string &file)
	{
		// How bright it gets, but for lamps: the brightest of blocks of 4 x 4.
		std::vector<float> v;
		double sum = 0;
		for (const auto &p : in.c)
			for (int j = 0; j + 4 <= in.h; j += 4)
				for (int i = 0; i + 4 <= in.w; i += 4) {
					float s = 0;
					for (int k = 0; k < 16; k++)
						s += p[size_t(j + k / 4) * in.w + i + k % 4];
					v.push_back(s / 16);
				}
		const auto at = v.begin() + ptrdiff_t(v.size() * .97);
		std::nth_element(v.begin(), at, v.end());
		const float bright = std::max(*at, 1.f);
		for (float x : v)
			sum += std::min(x, bright);
		if (sum / double(v.size()) > DARK * n.k)
			return false;
		// The strongest that still reaches over the bright parts, or the
		// weakest, which reaches furthest.
		zero = n.even(0);
		std::ifstream f(file);
		for (Level l; f >> l.strength >> l.in0 >> l.in1 >> l.out0 >> l.out1;) {
			if (!l.strength)
				continue;
			const float r = 255.f / l.strength, t = n.back(r + zero);
			const bool reaches = t >= bright * 1.6f;
			if (!level.strength || (reaches ? top < bright * 1.6f || t < top : t > top))
				level = l, range = r, top = t;
		}
		return level.strength;
	}

	static std::vector<int> starts(int n)
	{
		std::vector<int> s;
		for (int i = 0;; i += SIDE - 2 * MARGIN) {
			s.push_back(std::min(i, n - SIDE));
			if (i >= n - SIDE)
				return s;
		}
	}

	void ask(const char *path)
	{
		for (int y : starts(in.h))
			for (int x : starts(in.w))
				places.push_back({ x, y });
		const size_t piece = SIDE * SIDE * 4;
		tiles.resize(places.size() * 2 * piece);
		const float scale = 255 / (level.in1 - level.in0);
		uint8_t *t = tiles.data();
		for (auto [x, y] : places)
			for (const bool turned : { false, true })
				for (int k = 0; k < SIDE * SIDE; k++) {
					const int o = turned ? SIDE * SIDE - 1 - k : k;
					for (const auto &p : in.c) {
						const float v = (n.even(p[size_t(y + o / SIDE) * in.w + x + o % SIDE]) -
								 zero) / range;
						*t++ = uint8_t(std::clamp((v - level.in0) * scale + .5f, 0.f, 255.f));
					}
				}
		const int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		sockaddr_un to = { AF_UNIX, {} };
		strncpy(to.sun_path, path, sizeof(to.sun_path) - 1);
		const timeval wait = { 20, 0 };
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
		const uint32_t head[3] = { ASK, level.strength, uint32_t(places.size() * 2) };
		uint32_t answer[2];
		if (s < 0 || connect(s, reinterpret_cast<sockaddr *>(&to), sizeof(to)))
			why = "isn't there";
		else if (!put(s, head, sizeof(head)) || !put(s, tiles.data(), tiles.size()) ||
			 !get(s, answer, sizeof(answer)) || answer[0] != ASK || answer[1])
			why = "gave no answer";
		else if (!get(s, tiles.data(), tiles.size()))
			why = "stopped halfway";
		else
			ok = true;
		if (s >= 0)
			close(s);
	}

	// Its result into `out`, which has the other's: that stays where the photo
	// is brighter than this one was made for.
	void into(Planes &out) const
	{
		std::vector<float> bright(size_t(in.w) * in.h);
		for (size_t i = 0; i < bright.size(); i++)
			bright[i] = std::max({ out.c[0][i], out.c[1][i], out.c[2][i], out.c[3][i] });
		#pragma omp parallel for num_threads(THREADS)
		for (int c = 0; c < 4; c++) {
			std::vector<float> change(bright.size());
			const float step = (level.out1 - level.out0) / 255;
			const uint8_t *t = tiles.data();
			for (auto [x, y] : places) {
				const int l = x ? MARGIN : 0, r = x + SIDE < in.w ? SIDE - MARGIN : SIDE;
				const int u = y ? MARGIN : 0, d = y + SIDE < in.h ? SIDE - MARGIN : SIDE;
				const uint8_t *turned = t + SIDE * SIDE * 4;
				for (int j = u; j < d; j++)
					for (int i = l; i < r; i++) {
						const int k = j * SIDE + i;
						change[size_t(y + j) * in.w + x + i] = level.out0 + step / 2 *
							(t[k * 4 + c] + turned[(SIDE * SIDE - 1 - k) * 4 + c]);
					}
				t += SIDE * SIDE * 4 * 2;
			}
			// Grain has no slow part: what there is of it comes from the 8 bits.
			std::vector<float> slow = change;
			blur(slow, in.w, in.h, 12);
			blur(slow, in.w, in.h, 12);
			for (size_t i = 0; i < change.size(); i++) {
				const float mine = SHARE * std::clamp((top * .9f - bright[i]) / (top * .3f), 0.f, 1.f);
				if (mine > 0)
					out.c[c][i] += mine * (n.back(n.even(in.c[c][i]) + (change[i] - slow[i]) * range) -
							       out.c[c][i]);
			}
		}
	}
};

int main(int argc, char **argv)
{
	// The libraries may print; the answer goes out alone.
	const int reply = dup(STDOUT_FILENO);
	dup2(STDERR_FILENO, STDOUT_FILENO);
	const std::string dir = argc > 1 ? argv[1] : "/usr/share/photo-clean";
	const char *second = getenv("PHOTO_CLEAN_DARK"), *levels = getenv("PHOTO_CLEAN_LEVELS");

	Head h;
	if (reply < 0 || !get(STDIN_FILENO, &h, sizeof(h)) || h.magic != MAGIC || h.sensor[23] || h.width % 2 ||
	    h.height % 2 || h.width < 1024 || h.height < 1024 || h.width > MAX_SIDE || h.height > MAX_SIDE ||
	    h.width * h.height > MAX_PIXELS || h.red > 3 || !(h.gain >= 1 && h.gain <= 256) ||
	    !(h.black >= 0 && h.black < 512)) {
		fprintf(stderr, "photo-clean: not a request\n");
		return 2;
	}
	std::vector<uint16_t> photo(size_t(h.width) * h.height);
	if (!get(STDIN_FILENO, photo.data(), photo.size() * 2)) {
		fprintf(stderr, "photo-clean: the photo is too short\n");
		return 2;
	}
	const auto start = Clock::now();
	Noise noise = {};
	if (!measured(dir + "/sensors", h, noise)) {
		fprintf(stderr, "photo-clean: no measurements of %s at %u\n", h.sensor, h.width);
		const uint32_t no[2] = { MAGIC, 1 };
		return put(reply, no, sizeof(no)) ? 0 : 1;
	}

	// Red, the green beside it, the green beside blue, blue.
	const uint32_t from[4] = { h.red, h.red ^ 1, h.red ^ 2, h.red ^ 3 };
	Planes in(h.width / 2, h.height / 2), out(in.w, in.h);
	for (int c = 0; c < 4; c++)
		for (size_t i = 0; i < in.c[c].size(); i++)
			in.c[c][i] = photo[i * 4 + from[c]] - h.black;

	const int stuck = unstick(in, noise, from);

	Dark dark(in, noise);
	std::thread other;
	if (second && levels && dark.choose(levels))
		other = std::thread([&] { dark.ask(second); });
	const bool ok = pmrid(dir, in, noise, out);
	const int first = ms(start);
	if (other.joinable())
		other.join();
	if (!ok) {
		fprintf(stderr, "photo-clean: no network in %s, or no memory\n", dir.c_str());
		return 1;
	}
	if (dark.ok)
		dark.into(out);
	calm(out, noise);
	for (int c = 0; c < 4; c++)
		for (size_t i = 0; i < out.c[c].size(); i++) {
			// The sensor's clipped samples stay clipped. A NaN becomes 0.
			const uint16_t was = photo[i * 4 + from[c]];
			const float v = was >= WHITE - 3 ? was : out.c[c][i] + h.black;
			photo[i * 4 + from[c]] = v > 0 ? uint16_t(std::min(v, WHITE) * 16 + .5f) : 0;
		}
	const uint32_t answer[2] = { MAGIC, 0 };
	if (!put(reply, answer, sizeof(answer)) || !put(reply, photo.data(), photo.size() * 2))
		return 1;
	fprintf(stderr, "photo-clean: %ux%u at gain %.1f in %d ms, %d of them the first network; %d stuck pixels; ",
		h.width, h.height, h.gain, ms(start), first, stuck);
	if (dark.ok)
		fprintf(stderr, "very dark, strength %u up to level %.0f\n", dark.level.strength, dark.top);
	else if (dark.level.strength)
		fprintf(stderr, "very dark, but the second cleaner %s\n", dark.why.c_str());
	else
		fprintf(stderr, "not very dark\n");
	return 0;
}
