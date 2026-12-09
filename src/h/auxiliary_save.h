#ifndef AUXILIARY_SAVE_H
#define AUXILIARY_SAVE_H

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// A failed replacement leaves the old file intact. An uncertain replacement
// is already visible and must not be rolled back in memory.
enum AuxiliarySaveResult { AUX_SAVE_OK, AUX_SAVE_FAILED, AUX_SAVE_UNCERTAIN };

static inline bool auxiliary_filename(const char *name, const char *list)
{
  if(!name || !*name || strchr(".$'\"", name[0]) || !strcmp(name, list) || strlen(name) > 255)
    return false;
  for(const unsigned char *p = reinterpret_cast<const unsigned char *>(name); *p; ++p)
    if(*p <= ' ' || *p == 127 || *p == '/' || *p == '\\' || *p == '~')
      return false;
  return true;
}

template<class Serialize>
static AuxiliarySaveResult publish_auxiliary(const char *directory, const char *list,
                                              const char *name, Serialize serialize)
{
  if(!auxiliary_filename(name, list))
    return AUX_SAVE_FAILED;
  // O_NOFOLLOW must apply to the directory itself, not a trailing slash.
  char path[256];
  const size_t n = strlen(directory);
  if(n < 2 || n >= sizeof(path) || directory[n - 1] != '/')
    return AUX_SAVE_FAILED;
  memcpy(path, directory, n - 1);
  path[n - 1] = '\0';
  const int dir = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
  if(dir < 0)
    return AUX_SAVE_FAILED;
  struct stat st;
  const int exists = fstatat(dir, name, &st, AT_SYMLINK_NOFOLLOW);
  if((exists == 0 && !S_ISREG(st.st_mode)) || (exists != 0 && errno != ENOENT))
  {
    close(dir);
    return AUX_SAVE_FAILED;
  }
  static unsigned serial;
  char temp[96];
  int fd = -1;
  for(unsigned attempt = 0; attempt < 128; ++attempt)
  {
    snprintf(temp, sizeof(temp), ".aux-%ld-%u", static_cast<long>(getpid()), ++serial);
    fd = openat(dir, temp, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
    if(fd >= 0 || errno != EEXIST)
      break;
  }
  AuxiliarySaveResult result = AUX_SAVE_FAILED;
  if(fd >= 0)
  {
    FILE *fp = fdopen(fd, "w");
    if(fp)
    {
      serialize(fp);
      bool good = !ferror(fp) && fflush(fp) == 0 && fsync(fd) == 0;
      if((fclose)(fp) != 0)
        good = false;
      if(good && renameat(dir, temp, dir, name) == 0)
        result = fsync(dir) == 0 ? AUX_SAVE_OK : AUX_SAVE_UNCERTAIN;
    }
    else
      close(fd);
    if(result == AUX_SAVE_FAILED && unlinkat(dir, temp, 0) != 0)
      bug("Auxiliary save: cannot remove temporary %s/%s", path, temp);
  }
  if(close(dir) != 0 && result == AUX_SAVE_OK)
    result = AUX_SAVE_UNCERTAIN;
  return result;
}

static inline void log_auxiliary_result(const char *kind, const char *name, AuxiliarySaveResult result)
{
  if(result != AUX_SAVE_OK)
    bug("%s %s: %s", kind, name ? name : "(unknown)",
        result == AUX_SAVE_UNCERTAIN ? "replaced, directory durability not confirmed" : "not replaced");
}

bool clan_records_loaded();
bool city_records_loaded();
// A dirty record also conflicts: absence in memory cannot clear a rename target.
bool clan_identity_conflicts(const char *name);
bool city_identity_conflicts(const char *name);
// Same-boot deletion retries include changed/uncertain records even if the
// old name is absent. After a validated reload, republish can recheck all files.
AuxiliarySaveResult change_clan_identity(const char *old_name, const char *new_name, bool republish = false);
AuxiliarySaveResult change_city_identity(const char *old_name, const char *new_name, bool republish = false);

#endif
