#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace bpfirmware {
struct Chip { const char *id,*file,*programName,*dataName; size_t program,data; bool hleFallback,boot; };
inline constexpr Chip chips[] = {
    {"DSP1","dsp1.rom","upd7725.program.rom","upd7725.data.rom",6144,2048,false,false},
    {"DSP1B","dsp1b.rom","upd7725.program.rom","upd7725.data.rom",6144,2048,false,false},
    {"DSP2","dsp2.rom","upd7725.program.rom","upd7725.data.rom",6144,2048,true,false},
    {"DSP3","dsp3.rom","upd7725.program.rom","upd7725.data.rom",6144,2048,false,false},
    {"DSP4","dsp4.rom","upd7725.program.rom","upd7725.data.rom",6144,2048,true,false},
    {"ST010","st010.rom","upd96050.program.rom","upd96050.data.rom",49152,4096,false,false},
    {"ST011","st011.rom","upd96050.program.rom","upd96050.data.rom",49152,4096,false,false},
    {"ST018","st018.rom","arm6.program.rom","arm6.data.rom",131072,32768,false,false},
    {"Cx4","cx4.rom","","hg51bs169.data.rom",0,3072,false,false},
    {"SGB1","sgb_boot.bin","","",0,256,false,true},
    {"SGB2","sgb2_boot.bin","","",0,256,false,true},
};
// name is supplied only by the internal allowlist. Reject symlinks, non-regular
// files, large/truncated streams, and never write/discover/download firmware.
inline bool readLocal(const std::string& saveDir, const char* name, size_t lo, size_t hi, std::vector<uint8_t>& out) {
    namespace fs=std::filesystem;
    out.clear();
    auto dir = fs::path(saveDir)/"firmware";
    auto file = dir/name;
    std::error_code ec;
    if (!fs::is_directory(fs::symlink_status(dir,ec)) || ec || !fs::is_regular_file(fs::symlink_status(file,ec)) || ec) return false;
    std::ifstream in(file, std::ios::binary|std::ios::ate);
    if (!in) return false;
    const auto len=in.tellg();
    if (len < std::streamoff(lo) || len > std::streamoff(hi)) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(len));
    if (!in.seekg(0) || !in.read(reinterpret_cast<char*>(bytes.data()),len) || in.peek()!=std::char_traits<char>::eof()) return false;
    out.swap(bytes); return true;
}
}
