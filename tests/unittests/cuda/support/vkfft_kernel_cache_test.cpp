// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/cuda/support/vkfft_kernel_cache.h"
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace ocudu;
using namespace ocudu::cuda;

namespace {

/// Image the tests store and read back. Long enough for a truncation to have somewhere to happen.
const std::vector<char> test_image = [] {
  std::vector<char> image(512);
  for (size_t i = 0; i != image.size(); ++i) {
    image[i] = static_cast<char>(i * 7 + 1);
  }
  return image;
}();

/// Cache in a directory of its own, removed when the test ends.
class vkfft_kernel_cache_fixture : public ::testing::Test
{
protected:
  void SetUp() override
  {
    saved_xdg_cache = captured_env("XDG_CACHE_HOME");
    saved_home      = captured_env("HOME");

    std::string pattern = testing::TempDir() + "ocudu_vkfft_cache_XXXXXX";
    char*       made    = ::mkdtemp(pattern.data());
    ASSERT_NE(made, nullptr) << "Could not create the directory of the test";
    root = made;
  }

  void TearDown() override
  {
    // Put the environment back before anything else, so that a test which selected a directory of
    // its own leaves the next one reading the same values this one started from.
    restore_env("XDG_CACHE_HOME", saved_xdg_cache);
    restore_env("HOME", saved_home);

    if (!root.empty()) {
      remove_tree(root);
    }
  }

  /// Returns the value of \c name, or nothing when it is not set.
  static std::optional<std::string> captured_env(const char* name)
  {
    const char* value = std::getenv(name);
    return (value != nullptr) ? std::optional<std::string>(value) : std::nullopt;
  }

  /// Puts \c name back to the value captured for it.
  static void restore_env(const char* name, const std::optional<std::string>& value)
  {
    if (value.has_value()) {
      ::setenv(name, value->c_str(), 1);
      return;
    }
    ::unsetenv(name);
  }

  /// Returns the path the cache stores \c key at.
  std::string path_of(const std::string& key) const { return directory() + "/" + key + ".bin"; }

  /// Returns the directory the cache under test stores its images in.
  std::string directory() const { return root + "/images"; }

  /// Reads a whole file, or an empty vector when it is absent.
  static std::vector<char> read_file(const std::string& path)
  {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
      return {};
    }
    return std::vector<char>((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  }

  /// Replaces a file with the bytes given.
  static void write_file(const std::string& path, const std::vector<char>& bytes)
  {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  static void remove_tree(const std::string& path)
  {
    std::string command = "rm -rf '" + path + "'";
    ASSERT_EQ(std::system(command.c_str()), 0) << "Could not remove the directory of the test";
  }

  std::string                root;
  std::optional<std::string> saved_xdg_cache;
  std::optional<std::string> saved_home;
};

TEST_F(vkfft_kernel_cache_fixture, stores_and_returns_an_image)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.is_enabled());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  std::vector<char> read_back;
  ASSERT_TRUE(cache.read("plan", read_back));
  ASSERT_EQ(read_back, test_image);
}

TEST_F(vkfft_kernel_cache_fixture, creates_the_directory_for_its_owner_only)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  struct stat info = {};
  ASSERT_EQ(::stat(directory().c_str(), &info), 0);
  ASSERT_TRUE(S_ISDIR(info.st_mode));
  ASSERT_EQ(info.st_mode & 0777, 0700U);
}

TEST_F(vkfft_kernel_cache_fixture, reports_a_key_that_was_never_stored_as_absent)
{
  vkfft_kernel_cache cache(directory());

  std::vector<char> read_back;
  ASSERT_FALSE(cache.read("plan", read_back));
  ASSERT_TRUE(read_back.empty());
}

TEST_F(vkfft_kernel_cache_fixture, stores_nothing_without_a_directory)
{
  vkfft_kernel_cache cache("");
  ASSERT_FALSE(cache.is_enabled());
  ASSERT_FALSE(cache.write("plan", test_image.data(), test_image.size()));

  std::vector<char> read_back;
  ASSERT_FALSE(cache.read("plan", read_back));
}

TEST_F(vkfft_kernel_cache_fixture, refuses_a_key_that_is_not_a_plain_name)
{
  vkfft_kernel_cache cache(directory());

  // A key is turned into a file name, so one that walks out of the directory is refused.
  for (const std::string& key :
       {std::string(), std::string("../escape"), std::string("sub/plan"), std::string("/abs")}) {
    ASSERT_FALSE(cache.write(key, test_image.data(), test_image.size())) << "Key: " << key;

    std::vector<char> read_back;
    ASSERT_FALSE(cache.read(key, read_back)) << "Key: " << key;
  }
}

TEST_F(vkfft_kernel_cache_fixture, refuses_an_empty_image)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_FALSE(cache.write("plan", test_image.data(), 0));
  ASSERT_FALSE(cache.write("plan", nullptr, test_image.size()));
}

TEST_F(vkfft_kernel_cache_fixture, refuses_a_truncated_image)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  const std::vector<char> stored = read_file(path_of("plan"));
  ASSERT_FALSE(stored.empty());

  // VkFFT reads the length out of the image itself, so a file shorter than the header records would
  // be read past its end. Every truncation has to be refused, not only the ones that lose the header.
  for (size_t length = 0; length != stored.size(); ++length) {
    write_file(path_of("plan"), std::vector<char>(stored.begin(), stored.begin() + length));

    std::vector<char> read_back;
    ASSERT_FALSE(cache.read("plan", read_back)) << "Truncated to " << length << " bytes";
  }
}

TEST_F(vkfft_kernel_cache_fixture, refuses_an_image_that_grew)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  std::vector<char> stored = read_file(path_of("plan"));
  stored.push_back('\0');
  write_file(path_of("plan"), stored);

  std::vector<char> read_back;
  ASSERT_FALSE(cache.read("plan", read_back));
}

TEST_F(vkfft_kernel_cache_fixture, refuses_an_image_a_byte_of_which_changed)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  const std::vector<char> stored = read_file(path_of("plan"));
  ASSERT_FALSE(stored.empty());

  for (size_t position = 0; position != stored.size(); ++position) {
    std::vector<char> edited = stored;
    edited[position]         = static_cast<char>(edited[position] ^ 0xff);
    write_file(path_of("plan"), edited);

    std::vector<char> read_back;
    ASSERT_FALSE(cache.read("plan", read_back)) << "Byte " << position << " changed";
  }
}

TEST_F(vkfft_kernel_cache_fixture, refuses_a_file_that_is_not_an_image)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));
  write_file(path_of("plan"), std::vector<char>(64, 'x'));

  std::vector<char> read_back;
  ASSERT_FALSE(cache.read("plan", read_back));
}

TEST_F(vkfft_kernel_cache_fixture, replaces_the_image_held_under_a_key)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  const std::vector<char> replacement(96, 'z');
  ASSERT_TRUE(cache.write("plan", replacement.data(), replacement.size()));

  std::vector<char> read_back;
  ASSERT_TRUE(cache.read("plan", read_back));
  ASSERT_EQ(read_back, replacement);
}

TEST_F(vkfft_kernel_cache_fixture, leaves_no_temporary_file_behind)
{
  vkfft_kernel_cache cache(directory());
  ASSERT_TRUE(cache.write("plan", test_image.data(), test_image.size()));

  std::string command = "ls '" + directory() + "' | grep -qv '^plan.bin$'";
  ASSERT_NE(std::system(command.c_str()), 0) << "The directory holds more than the image";
}

TEST_F(vkfft_kernel_cache_fixture, takes_the_default_directory_from_the_environment)
{
  const std::string xdg_cache = root + "/xdg";
  ASSERT_EQ(::setenv("XDG_CACHE_HOME", xdg_cache.c_str(), 1), 0);
  ASSERT_EQ(vkfft_kernel_cache::default_directory(), xdg_cache + "/ocudu/vkfft");

  ASSERT_EQ(::unsetenv("XDG_CACHE_HOME"), 0);
  const std::string home = root + "/home";
  ASSERT_EQ(::setenv("HOME", home.c_str(), 1), 0);
  ASSERT_EQ(vkfft_kernel_cache::default_directory(), home + "/.cache/ocudu/vkfft");
}

TEST_F(vkfft_kernel_cache_fixture, resolves_an_unset_location_to_the_default_directory)
{
  const std::string xdg_cache = root + "/xdg";
  ASSERT_EQ(::setenv("XDG_CACHE_HOME", xdg_cache.c_str(), 1), 0);

  ASSERT_EQ(vkfft_kernel_cache::resolve_directory(""), vkfft_kernel_cache::default_directory());
  ASSERT_EQ(vkfft_kernel_cache::resolve_directory("auto"), vkfft_kernel_cache::default_directory());
}

TEST_F(vkfft_kernel_cache_fixture, resolves_none_to_a_cache_that_is_turned_off)
{
  ASSERT_TRUE(vkfft_kernel_cache::resolve_directory("none").empty());
  ASSERT_FALSE(vkfft_kernel_cache(vkfft_kernel_cache::resolve_directory("none")).is_enabled());
}

TEST_F(vkfft_kernel_cache_fixture, resolves_any_other_location_to_the_directory_it_names)
{
  const std::string named = root + "/named";
  ASSERT_EQ(vkfft_kernel_cache::resolve_directory(named), named);
}

} // namespace
