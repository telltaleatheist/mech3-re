// mw3indeo: plays MechWarrior 3's movies through the game's own Indeo 5 codec (ours, not original code; docs/fmv.md,
// The Indeo helper). It answers the movie player's Video for Windows calls over its stdin and stdout
// (platform/vfw_protocol.h), so the frames are the codec's own as the original showed them. It reads the codec and
// the movies, writes no file and opens no window or connection.
//
//   mw3indeo --serve DLL      answer mw3, which starts it and which it ends with
//
// Built 32-bit with clang-cl as a GUI program (tools/windows/build_indeo.cmd), so mw3 starting it opens no console.
#include "indeo_codec.h"

#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <map>

#include "platform/vfw_protocol.h"  // -I src

namespace {

using namespace indeo;

int serve(const char* dll) {
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
  std::string why;
  const bool codec = load_codec(dll, &why);
  AVIFileInit();
  std::map<uint32_t, Stream> streams;
  uint32_t next = 1;
  vfwpipe::Request r;
  while (vfwpipe::read_request(stdin, &r)) {
    auto it = streams.find(r.stream);
    Stream* s = it == streams.end() ? nullptr : &it->second;
    switch (r.op) {
      case vfwpipe::kHello: {
        const std::string text = codec ? "Indeo 5 from " + std::string(dll) : why;
        vfwpipe::write_answer(stdout, codec ? static_cast<int32_t>(vfwpipe::kVersion) : -1, text.data(),
                              static_cast<uint32_t>(text.size()));
        break;
      }
      case vfwpipe::kOpen: {
        const std::string path(r.data.begin(), r.data.end());
        Stream& n = streams[next];
        if (!open_stream(n, path.c_str(), r.a)) {
          streams.erase(next);
          vfwpipe::write_answer(stdout, static_cast<int32_t>(AVIERR_FILEOPEN), nullptr, 0);
        } else {
          const uint32_t id = next++;
          vfwpipe::write_answer(stdout, 0, &id, 4);
        }
        break;
      }
      case vfwpipe::kFormat:
        if (s) vfwpipe::write_answer(stdout, 0, s->format.data(), static_cast<uint32_t>(s->format.size()));
        else vfwpipe::write_answer(stdout, -1, nullptr, 0);
        break;
      case vfwpipe::kInfo:
        if (s) vfwpipe::write_answer(stdout, 0, &s->info, sizeof s->info);
        else vfwpipe::write_answer(stdout, -1, nullptr, 0);
        break;
      case vfwpipe::kLength:
        vfwpipe::write_answer(stdout, s ? AVIStreamLength(s->avi) : 0, nullptr, 0);
        break;
      case vfwpipe::kRead: {
        if (!s) {
          vfwpipe::write_answer(stdout, -1, nullptr, 0);
          break;
        }
        std::vector<uint8_t> buf(r.c);
        LONG got_bytes = 0, got_samples = 0;
        const HRESULT hr = AVIStreamRead(s->avi, static_cast<LONG>(r.a), static_cast<LONG>(r.b), buf.empty() ? nullptr : buf.data(),
                                         static_cast<LONG>(r.c), &got_bytes, &got_samples);
        if (s->info.fccType == streamtypeVIDEO) {
          s->chunk = std::move(buf);
          s->chunk_bytes = got_bytes;
          vfwpipe::write_answer(stdout, hr, nullptr, 0);
        } else {
          vfwpipe::write_answer(stdout, hr, buf.data(), static_cast<uint32_t>(buf.size()));
        }
        break;
      }
      case vfwpipe::kFind:
        vfwpipe::write_answer(stdout, s ? AVIStreamFindSample(s->avi, static_cast<LONG>(r.a), static_cast<LONG>(r.b)) : -1, nullptr,
                              0);
        break;
      case vfwpipe::kDecompress: {
        const LRESULT e = s ? decompress(*s, r.a, r.data) : ICERR_BADHANDLE;
        if (s && e == ICERR_OK) vfwpipe::write_answer(stdout, 0, s->image.data(), static_cast<uint32_t>(s->image.size()));
        else vfwpipe::write_answer(stdout, static_cast<int32_t>(e), nullptr, 0);
        break;
      }
      case vfwpipe::kRelease:
        if (s) streams.erase(it);
        vfwpipe::write_answer(stdout, 0, nullptr, 0);
        break;
      case vfwpipe::kQuit:
        vfwpipe::write_answer(stdout, 0, nullptr, 0);
        streams.clear();
        AVIFileExit();
        return 0;
      default:
        vfwpipe::write_answer(stdout, -1, nullptr, 0);
    }
  }
  streams.clear();
  AVIFileExit();
  return 0;
}

}  // namespace

int main() {
  const std::vector<std::string> args = arguments();
  return args.size() >= 3 && args[1] == "--serve" ? serve(args[2].c_str()) : 2;
}
