// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/cuda/support/vkfft_kernel_cache.h"
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

using namespace ocudu;
using namespace ocudu::cuda;

namespace {

/// Header written in front of every image.
struct image_header {
  /// Identifies the container and its layout.
  char magic[8];
  /// Length of the image that follows, in bytes.
  uint64_t payload_size;
  /// Hash of the image that follows.
  uint64_t payload_hash;
};

/// Value of image_header::magic written by this layout.
const char* image_magic()
{
  return "OCUVKF01";
}

/// Returns the FNV-1a hash of \c size bytes at \c data.
uint64_t hash_image(const void* data, size_t size)
{
  uint64_t       hash  = 0xcbf29ce484222325ULL;
  const uint8_t* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i != size; ++i) {
    hash ^= bytes[i];
    hash *= 0x100000001b3ULL;
  }
  return hash;
}

/// Returns true when \c key is made of alphanumeric characters, '.', '_' and '-' only.
bool is_valid_key(const std::string& key)
{
  if (key.empty()) {
    return false;
  }
  for (char c : key) {
    bool accepted = ((c >= '0') && (c <= '9')) || ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) ||
                    (c == '.') || (c == '_') || (c == '-');
    if (!accepted) {
      return false;
    }
  }
  return true;
}

/// Creates \c directory and its parents with owner-only access, and returns true when it can be used.
bool make_directory(const std::string& directory)
{
  for (size_t pos = directory.find('/', 1); pos != std::string::npos; pos = directory.find('/', pos + 1)) {
    std::string parent = directory.substr(0, pos);
    if ((::mkdir(parent.c_str(), 0700) != 0) && (errno != EEXIST)) {
      return false;
    }
  }
  if ((::mkdir(directory.c_str(), 0700) != 0) && (errno != EEXIST)) {
    return false;
  }

  struct stat info = {};
  return (::stat(directory.c_str(), &info) == 0) && S_ISDIR(info.st_mode);
}

/// Writes \c size bytes at \c data to \c fd, and returns true when all of them are written.
bool write_all(int fd, const void* data, size_t size)
{
  const char* bytes = static_cast<const char*>(data);
  size_t      left  = size;
  while (left != 0) {
    ssize_t written = ::write(fd, bytes, left);
    if (written <= 0) {
      // A write interrupted before it transferred anything is resumed, anything else is a failure.
      if ((written < 0) && (errno == EINTR)) {
        continue;
      }
      return false;
    }
    bytes += written;
    left -= static_cast<size_t>(written);
  }
  return true;
}

} // namespace

vkfft_kernel_cache::vkfft_kernel_cache(std::string directory_) : directory(std::move(directory_)) {}

std::string vkfft_kernel_cache::default_directory()
{
  const char* base = std::getenv("XDG_CACHE_HOME");
  if ((base != nullptr) && (base[0] != '\0')) {
    return std::string(base) + "/ocudu/vkfft";
  }

  base = std::getenv("HOME");
  if ((base != nullptr) && (base[0] != '\0')) {
    return std::string(base) + "/.cache/ocudu/vkfft";
  }

  return {};
}

std::string vkfft_kernel_cache::resolve_directory(const std::string& configured)
{
  if (configured.empty() || (configured == "auto")) {
    return default_directory();
  }
  if (configured == "none") {
    return {};
  }
  return configured;
}

std::string vkfft_kernel_cache::make_path(const std::string& key) const
{
  if (directory.empty() || !is_valid_key(key)) {
    return {};
  }
  return directory + "/" + key + ".bin";
}

bool vkfft_kernel_cache::read(const std::string& key, std::vector<char>& image) const
{
  image.clear();

  std::string path = make_path(key);
  if (path.empty()) {
    return false;
  }

  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return false;
  }
  std::vector<char> file((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  if (file.size() < sizeof(image_header)) {
    return false;
  }

  image_header header = {};
  std::memcpy(&header, file.data(), sizeof(header));
  if (std::memcmp(header.magic, image_magic(), sizeof(header.magic)) != 0) {
    return false;
  }
  // The recorded length has to account for exactly what the file holds. This is the check that keeps
  // VkFFT, which takes the image without a length, from reading past the end of a truncated one.
  if ((header.payload_size == 0) || (header.payload_size != (file.size() - sizeof(image_header)))) {
    return false;
  }

  const char* payload = file.data() + sizeof(image_header);
  if (hash_image(payload, header.payload_size) != header.payload_hash) {
    return false;
  }

  image.assign(payload, payload + header.payload_size);
  return true;
}

bool vkfft_kernel_cache::write(const std::string& key, const void* data, size_t size) const
{
  std::string path = make_path(key);
  if (path.empty() || (data == nullptr) || (size == 0)) {
    return false;
  }
  if (!make_directory(directory)) {
    return false;
  }

  std::string temporary_path = path + ".XXXXXX";
  int         fd             = ::mkstemp(temporary_path.data());
  if (fd < 0) {
    return false;
  }

  image_header header = {};
  std::memcpy(header.magic, image_magic(), sizeof(header.magic));
  header.payload_size = size;
  header.payload_hash = hash_image(data, size);

  // Written through the descriptor mkstemp returns, so nothing is substituted between creating the
  // file and filling it.
  bool written = write_all(fd, &header, sizeof(header)) && write_all(fd, data, size) && (::fsync(fd) == 0);
  if (::close(fd) != 0) {
    written = false;
  }

  // Renamed into place so that a reader sees one whole image or the other, and writers racing on the
  // same key cannot interleave.
  if (!written || (::rename(temporary_path.c_str(), path.c_str()) != 0)) {
    ::remove(temporary_path.c_str());
    return false;
  }
  return true;
}
