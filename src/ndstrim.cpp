#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
namespace fs = std::filesystem;
using File = std::unique_ptr<FILE, decltype(&std::fclose)>;

FILE* open_file(const fs::path& path, bool create) {
#ifdef _WIN32
    return _wfopen(path.c_str(), create ? L"wbx" : L"rb");
#else
    return std::fopen(path.c_str(), create ? "wbx" : "rb");
#endif
}

void read_exact(FILE* f, unsigned char* data, size_t n) {
    if (std::fread(data, 1, n, f) != n)
        throw std::runtime_error("short read or I/O error");
}

void trim(const fs::path& path, bool preview, const fs::path& suffix) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("expected a regular file");
    const auto size = fs::file_size(path);
    if (size < 512 || size > 0x40000000ULL) throw std::runtime_error("unsupported size");
    File in(open_file(path, false), std::fclose);
    if (!in) throw std::runtime_error("cannot open input");
    std::array<unsigned char,0x1000> h{};
    read_exact(in.get(), h.data(), 512);
    auto word = [&](int i) -> uint64_t {
        return h[i] | (h[i+1]<<8) | (h[i+2]<<16) | (uint32_t(h[i+3])<<24);
    };
    // DS header CRC-16, little endian.
    uint16_t crc = 0xffff;
    for (int i=0; i<0x15e; ++i) {
        crc ^= h[i];
        for (int j=0; j<8; ++j) crc = (crc>>1) ^ ((crc&1) ? 0xa001 : 0);
    }
    if (crc != (h[0x15e] | (h[0x15f]<<8))) throw std::runtime_error("invalid header CRC");
    const bool dsi = h[0x12]==2 || h[0x12]==3;
    if (!dsi && h[0x12]!=0) throw std::runtime_error("unsupported cartridge");
    const auto legacy = word(0x80);
    auto used = legacy;
    if (dsi) {
        read_exact(in.get(), h.data()+512, h.size()-512);
        const auto total = word(0x210);
        if (total && total<legacy) throw std::runtime_error("inconsistent DSi size");
        // Some headers omit the combined size. Bound every declared ROM region.
        used = std::max<uint64_t>(legacy,h.size());
        bool hasProgram = false;
        for (int i : {0x1c0,0x1d0,0x1e0,0x1e8,0x1f0,0x1f8,0x220,0x228,0x68}) {
            const bool program = i==0x1c0 || i==0x1d0;
            const auto len = word(i==0x68 ? 0x208 : i+(program ? 12 : 4));
            if (!len) continue;
            if (program) {
                if (word(i)<h.size()) throw std::runtime_error("invalid DSi program offset");
                hasProgram = true;
            }
            used = std::max(used,word(i)+len);
        }
        if (!hasProgram || (total && total<used))
            throw std::runtime_error("missing or inconsistent DSi sections");
        if (total) used = total;
    }
    if (used < 512 || used > size || word(0x84)>used)
        throw std::runtime_error("invalid used size");
    for (int i : {0x20,0x30,0x40,0x48,0x50,0x58}) {
        auto len = word(i + (i<0x40 ? 12 : 4));
        if ((i<0x40 && (!len || word(i)<512)) || (len && word(i)+len>used))
            throw std::runtime_error("invalid section bounds");
    }
    // Reserve 136 bytes for post-ROM data, then align to a sector.
    const auto keep = (used + 136 + 511) & ~uint64_t(511);
    if (keep>=size) { std::cout<<"no savings\n"; return; }
    if (std::fseek(in.get(), long(keep), SEEK_SET)) throw std::runtime_error("seek failed");
    std::vector<unsigned char> buf(1024*1024);
    int pad = -1;
    for (auto left=size-keep; left;) {
        size_t n = std::min<uint64_t>(left,buf.size());
        read_exact(in.get(),buf.data(),n);
        if (pad<0) pad=buf[0];
        if ((pad!=0 && pad!=255) || !std::all_of(buf.begin(),buf.begin()+n,
            [pad](unsigned char b){return b==pad;}))
            throw std::runtime_error("unexpected data after ROM, skipped");
        left-=n;
    }
    if (!preview) {
        auto dest=path;
        dest.replace_extension();
        dest += suffix;
        dest += ".nds";
        if (std::fseek(in.get(),0,SEEK_SET)) throw std::runtime_error("rewind failed");
        File out(open_file(dest,true),std::fclose);
        if (!out) throw std::runtime_error("output exists or cannot be created");
        try {
            for (auto left=keep; left;) {
                size_t n=std::min<uint64_t>(left,buf.size());
                read_exact(in.get(),buf.data(),n);
                if (std::fwrite(buf.data(),1,n,out.get())!=n) throw std::runtime_error("write failed");
                left-=n;
            }
            if (std::fclose(out.release())) throw std::runtime_error("close failed");
        } catch (...) {
            out.reset();
            std::error_code ec;
            fs::remove(dest,ec);
            throw;
        }
        std::cout<<dest.u8string()<<"  ";
    }
    const auto saved = size - keep;
    double amount = saved;
    const char* unit = "B";
    for (auto next : {"KB", "MB", "GB", "TB", "PB", "EB"}) {
        if (amount < 1000) break;
        amount /= 1000;
        unit = next;
    }
    std::cout << (preview ? "would save " : "saved ")
              << std::fixed << std::setprecision(1) << amount << ' ' << unit
              << " (" << saved << " bytes)\n";
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    bool preview=false, options=true;
    fs::path suffix(".trimmed");
    std::vector<fs::path> files;
    for(int i=1;i<argc;++i) {
        fs::path p(argv[i]);
        if(options && p=="--") options=false;
        else if(options && (p=="--dry-run" || p=="-n")) preview=true;
        else if(options && (p=="--suffix" || p=="-s")) {
            if (++i == argc) {
                std::cerr << "--suffix requires a value\n";
                return 2;
            }
            suffix = argv[i];
            if (suffix.empty() || suffix.u8string().find_first_of("/\\:") != std::string::npos) {
                std::cerr << "Use a nonempty suffix without path separators or colons\n";
                return 2;
            }
        }
        else if(options && (p=="--help" || p=="-h")) {
            std::cout<<"Usage: ndstrim [-n|--dry-run] [-s TEXT] [--] FILE.nds ...\n"
                       "Supports DS, DSi-enhanced and DSi-exclusive cartridges.\n"
                       "-s, --suffix TEXT  Append TEXT before .nds (default: .trimmed).\n"
                       "Example: ndstrim -s \" (T)\" Game.nds -> Game (T).nds\n"
                       "-n previews savings only.\n";
            return 0;
        } else files.push_back(p);
    }
    if(files.empty()) { std::cerr<<"Usage: ndstrim [-n] [-s TEXT] FILE.nds ...\n"; return 2; }
    int status=0;
    for(const auto& p:files) {
        try { std::cout<<p.u8string()<<": "; trim(p,preview,suffix); }
        catch(const std::exception& e) { std::cout<<e.what()<<"\n"; status=1; }
    }
    return status;
}
