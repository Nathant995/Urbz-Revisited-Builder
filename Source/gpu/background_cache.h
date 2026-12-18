#pragma once
#include "core/stream_stats.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace gpu {
// Render code only transfers references or consumes already validated bytes.
// The worker owns directory enumeration, reads, driver serialization and writes.
class BackgroundCache {
public:
    using Bytes = std::vector<uint8_t>;
    using Produce = std::function<Bytes()>;
    using Digest = uint64_t (*)(const void*,size_t,uint64_t);
    static constexpr size_t maxBlob=4u<<20;
    void Start(const std::filesystem::path& root, Digest hash) noexcept {
        if (worker_.joinable()) return;
        try {
            dirs_[0]=root/"shader-cache-v1";
            dirs_[1]=root/"pipeline-cache-m95";
            hash_=hash;
            worker_=std::thread([this]{Run();});
        } catch (...) { ++streamstats::skipped; }
    }
    ~BackgroundCache() {
        if (!worker_.joinable()) return;
        { std::lock_guard guard(lock_); stop_=true; }
        ready_.notify_one();
        worker_.join();
    }
    Bytes Take(bool pipeline,uint64_t key) {
        std::lock_guard guard(lock_);
        auto& map=warm_[pipeline];
        auto it=map.find(key);
        if (it==map.end()) return {};
        Bytes result=std::move(it->second);
        map.erase(it);
        return result;
    }
    template<class F> void Store(bool pipeline,uint64_t key,F make) noexcept {
        try {
            std::lock_guard guard(lock_);
            if (!worker_.joinable() || jobs_.size()>=96) { ++streamstats::skipped; return; }
            jobs_.push_back({pipeline,key,Produce(std::move(make))});
            ready_.notify_one();
        } catch (...) { ++streamstats::skipped; }
    }
    bool Loaded() const { return loaded_.load(); }
private:
    using Path=std::filesystem::path;
    struct Job { bool pipeline; uint64_t key; Produce make; };
    struct File { Path path; std::filesystem::file_time_type time; uint64_t size; };
    std::array<Path,2> dirs_;
    std::unordered_map<uint64_t,Bytes> warm_[2];
    Digest hash_{};
    std::mutex lock_;
    std::condition_variable ready_;
    std::deque<Job> jobs_;
    std::atomic<bool> stop_{false}, loaded_{false};
    std::thread worker_;
    // Worker only. Older shader-cache-v1 entries have the same two-word header.
    static constexpr uint64_t diskBudget=64ull<<20;
    uint64_t onDisk_[2]{};
    std::deque<File> oldest_[2];
    uint64_t Check(const Bytes& b,bool pipeline,uint64_t key) const {
        return hash_(b.data(),b.size(),pipeline ? key : 1469598103934665603ull);
    }
    void Warm(bool pipeline) {
        namespace fs=std::filesystem;
        auto& dir=dirs_[pipeline];
        std::error_code ec;
        fs::create_directories(dir,ec);
        if (ec) { ++streamstats::skipped; return; }
        auto& list=oldest_[pipeline];
        for (auto& e:fs::directory_iterator(dir)) {
            if (stop_) return;
            if (e.path().extension()!=".bin" || !e.is_regular_file() || e.is_symlink()) continue;
            const auto name=e.path().stem().string();
            if (name.empty() || name.size()>20 || name.find_first_not_of("0123456789")!=std::string::npos) continue;
            auto sz=e.file_size();
            list.push_back({e.path(),e.last_write_time(),sz});
            onDisk_[pipeline]+=sz;
        }
        std::sort(list.begin(),list.end(),[](const File& a,const File& b){return a.time<b.time;});
        Trim(pipeline,0);
        size_t remaining=pipeline ? 16u<<20 : 8u<<20;
        for (auto it=list.rbegin();it!=list.rend() && remaining && !stop_;++it) {
            try {
                const auto key=std::stoull(it->path.stem().string());
                std::ifstream f(it->path,std::ios::binary);
                uint64_t size=0,check=0;
                if (!f.read(reinterpret_cast<char*>(&size),8) || !f.read(reinterpret_cast<char*>(&check),8) ||
                    size<32 || size>maxBlob || size+16!=it->size) { ++streamstats::corrupt; continue; }
                if (size>remaining) continue;
                Bytes b(static_cast<size_t>(size));
                if (!f.read(reinterpret_cast<char*>(b.data()),size) ||
                    (!pipeline && std::memcmp(b.data(),"DXBC",4)) || Check(b,pipeline,key)!=check) {
                    ++streamstats::corrupt;
                    continue;
                }
                remaining-=size;
                std::lock_guard guard(lock_);
                warm_[pipeline].emplace(key,std::move(b));
                if (pipeline) ++streamstats::psoWarm; else ++streamstats::shaderWarm;
            } catch (...) { ++streamstats::skipped; }
        }
    }
    void Trim(bool i,uint64_t need) {
        auto& list=oldest_[i];
        while (!list.empty() && onDisk_[i]+need>diskBudget) {
            std::error_code ec;
            std::filesystem::remove(list.front().path,ec);
            if (ec) break;
            onDisk_[i]-=list.front().size;
            list.pop_front();
        }
    }
    void Write(const Job& j) {
        auto i=j.pipeline;
        auto bytes=j.make();
        const uint64_t size=bytes.size();
        if (size<32 || size>maxBlob) { ++streamstats::skipped; return; }
        const uint64_t check=Check(bytes,i,j.key);
        const auto path=dirs_[i]/(std::to_string(j.key)+".bin");
        auto& list=oldest_[i];
        auto old=std::find_if(list.begin(),list.end(),[&](const File& f){return f.path==path;});
        if (old!=list.end()) { onDisk_[i]-=old->size; list.erase(old); }
        Trim(i,size+16);
        if (onDisk_[i]+size+16>diskBudget) { ++streamstats::skipped; return; }
        // A partial record after forced termination fails the size/checksum test.
        std::ofstream f(path,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(&size),8);
        f.write(reinterpret_cast<const char*>(&check),8);
        f.write(reinterpret_cast<const char*>(bytes.data()),size);
        f.close();
        if (!f) { ++streamstats::skipped; return; }
        list.push_back({path,std::filesystem::file_time_type::clock::now(),size+16});
        onDisk_[i]+=size+16;
        if (i) ++streamstats::psoWrites; else ++streamstats::shaderWrites;
    }
    void Run() {
        for (bool i:{false,true}) {
            try { Warm(i); } catch (...) { ++streamstats::skipped; }
        }
        loaded_=true;
        for (;;) {
            std::unique_lock guard(lock_);
            ready_.wait(guard,[this]{return stop_ || !jobs_.empty();});
            if (jobs_.empty()) return;
            auto job=std::move(jobs_.front());
            jobs_.pop_front();
            guard.unlock();
            try { Write(job); } catch (...) { ++streamstats::skipped; }
        }
    }
};
}
