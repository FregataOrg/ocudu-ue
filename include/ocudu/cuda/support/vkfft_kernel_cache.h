// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace ocudu {
namespace cuda {

/// \brief On-disk store of compiled VkFFT kernel images.
///
/// Building a VkFFT plan compiles a kernel with NVRTC which costs tens of milliseconds and yields
/// the same image every time for the same inputs. Holding the image on disk turns the compile into
/// a file read from the second process start onwards.
///
/// VkFFT loads an image from a bare pointer and is never told how long the buffer is: it reads a
/// length out of the image and copies that many bytes. A file shorter than the image claims to be
/// would be read past its end, so an image is stored behind a header carrying its length and a
/// hash, and is handed over only once both check out. An image that does not check out is reported
/// as absent which leaves the caller compiling as it would with an empty cache.
///
/// \remark An image is a binary that the process loads and runs on the device, so the images are
/// held under a directory that only their owner can write.
class vkfft_kernel_cache
{
public:
  /// Creates a cache holding its images in \c directory, or a disabled cache when \c directory is empty.
  explicit vkfft_kernel_cache(std::string directory);

  /// Returns the directory holding the images of a cache that is not given one explicitly.
  static std::string default_directory();

  /// \brief Returns the directory a configured cache location names.
  ///
  /// \param[in] configured Empty or \c auto for the directory of the user running the process,
  /// \c none for no cache, any other value for the directory it names.
  /// \return The directory to hold the images in, empty when the cache is turned off.
  static std::string resolve_directory(const std::string& configured);

  /// Returns true when the cache has a directory to hold its images in.
  bool is_enabled() const { return !directory.empty(); }

  /// \brief Reads the image held under \c key.
  ///
  /// \param[in]  key   Identifies the image. Limited to alphanumeric characters, '.', '_' and '-'.
  /// \param[out] image Image on success, empty otherwise.
  /// \return True when an image that checks out is held under \c key.
  bool read(const std::string& key, std::vector<char>& image) const;

  /// \brief Writes \c size bytes at \c data as the image held under \c key.
  ///
  /// \param[in] key  Identifies the image. Limited to alphanumeric characters, '.', '_' and '-'.
  /// \param[in] data First byte of the image.
  /// \param[in] size Length of the image.
  /// \return True when the image is written.
  bool write(const std::string& key, const void* data, size_t size) const;

private:
  /// Path of the image held under \c key, or empty when the cache is disabled or the key is not valid.
  std::string make_path(const std::string& key) const;

  /// Directory holding the images. Empty when the cache is disabled.
  std::string directory;
};

} // namespace cuda
} // namespace ocudu
