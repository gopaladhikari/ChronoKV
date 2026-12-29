#include "StorageEngine.hpp"
#include <stdexcept>

const StorageEngine::Entry *
StorageEngine::findValidEntry(const std::string &key) const {
  if (key.empty())
    throw std::invalid_argument("Invalid key.");

  std::unordered_map<std::string, StorageEngine::Entry>::iterator it =
      store.find(key);

  if (it == store.end())
    return nullptr;

  if (Clock::now() >= it->second.expiresAt) {
    store.erase(it);
    ++expiredPurgedCount;
    return nullptr;
  }

  return &(it->second);
}

void StorageEngine::set(const std::string &key, const std::string &value) {
  if (key.empty())
    throw std::invalid_argument("Invalid key.");

  auto expiry = Clock::now() + std::chrono::hours(1);

  store.insert_or_assign(key, Entry{value, expiry});
}

bool StorageEngine::exists(const std::string &key) const {

  return findValidEntry(key) != nullptr;
}

std::optional<std::string> StorageEngine::get(const std::string &key) const

{
  const StorageEngine::Entry *entryPtr = findValidEntry(key);

  if (entryPtr == nullptr)
    return std::nullopt;

  return entryPtr->value;
}

const StorageEngine::Entry *StorageEngine::expire(const std::string &key,
                                                  const long long seconds) {
  if (key.empty())
    throw std::invalid_argument("Invalid key.");

  if (seconds <= 0)
    throw std::invalid_argument("Invalid ttl.");

  std::unordered_map<std::string, StorageEngine::Entry>::iterator it =
      store.find(key);

  if (it == store.end())
    return nullptr;

  if (Clock::now() >= it->second.expiresAt) {
    store.erase(it);
    ++expiredPurgedCount;
    return nullptr;
  }

  it->second.expiresAt = Clock::now() + std::chrono::seconds(seconds);

  return &(it->second);
}

long long StorageEngine::ttl(const std::string &key) const {

  const StorageEngine::Entry *entryPtr = findValidEntry(key);

  if (entryPtr == nullptr)
    return -1;

  return std::chrono::duration_cast<std::chrono::seconds>(entryPtr->expiresAt -
                                                          Clock::now())
      .count();
}

std::size_t StorageEngine::size() const { return store.size(); }

std::size_t StorageEngine::purgedCount() const noexcept {
  return StorageEngine::expiredPurgedCount;
}

const std::unordered_map<std::string, StorageEngine::Entry> &
StorageEngine::rawData() const noexcept {
  return store;
}

bool StorageEngine::del(const std::string &key) {
  if (key.empty())
    throw std::invalid_argument("Invalid key.");

  std::unordered_map<std::string, StorageEngine::Entry>::iterator it =
      store.find(key);

  if (it == store.end())
    return false;

  if (Clock::now() >= it->second.expiresAt) {
    store.erase(it);
    ++expiredPurgedCount;
    return false;
  }

  store.erase(it);

  return true;
}

void StorageEngine::clear() noexcept {
  store.clear();
  expiredPurgedCount = 0;
}