#pragma once

#include "StorageEngine.hpp"
#include <filesystem>

class SnapshotManager {
public:
  // save in the file from storage engine
  void save(const StorageEngine &engine, const std::filesystem::path &path);

  //   load in the storage engine from the file
  void load(StorageEngine &engine, const std::filesystem::path &path);
};