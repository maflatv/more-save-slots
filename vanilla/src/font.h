// The overlay text uses the game's own TeamMeat Ex 12 bitmap font, read at run time from the player's
// packed resources (no game art is shipped with the mod). If the archives cannot be read, a plain
// Windows font is rendered into the same atlas so the notices stay visible.
//
// ARCH000 archive, compression mode 2: header "ARCH000", u8 mode, u32 record table offset, u16 count;
// records {djb2(path), seeded FNV(path), offset, size, checksum}. An entry is a list of chunks of at most
// 1024 bytes, each preceded by u32 length (bit 31 = last): raw deflate, or, for files that do not
// compress, stored and XORed with Bob Jenkins' ISAAC seeded from the second name hash.
#pragma once
#include <windows.h>
#include <objidl.h>
#include <shlwapi.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace font {

constexpr int kAtlasW = 256;
struct Glyph { int x, y, w, h, xo, yo, xa; };
struct Font {
	Glyph glyphs[128] = {};
	std::vector<uint8_t> alpha;  // kAtlasW wide
};
typedef std::vector<uint8_t> Bytes;

// ---------------------------------------------------------------- raw deflate
struct Inflater {
	const uint8_t* in; size_t n, pos = 0; uint32_t bitbuf = 0; int bitcnt = 0; bool fail = false;
	int Bits(int need) {
		uint32_t v = bitbuf;
		while (bitcnt < need) {
			if (pos >= n) { fail = true; return 0; }
			v |= (uint32_t)in[pos++] << bitcnt;
			bitcnt += 8;
		}
		bitbuf = v >> need;
		bitcnt -= need;
		return (int)(v & ((1u << need) - 1));
	}
	struct Huff { short count[16]; short symbol[288]; };
	static void Build(Huff& h, const short* lengths, int num) {
		short offs[16] = {};
		memset(h.count, 0, sizeof(h.count));
		for (int s = 0; s < num; s++) h.count[lengths[s]]++;
		for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + h.count[l];
		for (int s = 0; s < num; s++) if (lengths[s]) h.symbol[offs[lengths[s]]++] = (short)s;
	}
	int Decode(const Huff& h) {
		int code = 0, first = 0, index = 0;
		for (int len = 1; len <= 15 && !fail; len++) {
			code |= Bits(1);
			const int count = h.count[len];
			if (code - count < first) return h.symbol[index + (code - first)];
			index += count;
			first = (first + count) << 1;
			code <<= 1;
		}
		fail = true;
		return 0;
	}
	bool Codes(Bytes& out, size_t start, const Huff& lit, const Huff& dist) {
		static const short lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
		static const short lext[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
		static const unsigned short dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
		static const short dext[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
		for (;;) {
			int sym = Decode(lit);
			if (fail || out.size() - start > 0x10000) return false;
			if (sym < 256) { out.push_back((uint8_t)sym); continue; }
			if (sym == 256) return true;
			sym -= 257;
			if (sym >= 29) return false;
			int len = lbase[sym] + Bits(lext[sym]);
			const int d = Decode(dist);
			if (fail || d >= 30) return false;
			const size_t back = dbase[d] + (size_t)Bits(dext[d]);
			if (back > out.size() - start) return false;
			while (len--) out.push_back(out[out.size() - back]);
		}
	}
	// Appends one chunk. Stops at the final block or once `expect` bytes are out (flushed streams).
	bool Run(Bytes& out, size_t expect) {
		const size_t start = out.size();
		for (;;) {
			const int final = Bits(1), type = Bits(2);
			if (fail) return false;
			if (type == 0) {
				bitbuf = 0; bitcnt = 0;
				if (pos + 4 > n) return false;
				const size_t len = in[pos] | ((size_t)in[pos + 1] << 8);
				pos += 4;
				if (pos + len > n) return false;
				out.insert(out.end(), in + pos, in + pos + len);
				pos += len;
			} else if (type == 1 || type == 2) {
				Huff lit, dist;
				short lengths[320] = {};
				if (type == 1) {
					for (int s = 0; s < 288; s++) lengths[s] = s < 144 ? 8 : s < 256 ? 9 : s < 280 ? 7 : 8;
					Build(lit, lengths, 288);
					for (int s = 0; s < 30; s++) lengths[s] = 5;
					Build(dist, lengths, 30);
				} else {
					static const short order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
					const int nlen = Bits(5) + 257, ndist = Bits(5) + 1, ncode = Bits(4) + 4;
					if (nlen > 286 || ndist > 30) return false;
					short codeLen[19] = {};
					for (int i = 0; i < ncode; i++) codeLen[order[i]] = (short)Bits(3);
					Huff codes;
					Build(codes, codeLen, 19);
					for (int i = 0; i < nlen + ndist && !fail;) {
						const int sym = Decode(codes);
						if (sym < 16) { lengths[i++] = (short)sym; continue; }
						short value = 0;
						int rep;
						if (sym == 16) { if (!i) return false; value = lengths[i - 1]; rep = 3 + Bits(2); }
						else if (sym == 17) rep = 3 + Bits(3);
						else rep = 11 + Bits(7);
						if (i + rep > nlen + ndist) return false;
						while (rep--) lengths[i++] = value;
					}
					Build(lit, lengths, nlen);
					Build(dist, lengths + nlen, ndist);
				}
				if (fail || !Codes(out, start, lit, dist)) return false;
			} else return false;
			if (final || out.size() - start >= expect) return true;
		}
	}
};

// ---------------------------------------------------------------- ISAAC
struct Isaac {
	uint32_t rsl[256], mm[256], a = 0, b = 0, c = 0;
	int cnt = 0;
	explicit Isaac(uint32_t seed) {
		const uint32_t lo = (((seed << 15) ^ seed) << 8) ^ (seed >> 9) ^ seed;
		uint64_t state = ((uint64_t)seed << 32) | lo;
		for (int i = 0; i < 256; i++) {  // PCG32 fills the seed block
			const uint64_t old = state;
			state = old * 0x5851f42d4c957f2dULL + 0x7f;
			const uint32_t x = (uint32_t)(((old >> 18) ^ old) >> 27), rot = (uint32_t)(old >> 59);
			rsl[i] = (x >> rot) | (x << ((32 - rot) & 31));
		}
		uint32_t v[8];
		for (uint32_t& x : v) x = 0x9e3779b9;
		for (int i = 0; i < 4; i++) Mix(v);
		for (const uint32_t* src : { rsl, mm })
			for (int i = 0; i < 256; i += 8) {
				for (int k = 0; k < 8; k++) v[k] += src[i + k];
				Mix(v);
				memcpy(mm + i, v, sizeof(v));
			}
		Generate();
	}
	static void Mix(uint32_t* v) {
		static const int shift[8] = { 11, 2, 8, 16, 10, 4, 8, 9 };
		for (int i = 0; i < 8; i++) {
			v[i] ^= (i & 1) ? v[(i + 1) & 7] >> shift[i] : v[(i + 1) & 7] << shift[i];
			v[(i + 3) & 7] += v[i];
			v[(i + 1) & 7] += v[(i + 2) & 7];
		}
	}
	void Generate() {
		b += ++c;
		for (int i = 0; i < 256; i++) {
			const uint32_t x = mm[i];
			switch (i & 3) {
			case 0: a ^= a << 13; break;
			case 1: a ^= a >> 6; break;
			case 2: a ^= a << 2; break;
			default: a ^= a >> 16; break;
			}
			a += mm[(i + 128) & 255];
			const uint32_t y = mm[(x >> 2) & 255] + a + b;
			mm[i] = y;
			rsl[i] = b = mm[(y >> 10) & 255] + x;
		}
	}
	void Xor(uint8_t* p, size_t len) {
		uint32_t word = 0;
		for (size_t i = 0; i < len; i++) {
			if (i % 4 == 0) {
				word = rsl[cnt++];
				if (cnt == 256) { Generate(); cnt = 0; }
			} else word >>= 8;
			p[i] ^= (uint8_t)word;
		}
	}
};

// ---------------------------------------------------------------- archive
inline bool ReadEntry(const std::string& archive, const std::string& name, Bytes& out) {
	uint32_t h1 = 5381, h2 = 0x5bb2220e;
	for (unsigned char ch : name) {
		h1 = h1 * 33 + ch;
		h2 = (h2 ^ ch) * 0x01000193;
	}
	FILE* f = nullptr;
	if (fopen_s(&f, archive.c_str(), "rb") != 0 || !f) return false;
	struct Closer { FILE* f; ~Closer() { fclose(f); } } closer{ f };
	uint8_t head[14];
	if (fread(head, 1, 14, f) != 14 || memcmp(head, "ARCH000", 7) != 0 || head[7] != 2) return false;
	uint32_t table; uint16_t count;
	memcpy(&table, head + 8, 4);
	memcpy(&count, head + 12, 2);
	std::vector<uint32_t> records((size_t)count * 5);
	if (!count || fseek(f, (long)table, SEEK_SET) || fread(records.data(), 20, count, f) != count) return false;
	for (size_t i = 0; i < count; i++) {
		const uint32_t* r = &records[i * 5];
		if (r[0] != h1 || r[1] != h2) continue;
		const size_t size = r[3];
		if (size > (16u << 20) || fseek(f, (long)r[2], SEEK_SET)) return false;
		out.clear();
		out.reserve(size);
		Isaac cipher(h2);
		bool stored = false;
		Bytes chunk;
		while (out.size() < size) {
			uint32_t len;
			if (fread(&len, 4, 1, f) != 1) return false;
			const bool last = (len >> 31) != 0;
			len &= 0x7fffffff;
			if (!len || len > 2048) return false;
			chunk.resize(len);
			if (fread(chunk.data(), 1, len, f) != len) return false;
			if (!stored && !last && len == 1024) stored = true;
			if (stored) {
				cipher.Xor(chunk.data(), len);
				out.insert(out.end(), chunk.begin(), chunk.end());
			} else {
				Inflater z{ chunk.data(), chunk.size() };
				const size_t before = out.size();
				if (!z.Run(out, std::min<size_t>(1024, size - before)) || out.size() == before) return false;
			}
		}
		return out.size() == size;
	}
	return false;
}

// Alpha channel of a PNG in memory.
inline bool DecodePng(const Bytes& png, std::vector<uint8_t>& alpha, int& w, int& h) {
	IStream* stream = SHCreateMemStream(png.data(), (UINT)png.size());
	if (!stream) return false;
	bool ok = false;
	{
		Gdiplus::Bitmap bmp(stream);
		Gdiplus::BitmapData data{};
		w = (int)bmp.GetWidth();
		h = (int)bmp.GetHeight();
		Gdiplus::Rect all(0, 0, w, h);
		if (w > 0 && h > 0 && bmp.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) == Gdiplus::Ok) {
			alpha.resize((size_t)w * h);
			for (int y = 0; y < h; y++) {
				const uint8_t* row = (const uint8_t*)data.Scan0 + (ptrdiff_t)data.Stride * y;
				for (int x = 0; x < w; x++) alpha[(size_t)y * w + x] = row[x * 4 + 3];
			}
			bmp.UnlockBits(&data);
			ok = true;
		}
	}
	stream->Release();
	return ok;
}

// ASCII glyphs of a BMFont binary file, repacked into the small atlas.
inline bool BuildFont(const std::string& archive, Font& out) {
	const std::string dir = "resources/font/teammeatex/";
	Bytes fnt;
	if (!ReadEntry(archive, dir + "teammeatex12.fnt", fnt) || fnt.size() < 4 || memcmp(fnt.data(), "BMF", 3) != 0) return false;
	std::vector<std::string> pages;
	const uint8_t* chars = nullptr;
	size_t charsSize = 0;
	for (size_t p = 4; p + 5 <= fnt.size();) {
		const int type = fnt[p];
		uint32_t size;
		memcpy(&size, &fnt[p + 1], 4);
		p += 5;
		if (size > fnt.size() - p) return false;
		if (type == 3)
			for (size_t s = 0; s < size;) {
				std::string page((const char*)&fnt[p + s], strnlen((const char*)&fnt[p + s], size - s));
				s += page.size() + 1;
				for (char& ch : page) ch = (char)tolower((unsigned char)ch);
				if (!page.empty()) pages.push_back(page);
			}
		if (type == 4) { chars = &fnt[p]; charsSize = size; }
		p += size;
	}
	if (!chars || pages.empty()) return false;

	std::vector<std::vector<uint8_t>> images(pages.size());
	std::vector<int> widths(pages.size()), heights(pages.size());
	int px = 0, py = 0, rowh = 0, found = 0;
	out.alpha.clear();
	for (size_t i = 0; i + 20 <= charsSize; i += 20) {
		const uint8_t* r = chars + i;
		uint32_t id; uint16_t x, y, w, h; int16_t xo, yo, xa;
		memcpy(&id, r, 4); memcpy(&x, r + 4, 2); memcpy(&y, r + 6, 2); memcpy(&w, r + 8, 2); memcpy(&h, r + 10, 2);
		memcpy(&xo, r + 12, 2); memcpy(&yo, r + 14, 2); memcpy(&xa, r + 16, 2);
		const size_t pg = r[18];
		if (id < 32 || id > 126 || pg >= pages.size() || w >= kAtlasW || h > 64) continue;
		if (images[pg].empty()) {
			Bytes png;
			if (!ReadEntry(archive, dir + pages[pg], png) || !DecodePng(png, images[pg], widths[pg], heights[pg])) return false;
		}
		if (x + w > widths[pg] || y + h > heights[pg]) return false;
		if (px + w + 1 > kAtlasW) { px = 0; py += rowh + 1; rowh = 0; }
		out.alpha.resize((size_t)kAtlasW * (py + std::max<int>(rowh, h) + 1));
		for (int row = 0; row < h; row++)
			memcpy(&out.alpha[(size_t)(py + row) * kAtlasW + px], &images[pg][(size_t)(y + row) * widths[pg] + x], w);
		out.glyphs[id] = { px, py, w, h, xo, yo, xa };
		px += w + 1;
		rowh = std::max<int>(rowh, h);
		found++;
	}
	return found >= 90;
}

// Fallback: Arial drawn with GDI with the same metrics (13 px caps-and-descenders, top at y = 4).
inline void BuildFallback(Font& out) {
	const int cell = 20, cols = kAtlasW / cell, rows = (95 + cols - 1) / cols;
	out.alpha.assign((size_t)kAtlasW * rows * cell, 0);
	BITMAPINFO bi{};
	bi.bmiHeader = { sizeof(BITMAPINFOHEADER), kAtlasW, -rows * cell, 1, 32, BI_RGB };
	void* bits = nullptr;
	HDC dc = CreateCompatibleDC(nullptr);
	HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	HFONT gdi = CreateFontA(-13, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Arial");
	if (bmp && bits) {
		SelectObject(dc, bmp);
		SelectObject(dc, gdi);
		SetTextColor(dc, RGB(255, 255, 255));
		SetBkMode(dc, TRANSPARENT);
		for (int c = 32; c < 127; c++) {
			const int x = (c - 32) % cols * cell, y = (c - 32) / cols * cell;
			const char ch = (char)c;
			SIZE sz{};
			GetTextExtentPoint32A(dc, &ch, 1, &sz);
			TextOutA(dc, x, y, &ch, 1);
			out.glyphs[c] = { x, y, std::min<int>((int)sz.cx, cell), 16, 0, 3, (int)sz.cx };
		}
		GdiFlush();
		for (size_t i = 0; i < out.alpha.size(); i++) out.alpha[i] = (uint8_t)(((uint32_t*)bits)[i] & 255);
	}
	DeleteObject(gdi);
	DeleteObject(bmp);
	DeleteDC(dc);
}

// gameDir ends with a backslash. Returns the archive used, or nullptr for the fallback font.
inline const char* Load(const std::string& gameDir, Font& out) {
	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token = 0;
	const char* used = nullptr;
	if (Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok) {
		for (const char* a : { "repentance.a", "afterbirthp.a" }) {
			Font f;
			if (BuildFont(gameDir + "resources\\packed\\" + a, f)) { out = std::move(f); used = a; break; }
		}
		Gdiplus::GdiplusShutdown(token);
	}
	if (!used) BuildFallback(out);
	return used;
}

}  // namespace font
