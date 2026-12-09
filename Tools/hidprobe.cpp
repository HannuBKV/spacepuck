// hidprobe — tiny CLI to verify the SpaceMouse Compact report decoding without Unreal.
// Build: g++ -O2 -std=c++17 -I<Hidapi>/include hidprobe.cpp <Hidapi>/lib/Linux/libhidapi-hidraw.a -o hidprobe
// Usage: ./hidprobe [seconds]   (default 10)

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include "hidapi/hidapi.h"

static int16_t le16(const unsigned char* p)
{
	return (int16_t)(uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

int main(int argc, char** argv)
{
	const double Seconds = (argc > 1) ? std::atof(argv[1]) : 10.0;

	if (hid_init() != 0)
	{
		std::printf("hid_init failed\n");
		return 1;
	}

	int Seen = 0;
	hid_device* Dev = nullptr;
	hid_device_info* List = hid_enumerate(0x256F, 0x0000);
	for (hid_device_info* It = List; It; It = It->next)
	{
		++Seen;
		std::printf("found %04x:%04x iface=%d usage_page=0x%02x usage=0x%02x path=%s\n",
			It->vendor_id, It->product_id, It->interface_number,
			It->usage_page, It->usage, It->path);
		if (!Dev && It->usage_page == 0x01 && It->usage == 0x08)
		{
			Dev = hid_open_path(It->path);
		}
	}
	hid_free_enumeration(List);

	if (Seen == 0)
	{
		std::printf("no 3Dconnexion device visible\n");
		return 2;
	}
	if (!Dev)
	{
		std::printf("device(s) visible but open failed — permissions. Install the udev rule and replug.\n");
		return 3;
	}
	std::printf("opened. reading for %.0f s — move the puck...\n\n", Seconds);

	// Reader thread feeds these; main loop prints a live line.
	std::atomic<int> tx{ 0 }, ty{ 0 }, tz{ 0 }, rx{ 0 }, ry{ 0 }, rz{ 0 }, btns{ 0 };
	std::atomic<bool> stop{ false };
	std::atomic<int> reports{ 0 };

	std::thread Reader([&] {
		unsigned char buf[64];
		while (!stop.load())
		{
			int n = hid_read_timeout(Dev, buf, sizeof(buf), 100);
			if (n < 3) continue;
			reports.fetch_add(1);
			if (buf[0] == 1 && n >= 7) { tx = le16(buf + 1); ty = le16(buf + 3); tz = le16(buf + 5); }
			else if (buf[0] == 2 && n >= 7) { rx = le16(buf + 1); ry = le16(buf + 3); rz = le16(buf + 5); }
			else if (buf[0] == 3) { btns = buf[1]; }
		}
	});

	const auto Start = std::chrono::steady_clock::now();
	while (std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count() < Seconds)
	{
		int a = tx, b = ty, c = tz, d = rx, e = ry, f = rz;
		// crude bar so you can see motion in a terminal
		auto bar = [](int v) {
			char out[23];
			int pos = (int)std::lround((v / 350.0) * 10.0);
			pos = pos < -10 ? -10 : (pos > 10 ? 10 : pos);
			for (int i = 0; i < 21; ++i) out[i] = (i == 10) ? '|' : '-';
			out[10 + pos] = '#';
			out[21] = 0;
			return std::string(out);
		};
		std::printf("\rT[%s] x%5d y%5d z%5d  R x%5d y%5d z%5d  btn=%d rep=%d   ",
			bar(a).c_str(), a, b, c, d, e, f, (int)btns, reports.load());
		std::fflush(stdout);
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}

	stop = true;
	Reader.join();
	std::printf("\n\n%d reports received\n", reports.load());
	hid_close(Dev);
	hid_exit();
	return 0;
}
