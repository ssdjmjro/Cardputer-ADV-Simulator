// WAVE OS simulator - the SD card is a folder on the PC. Paths are matched without case like FAT.
#include <SD.h>
#include <Preferences.h>
#include "sim.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <map>
#include <mutex>

SDFS SD;
SPIClass SPI;

// "/Music/a.MP3" -> "<root>/music/a.mp3" if that is how it is spelled on disk
std::string simSdPath(const char* p) {
  std::string root = sim::sdRoot();
  std::string cur = root;
  std::string in = p ? p : "/";
  size_t i = 0;
  while (i < in.size()) {
    while (i < in.size() && in[i] == '/') i++;
    if (i >= in.size()) break;
    size_t j = in.find('/', i);
    std::string part = in.substr(i, j == std::string::npos ? std::string::npos : j - i);
    i = j == std::string::npos ? in.size() : j;
    if (part == "." ) continue;
    std::string cand = cur + "/" + part;
    struct stat st;
    if (stat(cand.c_str(), &st) != 0) {
      if (DIR* d = opendir(cur.c_str())) {
        while (dirent* e = readdir(d))
          if (strcasecmp(e->d_name, part.c_str()) == 0) { cand = cur + "/" + e->d_name; break; }
        closedir(d);
      }
    }
    cur = cand;
  }
  return cur;
}

namespace fs {
struct FileImpl {
  FILE* f = nullptr;
  bool dir = false;
  std::string path;   // as the firmware sees it ("/music/a.mp3")
  std::string real;   // on the PC
  std::vector<std::pair<std::string, bool>> entries;
  size_t next = 0;
  ~FileImpl() { if (f) fclose(f); }
};
}  // namespace fs
using fs::FileImpl;

static std::string joinPath(const std::string& dir, const std::string& name) {
  return dir.empty() || dir.back() == '/' ? dir + name : dir + "/" + name;
}
static void listDir(FileImpl* d) {
  d->entries.clear();
  d->next = 0;
  if (DIR* dd = opendir(d->real.c_str())) {
    while (dirent* e = readdir(dd)) {
      if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
      struct stat st;
      bool isDir = stat((d->real + "/" + e->d_name).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
      d->entries.push_back({e->d_name, isDir});
    }
    closedir(dd);
  }
  // FAT returns entries in the order they were created; a PC folder has no such order, so sort by name
  std::sort(d->entries.begin(), d->entries.end(), [](auto& a, auto& b) { return strcasecmp(a.first.c_str(), b.first.c_str()) < 0; });
}
static std::string normPath(const char* p) {
  std::string s = p && *p ? p : "/";
  if (s[0] != '/') s = "/" + s;
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  return s;
}

File fs::FS::open(const char* path, const char* mode, bool create) {
  auto impl = std::make_shared<FileImpl>();
  impl->path = normPath(path);
  impl->real = simSdPath(impl->path.c_str());
  struct stat st;
  bool exists = stat(impl->real.c_str(), &st) == 0;
  std::string m = mode ? mode : "r";
  if (exists && S_ISDIR(st.st_mode)) {
    if (m != "r") return File();
    impl->dir = true;
    listDir(impl.get());
    return File(impl);
  }
  if (m == "r" && !exists) return File();
  if (create && m != "r") {  // make the missing folders
    std::string dir = impl->real.substr(0, impl->real.rfind('/'));
    for (size_t k = sim::sdRoot().size() + 1; k <= dir.size(); k++)
      if (k == dir.size() || dir[k] == '/') ::mkdir(dir.substr(0, k).c_str(), 0755);
  }
  const char* fm = m == "w" ? "w+b" : m == "a" ? "a+b" : m == "r+" ? "r+b" : m == "w+" ? "w+b" : m == "a+" ? "a+b" : "rb";
  impl->f = fopen(impl->real.c_str(), fm);
  if (!impl->f) return File();
  return File(impl);
}
bool fs::FS::exists(const char* path) { struct stat st; return stat(simSdPath(normPath(path).c_str()).c_str(), &st) == 0; }
bool fs::FS::remove(const char* path) {
  std::string r = simSdPath(normPath(path).c_str());
  struct stat st;
  if (stat(r.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) return false;
  return ::unlink(r.c_str()) == 0;
}
bool fs::FS::rename(const char* a, const char* b) {
  std::string ra = simSdPath(normPath(a).c_str());
  std::string rb = simSdPath(normPath(b).c_str());
  struct stat st;
  if (stat(rb.c_str(), &st) == 0) return false;  // FAT won't overwrite
  return ::rename(ra.c_str(), rb.c_str()) == 0;
}
bool fs::FS::mkdir(const char* path) {
  std::string r = simSdPath(normPath(path).c_str());
  return ::mkdir(r.c_str(), 0755) == 0 || errno == EEXIST;
}
bool fs::FS::rmdir(const char* path) { return ::rmdir(simSdPath(normPath(path).c_str()).c_str()) == 0; }

size_t File::write(uint8_t c) { return p && p->f ? fwrite(&c, 1, 1, p->f) : 0; }
size_t File::write(const uint8_t* b, size_t n) { return p && p->f ? fwrite(b, 1, n, p->f) : 0; }
int File::available() {
  if (!p || !p->f) return 0;
  long pos = ftell(p->f);
  fseek(p->f, 0, SEEK_END); long e = ftell(p->f); fseek(p->f, pos, SEEK_SET);
  return (int)std::max(0L, e - pos);
}
int File::read() { if (!p || !p->f) return -1; int c = fgetc(p->f); return c == EOF ? -1 : c; }
int File::peek() { if (!p || !p->f) return -1; int c = fgetc(p->f); if (c != EOF) ungetc(c, p->f); return c == EOF ? -1 : c; }
size_t File::read(uint8_t* b, size_t n) { return p && p->f ? fread(b, 1, n, p->f) : 0; }
void File::flush() { if (p && p->f) fflush(p->f); }
bool File::seek(uint32_t pos, SeekMode m) { return p && p->f && fseek(p->f, pos, m == SeekSet ? SEEK_SET : m == SeekCur ? SEEK_CUR : SEEK_END) == 0; }
size_t File::position() const { return p && p->f ? (size_t)ftell(p->f) : 0; }
size_t File::size() const {
  if (!p) return 0;
  if (p->f) { fflush(p->f); struct stat st; return fstat(fileno(p->f), &st) == 0 ? st.st_size : 0; }
  return 0;
}
void File::close() { p.reset(); }
File::operator bool() const { return p && (p->f || p->dir); }
const char* File::name() const {
  if (!p) return "";
  size_t k = p->path.rfind('/');
  return p->path.c_str() + (k == std::string::npos ? 0 : k + 1);
}
const char* File::path() const { return p ? p->path.c_str() : ""; }
bool File::isDirectory() const { return p && p->dir; }
File File::openNextFile(const char* mode) {
  if (!p || !p->dir) return File();
  while (p->next < p->entries.size()) {
    auto& e = p->entries[p->next++];
    File f = SD.open(joinPath(p->path, e.first).c_str(), mode);
    if (f) return f;
  }
  return File();
}
String File::getNextFileName(bool* isDir) {
  if (!p || !p->dir || p->next >= p->entries.size()) return String();
  auto& e = p->entries[p->next++];
  if (isDir) *isDir = e.second;
  return String(joinPath(p->path, e.first));
}
void File::rewindDirectory() { if (p && p->dir) listDir(p.get()); }
time_t File::getLastWrite() {
  if (!p) return 0;
  struct stat st;
  return stat(p->real.c_str(), &st) == 0 ? st.st_mtime : 0;
}

bool SDFS::begin(uint8_t, SPIClass&, uint32_t, const char*, uint8_t, bool) { return access(sim::sdRoot().c_str(), R_OK | W_OK) == 0; }
uint64_t SDFS::cardSize() { return 16ull * 1000 * 1000 * 1000; }
uint64_t SDFS::totalBytes() { return 15931539456ull; }
static uint64_t duTree(const std::string& d, int depth) {
  uint64_t n = 0;
  if (DIR* dd = opendir(d.c_str())) {
    while (dirent* e = readdir(dd)) {
      if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
      std::string p = d + "/" + e->d_name;
      struct stat st;
      if (stat(p.c_str(), &st) != 0) continue;
      if (S_ISDIR(st.st_mode)) { if (depth < 12) n += duTree(p, depth + 1) + 32768; }
      else n += (st.st_size + 32767) / 32768 * 32768;  // 32 KB clusters
    }
    closedir(dd);
  }
  return n;
}
uint64_t SDFS::usedBytes() { return duTree(sim::sdRoot(), 0); }

// ------------------------------------------------------------------ Preferences (NVS) -> one text file
static std::mutex prefMx;
static std::map<std::string, int32_t> prefs;
static bool prefsLoaded = false;
static void prefsLoad() {
  if (prefsLoaded) return;
  prefsLoaded = true;
  FILE* f = fopen((sim::dataDir() + "/nvs.txt").c_str(), "r");
  if (!f) return;
  char k[96]; int v;
  while (fscanf(f, "%95s %d", k, &v) == 2) prefs[k] = v;
  fclose(f);
}
int32_t Preferences::getInt(const char* key, int32_t def) {
  std::lock_guard<std::mutex> l(prefMx);
  prefsLoad();
  auto it = prefs.find(ns + "." + key);
  return it == prefs.end() ? def : it->second;
}
size_t Preferences::putInt(const char* key, int32_t v) {
  std::lock_guard<std::mutex> l(prefMx);
  prefsLoad();
  prefs[ns + "." + key] = v;
  if (FILE* f = fopen((sim::dataDir() + "/nvs.txt").c_str(), "w")) {
    for (auto& kv : prefs) fprintf(f, "%s %d\n", kv.first.c_str(), kv.second);
    fclose(f);
  }
  return 4;
}
