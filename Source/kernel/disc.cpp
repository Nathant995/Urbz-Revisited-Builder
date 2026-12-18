#include "kernel/disc.h"
#include "core/perf_io.h"
#include "core/stream_stats.h"
#include <condition_variable>
#include <thread>

#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace kernel {

namespace {

constexpr uint32_t kSector = 2048;
// the game partition: at the start of an xiso, past the video partition of a whole original Xbox disc dump
constexpr uint64_t kPartitions[] = {0, 0x18300000};
// volume descriptor, sector 32 of the partition: magic, root table sector and size, FILETIME, magic again at +0x7EC
constexpr uint32_t kVolume = 32 * kSector;
constexpr char kMagic[] = "MICROSOFT*XBOX*MEDIA";
constexpr size_t kMagicSize = sizeof(kMagic) - 1;
// A folder is a table of entries in a binary tree: +0 left and +2 right entry (in 4-byte units, 0 for none),
// +4 sector, +8 size, +0xC attributes (0x10 folder), +0xD name length, +0xE name. A table of 0xFF is empty.
constexpr uint32_t kEntryHead = 0xE;
constexpr uint8_t kFolder = 0x10;
constexpr uint32_t kMaxTable = 16 << 20;

std::unique_ptr<Disc> g_mounted;

bool SameName(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(uint8_t(x)) == std::toupper(uint8_t(y));
           });
}

std::string Upper(std::string s) {
    for (char& c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

}  // namespace

// Jobs carry physical byte ranges only. A queued read never owns a guest pointer,
// an Entry reference or any writable file. Disk I/O is always outside the lock.
struct Disc::Stream {
    static constexpr uint32_t block = 65536;
    enum Kind { Demand, Sequential, District };
    struct Job {
        uint64_t at = 0;
        uint32_t size = 0;
        Kind kind = Demand;
        uint64_t epoch = 0;
    };
    struct Slot {
        Job key{};
        uint64_t stamp = 0;
        std::array<uint8_t, block> data;
    };
    struct Profile { std::array<Job,32> jobs{}; size_t count = 0; };
    const Disc& owner;
    std::array<Slot,64> slots;
    std::array<Profile,13> learned{};
    std::array<Job,40> pending{};
    size_t count = 0;
    Job active{};
    uint64_t epoch = 1, tick = 0, lastAt = UINT64_MAX, lastFile = UINT64_MAX;
    uint32_t lot = 0;
    std::chrono::steady_clock::time_point until{};
    std::mutex mutex;
    std::condition_variable wake;
    bool quit = false;
    std::thread worker;

    explicit Stream(const Disc& disc) : owner(disc), worker([this]{ Run(); }) {}
    ~Stream() {
        { std::lock_guard guard(mutex); quit = true; }
        wake.notify_one();
        worker.join();
    }
    Slot* Find(const Job& j) {
        for (auto& s : slots)
            if (s.key.at == j.at && s.key.size >= j.size) return &s;
        return nullptr;
    }
    void Queue(Job j) {
        if (count == pending.size() || Find(j) || (active.at == j.at && active.size)) return;
        for (size_t i=0; i<count; ++i) if (pending[i].at == j.at) return;
        j.epoch = epoch;
        pending[count++] = j;
        wake.notify_one();
    }
    void Publish(Job j, const uint8_t* data) {
        if (Find(j)) return;
        // Protect the first 16 slots from speculative eviction. Demand can
        // use the entire cache. At most 3 MiB can be held by speculation.
        auto begin = slots.begin() + (j.kind == Demand ? 0 : 16);
        auto& dst = *std::min_element(begin, slots.end(),
            [](const auto& a,const auto& b){return a.stamp < b.stamp;});
        std::memcpy(dst.data.data(), data, j.size);
        dst.key = j;
        dst.stamp = ++tick;
    }
    void Run() {
        std::array<uint8_t,block> temp;
        std::unique_lock lock(mutex);
        for (;;) {
            wake.wait(lock,[&]{return quit || count;});
            if (quit) return;
            Job j = pending[0];
            --count;
            for (size_t i=0;i<count;i++) pending[i]=pending[i+1];
            if (Find(j)) continue;
            active=j;
            lock.unlock();
            auto got = owner.ReadAt(j.at,temp.data(),j.size);
            lock.lock();
            active={};
            if (got!=j.size) { ++streamstats::discErrors; continue; }
            if (quit || j.epoch!=epoch) continue;
            Publish(j,temp.data());
            if (j.kind==District) ++streamstats::predicted;
            else ++streamstats::ahead;
        }
    }
    void Enter(uint32_t id) {
        if (!id || id>=learned.size()) return;
        std::lock_guard lock(mutex);
        if (lot==id) return;
        ++epoch;
        count=0;
        lot=id;
        streamstats::lot=id;
        ++streamstats::visits;
        auto& p=learned[id];
        for (size_t i=0;i<p.count;i++) Queue(p.jobs[i]);
        until=std::chrono::steady_clock::now()+std::chrono::seconds(8);
        lastFile=UINT64_MAX;
    }
    uint32_t Read(const Entry& file, uint64_t pos, uint8_t* out, uint32_t len) {
        uint32_t copied=0;
        while (copied<len) {
            const uint64_t start=pos/block*block;
            const uint32_t skip=uint32_t(pos-start);
            const uint32_t part=std::min(len-copied,block-skip);
            Job job{file.offset+start, uint32_t(std::min<uint64_t>(file.size-start,block))};
            std::unique_lock lock(mutex);
            if (lot && learned[lot].count<32 && std::chrono::steady_clock::now()<until) {
                auto& profile=learned[lot];
                auto end=profile.jobs.begin()+profile.count;
                if (std::none_of(profile.jobs.begin(),end,[&](const Job& j){return j.at==job.at;}))
                    profile.jobs[profile.count++]={job.at,job.size,District};
            }
            // On a sequential run, prefetch two blocks beyond the current
            // request. Never cross the file boundary or queue the demand span.
            if ((lastFile==file.offset && start==lastAt+block) || len>=block) {
                const uint64_t end=(pos+(len-copied)+block-1)/block*block;
                for (uint64_t next=end; next<file.size && next<end+2*block; next+=block)
                    Queue({file.offset+next,uint32_t(std::min<uint64_t>(block,file.size-next)),Sequential});
            }
            lastAt=start; lastFile=file.offset;
            if (auto* s=Find(job)) {
                ++streamstats::hits;
                if (s->key.kind==District) ++streamstats::predictedUsed;
                if (s->key.kind==Sequential) ++streamstats::aheadUsed;
                s->key.kind=Demand; s->stamp=++tick;
                std::memcpy(out+copied,s->data.data()+skip,part);
            } else {
                ++streamstats::misses;
                lock.unlock();
                // Large cold requests retain the original single I/O operation.
                if (len-copied>2*block)
                    return copied+owner.ReadAt(file.offset+pos,out+copied,len-copied);
                thread_local std::array<uint8_t,block> scratch;
                if (owner.ReadAt(job.at,scratch.data(),job.size)!=job.size) {
                    ++streamstats::discErrors;
                    return copied+owner.ReadAt(file.offset+pos,out+copied,len-copied);
                }
                std::memcpy(out+copied,scratch.data()+skip,part);
                lock.lock();
                Publish(job,scratch.data());
            }
            copied+=part;
            pos+=part;
        }
        return copied;
    }
};

Disc::Disc() = default;
void Disc::HintDistrict(uint32_t id) const { if (stream_) stream_->Enter(id); }

Disc::~Disc() {
    stream_.reset(); // join before closing the read handle
    if (file_ == -1) return;
#ifdef _WIN32
    CloseHandle(HANDLE(file_));
#else
    close(int(file_));
#endif
}

// each read carries its own position, so threads reading at once do not queue on one handle
uint32_t Disc::ReadAt(uint64_t at, void* out, uint32_t len) const {
#ifdef _WIN32
#if defined(XBE_UWP)
    struct ReadEvent {
        HANDLE value = CreateEventExW(nullptr, nullptr, CREATE_EVENT_MANUAL_RESET, SYNCHRONIZE | EVENT_MODIFY_STATE);
        ~ReadEvent() { if (value) CloseHandle(value); }
    };
    thread_local ReadEvent readEvent;
    HANDLE event = readEvent.value;
    if (!event) return 0;
#else
    thread_local HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
#endif
    OVERLAPPED o{};
    o.Offset = DWORD(at);
    o.OffsetHigh = DWORD(at >> 32);
    o.hEvent = event;
    DWORD got = 0;
    if (!ReadFile(HANDLE(file_), out, len, nullptr, &o) && GetLastError() != ERROR_IO_PENDING) return 0;
    if (!GetOverlappedResult(HANDLE(file_), &o, &got, TRUE)) return 0;
    return got;
#else
    ssize_t got = pread(int(file_), out, len, off_t(at));
    return got > 0 ? uint32_t(got) : 0;
#endif
}

bool Disc::Open(const std::filesystem::path& path, std::string& error) {
    if (file_ != -1) { error="disc already open"; return false; }
    path_ = path;
#if defined(_WIN32) && defined(XBE_UWP)
    CREATEFILE2_EXTENDED_PARAMETERS params{};
    params.dwSize = sizeof(params);
    params.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
    params.dwFileFlags = FILE_FLAG_OVERLAPPED;
    file_ = intptr_t(CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, &params));
#elif defined(_WIN32)
    file_ = intptr_t(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr));
#else
    file_ = open(path.c_str(), O_RDONLY | O_CLOEXEC);  // review note: not inherited across Relaunch's execv
#endif
    if (file_ == -1) {
        error = "cannot open the file";
        return false;
    }
    for (uint64_t base : kPartitions) {
        uint8_t volume[kSector];
        if (ReadAt(base + kVolume, volume, kSector) != kSector || std::memcmp(volume, kMagic, kMagicSize) != 0 ||
            std::memcmp(volume + 0x7EC, kMagic, kMagicSize) != 0)
            continue;
        base_ = base;
        uint32_t sector, size;
        std::memcpy(&sector, volume + 0x14, 4);
        std::memcpy(&size, volume + 0x18, 4);
        std::memcpy(&time_, volume + 0x1C, 8);
        root_ = {{}, base + uint64_t(sector) * kSector, size, true, {}};
        if (!ReadDir(root_, 0)) {
            error = "its folders cannot be read";
            return false;
        }
        try { stream_=std::make_unique<Stream>(*this); }
        catch (...) { ++streamstats::discErrors; } // synchronous fallback
        return true;
    }
    error = "no Xbox disc image";
    return false;
}

bool Disc::ReadDir(Entry& dir, int depth) {
    if (!dir.size) return true;
    if (depth > 32 || dir.size > kMaxTable) return false;
    std::vector<uint8_t> table(dir.size);
    if (ReadAt(dir.offset, table.data(), dir.size) != dir.size) return false;
    std::vector<bool> seen(dir.size / 4 + 1);
    std::vector<uint32_t> todo{0};
    while (!todo.empty()) {
        uint32_t at = todo.back();
        todo.pop_back();
        if (at + kEntryHead > dir.size || seen[at / 4]) continue;
        seen[at / 4] = true;
        uint16_t left, right;
        uint32_t sector, size;
        std::memcpy(&left, &table[at], 2);
        std::memcpy(&right, &table[at + 2], 2);
        if (left == 0xFFFF) continue;
        std::memcpy(&sector, &table[at + 4], 4);
        std::memcpy(&size, &table[at + 8], 4);
        uint8_t attributes = table[at + 0xC], length = table[at + 0xD];
        if (at + kEntryHead + length > dir.size) continue;
        if (left) todo.push_back(uint32_t(left) * 4);
        if (right) todo.push_back(uint32_t(right) * 4);
        dir.children.push_back({std::string(reinterpret_cast<const char*>(&table[at + kEntryHead]), length),
                                base_ + uint64_t(sector) * kSector, size, (attributes & kFolder) != 0, {}});
    }
    std::sort(dir.children.begin(), dir.children.end(),
              [](const Entry& a, const Entry& b) { return Upper(a.name) < Upper(b.name); });
    for (Entry& child : dir.children)
        if (child.dir && !ReadDir(child, depth + 1)) return false;
    return true;
}

const Disc::Entry* Disc::Find(const std::vector<std::string>& parts) const {
    std::vector<const Entry*> path{&root_};
    for (const std::string& part : parts) {
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (path.size() > 1) path.pop_back();
            continue;
        }
        const Entry* dir = path.back();
        auto it = std::find_if(dir->children.begin(), dir->children.end(), [&](const Entry& e) { return SameName(e.name, part); });
        if (it == dir->children.end()) return nullptr;
        path.push_back(&*it);
    }
    return path.back();
}

const Disc::Entry* Disc::Find(std::string_view path) const {
    std::vector<std::string> parts;
    size_t s = 0;
    while (s <= path.size()) {
        size_t e = std::min(path.find('\\', s), path.size());
        parts.emplace_back(path.substr(s, e - s));
        s = e + 1;
    }
    return Find(parts);
}

uint32_t Disc::Read(const Entry& file, uint64_t pos, void* out, uint32_t len) const {
    if (file.dir || pos >= file.size) return 0;
    len = uint32_t(std::min<uint64_t>(len, file.size - pos));
    if (!len) return 0;
    perfio::Scope metric;
    if (stream_) return metric.count=stream_->Read(file,pos,static_cast<uint8_t*>(out),len);
    return metric.count=ReadAt(file.offset+pos,out,len);
}

bool Disc::Load(std::string_view path, std::vector<uint8_t>& out) const {
    const Entry* e = Find(path);
    if (!e || e->dir) return false;
    out.resize(e->size);
    return Read(*e, 0, out.data(), e->size) == e->size;
}

void MountDisc(std::unique_ptr<Disc> disc) { g_mounted = std::move(disc); }

const Disc* MountedDisc() { return g_mounted.get(); }

}  // namespace kernel
