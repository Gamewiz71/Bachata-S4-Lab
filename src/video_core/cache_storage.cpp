// SPDX-FileCopyrightText: Copyright 2025-2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/elf_info.h"
#include "common/io_file.h"
#include "common/polyfill_thread.h"
#include "common/thread.h"
#include "core/emulator_settings.h"

#include "video_core/cache_storage.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_pipeline_cache.h"

#include <miniz.h>

#include <condition_variable>
#include <cstdlib>
#include <exception>
#include <algorithm>
#include <string_view>
#include <functional>
#include <future>
#include <mutex>
#include <queue>

namespace {

std::mutex submit_mutex{};
std::condition_variable_any request_cv{};
std::queue<std::packaged_task<void()>> req_queue{};
bool accepting_requests{};
constexpr size_t MaxCacheBlobBytes = 128 * 1024 * 1024;

mz_zip_archive zip_ar{};
bool ar_is_read_only{true};

} // namespace

namespace Storage {

void ProcessIO(const std::stop_token& stoken) {
    Common::SetCurrentThreadName("shadPS4:PipelineCacheIO");

    // Drain already-enqueued work even when normal shutdown requests stop.
    for (;;) {
        std::packaged_task<void()> request;
        {
            std::unique_lock lock{submit_mutex};
            Common::CondvarWait(request_cv, lock, stoken, [&] { return !req_queue.empty(); });
            if (req_queue.empty()) {
                if (stoken.stop_requested()) return;
                continue;
            }
            request = std::move(req_queue.front());
            req_queue.pop();
        }
        if (request.valid()) {
            request();
            // packaged_task stores exceptions; report rather than terminate the worker.
            try {
                request.get_future().get();
            } catch (const std::exception& error) {
                LOG_WARNING(Render, "Cache write failed: {}", error.what());
            }
        }
    }
}

constexpr std::string GetBlobFileExtension(BlobType type) {
    switch (type) {
    case BlobType::ShaderMeta: {
        return "meta";
    }
    case BlobType::ShaderBinary: {
        return "spv";
    }
    case BlobType::PipelineKey: {
        return "key";
    }
    case BlobType::ShaderProfile: {
        return "bin";
    }
    case BlobType::DriverPipeline: {
        return "vkcache";
    }
    default:
        UNREACHABLE();
    }
}

void DataBase::Open() {
    if (opened) {
        return;
    }

    const auto& game_info = Common::ElfInfo::Instance();

    using namespace Common::FS;
    auto base = GetUserPath(PathType::CacheDir);
#ifdef ENABLE_BACHATA_RUNTIME
    // Keep stale runtime/driver caches separate, without moving save data.
    if (const char* raw = std::getenv("BACHATA_LAB_CACHE_KEY")) {
        const std::string_view key{raw};
        if (key.size() == 64 && std::all_of(key.begin(), key.end(), [](char c) {
                return (c >= 'a' && c <= 'f') || (c >= '0' && c <= '9');
            })) {
            base /= std::string(key);
        }
    }
#endif
    std::filesystem::create_directories(base);
    if (EmulatorSettings.IsPipelineCacheArchived()) {
        mz_zip_zero_struct(&zip_ar);

        cache_path = base /
                     std::filesystem::path{game_info.GameSerial()}.replace_extension(".zip");

        if (!mz_zip_reader_init_file(&zip_ar, cache_path.string().c_str(),
                                     MZ_ZIP_FLAG_READ_ALLOW_WRITING) ||
            !mz_zip_validate_archive(&zip_ar, 0)) {
            LOG_INFO(Render, "Cache archive {} is not found or archive is corrupted",
                     cache_path.string().c_str());
            mz_zip_reader_end(&zip_ar);
            mz_zip_writer_init_file(&zip_ar, cache_path.string().c_str(), 0);
        }
    } else {
        cache_path = base / game_info.GameSerial();
        if (!std::filesystem::exists(cache_path)) {
            std::filesystem::create_directories(cache_path);
        }
    }

    {
        std::scoped_lock lock{submit_mutex};
        accepting_requests = true;
    }
    io_worker = std::jthread{ProcessIO};
    opened = true;
}

void DataBase::Close() {
    if (!IsOpened()) {
        return;
    }

    {
        std::scoped_lock lock{submit_mutex};
        accepting_requests = false;
    }
    io_worker.request_stop();
    request_cv.notify_all();
    io_worker.join();

    if (EmulatorSettings.IsPipelineCacheArchived()) {
        mz_zip_writer_finalize_archive(&zip_ar);
        mz_zip_writer_end(&zip_ar);
    }

    opened = false;
    LOG_INFO(Render, "Cache dumped");
}

template <typename T>
bool WriteVector(const BlobType type, std::filesystem::path&& path_, std::vector<T>&& v) {
    {
        if (v.size() > MaxCacheBlobBytes / sizeof(T)) return false;
        auto request = std::packaged_task<void()>{[path_ = std::move(path_), v = std::move(v), type]() {
            auto path{path_};
            path.replace_extension(GetBlobFileExtension(type));
            if (EmulatorSettings.IsPipelineCacheArchived()) {
                ASSERT_MSG(!ar_is_read_only,
                           "The archive is read-only. Did you forget to call `FinishPreload`?");
                if (!mz_zip_writer_add_mem(&zip_ar, path.string().c_str(), v.data(),
                                           v.size() * sizeof(T), MZ_BEST_COMPRESSION)) {
                    LOG_ERROR(Render, "Failed to add {} to the archive", path.string().c_str());
                }
            } else {
                using namespace Common::FS;
                auto temporary = path;
                temporary += ".tmp";
                bool ok = false;
                {
                    auto file = IOFile{temporary, FileAccessMode::Create};
                    ok = file.IsOpen() && file.Write(v) == v.size() && file.Commit();
                }
                std::error_code ec;
                if (ok) {
                    std::filesystem::rename(temporary, path, ec);
                }
                if (!ok || ec) {
                    LOG_WARNING(Render, "Unable to preserve cache blob {}", path.string());
                    std::filesystem::remove(temporary, ec);
                }
            }
        }};
        std::scoped_lock lock{submit_mutex};
        if (!accepting_requests) return false;
        req_queue.emplace(std::move(request));
    }
    request_cv.notify_one();
    return true;
}

template <typename T>
void LoadVector(BlobType type, std::filesystem::path& path, std::vector<T>& v) {
    using namespace Common::FS;
    path.replace_extension(GetBlobFileExtension(type));
    if (EmulatorSettings.IsPipelineCacheArchived()) {
        int index{-1};
        index = mz_zip_reader_locate_file(&zip_ar, path.string().c_str(), nullptr, 0);
        if (index < 0) {
            LOG_WARNING(Render, "File {} is not found in the archive", path.string().c_str());
            return;
        }
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip_ar, index, &stat) ||
            stat.m_uncomp_size > MaxCacheBlobBytes || stat.m_uncomp_size % sizeof(T)) return;
        v.resize(stat.m_uncomp_size / sizeof(T));
        if (!mz_zip_reader_extract_to_mem(&zip_ar, index, v.data(), stat.m_uncomp_size, 0)) v.clear();
    } else {
        const auto file = IOFile{path, FileAccessMode::Read};
        if (!file.IsOpen()) return;
        const auto bytes = file.GetSize();
        if (bytes > MaxCacheBlobBytes || bytes % sizeof(T)) return;
        v.resize(bytes / sizeof(T));
        if (file.Read(v) != v.size()) v.clear();
    }
}

bool DataBase::Save(BlobType type, const std::string& name, std::vector<u8>&& data) {
    if (!opened) {
        return false;
    }

    auto path = EmulatorSettings.IsPipelineCacheArchived() ? std::filesystem::path{name}
                                                           : cache_path / name;
    return WriteVector(type, std::move(path), std::move(data));
}

bool DataBase::Save(BlobType type, const std::string& name, std::vector<u32>&& data) {
    if (!opened) {
        return false;
    }

    auto path = EmulatorSettings.IsPipelineCacheArchived() ? std::filesystem::path{name}
                                                           : cache_path / name;
    return WriteVector(type, std::move(path), std::move(data));
}

void DataBase::Load(BlobType type, const std::string& name, std::vector<u8>& data) {
    if (!opened) {
        return;
    }

    auto path = EmulatorSettings.IsPipelineCacheArchived() ? std::filesystem::path{name}
                                                           : cache_path / name;
    return LoadVector(type, path, data);
}

void DataBase::Load(BlobType type, const std::string& name, std::vector<u32>& data) {
    if (!opened) {
        return;
    }

    auto path = EmulatorSettings.IsPipelineCacheArchived() ? std::filesystem::path{name}
                                                           : cache_path / name;
    return LoadVector(type, path, data);
}

void DataBase::ForEachBlob(BlobType type, const std::function<void(std::vector<u8>&& data)>& func) {
    const auto& ext = GetBlobFileExtension(type);
    if (EmulatorSettings.IsPipelineCacheArchived()) {
        const auto num_files = mz_zip_reader_get_num_files(&zip_ar);
        for (int index = 0; index < num_files; ++index) {
            std::array<char, MZ_ZIP_MAX_ARCHIVE_FILENAME_SIZE> file_name{};
            file_name.fill(0);
            mz_zip_reader_get_filename(&zip_ar, index, file_name.data(), file_name.size());
            if (std::string{file_name.data()}.ends_with(ext)) {
                mz_zip_archive_file_stat stat{};
                if (!mz_zip_reader_file_stat(&zip_ar, index, &stat) ||
                    stat.m_uncomp_size > MaxCacheBlobBytes) continue;
                std::vector<u8> data(stat.m_uncomp_size);
                if (mz_zip_reader_extract_to_mem(&zip_ar, index, data.data(), data.size(), 0))
                    func(std::move(data));
            }
        }
    } else {
        for (const auto& file_name : std::filesystem::directory_iterator{cache_path}) {
            if (file_name.path().extension().string() == "." + ext) {
                using namespace Common::FS;
                const auto& file = IOFile{file_name, FileAccessMode::Read};
                if (file.IsOpen()) {
                    const auto bytes = file.GetSize();
                    if (bytes > MaxCacheBlobBytes) continue;
                    std::vector<u8> data(bytes);
                    if (file.Read(data) == data.size()) func(std::move(data));
                }
            }
        }
    }
}

void DataBase::FinishPreload() {
    if (EmulatorSettings.IsPipelineCacheArchived()) {
        mz_zip_writer_init_from_reader(&zip_ar, cache_path.string().c_str());
        ar_is_read_only = false;
    }
}

} // namespace Storage
