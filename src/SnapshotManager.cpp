#include "SnapshotManager.hpp"
#include "StorageEngine.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>

void SnapshotManager::save(const StorageEngine &engine,
                           const std::filesystem::path &path) {
  if (path.empty())
    throw std::invalid_argument("Snapshot path cannot be empty.");

  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path());
  }

  std::ofstream out(path, std::ios::binary | std::ios::trunc);

  if (!out.is_open()) {
    throw std::runtime_error("Failed to open snapshot file for writing.");
  }

  // Write a tiny header so load() can reject unrelated/corrupt files early.

  constexpr char magic[4] = {'C', 'K', 'V', '1'};

  out.write(magic, sizeof(magic));

  const auto now = StorageEngine::Clock::now();

  // Reserve a slot for the active entry count and patch it after the loop.

  const auto countPos = out.tellp();
  std::uint64_t writtenCount = 0;
  out.write(reinterpret_cast<const char *>(&writtenCount),
            sizeof(writtenCount));

  for (const auto &[key, entry] : engine.rawData()) {
    if (now >= entry.expiresAt) {
      continue;
    }

    const auto remainingSec =
        std::chrono::duration_cast<std::chrono::seconds>(entry.expiresAt - now)
            .count();
    if (remainingSec <= 0) {
      continue;
    }

    const std::uint64_t keyLen = static_cast<std::uint64_t>(key.size());
    const std::uint64_t valLen = static_cast<std::uint64_t>(entry.value.size());
    const std::int64_t ttlSec = static_cast<std::int64_t>(remainingSec);

    out.write(reinterpret_cast<const char *>(&keyLen), sizeof(keyLen));
    out.write(key.data(), static_cast<std::streamsize>(keyLen));
    out.write(reinterpret_cast<const char *>(&valLen), sizeof(valLen));
    out.write(entry.value.data(), static_cast<std::streamsize>(valLen));
    out.write(reinterpret_cast<const char *>(&ttlSec), sizeof(ttlSec));

    ++writtenCount;
  }

  // Back-patch the exact number of live records written.
  out.seekp(countPos);
  out.write(reinterpret_cast<const char *>(&writtenCount),
            sizeof(writtenCount));
  out.flush();

  if (!out.good()) {
    throw std::runtime_error("Failed while writing snapshot data.");
  }
}

void SnapshotManager::load(StorageEngine &engine,
                           const std::filesystem::path &path) {
  if (path.empty()) {
    throw std::invalid_argument("Snapshot path cannot be empty.");
  }

  if (!std::filesystem::exists(path) ||
      !std::filesystem::is_regular_file(path)) {
    throw std::runtime_error("Snapshot file does not exist.");
  }

  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    throw std::runtime_error("Failed to open snapshot file for reading.");
  }

  // 1. Verify header magic bytes.
  char magic[4] = {};
  in.read(magic, sizeof(magic));
  if (!in || magic[0] != 'C' || magic[1] != 'K' || magic[2] != 'V' ||
      magic[3] != '1') {
    throw std::runtime_error("Invalid or corrupted snapshot header.");
  }

  // 2. Read how many records were written.
  std::uint64_t recordCount = 0;
  in.read(reinterpret_cast<char *>(&recordCount), sizeof(recordCount));
  if (!in) {
    throw std::runtime_error("Corrupted snapshot record count.");
  }

  // 3. Replace current in-memory state with the snapshot.
  engine.clear();

  // 4. Read each record and restore live entries with their remaining TTL.
  for (std::uint64_t i = 0; i < recordCount; ++i) {
    std::uint64_t keyLen = 0;
    std::uint64_t valLen = 0;
    std::int64_t ttlSec = 0;

    in.read(reinterpret_cast<char *>(&keyLen), sizeof(keyLen));
    if (!in) {
      throw std::runtime_error("Truncated snapshot key length.");
    }

    std::string key(static_cast<std::size_t>(keyLen), '\0');
    in.read(key.data(), static_cast<std::streamsize>(keyLen));

    in.read(reinterpret_cast<char *>(&valLen), sizeof(valLen));
    if (!in) {
      throw std::runtime_error("Truncated snapshot value length.");
    }

    std::string value(static_cast<std::size_t>(valLen), '\0');
    in.read(value.data(), static_cast<std::streamsize>(valLen));

    in.read(reinterpret_cast<char *>(&ttlSec), sizeof(ttlSec));
    if (!in) {
      throw std::runtime_error("Truncated snapshot TTL.");
    }

    if (key.empty() || ttlSec <= 0) {
      continue;
    }

    engine.set(key, value);
    engine.expire(key, ttlSec);
  }
}