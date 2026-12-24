// mw3indeo_check: the development check of the codec (ours; docs/windows.md, The Indeo helper), never in a package:
//
//   mw3indeo_check DLL AVI [N [OUT [REF]]]   the codec loaded and opened, every frame decoded and timed, frame N
//       (default 30) written as OUT.bmp (24-bit) and OUT.565 (the raw 16 bits), and compared with REF (raw RGB565,
//       FFmpeg's decode of that frame); the DLLs loaded.
//
// Built by tools/windows/build_indeo.cmd with "check" (a console program).
#include "indeo_codec.h"

#include <psapi.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using namespace indeo;

std::FILE* open_file(const std::string& path, const wchar_t* mode) { return _wfopen(wide(path).c_str(), mode); }

void write_bmp(const std::string& path, const std::vector<uint8_t>& image, int w, int h) {
  const int row = (w * 3 + 3) & ~3;
  BITMAPFILEHEADER f{};
  BITMAPINFOHEADER b{};
  f.bfType = 0x4d42;
  f.bfOffBits = sizeof f + sizeof b;
  f.bfSize = f.bfOffBits + row * h;
  b.biSize = sizeof b, b.biWidth = w, b.biHeight = -h, b.biPlanes = 1, b.biBitCount = 24;
  std::FILE* out = open_file(path, L"wb");
  if (!out) return;
  std::fwrite(&f, sizeof f, 1, out);
  std::fwrite(&b, sizeof b, 1, out);
  const int pitch = (w * 2 + 3) & ~3;
  std::vector<uint8_t> line(row, 0);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      uint16_t p;
      std::memcpy(&p, &image[y * pitch + x * 2], 2);
      const int r = p >> 11, g = (p >> 5) & 63, bl = p & 31;
      line[x * 3 + 0] = static_cast<uint8_t>(bl << 3 | bl >> 2);
      line[x * 3 + 1] = static_cast<uint8_t>(g << 2 | g >> 4);
      line[x * 3 + 2] = static_cast<uint8_t>(r << 3 | r >> 2);
    }
    std::fwrite(line.data(), 1, line.size(), out);
  }
  std::fclose(out);
}

void list_modules() {
  HMODULE mods[512];
  DWORD bytes = 0;
  if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &bytes)) return;
  for (DWORD i = 0; i < bytes / sizeof(HMODULE); ++i) {
    char name[MAX_PATH];
    if (GetModuleFileNameA(mods[i], name, MAX_PATH)) {
      std::string n = name;
      for (char& c : n) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
      if (n.find("ir50") != std::string::npos || n.find("indeo") != std::string::npos || n.find("avifil") != std::string::npos ||
          n.find("msvfw") != std::string::npos)
        std::printf("  loaded: %s\n", name);
    }
  }
}

// Frame against a reference (both 16-bit 565, `pitch` bytes a row): the PSNR
// over the three channels widened to 8 bits, and the largest difference.
void compare(const std::vector<uint8_t>& a, const std::string& ref_path, int w, int h) {
  std::vector<uint8_t> ref;
  if (std::FILE* f = open_file(ref_path, L"rb")) {
    uint8_t buf[1 << 16];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) ref.insert(ref.end(), buf, buf + n);
    std::fclose(f);
  }
  const int pitch = (w * 2 + 3) & ~3;
  if (ref.size() < static_cast<size_t>(w) * h * 2) return (void)std::printf("reference %s: too short\n", ref_path.c_str());
  double sq = 0;
  int worst = 0;
  auto wide = [](uint16_t p, int c) {
    const int v = c == 0 ? p >> 11 : c == 1 ? (p >> 5) & 63 : p & 31;
    return c == 1 ? (v << 2 | v >> 4) : (v << 3 | v >> 2);
  };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      uint16_t p, q;
      std::memcpy(&p, &a[y * pitch + x * 2], 2);
      std::memcpy(&q, &ref[(y * w + x) * 2], 2);  // FFmpeg's rows are unpadded
      for (int c = 0; c < 3; ++c) {
        const int d = wide(p, c) - wide(q, c);
        sq += d * d;
        worst = d < 0 ? (-d > worst ? -d : worst) : (d > worst ? d : worst);
      }
    }
  const double mse = sq / (3.0 * w * h);
  std::printf("against %s: PSNR %.1f dB, largest difference %d of 255\n", ref_path.c_str(),
              mse > 0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.0, worst);
}

int check(const char* dll, const char* avi, int want, const std::string& out, const char* ref) {
  std::string why;
  std::printf("loading %s\n", dll);
  if (!load_codec(dll, &why)) return std::printf("codec: %s\n", why.c_str()), 1;
  std::printf("codec: loaded, DRV_LOAD and DRV_ENABLE sent\n");
  // DRV_OPEN with an ICOPEN, then ICM_GETINFO: the driver's own name and description.
  {
    Codec c;
    if (!c.open(kIV50)) return std::printf("DRV_OPEN(vidc, IV50, decompress) failed\n"), 1;
    std::printf("DRV_OPEN: instance 0x%08lx\n", static_cast<unsigned long>(c.id));
    ICINFO info{};
    info.dwSize = sizeof info;
    const LRESULT got = c.send(ICM_GETINFO, reinterpret_cast<LPARAM>(&info), sizeof info);
    std::printf("ICM_GETINFO: %ld bytes, \"%ls\", \"%ls\", version 0x%lx\n", static_cast<long>(got), info.szName,
                info.szDescription, static_cast<unsigned long>(info.dwVersion));
  }
  AVIFileInit();
  int status = 1;
  {
    Stream s;
    if (!open_stream(s, avi, streamtypeVIDEO)) {
      std::printf("AVIStreamOpenFromFile %s failed\n", avi);
    } else {
      const auto* in = reinterpret_cast<const BITMAPINFOHEADER*>(s.format.data());
      const LONG frames = AVIStreamLength(s.avi);
      std::printf("%s: %ldx%ld, %ld frames, handler %.4s\n", avi, static_cast<long>(in->biWidth), static_cast<long>(in->biHeight),
                  static_cast<long>(frames), reinterpret_cast<const char*>(&s.info.fccHandler));
      // The movie player's output: 16 bits, BI_BITFIELDS 565, top down.
      std::vector<uint8_t> o(sizeof(BITMAPINFOHEADER) + 12, 0);
      auto* b = reinterpret_cast<BITMAPINFOHEADER*>(o.data());
      b->biSize = sizeof(BITMAPINFOHEADER), b->biWidth = in->biWidth, b->biHeight = -in->biHeight, b->biPlanes = 1;
      b->biBitCount = 16, b->biCompression = BI_BITFIELDS;
      const DWORD masks[3] = {0xf800, 0x07e0, 0x001f};
      std::memcpy(o.data() + sizeof(BITMAPINFOHEADER), masks, sizeof masks);
      b->biSizeImage = static_cast<DWORD>(image_bytes(*b));
      LARGE_INTEGER f, t0, t1;
      QueryPerformanceFrequency(&f);
      QueryPerformanceCounter(&t0);
      int failed = 0;
      std::vector<uint8_t> kept;
      for (LONG n = 0; n < frames; ++n) {
        LONG need = 0;
        AVIStreamRead(s.avi, n, 1, nullptr, 0, &need, nullptr);
        s.chunk.assign(need > 0 ? static_cast<size_t>(need) : 1, 0);
        AVIStreamRead(s.avi, n, 1, s.chunk.data(), need, &s.chunk_bytes, nullptr);
        const DWORD flags = AVIStreamIsKeyFrame(s.avi, n) ? 0 : ICDECOMPRESS_NOTKEYFRAME;
        const LRESULT e = decompress(s, flags, o);
        if (e != ICERR_OK) ++failed;
        if (n < 3 || (e != ICERR_OK && failed <= 3))
          std::printf("frame %ld (%s, %ld bytes): %ld\n", static_cast<long>(n), flags ? "delta" : "key", static_cast<long>(s.chunk_bytes),
                      static_cast<long>(e));
        if (n == want) kept = s.image;
      }
      QueryPerformanceCounter(&t1);
      const double ms = 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
      std::printf("decoded %ld frames in %.0f ms (%.2f ms a frame), %d failed\n", static_cast<long>(frames), ms,
                  frames ? ms / frames : 0.0, failed);
      if (!kept.empty()) {
        write_bmp(out + ".bmp", kept, in->biWidth, in->biHeight);
        if (std::FILE* raw = open_file(out + ".565", L"wb")) std::fwrite(kept.data(), 1, kept.size(), raw), std::fclose(raw);
        std::printf("frame %d written to %s.bmp and %s.565\n", want, out.c_str(), out.c_str());
        if (ref) compare(kept, ref, in->biWidth, in->biHeight);
      }
      status = failed ? 1 : 0;
    }
  }
  list_modules();
  AVIFileExit();
  return status;
}

}  // namespace

int main() {
  const std::vector<std::string> args = arguments();
  if (args.size() < 3) {
    std::fprintf(stderr, "mw3indeo_check Ir50_32.dll MOVIE.AVI [N [OUT [REF.565]]] (docs/windows.md, The Indeo helper)\n");
    return 2;
  }
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps what came before it
  return check(args[1].c_str(), args[2].c_str(), args.size() >= 4 ? std::atoi(args[3].c_str()) : 30,
               args.size() >= 5 ? args[4] : "mw3indeo-frame", args.size() >= 6 ? args[5].c_str() : nullptr);
}
