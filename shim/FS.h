// WAVE OS simulator - SD card = a folder on the PC (sim/sdcard)
#pragma once
#include "Arduino.h"
#include <memory>
#include <vector>

#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"

enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };
enum sdcard_type_t { CARD_NONE, CARD_MMC, CARD_SD, CARD_SDHC, CARD_UNKNOWN };

namespace fs {
struct FileImpl;
class File : public Stream {
 public:
  std::shared_ptr<FileImpl> p;
  File() {}
  explicit File(std::shared_ptr<FileImpl> i) : p(std::move(i)) {}
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* b, size_t n) override;
  using Print::write;
  int available() override;
  int read() override;
  int peek() override;
  size_t read(uint8_t* b, size_t n);
  size_t read(char* b, size_t n) { return read((uint8_t*)b, n); }
  void flush() override;
  bool seek(uint32_t pos, SeekMode m = SeekSet);
  size_t position() const;
  size_t size() const;
  void close();
  operator bool() const;
  const char* name() const;
  const char* path() const;
  bool isDirectory() const;
  File openNextFile(const char* mode = FILE_READ);
  String getNextFileName(bool* isDir = nullptr);
  String getNextFileName(void) { return getNextFileName(nullptr); }
  void rewindDirectory();
  time_t getLastWrite();
};

class FS {
 public:
  File open(const char* path, const char* mode = FILE_READ, bool create = false);
  File open(const String& path, const char* mode = FILE_READ, bool create = false) { return open(path.c_str(), mode, create); }
  bool exists(const char* path);
  bool exists(const String& path) { return exists(path.c_str()); }
  bool remove(const char* path);
  bool remove(const String& path) { return remove(path.c_str()); }
  bool rename(const char* a, const char* b);
  bool rename(const String& a, const String& b) { return rename(a.c_str(), b.c_str()); }
  bool mkdir(const char* path);
  bool mkdir(const String& path) { return mkdir(path.c_str()); }
  bool rmdir(const char* path);
  bool rmdir(const String& path) { return rmdir(path.c_str()); }
};
}  // namespace fs
using fs::File;
using fs::FS;

std::string simSdPath(const char* p);  // "/music/a.mp3" -> "<sdroot>/music/a.mp3"
