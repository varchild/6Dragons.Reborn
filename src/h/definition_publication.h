#ifndef REBORN_DEFINITION_PUBLICATION_H
#define REBORN_DEFINITION_PUBLICATION_H
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// Public definitions only. The game is the sole writer in trusted directories.
namespace definition_publication
{
enum class Result { failed, published, uncertain };
class Output
{
  std::string path, temporary;
  FILE *stream = nullptr;
  bool owned = false;
  struct stat previous{};
  bool existed = false;
public:
  explicit Output(const char *target) : path(target), temporary(path + ".tmp.XXXXXX")
  {
    existed = lstat(target, &previous) == 0;
    if(existed ? (!S_ISREG(previous.st_mode) || previous.st_nlink != 1 || access(target, W_OK) != 0) : errno != ENOENT)
      return;
    const int fd = mkstemp(temporary.data());
    if(fd < 0) return;
    owned = true;
    stream = fdopen(fd, "w");
    if(!stream) close(fd);
  }
  Output(const Output &) = delete;
  Output &operator=(const Output &) = delete;
  ~Output()
  {
    if(stream) (std::fclose)(stream);
    if(owned && unlink(temporary.c_str()) != 0) std::perror(temporary.c_str());
  }
  FILE *get() const { return stream; }
  Result commit()
  {
    if(!stream) return Result::failed;
    const int fd = fileno(stream);
    struct stat current{};
    bool ok = !std::ferror(stream) && std::fflush(stream) == 0 && !std::ferror(stream);
    if(ok && existed)
      ok = fstat(fd, &current) == 0
          && ((current.st_uid == previous.st_uid && current.st_gid == previous.st_gid)
              || fchown(fd, previous.st_uid, previous.st_gid) == 0)
          && fchmod(fd, previous.st_mode & 07777) == 0;
    if(ok) ok = fsync(fd) == 0;
    if((std::fclose)(stream) != 0) ok = false;
    stream = nullptr;
    if(!ok) return Result::failed;
    const auto slash = path.rfind('/');
    const auto parent = slash == path.npos ? std::string(".") : path.substr(0, slash ? slash : 1);
    const int directory = open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if(directory < 0) return Result::failed;
    const bool unchanged = lstat(path.c_str(), &current) == 0
        ? existed && current.st_dev == previous.st_dev && current.st_ino == previous.st_ino
        : !existed && errno == ENOENT;
    if(!unchanged || std::rename(temporary.c_str(), path.c_str()) != 0)
    {
      close(directory);
      return Result::failed;
    }
    owned = false;
    const bool synced = fsync(directory) == 0;
    return close(directory) == 0 && synced ? Result::published : Result::uncertain;
  }
  bool finish()
  {
    const auto result = commit();
    if(result == Result::published) return true;
    std::fprintf(stderr, "%s: %s\n", path.c_str(), result == Result::failed
                 ? "definition not replaced" : "replaced; directory durability uncertain");
    return false;
  }
};
}
#endif
