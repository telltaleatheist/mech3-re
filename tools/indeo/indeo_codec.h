#pragma once
// The install's Indeo 5 codec, Ir50_32.dll, and the AVI it decodes (ours, not original code; docs/fmv.md, The Indeo
// helper): shared by mw3indeo.exe, which mw3 starts, and the development check mw3indeo_check.exe. FIX (A): the codec
// is a 32-bit Video for Windows driver that 64-bit mw3 cannot load and that modern Windows no longer registers. Its
// DriverProc is called here, as the ICM layer would (DRV_LOAD, DRV_ENABLE, DRV_OPEN with an ICOPEN, the
// ICM_DECOMPRESS messages): no registry, no administrator, and no MSVFW32 between (its ICM opened the driver without
// an ICOPEN, whose "configure" instance 0xffff0000 then crashed ICM_GETINFO). The AVI comes from Windows' own AVIFIL32.
#if !defined(_WIN32)
#error "the Indeo codec is an x86 Win32 driver: 32-bit Windows only"
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vfw.h>
#include <shellapi.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace indeo {

constexpr DWORD kIV50 = mmioFOURCC('I', 'V', '5', '0');

using DriverProcFn = LRESULT(WINAPI*)(DWORD_PTR, HDRVR, UINT, LPARAM, LPARAM);
inline DriverProcFn g_proc = nullptr;
inline HDRVR const kDriver = reinterpret_cast<HDRVR>(1);  // the codec only hands it back to DefDriverProc

// Paths are UTF-8 here, as mw3 sends them, and reach Windows through the wide calls, never the ANSI ones
// (2026-11-28: a user folder C:\\Users\\Jörg\\...; the manifest covers the narrow calls only from Windows 10 1903).
inline std::wstring wide(const std::string& utf8) {
  std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0)), L'\0');
  if (!w.empty()) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), static_cast<int>(w.size()));
  return w;
}
inline std::string utf8(const wchar_t* w) {
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
  std::string s(n > 0 ? static_cast<size_t>(n - 1) : 0, '\0');
  if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
  return s;
}

// The codec loaded, DRV_LOAD and DRV_ENABLE sent; the error text when not.
inline bool load_codec(const char* dll, std::string* why) {
  HMODULE m = LoadLibraryW(wide(dll).c_str());
  if (!m) {
    *why = std::string("LoadLibrary ") + dll + " failed, error " + std::to_string(GetLastError());
    return false;
  }
  g_proc = reinterpret_cast<DriverProcFn>(reinterpret_cast<void*>(GetProcAddress(m, "DriverProc")));
  if (!g_proc) {
    *why = "no DriverProc in the codec";
    return false;
  }
  if (!g_proc(0, kDriver, DRV_LOAD, 0, 0)) {
    *why = "the codec refused DRV_LOAD";
    return false;
  }
  g_proc(0, kDriver, DRV_ENABLE, 0, 0);
  return true;
}

// One open instance of the codec, as ICOpen(vidc, handler, ICMODE_DECOMPRESS) gives it.
struct Codec {
  DWORD_PTR id = 0;
  bool begun = false;
  bool open(DWORD handler) {
    ICOPEN o{};
    o.dwSize = sizeof o, o.fccType = ICTYPE_VIDEO, o.fccHandler = handler, o.dwVersion = ICVERSION;
    o.dwFlags = ICMODE_DECOMPRESS;
    const LRESULT r = g_proc(0, kDriver, DRV_OPEN, 0, reinterpret_cast<LPARAM>(&o));
    id = r == static_cast<LRESULT>(0xffff0000) ? 0 : static_cast<DWORD_PTR>(r);  // 0xffff0000: its configure instance
    return id != 0;
  }
  LRESULT send(UINT msg, LPARAM a, LPARAM b) { return g_proc(id, kDriver, msg, a, b); }
  void end() {
    if (begun) send(ICM_DECOMPRESS_END, 0, 0);
    begun = false;
  }
  ~Codec() {
    if (!id) return;
    end();
    send(DRV_CLOSE, 0, 0);
  }
};

// The image's bytes for a 16-bit BITMAPINFOHEADER: rows of DWORDs.
inline size_t image_bytes(const BITMAPINFOHEADER& b) {
  const LONG h = b.biHeight < 0 ? -b.biHeight : b.biHeight;
  return static_cast<size_t>(h) * ((static_cast<size_t>(b.biWidth) * b.biBitCount / 8 + 3) & ~size_t(3));
}

struct Stream {
  PAVISTREAM avi = nullptr;
  AVISTREAMINFOA info{};
  std::vector<uint8_t> format;  // AVIStreamReadFormat's
  std::vector<uint8_t> chunk;   // the picture's chunk read last
  LONG chunk_bytes = 0;
  std::unique_ptr<Codec> codec;
  std::vector<uint8_t> out;     // the output format ICM_DECOMPRESS_BEGIN was given
  std::vector<uint8_t> image;
  ~Stream() {
    codec.reset();
    if (avi) AVIStreamRelease(avi);
  }
};

// ICDecompress of the chunk read last, as the movie player asks it.
inline LRESULT decompress(Stream& s, DWORD flags, const std::vector<uint8_t>& out) {
  if (s.format.size() < sizeof(BITMAPINFOHEADER) || out.size() < sizeof(BITMAPINFOHEADER)) return ICERR_BADFORMAT;
  auto* in = reinterpret_cast<BITMAPINFOHEADER*>(s.format.data());
  const auto* o = reinterpret_cast<const BITMAPINFOHEADER*>(out.data());
  if (!g_proc) return ICERR_UNSUPPORTED;
  if (!s.codec) {
    s.codec = std::make_unique<Codec>();
    if (!s.codec->open(s.info.fccHandler) && !s.codec->open(kIV50)) {
      s.codec.reset();
      return ICERR_UNSUPPORTED;
    }
  }
  const LPARAM lin = reinterpret_cast<LPARAM>(in), lout = reinterpret_cast<LPARAM>(o);
  if (!s.codec->begun || s.out != out) {
    s.codec->end();
    const LRESULT q = s.codec->send(ICM_DECOMPRESS_QUERY, lin, lout);
    if (q != ICERR_OK) return q;
    const LRESULT begun = s.codec->send(ICM_DECOMPRESS_BEGIN, lin, lout);
    if (begun != ICERR_OK) return begun;
    s.codec->begun = true;
    s.out = out;
  }
  s.image.assign(image_bytes(*o), 0);
  in->biSizeImage = static_cast<DWORD>(s.chunk_bytes);
  ICDECOMPRESS d{};
  d.dwFlags = flags, d.lpbiInput = in, d.lpInput = s.chunk.data();
  d.lpbiOutput = const_cast<BITMAPINFOHEADER*>(o), d.lpOutput = s.image.data();
  return s.codec->send(ICM_DECOMPRESS, reinterpret_cast<LPARAM>(&d), sizeof d);
}

inline bool open_stream(Stream& s, const char* path, DWORD type) {
  if (AVIStreamOpenFromFileW(&s.avi, wide(path).c_str(), type, 0, OF_READ, nullptr) != 0) return false;
  AVIStreamInfoA(s.avi, &s.info, sizeof s.info);
  LONG size = 0;
  AVIStreamReadFormat(s.avi, 0, nullptr, &size);
  s.format.assign(size > 0 ? static_cast<size_t>(size) : 0, 0);
  if (size > 0) AVIStreamReadFormat(s.avi, 0, s.format.data(), &size);
  return true;
}

// The arguments in UTF-8 from the wide command line, not the C runtime's ANSI argv.
inline std::vector<std::string> arguments() {
  std::vector<std::string> args;
  int wargc = 0;
  if (wchar_t** wargv = CommandLineToArgvW(GetCommandLineW(), &wargc)) {
    for (int i = 0; i < wargc; ++i) args.push_back(utf8(wargv[i]));
    LocalFree(wargv);
  }
  return args;
}

}  // namespace indeo
