#include "h/account.h"

#include <cerrno>
#include <cstring>
#include <inttypes.h>
#include <set>
#include <string>
#include <memory>
#include <dirent.h>
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

struct LOGIN_ACCOUNT_DATA
{
  std::string name;
  std::string password_hash;
  uint32_t key;
  std::set<std::string> characters;
};

struct LOGIN_ACCOUNT_SESSION
{
  std::unique_ptr<LOGIN_ACCOUNT_DATA> account;
};

namespace
{
constexpr char instance_file[] = ".instance.key";
constexpr char instance_marker[] = ".initialized";
constexpr unsigned account_file_limit = 1024 * 1024; // Parser resource bound, not a slot policy.

struct Fd
{
  explicit Fd(int value) : fd(value) {}
  ~Fd() { if(fd >= 0) close(fd); }
  Fd(const Fd &) = delete;
  Fd &operator=(const Fd &) = delete;
  int fd;
};

unsigned char lowercase(unsigned char c)
{
  return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
}

bool canonical_name(const char *input, char *output, unsigned max, bool character)
{
  if(!input || !*input)
    return false;
  unsigned i = 0;
  bool all_il = true;
  for(; input[i]; ++i)
  {
    unsigned char c = lowercase(static_cast<unsigned char>(input[i]));
    if(i == max || (!(c >= 'a' && c <= 'z') && (character || i == 0 || c < '0' || c > '9')))
      return false;
    all_il = all_il && (c == 'i' || c == 'l');
    output[i] = static_cast<char>(i == 0 ? c - ('a' - 'A') : c);
  }
  output[i] = '\0';
  return !character || (!all_il && (i >= 4 || !strcmp(output, "New") || !strcmp(output, "Fya")));
}

bool decimal(const char *s, uint32_t limit, uint32_t &value)
{
  if(!*s)
    return false;
  uint32_t result = 0;
  for(; *s; ++s)
  {
    if(*s < '0' || *s > '9')
      return false;
    uint32_t digit = static_cast<uint32_t>(*s - '0');
    if(result > (limit - digit) / 10u)
      return false;
    result = result * 10u + digit;
  }
  value = result;
  return true;
}

// Consume one whole line, even when invalid. Never let a player record read into
// the next field. A missing final newline or an embedded NUL is not a record.
enum LineResult { LINE_OK, LINE_EOF, LINE_INVALID, LINE_IO };
LineResult read_line(FILE *fp, char *line, size_t capacity)
{
  size_t length = 0;
  bool valid = true;
  int c;
  while((c = getc(fp)) != EOF && c != '\n')
  {
    if(c == 0 || length == capacity - 1)
      valid = false;
    else
      line[length++] = static_cast<char>(c);
  }
  if(ferror(fp))
    return LINE_IO;
  if(length && line[length - 1] == '\r')
    --length;
  line[length] = '\0';
  if(c == EOF)
    return length == 0 && valid ? LINE_EOF : LINE_INVALID;
  return valid ? LINE_OK : LINE_INVALID;
}

bool tilde_record(char *value)
{
  const size_t length = strlen(value);
  if(length < 2 || value[length - 1] != '~')
    return false;
  value[length - 1] = '\0';
  return true;
}

bool crypt_char(char c)
{
  return c == '.' || c == '/' || (c >= '0' && c <= '9')
      || (lowercase(static_cast<unsigned char>(c)) >= 'a' && lowercase(static_cast<unsigned char>(c)) <= 'z');
}

// Validate a standard SHA-512 crypt envelope. This is not a password verifier.
// Choosing an approved cost, generating salt, and hashing require the backend.
bool valid_encoded_hash(const char *s)
{
  if(!s || strncmp(s, "$6$", 3))
    return false;
  s += 3;
  if(!strncmp(s, "rounds=", 7))
  {
    s += 7;
    const char *end = strchr(s, '$');
    if(!end || end - s < 4 || end - s > 9 || *s == '0')
      return false;
    char count[10] = {};
    memcpy(count, s, static_cast<size_t>(end - s));
    uint32_t rounds;
    if(!decimal(count, 999999999u, rounds) || rounds < 1000)
      return false;
    s = end + 1;
  }
  const char *salt = s;
  while(crypt_char(*s))
    ++s;
  if(*s != '$' || s - salt < 1 || s - salt > 16)
    return false;
  const char *digest = ++s;
  while(crypt_char(*s))
    ++s;
  return !*s && s - digest == 86;
}

int open_directory(int parent, const char *name)
{
  int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if(fd >= 0)
  {
    struct stat st;
    if(fstat(fd, &st) != 0 || st.st_uid != geteuid() || (st.st_mode & 0022))
    {
      close(fd);
      errno = EACCES;
      return -1;
    }
  }
  return fd;
}

AccountResult make_directory(int parent, const char *name)
{
  if(mkdirat(parent, name, 0700) != 0 && errno != EEXIST)
    return ACCOUNT_IO_ERROR;
  Fd dir(open_directory(parent, name));
  return dir.fd >= 0 && fchmod(dir.fd, 0700) == 0 && fsync(dir.fd) == 0 ? ACCOUNT_OK : ACCOUNT_IO_ERROR;
}

AccountResult open_private_file(int dir, const char *name, FILE *&fp, off_t limit)
{
  int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  if(fd < 0)
    return errno == ENOENT ? ACCOUNT_NOT_FOUND : ACCOUNT_IO_ERROR;
  struct stat st;
  if(fstat(fd, &st) != 0)
  {
    close(fd);
    return ACCOUNT_IO_ERROR;
  }
  if(!S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0077) || st.st_nlink != 1 || st.st_size > limit)
  {
    close(fd);
    return ACCOUNT_INVALID;
  }
  fp = fdopen(fd, "r");
  if(fp)
    return ACCOUNT_OK;
  close(fd);
  return ACCOUNT_IO_ERROR;
}

bool random_word(uint32_t &value)
{
  unsigned char *out = reinterpret_cast<unsigned char *>(&value);
  size_t done = 0;
  while(done < sizeof(value))
  {
    ssize_t n = getrandom(out + done, sizeof(value) - done, 0);
    if(n < 0 && errno == EINTR)
      continue;
    if(n <= 0)
      return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

AccountResult read_instance(int dir, uint32_t &key)
{
  FILE *fp = nullptr;
  AccountResult result = open_private_file(dir, instance_file, fp, 32);
  if(result != ACCOUNT_OK)
    return result;
  char line[33];
  size_t len = fread(line, 1, sizeof(line) - 1, fp);
  bool valid = getc(fp) == EOF && !memchr(line, '\0', len);
  bool io_error = ferror(fp);
  if(fclose(fp) != 0 || io_error)
    return ACCOUNT_IO_ERROR;
  if(len && line[len - 1] == '\n')
  {
    --len;
    if(len && line[len - 1] == '\r')
      --len;
  }
  line[len] = '\0';
  uint32_t value;
  if(!valid || !decimal(line, ACCOUNT_KEY_MASK, value))
    return ACCOUNT_INVALID;
  key = value;
  return ACCOUNT_OK;
}

// Examine the tree only when no instance file is present. Any non-placeholder
// evidence (including abandoned temporary files) prevents reinitialization.
AccountResult classify_missing_instance(int parent, bool root)
{
  if(root)
  {
    struct stat marker;
    if(fstatat(parent, instance_marker, &marker, AT_SYMLINK_NOFOLLOW) == 0)
      return ACCOUNT_INSTANCE_MISSING;
    if(errno != ENOENT)
      return ACCOUNT_IO_ERROR;
  }
  Fd scan_fd(dup(parent));
  if(scan_fd.fd < 0)
    return ACCOUNT_IO_ERROR;
  DIR *scan = fdopendir(scan_fd.fd);
  if(!scan)
    return ACCOUNT_IO_ERROR;
  scan_fd.fd = -1;
  AccountResult result = ACCOUNT_UNINITIALIZED;
  for(;;)
  {
    errno = 0;
    dirent *entry = readdir(scan);
    if(!entry)
    {
      if(errno)
        result = ACCOUNT_IO_ERROR;
      break;
    }
    const char *name = entry->d_name;
    if(!strcmp(name, ".") || !strcmp(name, ".."))
      continue;
    if(!root && !strcmp(name, ".gitkeep"))
    {
      struct stat st;
      if(fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode) && st.st_size == 0)
        continue;
    }
    if(root && name[0] >= 'a' && name[0] <= 'z' && !name[1])
    {
      Fd child(open_directory(parent, name));
      result = child.fd >= 0 ? classify_missing_instance(child.fd, false) : ACCOUNT_IO_ERROR;
      if(result == ACCOUNT_UNINITIALIZED)
        continue;
    }
    else
      result = ACCOUNT_INSTANCE_MISSING;
    break;
  }
  if(closedir(scan) != 0)
    return ACCOUNT_IO_ERROR;
  return result;
}

template <class Writer>
AccountResult write_private(int dir, const char *name, bool create, Writer write_body)
{
  char temp[32];
  int fd = -1;
  for(int attempt = 0; attempt < 32; ++attempt)
  {
    uint32_t nonce;
    if(!random_word(nonce))
      return ACCOUNT_RANDOM_ERROR;
    snprintf(temp, sizeof(temp), ".tmp.%08" PRIx32, nonce);
    fd = openat(dir, temp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if(fd >= 0)
      break;
    if(errno != EEXIST)
      return ACCOUNT_IO_ERROR;
  }
  if(fd < 0)
    return ACCOUNT_IO_ERROR;

  FILE *fp = fdopen(fd, "w");
  if(!fp)
  {
    close(fd);
    unlinkat(dir, temp, 0);
    return ACCOUNT_IO_ERROR;
  }
  write_body(fp);
  bool ok = !ferror(fp);
  if(fflush(fp) != 0 || fsync(fd) != 0)
    ok = false;
  if(fclose(fp) != 0)
    ok = false;

  AccountResult result = ACCOUNT_IO_ERROR;
  if(ok && create)
  {
    if(linkat(dir, temp, dir, name, 0) == 0)
      result = ACCOUNT_OK;
    else if(errno == EEXIST)
      result = ACCOUNT_EXISTS;
  }
  else if(ok && renameat(dir, temp, dir, name) == 0)
    return fsync(dir) == 0 ? ACCOUNT_OK : ACCOUNT_IO_ERROR;

  if(unlinkat(dir, temp, 0) != 0 || fsync(dir) != 0)
    return ACCOUNT_IO_ERROR;
  return result;
}

AccountResult read_account(FILE *fp, const char *expected, LOGIN_ACCOUNT_DATA &data)
{
  char line[256];
  if(read_line(fp, line, sizeof(line)) != LINE_OK || strcmp(line, "#ACCOUNT"))
    return ACCOUNT_INVALID;
  bool key_seen = false;
  unsigned bytes = 9;
  for(;;)
  {
    if(read_line(fp, line, sizeof(line)) != LINE_OK)
      return ACCOUNT_INVALID;
    bytes += static_cast<unsigned>(strlen(line)) + 2;
    if(bytes > account_file_limit)
      return ACCOUNT_INVALID;
    if(!strcmp(line, "End"))
      break;
    char *value = line + strcspn(line, " \t");
    if(!*value)
      return ACCOUNT_INVALID;
    *value++ = '\0';
    value += strspn(value, " \t");
    if(!strcmp(line, "Name"))
    {
      char name[LOGIN_ACCOUNT_NAME_MAX + 1];
      if(!data.name.empty() || !tilde_record(value) || !canonical_name(value, name, LOGIN_ACCOUNT_NAME_MAX, false) || strcmp(name, expected))
        return ACCOUNT_INVALID;
      data.name = name;
    }
    else if(!strcmp(line, "Password"))
    {
      if(!data.password_hash.empty() || !tilde_record(value) || !valid_encoded_hash(value))
        return ACCOUNT_INVALID;
      data.password_hash = value;
    }
    else if(!strcmp(line, "AccountKey"))
    {
      if(key_seen || !decimal(value, ACCOUNT_KEY_MASK, data.key))
        return ACCOUNT_INVALID;
      key_seen = true;
    }
    else if(!strcmp(line, "Character"))
    {
      char character[13];
      if(!tilde_record(value) || !canonical_name(value, character, 12, true) || !data.characters.insert(character).second)
        return ACCOUNT_INVALID;
    }
    else
      return ACCOUNT_INVALID;
  }
  if(!key_seen || data.name.empty() || data.password_hash.empty())
    return ACCOUNT_INVALID;
  LineResult status;
  do
  {
    if(++bytes > account_file_limit)
      return ACCOUNT_INVALID;
    status = read_line(fp, line, sizeof(line));
  }
  while(status == LINE_OK && !*line);
  return status == LINE_OK && !strcmp(line, "#END") && getc(fp) == EOF ? ACCOUNT_OK : ACCOUNT_INVALID;
}

AccountResult load_at(int dir, const char *canonical, LOGIN_ACCOUNT_DATA &data)
{
  FILE *fp = nullptr;
  AccountResult result = open_private_file(dir, canonical, fp, account_file_limit);
  if(result != ACCOUNT_OK)
    return result;
  result = read_account(fp, canonical, data);
  bool io_error = ferror(fp);
  return fclose(fp) != 0 || io_error ? ACCOUNT_IO_ERROR : result;
}

AccountResult write_account(int dir, const LOGIN_ACCOUNT_DATA &data, const char *encoded_hash, bool create)
{
  // Check a conservative bound including the parser's CRLF allowance before publication.
  size_t bytes = 128 + data.name.size() + strlen(encoded_hash);
  for(const auto &character : data.characters)
  {
    bytes += 17 + character.size();
    if(bytes > account_file_limit)
      return ACCOUNT_INVALID;
  }
  return write_private(dir, data.name.c_str(), create, [&](FILE *fp) {
    fprintf(fp, "#ACCOUNT\nName         %s~\nPassword     %s~\nAccountKey   %" PRIu32 "\n",
            data.name.c_str(), encoded_hash, data.key);
    for(const auto &character : data.characters)
      fprintf(fp, "Character    %s~\n", character.c_str());
    fputs("End\n\n#END\n", fp);
  });
}

int account_subdir(int root, const char *canonical)
{
  const char subdir[] = {static_cast<char>(lowercase(static_cast<unsigned char>(canonical[0]))), '\0'};
  return open_directory(root, subdir);
}
}

AccountResult initialize_login_account_directories()
{
  Fd parent(open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if(parent.fd < 0 || make_directory(parent.fd, LOGIN_ACCOUNT_DIR) != ACCOUNT_OK)
    return ACCOUNT_IO_ERROR;
  Fd root(open_directory(parent.fd, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  char letter[] = "a";
  for(; letter[0] <= 'z'; ++letter[0])
    if(make_directory(root.fd, letter) != ACCOUNT_OK)
      return ACCOUNT_IO_ERROR;
  return fsync(root.fd) == 0 && fsync(parent.fd) == 0 ? ACCOUNT_OK : ACCOUNT_IO_ERROR;
}

AccountResult load_login_account_instance(uint32_t &key)
{
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return errno == ENOENT ? ACCOUNT_UNINITIALIZED : ACCOUNT_IO_ERROR;
  AccountResult result = read_instance(root.fd, key);
  return result == ACCOUNT_NOT_FOUND ? classify_missing_instance(root.fd, true) : result;
}

AccountResult initialize_login_account_instance()
{
  AccountResult result = initialize_login_account_directories();
  if(result != ACCOUNT_OK)
    return result;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  uint32_t key;
  result = read_instance(root.fd, key);
  if(result != ACCOUNT_NOT_FOUND)
    return result == ACCOUNT_OK ? ACCOUNT_EXISTS : result;
  result = classify_missing_instance(root.fd, true);
  if(result != ACCOUNT_UNINITIALIZED)
    return result;
  if(!random_word(key))
    return ACCOUNT_RANDOM_ERROR;
  key &= ACCOUNT_KEY_MASK;
  if(mkdirat(root.fd, instance_marker, 0700) != 0)
    return errno == EEXIST ? ACCOUNT_INSTANCE_MISSING : ACCOUNT_IO_ERROR;
  if(fsync(root.fd) != 0)
    return ACCOUNT_IO_ERROR;
  return write_private(root.fd, instance_file, true, [key](FILE *fp) { fprintf(fp, "%" PRIu32 "\n", key); });
}

AccountResult load_login_account(const char *name, LOGIN_ACCOUNT_DATA *&account)
{
  account = nullptr;
  char canonical[LOGIN_ACCOUNT_NAME_MAX + 1];
  if(!canonical_name(name, canonical, LOGIN_ACCOUNT_NAME_MAX, false))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd dir(account_subdir(root.fd, canonical));
  if(dir.fd < 0)
    return ACCOUNT_IO_ERROR;
  std::unique_ptr<LOGIN_ACCOUNT_DATA> data(new LOGIN_ACCOUNT_DATA{});
  AccountResult result = load_at(dir.fd, canonical, *data);
  if(result == ACCOUNT_OK)
    account = data.release();
  return result;
}

void free_login_account(LOGIN_ACCOUNT_DATA *account)
{
  delete account;
}

AccountResult create_login_account_record(const char *name, const char *encoded_hash)
{
  char canonical[LOGIN_ACCOUNT_NAME_MAX + 1];
  if(!canonical_name(name, canonical, LOGIN_ACCOUNT_NAME_MAX, false) || !valid_encoded_hash(encoded_hash))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  uint32_t instance;
  AccountResult result = read_instance(root.fd, instance);
  if(result != ACCOUNT_OK)
    return result == ACCOUNT_NOT_FOUND ? classify_missing_instance(root.fd, true) : result;
  Fd dir(account_subdir(root.fd, canonical));
  if(dir.fd < 0)
    return ACCOUNT_IO_ERROR;
  LOGIN_ACCOUNT_DATA data{};
  result = load_at(dir.fd, canonical, data);
  if(result != ACCOUNT_NOT_FOUND)
    return result == ACCOUNT_OK ? ACCOUNT_EXISTS : result;
  if(!random_word(data.key))
    return ACCOUNT_RANDOM_ERROR;
  data.key &= ACCOUNT_KEY_MASK;
  data.name = canonical;
  return write_account(dir.fd, data, encoded_hash, true);
}

AccountResult update_login_account_password_record(const LOGIN_ACCOUNT_DATA &account, const char *encoded_hash)
{
  if(!valid_encoded_hash(encoded_hash))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd dir(account_subdir(root.fd, account.name.c_str()));
  if(dir.fd < 0)
    return ACCOUNT_IO_ERROR;
  LOGIN_ACCOUNT_DATA current{};
  AccountResult result = load_at(dir.fd, account.name.c_str(), current);
  if(result != ACCOUNT_OK)
    return result;
  if(current.key != account.key || current.characters != account.characters || current.password_hash != account.password_hash)
    return ACCOUNT_INVALID;
  return write_account(dir.fd, current, encoded_hash, false);
}

bool calculate_account_link(uint32_t instance_key, uint32_t account_key, const char *character, uint32_t &link)
{
  char canonical[13];
  if(instance_key > ACCOUNT_KEY_MASK || account_key > ACCOUNT_KEY_MASK || !canonical_name(character, canonical, 12, true))
    return false;
  uint32_t key = (instance_key ^ account_key) & ACCOUNT_KEY_MASK;
  for(const char *p = canonical; *p; ++p)
    key = (key * 31u + lowercase(static_cast<unsigned char>(*p))) & ACCOUNT_KEY_MASK;
  link = key;
  return true;
}

bool login_account_ownership_matches(const LOGIN_ACCOUNT_DATA &account, uint32_t instance_key,
                                     const char *character, const LoginOwnership &ownership)
{
  char canonical[13];
  uint32_t link;
  return ownership.state == LOGIN_OWNERSHIP_COMPLETE && ownership.name_seen && ownership.link_seen
      && account.name == ownership.name && canonical_name(character, canonical, 12, true)
      && calculate_account_link(instance_key, account.key, canonical, link) && link == ownership.link
      && account.characters.find(canonical) != account.characters.end();
}

bool login_account_character_access(const LOGIN_ACCOUNT_SESSION *session, const char *character,
                                    const LoginOwnership &ownership)
{
  uint32_t instance;
  return session && session->account && load_login_account_instance(instance) == ACCOUNT_OK
      && login_account_ownership_matches(*session->account, instance, character, ownership);
}

void free_login_account_session(LOGIN_ACCOUNT_SESSION *session)
{
  delete session;
}

void read_login_ownership_record(FILE *fp, LoginOwnership &ownership, bool is_name, bool whole_key)
{
  char line[128];
  LineResult status = read_line(fp, line, sizeof(line));
  bool &seen = is_name ? ownership.name_seen : ownership.link_seen;
  char *value = status == LINE_OK ? line + strspn(line, " \t") : line;
  if(seen || !whole_key || status != LINE_OK || (is_name
       ? !tilde_record(value) || !canonical_name(value, ownership.name, LOGIN_ACCOUNT_NAME_MAX, false)
       : !decimal(value, ACCOUNT_KEY_MASK, ownership.link)))
    ownership.state = LOGIN_OWNERSHIP_INVALID;
  seen = true;
}

void finish_login_ownership(LoginOwnership &ownership, bool complete_player_record)
{
  if(ownership.state == LOGIN_OWNERSHIP_INVALID)
    return;
  if(!complete_player_record)
    ownership.state = LOGIN_OWNERSHIP_UNCHECKED;
  else if(ownership.name_seen && ownership.link_seen)
    ownership.state = LOGIN_OWNERSHIP_COMPLETE;
  else if(ownership.name_seen || ownership.link_seen)
    ownership.state = LOGIN_OWNERSHIP_INCOMPLETE;
  else
    ownership.state = LOGIN_UNASSOCIATED;
}

void write_login_ownership(FILE *fp, const LoginOwnership &ownership)
{
  if(ownership.state == LOGIN_OWNERSHIP_COMPLETE)
    fprintf(fp, "LoginAccount %s~\nAccountLink  %" PRIu32 "\n", ownership.name, ownership.link);
}
