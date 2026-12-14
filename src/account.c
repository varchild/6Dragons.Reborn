#include <limits.h>
#include "h/account.h"
#include "h/files.h"

#include <cerrno>
#include <crypt.h>
#include <cstring>
#include <new>
#include <inttypes.h>
#include <set>
#include <string>
#include <memory>
#include <sstream>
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
  unsigned char admin;
  std::set<std::string> characters;
};

struct LOGIN_ACCOUNT_SESSION
{
  std::unique_ptr<LOGIN_ACCOUNT_DATA> account;
  char deletion_target[13];
};

namespace
{
constexpr char instance_file[] = ".instance.key";
constexpr char instance_marker[] = ".initialized";
constexpr unsigned account_file_limit = 1024 * 1024; // Parser resource bound, not a slot policy.
constexpr uint32_t password_min_rounds = 5000;
constexpr uint32_t password_rounds = 10000;
constexpr uint32_t password_max_rounds = 20000;
constexpr size_t password_min_size = 8;
constexpr size_t password_max_size = 128;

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
    if(!decimal(count, password_max_rounds, rounds) || rounds < password_min_rounds)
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

bool random_bytes(void *storage, size_t size)
{
  unsigned char *out = static_cast<unsigned char *>(storage);
  size_t done = 0;
  while(done < size)
  {
    ssize_t n = getrandom(out + done, size - done, 0);
    if(n < 0 && errno == EINTR)
      continue;
    if(n <= 0)
      return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

bool random_word(uint32_t &value)
{
  return random_bytes(&value, sizeof(value));
}

bool valid_password(const char *password)
{
  if(!password)
    return false;
  size_t size = 0;
  while(password[size])
  {
    const unsigned char c = static_cast<unsigned char>(password[size]);
    if(size == password_max_size || c < 0x20 || c > 0x7e)
      return false;
    ++size;
  }
  return size >= password_min_size;
}

bool equal_secret(const char *a, const char *b)
{
  const size_t size = strlen(a);
  if(size != strlen(b))
    return false;
  unsigned difference = 0;
  for(size_t i = 0; i < size; ++i)
    difference |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
  return difference == 0;
}

struct CryptState
{
  crypt_data *data = new(std::nothrow) crypt_data{};
  ~CryptState()
  {
    if(data)
    {
      clear_login_secret(data, sizeof(*data));
      delete data;
    }
  }
};

AccountResult hash_new_password(const char *password, const char *confirmation, std::string &hash)
{
  if(!valid_password(password) || !valid_password(confirmation))
    return ACCOUNT_BAD_PASSWORD;
  if(!equal_secret(password, confirmation))
    return ACCOUNT_PASSWORD_MISMATCH;

  // Six uniform bits per character, with 96 total salt bits. Neither linkage key is involved.
  constexpr char alphabet[] = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  unsigned char random_salt[16];
  if(!random_bytes(random_salt, sizeof(random_salt)))
    return ACCOUNT_RANDOM_ERROR;
  char salt[17];
  for(size_t i = 0; i < sizeof(random_salt); ++i)
    salt[i] = alphabet[random_salt[i] & 63u];
  salt[sizeof(salt) - 1] = '\0';
  char setting[48];
  snprintf(setting, sizeof(setting), "$6$rounds=%" PRIu32 "$%s$", password_rounds, salt);

  CryptState state;
  const char *encoded = state.data ? crypt_r(password, setting, state.data) : nullptr;
  if(!valid_encoded_hash(encoded) || strncmp(encoded, setting, strlen(setting)))
    return ACCOUNT_CRYPTO_ERROR;
  hash = encoded;
  return ACCOUNT_OK;
}

AccountResult verify_password(const LOGIN_ACCOUNT_DATA &account, const char *password)
{
  if(!valid_password(password))
    return ACCOUNT_BAD_PASSWORD;
  if(!valid_encoded_hash(account.password_hash.c_str()))
    return ACCOUNT_INVALID;
  CryptState state;
  const char *encoded = state.data ? crypt_r(password, account.password_hash.c_str(), state.data) : nullptr;
  if(!valid_encoded_hash(encoded))
    return ACCOUNT_CRYPTO_ERROR;
  return equal_secret(encoded, account.password_hash.c_str()) ? ACCOUNT_OK : ACCOUNT_AUTH_REJECTED;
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
  bool admin_seen = false;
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
    else if(!strcmp(line, "Admin"))
    {
      if(admin_seen || (strcmp(value, "0") && strcmp(value, "1")))
        return ACCOUNT_INVALID;
      data.admin = static_cast<unsigned char>(value[0] - '0');
      admin_seen = true;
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
  if(data.admin > 1)
    return ACCOUNT_INVALID;
  size_t bytes = 145 + data.name.size() + strlen(encoded_hash);
  for(const auto &character : data.characters)
  {
    bytes += 17 + character.size();
    if(bytes > account_file_limit)
      return ACCOUNT_INVALID;
  }
  return write_private(dir, data.name.c_str(), create, [&](FILE *fp) {
    fprintf(fp, "#ACCOUNT\nName         %s~\nPassword     %s~\nAccountKey   %" PRIu32 "\nAdmin        %u\n",
            data.name.c_str(), encoded_hash, data.key, static_cast<unsigned>(data.admin));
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

AccountResult prepare_login_account_storage()
{
  uint32_t key;
  AccountResult result = load_login_account_instance(key);
  if(result == ACCOUNT_OK)
    return initialize_login_account_directories();
  if(result == ACCOUNT_UNINITIALIZED)
    return initialize_login_account_instance();
  return result;
}

void describe_login_account_storage_failure(FILE *out)
{
  struct stat st;
  if(lstat(LOGIN_ACCOUNT_DIR, &st) != 0)
  {
    fprintf(out, errno == ENOENT ? "Account directory is missing. Run --initialize-accounts from the installation root.\n"
                                  : "Account directory cannot be inspected: %s.\n", strerror(errno));
    return;
  }
  if(S_ISLNK(st.st_mode)) { fputs("Account directory is a symbolic link; symbolic links are refused.\n", out); return; }
  if(!S_ISDIR(st.st_mode)) { fputs("Account path is not a directory.\n", out); return; }
  if(st.st_uid != geteuid()) { fputs("Account directory is not owned by the server user.\n", out); return; }
  if(st.st_mode & 0022) { fprintf(out, "Account directory permissions are insecure (%03o); group/other write access is refused.\n", st.st_mode & 0777); return; }
  fputs("Account directories passed the top-level ownership check; inspect letter-directory permissions, instance metadata, free space, and filesystem sync errors.\n", out);
}

const char *login_account_result_message(AccountResult result)
{
  switch(result)
  {
    case ACCOUNT_OK: return "Account operation completed.";
    case ACCOUNT_NOT_FOUND: return "Account record not found.";
    case ACCOUNT_INVALID: return "Account data or instance metadata is invalid.";
    case ACCOUNT_IO_ERROR: return "Account storage I/O or permissions failure.";
    case ACCOUNT_EXISTS: return "The account record or instance key already exists.";
    case ACCOUNT_UNINITIALIZED: return "Account storage has not been initialized.";
    case ACCOUNT_INSTANCE_MISSING: return "An established instance key is missing; restore it from backup.";
    case ACCOUNT_RANDOM_ERROR: return "Operating-system randomness is unavailable.";
    case ACCOUNT_AUTH_REJECTED: return "Authentication rejected.";
    case ACCOUNT_BAD_PASSWORD: return "Use 8 to 128 printable ASCII characters.";
    case ACCOUNT_PASSWORD_MISMATCH: return "Passwords do not match.";
    case ACCOUNT_DELETE_PENDING: return "Deletion is incomplete or uncertain. The name remains reserved; contact staff.";
    case ACCOUNT_CRYPTO_ERROR: return "The password backend failed.";
  }
  return "Account operation failed.";
}

static AccountResult load_login_account(const char *name, LOGIN_ACCOUNT_DATA *&account)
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

static AccountResult create_login_account_record(const char *name, const char *encoded_hash)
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

static AccountResult update_login_account_password_record(const LOGIN_ACCOUNT_DATA &account, const char *encoded_hash)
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
  if(current.key != account.key || current.characters != account.characters || current.admin != account.admin || current.password_hash != account.password_hash)
    return ACCOUNT_INVALID;
  return write_account(dir.fd, current, encoded_hash, false);
}

void clear_login_secret(void *storage, size_t size)
{
  volatile unsigned char *bytes = static_cast<volatile unsigned char *>(storage);
  while(size--)
    *bytes++ = 0;
}

AccountResult restore_login_account_session(const char *name, LOGIN_ACCOUNT_SESSION *&session)
{
  if(session)
    return ACCOUNT_INVALID;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  AccountResult result = load_login_account(name, raw);
  if(result != ACCOUNT_OK)
    return result;
  std::unique_ptr<LOGIN_ACCOUNT_SESSION> restored(new LOGIN_ACCOUNT_SESSION{});
  restored->account.reset(raw);
  session = restored.release();
  return ACCOUNT_OK;
}

AccountResult authenticate_login_account(const char *name, const char *password, LOGIN_ACCOUNT_SESSION *&session)
{
  if(session)
    return ACCOUNT_INVALID;
  uint32_t instance;
  AccountResult result = load_login_account_instance(instance);
  if(result != ACCOUNT_OK)
    return result;
  if(!valid_password(password))
    return ACCOUNT_BAD_PASSWORD;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  result = load_login_account(name, raw);
  if(result != ACCOUNT_OK)
    return result;
  std::unique_ptr<LOGIN_ACCOUNT_DATA> account(raw);
  result = verify_password(*account, password);
  if(result == ACCOUNT_OK)
  {
    // Successfully parsing an account is not sufficient to reach this point.
    std::unique_ptr<LOGIN_ACCOUNT_SESSION> authenticated(new LOGIN_ACCOUNT_SESSION{});
    authenticated->account.swap(account);
    session = authenticated.release();
  }
  return result;
}

AccountResult validate_login_account_name(const char *name, char (&canonical)[LOGIN_ACCOUNT_NAME_MAX + 1])
{
  return canonical_name(name, canonical, LOGIN_ACCOUNT_NAME_MAX, false) && strcmp(canonical, "New")
      ? ACCOUNT_OK : ACCOUNT_INVALID;
}

AccountResult check_login_account_availability(const char *name)
{
  char canonical[LOGIN_ACCOUNT_NAME_MAX + 1];
  if(validate_login_account_name(name, canonical) != ACCOUNT_OK)
    return ACCOUNT_INVALID;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  AccountResult result = load_login_account(canonical, raw);
  delete raw;
  return result == ACCOUNT_NOT_FOUND ? ACCOUNT_OK : (result == ACCOUNT_OK ? ACCOUNT_EXISTS : result);
}

AccountResult register_login_account(const char *name, const char *password, const char *confirmation,
                                     LOGIN_ACCOUNT_SESSION *&session)
{
  char canonical[LOGIN_ACCOUNT_NAME_MAX + 1];
  if(session || !canonical_name(name, canonical, LOGIN_ACCOUNT_NAME_MAX, false) || !strcmp(canonical, "New"))
    return ACCOUNT_INVALID;
  uint32_t instance;
  AccountResult result = load_login_account_instance(instance);
  if(result != ACCOUNT_OK)
    return result;

  LOGIN_ACCOUNT_DATA *raw = nullptr;
  result = load_login_account(canonical, raw);
  std::unique_ptr<LOGIN_ACCOUNT_DATA> existing(raw);
  if(result != ACCOUNT_NOT_FOUND)
    return result == ACCOUNT_OK ? ACCOUNT_EXISTS : result;

  std::string encoded;
  result = hash_new_password(password, confirmation, encoded);
  if(result != ACCOUNT_OK)
    return result;
  result = create_login_account_record(canonical, encoded.c_str());
  if(result != ACCOUNT_OK)
    return result;

  // Re-read the durable record; do not trust a provisionally hashed password
  // as an authenticated session if publication or subsequent loading failed.
  result = load_login_account(canonical, raw);
  std::unique_ptr<LOGIN_ACCOUNT_DATA> created(raw);
  if(result != ACCOUNT_OK)
    return result;
  if(!equal_secret(created->password_hash.c_str(), encoded.c_str()))
    return ACCOUNT_INVALID;
  std::unique_ptr<LOGIN_ACCOUNT_SESSION> authenticated(new LOGIN_ACCOUNT_SESSION{});
  authenticated->account.swap(created);
  session = authenticated.release();
  return ACCOUNT_OK;
}

AccountResult refresh_login_account_session(LOGIN_ACCOUNT_SESSION *session)
{
  if(!session || !session->account)
    return ACCOUNT_AUTH_REJECTED;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  AccountResult result = load_login_account(session->account->name.c_str(), raw);
  std::unique_ptr<LOGIN_ACCOUNT_DATA> current(raw);
  if(result == ACCOUNT_OK)
  {
    if(current->key == session->account->key && equal_secret(current->password_hash.c_str(), session->account->password_hash.c_str()))
    {
      session->account.swap(current);
      return ACCOUNT_OK;
    }
    result = ACCOUNT_AUTH_REJECTED;
  }
  session->account.reset();
  return result;
}

AccountResult verify_login_account_password(LOGIN_ACCOUNT_SESSION *session, const char *password)
{
  uint32_t instance;
  AccountResult result = load_login_account_instance(instance);
  if(result == ACCOUNT_OK)
    result = refresh_login_account_session(session);
  return result == ACCOUNT_OK ? verify_password(*session->account, password) : result;
}

AccountResult change_login_account_password(LOGIN_ACCOUNT_SESSION *session, const char *current,
                                            const char *replacement, const char *confirmation)
{
  AccountResult result = verify_login_account_password(session, current);
  if(result != ACCOUNT_OK)
    return result;
  std::string encoded;
  result = hash_new_password(replacement, confirmation, encoded);
  if(result != ACCOUNT_OK)
    return result;
  result = update_login_account_password_record(*session->account, encoded.c_str());
  if(result == ACCOUNT_OK)
    session->account->password_hash.swap(encoded);
  else
    session->account.reset(); // A failed directory sync may follow successful publication.
  return result;
}

unsigned char login_account_is_admin(const LOGIN_ACCOUNT_SESSION *session)
{
  return session && session->account && session->account->admin == 1;
}

const char *login_account_name(const LOGIN_ACCOUNT_SESSION *session)
{
  return session && session->account ? session->account->name.c_str() : nullptr;
}

void visit_login_account_members(const LOGIN_ACCOUNT_SESSION *session, LoginMemberVisitor visit, void *context)
{
  if(session && session->account && visit)
    for(const auto &character : session->account->characters)
      visit(context, character.c_str());
}

unsigned char login_account_has_member(const LOGIN_ACCOUNT_SESSION *session, const char *character)
{
  char canonical[13];
  return session && session->account && canonical_login_character(character, canonical)
      && session->account->characters.find(canonical) != session->account->characters.end();
}

unsigned char canonical_login_character(const char *name, char (&canonical)[13])
{
  return canonical_name(name, canonical, 12, true);
}

AccountResult calculate_login_account_character_link(LOGIN_ACCOUNT_SESSION *session, const char *character, uint32_t &link)
{
  uint32_t instance;
  if(!session || !session->account || load_login_account_instance(instance) != ACCOUNT_OK
     || !calculate_account_link(instance, session->account->key, character, link))
    return ACCOUNT_INVALID;
  return ACCOUNT_OK;
}

unsigned char calculate_account_link(uint32_t instance_key, uint32_t account_key, const char *character, uint32_t &link)
{
  char canonical[13];
  if(instance_key > ACCOUNT_KEY_MASK || account_key > ACCOUNT_KEY_MASK || !canonical_login_character(character, canonical))
    return false;
  uint32_t key = (instance_key ^ account_key) & ACCOUNT_KEY_MASK;
  for(const char *p = canonical; *p; ++p)
    key = (key * 31u + lowercase(static_cast<unsigned char>(*p))) & ACCOUNT_KEY_MASK;
  link = key;
  return true;
}

static bool login_account_ownership_matches(const LOGIN_ACCOUNT_DATA &account, uint32_t instance_key,
                                     const char *character, const LoginOwnership &ownership)
{
  char canonical[13];
  uint32_t link;
  return complete_login_ownership(ownership) && account.name == ownership.name && canonical_login_character(character, canonical)
      && calculate_account_link(instance_key, account.key, canonical, link) && link == ownership.link
      && account.characters.find(canonical) != account.characters.end();
}

unsigned char login_account_character_access(LOGIN_ACCOUNT_SESSION *session, const char *character,
                                            const LoginOwnership &ownership)
{
  char canonical[13];
  uint32_t instance;
  // Copy the identity before refresh, which invalidates borrowed member names.
  return session && session->account && canonical_login_character(character, canonical)
      && login_character_creation_clear(canonical)
      && load_login_account_instance(instance) == ACCOUNT_OK && refresh_login_account_session(session) == ACCOUNT_OK
      && login_account_ownership_matches(*session->account, instance, canonical, ownership);
}

AccountResult prepare_new_character_ownership(LOGIN_ACCOUNT_SESSION *session, const char *character,
                                              LoginOwnership &ownership)
{
  char canonical[13];
  if(ownership.state != LOGIN_UNASSOCIATED || ownership.name_seen || ownership.link_seen
      || !canonical_login_character(character, canonical))
    return ACCOUNT_INVALID;
  uint32_t instance;
  AccountResult result = load_login_account_instance(instance);
  if(result == ACCOUNT_OK)
    result = refresh_login_account_session(session);
  if(result != ACCOUNT_OK)
    return result;
  if(login_account_has_member(session, canonical))
    return ACCOUNT_EXISTS;

  LoginOwnership staged{};
  if(!calculate_account_link(instance, session->account->key, canonical, staged.link))
    return ACCOUNT_INVALID;
  strcpy(staged.name, session->account->name.c_str()); // Parsed with LOGIN_ACCOUNT_NAME_MAX.
  staged.name_seen = staged.link_seen = 1;
  staged.state = LOGIN_OWNERSHIP_COMPLETE;
  ownership = staged;
  return ACCOUNT_OK;
}

namespace
{
bool creation_marker(const char *character, char (&file)[32])
{
  char canonical[13];
  if(!canonical_login_character(character, canonical))
    return false;
  snprintf(file, sizeof(file), ".create.%s", canonical);
  return true;
}

bool creation_payload(const LoginOwnership &ownership, char (&line)[80])
{
  char account[LOGIN_ACCOUNT_NAME_MAX + 1];
  if(ownership.state != LOGIN_OWNERSHIP_COMPLETE || !ownership.name_seen || !ownership.link_seen
     || ownership.link > ACCOUNT_KEY_MASK || !canonical_name(ownership.name, account, LOGIN_ACCOUNT_NAME_MAX, false)
     || strcmp(ownership.name, account))
    return false;
  snprintf(line, sizeof(line), "Create %s %" PRIu32, account, ownership.link);
  return true;
}

AccountResult check_creation_marker(int root, const char *file, const char *expected)
{
  FILE *fp = nullptr;
  AccountResult result = open_private_file(root, file, fp, 80);
  if(result != ACCOUNT_OK)
    return result;
  char line[80];
  const bool valid = read_line(fp, line, sizeof(line)) == LINE_OK && !strcmp(line, expected) && getc(fp) == EOF;
  const bool io = ferror(fp);
  if(fclose(fp) != 0 || io)
    return ACCOUNT_IO_ERROR;
  return valid ? ACCOUNT_OK : ACCOUNT_INVALID;
}

AccountResult remove_creation_marker(int root, const char *file)
{
  return unlinkat(root, file, 0) == 0 && fsync(root) == 0 ? ACCOUNT_OK : ACCOUNT_IO_ERROR;
}
}

unsigned char login_character_creation_clear(const char *character)
{
  char file[32];
  if(!creation_marker(character, file))
    return false;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  struct stat st;
  if(root.fd < 0 || fstatat(root.fd, file, &st, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
    return false;
  char name[13];
  if(!canonical_login_character(character, name))
    return false;
  const char *markers[] = {".delete.", ".rename.", ".rename-to."};
  for(const char *prefix : markers)
  {
    snprintf(file, sizeof(file), "%s%s", prefix, name);
    if(fstatat(root.fd, file, &st, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
      return false;
  }
  return true;
}


unsigned char login_character_name_available(const char *character)
{
  char canonical[13], file[64];
  if(!canonical_login_character(character, canonical))
    return false;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return false;
  const char *markers[] = {".create.", ".delete."};
  struct stat st;
  for(const char *prefix : markers)
  {
    snprintf(file, sizeof(file), "%s%s", prefix, canonical);
    if(fstatat(root.fd, file, &st, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
      return false;
  }
  snprintf(file, sizeof(file), ".rename.%s", canonical);
  if(fstatat(root.fd, file, &st, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
    return false;
  snprintf(file, sizeof(file), ".rename-to.%s", canonical);
  if(fstatat(root.fd, file, &st, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
    return false;
  return true;
}

namespace
{
CharacterInspection inspect_character_snapshot(const char *, bool, LoginOwnership *, struct stat *);
}

AccountResult begin_account_character_rename(LOGIN_ACCOUNT_SESSION *session, const char *old_name, const char *new_name)
{
  char old_canonical[13], new_canonical[13];
  LoginOwnership durable{};
  if(!session || !canonical_login_character(old_name, old_canonical) || !canonical_login_character(new_name, new_canonical)
     || !strcmp(old_canonical, new_canonical) || !login_account_has_member(session, old_canonical)
     || login_account_has_member(session, new_canonical) || !login_character_name_available(new_canonical)
     || inspect_character_snapshot(old_canonical, true, &durable, nullptr) != CHARACTER_ASSOCIATED
     || !login_account_character_access(session, old_canonical, durable))
    return ACCOUNT_INVALID;
  char player_root[] = PLAYER_DIR;
  player_root[sizeof(player_root) - 2] = '\0';
  char path[64];
  snprintf(path, sizeof(path), "%s/%c/%s", player_root, lowercase(new_canonical[0]), new_canonical);
  struct stat st;
  if(lstat(path, &st) == 0 || errno != ENOENT)
    return ACCOUNT_EXISTS;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  char marker[64];
  snprintf(marker, sizeof(marker), ".rename.%s", old_canonical);
  AccountResult result = write_private(root.fd, marker, true, [&](FILE *fp) {
    fprintf(fp, "Rename 1 %s %s %s\n", session->account->name.c_str(), old_canonical, new_canonical);
  });
  if(result != ACCOUNT_OK)
    return result == ACCOUNT_EXISTS ? ACCOUNT_EXISTS : ACCOUNT_DELETE_PENDING;
  snprintf(marker, sizeof(marker), ".rename-to.%s", new_canonical);
  result = write_private(root.fd, marker, true, [&](FILE *fp) {
    fprintf(fp, "Rename 1 %s %s %s\n", session->account->name.c_str(), old_canonical, new_canonical);
  });
  if(result != ACCOUNT_OK)
    return ACCOUNT_DELETE_PENDING;
  return ACCOUNT_OK;
}

AccountResult finish_account_character_rename(LOGIN_ACCOUNT_SESSION *session, const char *old_name, const char *new_name)
{
  char old_canonical[13], new_canonical[13];
  if(!session || !canonical_login_character(old_name, old_canonical) || !canonical_login_character(new_name, new_canonical)
     || !login_account_has_member(session, old_canonical))
    return ACCOUNT_INVALID;
  AccountResult result = refresh_login_account_session(session);
  if(result != ACCOUNT_OK || !login_account_has_member(session, old_canonical) || login_account_has_member(session, new_canonical))
    return ACCOUNT_DELETE_PENDING;
  // Stage only the membership set, without duplicating account credentials.
  auto staged = session->account->characters;
  staged.erase(old_canonical);
  staged.insert(new_canonical);
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  Fd dir(root.fd >= 0 ? account_subdir(root.fd, session->account->name.c_str()) : -1);
  if(root.fd < 0 || dir.fd < 0) return ACCOUNT_DELETE_PENDING;
  session->account->characters.swap(staged);
  if(write_account(dir.fd, *session->account, session->account->password_hash.c_str(), false) != ACCOUNT_OK)
  {
    session->account->characters.swap(staged);
    return ACCOUNT_DELETE_PENDING;
  }
  // Keep both reservations until the lifecycle caller has removed the old
  // pathname and refreshed the live descriptor identity.
  return ACCOUNT_OK;
}

AccountResult cancel_account_character_rename(const char *old_name, const char *new_name)
{
  char old_canonical[13], new_canonical[13];
  if(!canonical_login_character(old_name, old_canonical) || !canonical_login_character(new_name, new_canonical))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0) return ACCOUNT_IO_ERROR;
  char marker[64];
  snprintf(marker, sizeof(marker), ".rename.%s", old_canonical);
  if(remove_creation_marker(root.fd, marker) != ACCOUNT_OK)
    return ACCOUNT_DELETE_PENDING;
  snprintf(marker, sizeof(marker), ".rename-to.%s", new_canonical);
  return remove_creation_marker(root.fd, marker) == ACCOUNT_OK ? ACCOUNT_OK : ACCOUNT_DELETE_PENDING;
}

namespace
{
// Record framing from the corresponding save writers. Unknown fields fail
// closed rather than risking interpretation of text as ownership metadata.
constexpr char player0[] =
  " ACPenalty Act Adjust AffectDataL AffectL AffectedBy Age Alignment AppBlood ArenaLoss "
  " ArenaWins Armor AttrMod AttrPerm Banish Bardsn Bardtimer BaseHp Blood Boatvnum Cansail "
  " ChanInvite Choice ClanTimer Clanpoints Class CoCount CoLevel CoMaxBlood CoMaxHit "
  " CoMaxMana CoMaxMove CoSkill CoTrust CoVersion Colors Condition Craftpoints DExpTimer "
  " Damroll Deaf Direction Exp Failsafe Faith FirstExpR Firstexp Firstlevel Flags Frostbite "
  " GetsDExp Height Hitroll Holdbreath HpManaMove Hull IllegalPK Immune Invite Killed LAIR "
  " LDExpUpdate Languages LastNews Lastrated Level MB MDeaths MKills MapDescToggle "
  " MapNameToggle MapSize MapToggle MapType MartialArts MaxColors Mentalstate Minsnoop "
  " MobCount MobRange Money MonkBlood NNSkill NNSong NNSpell NNTongue NNWeapon NoAffectedBy "
  " NoImmune NoResistant NoSusceptible NuisanceNew ObjCount ObjRange PDeaths PKills PTimer "
  " Pagerlen Palace Petaffection Petexp Pethp Pethungry Petlevel Petthirsty Played "
  " Portalstonelag Position PotionTimer Practice QuestAccum QuestCurr RECAST Race Resistant "
  " Room RoomRange Rprate SavingThrows SecondExpR Secondclass Secondexp Secondlevel Sex Ship "
  " Siege Site Speed Style Susceptible THYQuestN Textspeed ThirdExpR Thirdclass Thirdexp "
  " Thirdlevel TmpResist Tradeclass Tradelevel Trust UsedTrade Version Watervnum Weight "
  " Wimpy WizInvis extlevel timezone tmparmor tmpclass tmpcrawl tmpheight tmplevel tmprace "
  " tmproom tmpsecond tmpthird tmptrust tmpweight ";
constexpr char player1[] =
  " Account Alt1 Alt10 Alt11 Alt12 Alt2 Alt3 Alt4 Alt5 Alt6 Alt7 Alt8 Alt9 AuthedBy Bamfin "
  " Bamfout Bank Bestowments Bio Channels City Clan Coal1 Coal2 Coal3 Combo1 Combo2 Combo3 "
  " Council Description Email FPrompt Fightingip FoundArea Helled Homepage Htown Ignored "
  " Lastip Name PKilled Password Prompt Rand Rank Title Vamp_status ";
constexpr char player2[] =
  " Alias ";
constexpr char object0[] =
  " Affect AffectData Color Cost Count Craft1 Craft10 Craft11 Craft12 Craft13 Craft14 "
  " Craft15 Craft16 Craft17 Craft18 Craft19 Craft2 Craft20 Craft3 Craft4 Craft5 Craft6 "
  " Craft7 Craft8 Craft9 Currtype Extra Extra2 Extra3 Extra4 ExtraFlags Glory ItemType Level "
  " Nest Room Rvnum Size Spell Timer Values Vnum WearFlags WearLoc Weight ";
constexpr char object1[] =
  " ActionDesc City Description Name Owner ShortDescr ";
constexpr char object2[] =
  " ExtraDescr ";
constexpr char mobile0[] =
  " Armor Color Damroll Flags Hitpoints Hitroll Influence Level Mana Move Position Room Vnum ";
constexpr char mobile1[] =
  " Clanname Description Long Name Short ";
constexpr char mobile2[] = "";
constexpr char morph0[] =
  " Affect Affect2 Armor Blood Charisma Constitution Damroll Dexterity Dodge Hit Hitroll "
  " Immune Intelligence Luck Mana Move NoAffect NoAffect2 NoImmune NoResistant NoSuscept "
  " Parry Resistant Save1 Save2 Save3 Save4 Save5 Strength Suscept Timer Tumble Vnum Wisdom ";
constexpr char morph1[] =
  " Name ";
constexpr char morph2[] = "";
constexpr char variable0[] =
  " Ctime Flags Int Mtime Rtime Timer Type Vnum Xbit ";
constexpr char variable1[] =
  " Str Tag ";
constexpr char variable2[] = "";


bool framed_field(const char *fields, const char *key)
{
  char needle[64];
  if(strlen(key) > sizeof(needle) - 3)
    return false;
  snprintf(needle, sizeof(needle), " %s ", key);
  return strstr(fields, needle) != nullptr;
}

CharacterInspection inspect_player_sections(FILE *fp, const char *canonical, LoginOwnership &ownership)
{
  struct Section { const char *tag, *end, *plain, *one, *two; };
  constexpr Section schema[] = {
    {"#PLAYER", "End", player0, player1, player2},
    {"#OBJECT", "End", object0, object1, object2},
    {"#MOBILE", "EndMobile", mobile0, mobile1, mobile2},
    {"#MorphData", "End", morph0, morph1, morph2},
    {"#VARIABLE", "End", variable0, variable1, variable2}
  };
  char line[16384];
  int section = -1, strings = 0;
  bool player = false, mobile = false, object_in_mobile = false, named = false, level_seen = false;
  for(unsigned rows = 0; rows < 131072; ++rows)
  {
    const LineResult status = read_line(fp, line, sizeof(line));
    if(status != LINE_OK)
      return status == LINE_IO ? CHARACTER_IO : CHARACTER_MALFORMED;
    const long offset = ftell(fp);
    if(offset < 0)
      return CHARACTER_IO;
    if(offset > 16 * 1024 * 1024)
      return CHARACTER_MALFORMED;
    char *text = line + strspn(line, " \t");
    if(!strings)
    {
      char *end = text + strlen(text);
      while(end > text && (end[-1] == ' ' || end[-1] == '\t'))
        *--end = '\0';
      if(!*text)
        continue;
      if(section < 0 || (section == 2 && !strcmp(text, "#OBJECT")))
      {
        if(player && !mobile && !strcmp(text, "#END"))
        {
          int c;
          do { c = getc(fp); } while(c == ' ' || c == '\t' || c == '\r' || c == '\n');
          if(ferror(fp))
            return CHARACTER_IO;
          if(c != EOF || !named || !level_seen)
            return CHARACTER_MALFORMED;
          finish_login_ownership(ownership, 1);
          return ownership.state == LOGIN_UNASSOCIATED ? CHARACTER_UNASSOCIATED :
                 ownership.state == LOGIN_OWNERSHIP_COMPLETE ? CHARACTER_ASSOCIATED : CHARACTER_MALFORMED;
        }
        int next = 0;
        while(next < 5 && strcmp(text, schema[next].tag))
          ++next;
        if(next == 5 || (!player && next != 0) || (player && next == 0))
          return CHARACTER_MALFORMED;
        object_in_mobile = section == 2 && next == 1;
        section = next;
        player = true;
        if(next == 2)
          mobile = true;
        continue;
      }
      if(!strcmp(text, schema[section].end))
      {
        if(section == 2)
          mobile = false;
        section = object_in_mobile ? 2 : -1;
        object_in_mobile = false;
        continue;
      }
      char *value = text + strcspn(text, " \t");
      if(!*value)
        return CHARACTER_MALFORMED;
      *value++ = '\0';
      value += strspn(value, " \t");
      if(section == 0 && !strcmp(text, "Name"))
      {
        char identity[13];
        if(named || !tilde_record(value) || !canonical_login_character(value, identity) || strcmp(canonical, identity))
          return CHARACTER_INVALID_ID;
        named = true;
        continue;
      }
      if(section == 0 && !strcmp(text, "Level"))
      {
        uint32_t level;
        if(level_seen || !decimal(value, 108, level) || level == 0)
          return CHARACTER_MALFORMED;
        level_seen = true;
        continue;
      }
      if(section == 0 && !strcmp(text, "LoginAccount"))
      {
        if(ownership.name_seen || !tilde_record(value) || !canonical_name(value, ownership.name, LOGIN_ACCOUNT_NAME_MAX, false))
          return CHARACTER_MALFORMED;
        ownership.name_seen = 1;
        continue;
      }
      if(section == 0 && !strcmp(text, "AccountLink"))
      {
        if(ownership.link_seen || !decimal(value, ACCOUNT_KEY_MASK, ownership.link))
          return CHARACTER_MALFORMED;
        ownership.link_seen = 1;
        continue;
      }
      if(framed_field(schema[section].plain, text))
      {
        if(!*value || strchr(value, '~'))
          return CHARACTER_MALFORMED;
        continue;
      }
      strings = framed_field(schema[section].one, text) ? 1 : framed_field(schema[section].two, text) ? 2 : 0;
      if(!strings)
        return CHARACTER_MALFORMED;
      text = value;
    }
    while(strings && (text = strchr(text, '~')) != nullptr)
    {
      --strings;
      ++text;
    }
    if(!strings && text[strspn(text, " \t")])
      return CHARACTER_MALFORMED;
  }
  return CHARACTER_MALFORMED;
}

CharacterInspection inspect_character_snapshot(const char *character, bool report_pending, LoginOwnership *observed = nullptr, struct stat *identity = nullptr)
{
  char name[13], marker[32];
  if(!canonical_login_character(character, name) || !creation_marker(name, marker))
    return CHARACTER_INVALID_ID;
  if(report_pending)
  {
    Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
    struct stat st;
    if(root.fd < 0)
      return CHARACTER_IO;
    if(fstatat(root.fd, marker, &st, AT_SYMLINK_NOFOLLOW) == 0)
      return CHARACTER_CREATION_PENDING;
    if(errno != ENOENT)
      return CHARACTER_IO;
    if(!login_character_creation_clear(name))
      return CHARACTER_CREATION_PENDING;
  }
  // Use no-follow directory handles for both components of the player path.
  char player_root[] = PLAYER_DIR;
  player_root[sizeof(player_root) - 2] = '\0'; // PLAYER_DIR has a trailing slash.
  Fd players(openat(AT_FDCWD, player_root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  char bucket[] = {static_cast<char>(lowercase(name[0])), '\0'};
  if(players.fd < 0)
    return CHARACTER_IO;
  Fd sub(openat(players.fd, bucket, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if(sub.fd < 0)
    return CHARACTER_IO;
  Fd file(openat(sub.fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  if(file.fd < 0)
    return errno == ENOENT ? CHARACTER_ABSENT : errno == ELOOP ? CHARACTER_MALFORMED : CHARACTER_IO;
  struct stat st;
  if(fstat(file.fd, &st) != 0)
    return CHARACTER_IO;
  if(!S_ISREG(st.st_mode) || st.st_size > 16 * 1024 * 1024)
    return CHARACTER_MALFORMED;
  FILE *fp = fdopen(file.fd, "r");
  if(!fp)
    return CHARACTER_IO;
  file.fd = -1;
  LoginOwnership ownership{};
  CharacterInspection parsed = inspect_player_sections(fp, name, ownership);
  if(fclose(fp) != 0)
    return CHARACTER_IO;
  if(parsed != CHARACTER_ASSOCIATED)
  {
    if(parsed == CHARACTER_UNASSOCIATED && identity)
      *identity = st;
    return parsed;
  }

  uint32_t instance, expected;
  if(load_login_account_instance(instance) != ACCOUNT_OK)
    return CHARACTER_INSTANCE_INVALID;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  AccountResult result = load_login_account(ownership.name, raw);
  std::unique_ptr<LOGIN_ACCOUNT_DATA> account(raw);
  if(result == ACCOUNT_NOT_FOUND)
    return CHARACTER_ACCOUNT_ABSENT;
  if(result != ACCOUNT_OK)
    return result == ACCOUNT_IO_ERROR ? CHARACTER_IO : CHARACTER_ACCOUNT_INVALID;
  if(!account->characters.count(name))
    return CHARACTER_MEMBERSHIP_ABSENT;
  if(!calculate_account_link(instance, account->key, name, expected) || expected != ownership.link)
    return CHARACTER_LINK_MISMATCH;
  if(observed)
    *observed = ownership;
  if(identity)
    *identity = st;
  return CHARACTER_ASSOCIATED;
}

}

CharacterInspection inspect_offline_character(const char *character)
{
  return inspect_character_snapshot(character, true);
}

void cancel_character_deletion(LOGIN_ACCOUNT_SESSION *session)
{
  if(session)
    session->deletion_target[0] = '\0';
}

AccountResult authorize_character_deletion(LOGIN_ACCOUNT_SESSION *session, const char *character, const char *password)
{
  cancel_character_deletion(session);
  char name[13];
  LoginOwnership ownership{};
  if(!session || !canonical_login_character(character, name) || !login_account_has_member(session, name)
     || inspect_character_snapshot(name, true, &ownership) != CHARACTER_ASSOCIATED)
    return ACCOUNT_INVALID;
  AccountResult result = verify_login_account_password(session, password);
  if(result != ACCOUNT_OK)
    return result;
  if(session->account->name != ownership.name || !login_account_has_member(session, name))
    return ACCOUNT_AUTH_REJECTED;
  strcpy(session->deletion_target, name);
  return ACCOUNT_OK;
}

namespace
{
bool same_delete_file(const struct stat &a, const struct stat &b)
{
  return S_ISREG(b.st_mode) && a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size
      && a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec;
}

// The reservation and this fingerprint bind the completion stage to one
// quarantined save, independently of the player's truncated AccountLink.
std::string delete_file_fingerprint(const struct stat &st)
{
  char value[160];
  snprintf(value, sizeof(value), "%ju:%ju:%jd:%jd:%ld",
    static_cast<uintmax_t>(st.st_dev), static_cast<uintmax_t>(st.st_ino),
    static_cast<intmax_t>(st.st_size), static_cast<intmax_t>(st.st_mtim.tv_sec), st.st_mtim.tv_nsec);
  return value;
}

bool valid_delete_fingerprint(const std::string &value)
{
  const char *part = value.c_str();
  for(int i = 0; i < 5; ++i)
  {
    const char *digits = i == 3 && *part == '-' ? part + 1 : part;
    if(*digits < '0' || *digits > '9')
      return false;
    errno = 0;
    char *end;
    if(i == 3)
      strtoimax(part, &end, 10);
    else
    {
      const uintmax_t number = strtoumax(part, &end, 10);
      if((i == 1 && !number) || (i == 2 && number > 16 * 1024 * 1024) || (i == 4 && number >= 1000000000))
        return false;
    }
    if(errno == ERANGE || *end != (i == 4 ? '\0' : ':'))
      return false;
    if(i == 4)
      return true;
    part = end + 1;
  }
  return false;
}

// Single server writer. Do not edit account or player files concurrently from
// outside the server. A failed step after intent creation leaves the name locked.
AccountResult delete_character_record(const char *name, const char *required_account, unsigned char (*cleanup)(char *))
{
  LoginOwnership ownership{};
  struct stat inspected, current;
  const CharacterInspection inspection = inspect_character_snapshot(name, true, &ownership, &inspected);
  const bool associated = inspection == CHARACTER_ASSOCIATED;
  // Historical unassociated records are inspectable, not destruction targets.
  if(!associated)
    return ACCOUNT_INVALID;
  if(required_account && strcmp(required_account, ownership.name))
    return ACCOUNT_AUTH_REJECTED;

  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd directory(associated ? account_subdir(root.fd, ownership.name) : -1);
  if(associated && directory.fd < 0)
    return ACCOUNT_IO_ERROR;
  LOGIN_ACCOUNT_DATA account{};
  uint32_t instance, expected;
  if(associated && (read_instance(root.fd, instance) != ACCOUNT_OK || load_at(directory.fd, ownership.name, account) != ACCOUNT_OK
     || !account.characters.count(name) || !calculate_account_link(instance, account.key, name, expected)
     || expected != ownership.link))
    return ACCOUNT_INVALID;

  char player_root[] = PLAYER_DIR;
  player_root[sizeof(player_root) - 2] = '\0';
  const char letter[] = {static_cast<char>(lowercase(name[0])), '\0'};
  Fd players(open_directory(AT_FDCWD, player_root));
  if(players.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd bucket(open_directory(players.fd, letter));
  if(bucket.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd original(openat(bucket.fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  if(original.fd < 0 || fstat(original.fd, &current) != 0 || !same_delete_file(inspected, current)
      || current.st_nlink != 1 || fsync(original.fd) != 0)
    return ACCOUNT_INVALID;

  if(mkdirat(bucket.fd, ".deleted", 0700) != 0 && errno != EEXIST)
    return ACCOUNT_IO_ERROR;
  Fd quarantine(open_directory(bucket.fd, ".deleted"));
  if(quarantine.fd < 0 || fstat(quarantine.fd, &current) != 0 || (current.st_mode & 0077)
      || current.st_uid != geteuid() || fsync(bucket.fd) != 0)
    return ACCOUNT_IO_ERROR;
  char marker[32];
  snprintf(marker, sizeof(marker), ".delete.%s", name);
  if(fstatat(quarantine.fd, name, &current, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
    return ACCOUNT_INVALID;
  const AccountResult intent = write_private(root.fd, marker, true, [&](FILE *fp) {
    fprintf(fp, "Delete 1 %s %s %" PRIu32 " %ju %ju\n", associated ? account.name.c_str() : "-", name, ownership.link,
            static_cast<uintmax_t>(inspected.st_dev), static_cast<uintmax_t>(inspected.st_ino));
  });
  if(intent != ACCOUNT_OK)
  {
    if(intent == ACCOUNT_EXISTS)
      return intent;
    if(fstatat(root.fd, marker, &current, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT)
      return intent; // No marker was published; the primary save is untouched.
    return ACCOUNT_DELETE_PENDING;
  }

  if(linkat(bucket.fd, name, quarantine.fd, name, 0) != 0
     || fstatat(quarantine.fd, name, &current, AT_SYMLINK_NOFOLLOW) != 0 || !same_delete_file(inspected, current)
     || fsync(quarantine.fd) != 0
     || fstatat(bucket.fd, name, &current, AT_SYMLINK_NOFOLLOW) != 0 || !same_delete_file(inspected, current)
     || unlinkat(bucket.fd, name, 0) != 0 || fsync(bucket.fd) != 0)
    return ACCOUNT_DELETE_PENDING;

  account.characters.erase(name);
  if(associated && write_account(directory.fd, account, account.password_hash.c_str(), false) != ACCOUNT_OK)
    return ACCOUNT_DELETE_PENDING;
  char cleanup_name[13];
  strcpy(cleanup_name, name);
  if(!cleanup(cleanup_name))
    return ACCOUNT_DELETE_PENDING;
  if(fstatat(quarantine.fd, name, &current, AT_SYMLINK_NOFOLLOW) != 0 || !same_delete_file(inspected, current)
     || current.st_nlink != 1)
    return ACCOUNT_DELETE_PENDING;
  // Only this terminal stage is recoverable offline. Do not publish it until
  // membership, primary-path removal and all auxiliary updates are durable.
  if(associated && write_private(root.fd, marker, false, [&](FILE *fp) {
    fprintf(fp, "Delete 2 Ready %s %s %" PRIu32 " %s\n", account.name.c_str(), name,
            ownership.link, delete_file_fingerprint(inspected).c_str());
  }) != ACCOUNT_OK)
    return ACCOUNT_DELETE_PENDING;
  if(unlinkat(quarantine.fd, name, 0) != 0 || fsync(quarantine.fd) != 0
     || remove_creation_marker(root.fd, marker) != ACCOUNT_OK)
    return ACCOUNT_DELETE_PENDING;
  return ACCOUNT_OK;
}
}

unsigned char character_deletion_eligible(const char *character);

AccountResult delete_account_character(LOGIN_ACCOUNT_SESSION *session, const char *character, unsigned char (*cleanup)(char *))
{
  char name[13];
  bool permitted = session && canonical_login_character(character, name) && !strcmp(name, session->deletion_target);
  cancel_character_deletion(session);
  if(!permitted || !character_deletion_eligible(name) || refresh_login_account_session(session) != ACCOUNT_OK)
    return ACCOUNT_AUTH_REJECTED;
  return delete_character_record(name, session->account->name.c_str(), cleanup);
}

struct char_data;
unsigned char authorized_offline_destruction(const char_data *actor, const char *name);
AccountResult destroy_validated_offline_account_character(const char_data *actor, const char *character,
                                                          unsigned char (*cleanup)(char *))
{
  char name[13];
  if(!canonical_login_character(character, name) || !authorized_offline_destruction(actor, name))
    return ACCOUNT_AUTH_REJECTED;
  return delete_character_record(name, nullptr, cleanup);
}

AccountResult inspect_login_rename(const char *character, FILE *out)
{
  char old_name[13], marker[64], line[160];
  if(!canonical_login_character(character, old_name)) return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0) return ACCOUNT_IO_ERROR;
  snprintf(marker, sizeof(marker), ".rename.%s", old_name);
  FILE *fp = nullptr;
  AccountResult result = open_private_file(root.fd, marker, fp, sizeof(line));
  if(result != ACCOUNT_OK) return result;
  const bool complete = read_line(fp, line, sizeof(line)) == LINE_OK && getc(fp) == EOF;
  const bool io = ferror(fp);
  if((fclose)(fp) != 0 || io) return ACCOUNT_IO_ERROR;
  char account[33], recorded_old[13], new_name[13], extra[2];
  if(!complete || sscanf(line, "Rename 1 %32s %12s %12s %1s", account, recorded_old, new_name, extra) != 3
     || strcmp(recorded_old, old_name)) return ACCOUNT_INVALID;
  snprintf(marker, sizeof(marker), ".rename-to.%s", new_name);
  struct stat st;
  const bool destination_reserved = fstatat(root.fd, marker, &st, AT_SYMLINK_NOFOLLOW) == 0;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  result = load_login_account(account, raw);
  std::unique_ptr<LOGIN_ACCOUNT_DATA> record(raw);
  if(result != ACCOUNT_OK) return result;
  fprintf(out, "Rename intent: %s -> %s. Destination reservation: %s.\n", old_name, new_name,
          destination_reserved ? "present" : "missing");
  fprintf(out, "Membership: old=%s new=%s.\n", record->characters.count(old_name) ? "present" : "absent",
          record->characters.count(new_name) ? "present" : "absent");
  const char *names[] = {old_name, new_name};
  for(const char *name : names)
  {
    char path[PATH_MAX]; snprintf(path, sizeof(path), "%s%c/%s", PLAYER_DIR, lowercase(name[0]), name);
    if(lstat(path, &st) == 0)
      fprintf(out, "%s player path: regular=%s. Path existence alone is not transaction provenance.\n", name,
              S_ISREG(st.st_mode) ? "yes" : "no");
    else if(errno == ENOENT) fprintf(out, "%s player path: absent.\n", name);
    else return ACCOUNT_IO_ERROR;
  }
  fputs("No changes made. Missing reservations or conflicting membership require stopped-server owner review.\n", out);
  return destination_reserved ? ACCOUNT_OK : ACCOUNT_INVALID;
}

// Caller must hold the installation lock when finalizing. This path must not
// load the world: only a checked receipt after auxiliary cleanup qualifies.
static AccountResult deletion_ready_stage(int root, const char *marker, const char *name,
                                           const char *line, FILE *out, bool finalize)
{
  std::istringstream input(line);
  std::string kind, version, stage, account_name, character, link_text, fingerprint, extra;
  char canonical[LOGIN_ACCOUNT_NAME_MAX + 1];
  uint32_t link, expected, instance;
  if(!(input >> kind >> version >> stage >> account_name >> character >> link_text >> fingerprint)
     || (input >> extra) || kind != "Delete" || version != "2" || stage != "Ready" || character != name
     || !canonical_name(account_name.c_str(), canonical, LOGIN_ACCOUNT_NAME_MAX, false) || account_name != canonical
     || !decimal(link_text.c_str(), ACCOUNT_KEY_MASK, link) || !valid_delete_fingerprint(fingerprint))
    return ACCOUNT_INVALID;
  const char *conflicting[] = {".create.", ".rename.", ".rename-to."};
  struct stat current;
  for(const char *prefix : conflicting)
  {
    char path[32];
    snprintf(path, sizeof(path), "%s%s", prefix, name);
    if(fstatat(root, path, &current, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
      return ACCOUNT_DELETE_PENDING;
  }

  Fd account_dir(account_subdir(root, canonical));
  LOGIN_ACCOUNT_DATA account{};
  if(account_dir.fd < 0 || read_instance(root, instance) != ACCOUNT_OK
     || load_at(account_dir.fd, canonical, account) != ACCOUNT_OK || account.characters.count(name)
     || !calculate_account_link(instance, account.key, name, expected) || expected != link)
    return ACCOUNT_DELETE_PENDING;

  char player_root[] = PLAYER_DIR;
  player_root[sizeof(player_root) - 2] = '\0';
  const char letter[] = {static_cast<char>(lowercase(name[0])), '\0'};
  Fd players(open_directory(AT_FDCWD, player_root));
  if(players.fd < 0) return ACCOUNT_DELETE_PENDING;
  Fd bucket(open_directory(players.fd, letter));
  if(bucket.fd < 0) return ACCOUNT_DELETE_PENDING;
  if(fstatat(bucket.fd, name, &current, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT)
    return ACCOUNT_DELETE_PENDING;
  Fd quarantine(open_directory(bucket.fd, ".deleted"));
  if(quarantine.fd < 0 || fstat(quarantine.fd, &current) != 0 || (current.st_mode & 0077)
     || current.st_uid != geteuid())
    return ACCOUNT_DELETE_PENDING;
  Fd file(openat(quarantine.fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  const bool present = file.fd >= 0;
  if(!present && errno != ENOENT)
    return ACCOUNT_DELETE_PENDING;
  if(present)
  {
    struct stat inspected;
    if(fstat(file.fd, &inspected) != 0 || !S_ISREG(inspected.st_mode) || inspected.st_nlink != 1
       || inspected.st_size > 16 * 1024 * 1024 || fingerprint != delete_file_fingerprint(inspected))
      return ACCOUNT_DELETE_PENDING;
    FILE *fp = fdopen(file.fd, "r");
    if(!fp) return ACCOUNT_DELETE_PENDING;
    file.fd = -1;
    LoginOwnership ownership{};
    const CharacterInspection parsed = inspect_player_sections(fp, name, ownership);
    const int closed = fclose(fp);
    if(closed != 0 || parsed != CHARACTER_ASSOCIATED || account_name != ownership.name || ownership.link != link
       || fstatat(quarantine.fd, name, &current, AT_SYMLINK_NOFOLLOW) != 0
       || !same_delete_file(inspected, current) || current.st_nlink != 1)
      return ACCOUNT_DELETE_PENDING;
  }
  if(!finalize)
  {
    fprintf(out, "Checked completion receipt present; primary path and membership absent; quarantine %s. No changes made.\n",
            present ? "matches receipt" : "already absent");
    return ACCOUNT_OK;
  }
  // Make the receipt durable even if its original publication was uncertain.
  if(fsync(root) != 0 || fsync(account_dir.fd) != 0 || fsync(bucket.fd) != 0
     || (present && unlinkat(quarantine.fd, name, 0) != 0) || fsync(quarantine.fd) != 0
     || remove_creation_marker(root, marker) != ACCOUNT_OK)
    return ACCOUNT_DELETE_PENDING;
  return ACCOUNT_OK;
}

static AccountResult read_deletion_stage(const char *character, FILE *out, bool finalize)
{
  char name[13], marker[32], line[256];
  if(!canonical_login_character(character, name))
    return ACCOUNT_INVALID;
  snprintf(marker, sizeof(marker), ".delete.%s", name);
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  FILE *fp = nullptr;
  AccountResult status = open_private_file(root.fd, marker, fp, sizeof(line));
  if(status != ACCOUNT_OK)
    return status;
  const bool complete = read_line(fp, line, sizeof(line)) == LINE_OK && getc(fp) == EOF;
  const bool io = ferror(fp);
  if(fclose(fp) != 0 || io)
    return ACCOUNT_IO_ERROR;
  if(complete && !strncmp(line, "Delete 2 ", 9))
    return deletion_ready_stage(root.fd, marker, name, line, out, finalize);
  if(finalize)
    return ACCOUNT_INVALID; // Legacy and pre-cleanup intents are not recoverable here.
  char account_name[33], saved_name[13], link[16], device[32], inode[32], extra[2];
  if(!complete || strncmp(line, "Delete 1 ", 9)
     || sscanf(line + 9, "%32s %12s %15s %31s %31s %1s", account_name, saved_name, link, device, inode, extra) != 5
     || strcmp(saved_name, name))
    return ACCOUNT_INVALID;
  if(!strcmp(account_name, "-"))
    fputs("Deletion intent present. Membership: not applicable.\n", out);
  else
  {
    LOGIN_ACCOUNT_DATA *raw = nullptr;
    status = load_login_account(account_name, raw);
    std::unique_ptr<LOGIN_ACCOUNT_DATA> account(raw);
    if(status != ACCOUNT_OK)
      return status;
    fprintf(out, "Deletion intent present. Membership: %s.\n", account->characters.count(name) ? "present" : "absent");
  }
  char player_root[] = PLAYER_DIR;
  player_root[sizeof(player_root) - 2] = '\0';
  const char letter[] = {static_cast<char>(lowercase(name[0])), '\0'};
  Fd players(open_directory(AT_FDCWD, player_root));
  if(players.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd bucket(open_directory(players.fd, letter));
  if(bucket.fd < 0)
    return ACCOUNT_IO_ERROR;
  Fd quarantine(open_directory(bucket.fd, ".deleted"));
  if(quarantine.fd < 0)
    return ACCOUNT_IO_ERROR;
  const int locations[] = {bucket.fd, quarantine.fd};
  const char *const labels[] = {"Primary path", "Quarantine"};
  for(unsigned i = 0; i < 2; ++i)
  {
    struct stat st;
    if(fstatat(locations[i], name, &st, AT_SYMLINK_NOFOLLOW) != 0)
    {
      if(errno != ENOENT)
        return ACCOUNT_IO_ERROR;
      fprintf(out, "%s: absent.\n", labels[i]);
      continue;
    }
    char actual_device[32], actual_inode[32];
    snprintf(actual_device, sizeof(actual_device), "%ju", static_cast<uintmax_t>(st.st_dev));
    snprintf(actual_inode, sizeof(actual_inode), "%ju", static_cast<uintmax_t>(st.st_ino));
    fprintf(out, "%s: %s.\n", labels[i], S_ISREG(st.st_mode) && !strcmp(device, actual_device)
        && !strcmp(inode, actual_inode) ? "present, matches recorded device and inode" : "unexpected entry; do not remove");
  }
  fputs("No changes made. Auxiliary cleanup or durability may be uncertain; leave the reservation for owner review.\n", out);
  return ACCOUNT_OK;
}

AccountResult inspect_login_deletion(const char *character, FILE *out)
{
  return read_deletion_stage(character, out, false);
}

AccountResult finalize_login_deletion_locked(const char *character)
{
  return read_deletion_stage(character, nullptr, true);
}

AccountResult inspect_login_creation(const char *character, const char *player_dir, FILE *out)
{
  char canonical[13], marker[32];
  if(!canonical_login_character(character, canonical) || !creation_marker(canonical, marker))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  FILE *fp = nullptr;
  AccountResult result = open_private_file(root.fd, marker, fp, 80);
  if(result != ACCOUNT_OK)
  {
    if(result == ACCOUNT_NOT_FOUND)
      fputs("No pending creation intent for that name.\n", out);
    return result;
  }
  char line[80];
  const bool complete = read_line(fp, line, sizeof(line)) == LINE_OK && getc(fp) == EOF;
  const bool io = ferror(fp);
  if(fclose(fp) != 0 || io)
    return ACCOUNT_IO_ERROR;
  if(!complete || strncmp(line, "Create ", 7))
    return ACCOUNT_INVALID;
  char *name = line + 7;
  char *separator = strchr(name, ' ');
  char account_name[LOGIN_ACCOUNT_NAME_MAX + 1];
  uint32_t link, instance;
  if(!separator)
    return ACCOUNT_INVALID;
  *separator++ = '\0';
  if(!canonical_name(name, account_name, LOGIN_ACCOUNT_NAME_MAX, false) || strcmp(name, account_name)
      || !decimal(separator, ACCOUNT_KEY_MASK, link))
    return ACCOUNT_INVALID;
  fputs("Creation intent: present (name remains reserved).\n", out);
  result = read_instance(root.fd, instance);
  if(result == ACCOUNT_NOT_FOUND)
    return ACCOUNT_INSTANCE_MISSING;
  if(result != ACCOUNT_OK)
    return result;
  LOGIN_ACCOUNT_DATA *raw = nullptr;
  result = load_login_account(account_name, raw);
  std::unique_ptr<LOGIN_ACCOUNT_DATA> account(raw);
  if(result != ACCOUNT_OK)
  {
    fputs("Membership could not be inspected. Leave the intent in place.\n", out);
    return result;
  }
  fprintf(out, "Membership: %s.\n", account->characters.count(canonical) ? "present" : "absent");
  uint32_t expected;
  if(!calculate_account_link(instance, account->key, canonical, expected) || link != expected)
    return ACCOUNT_INVALID;

  (void)player_dir; // Retained for the existing maintenance caller; use PLAYER_DIR only.
  switch(inspect_character_snapshot(canonical, false))
  {
    case CHARACTER_ABSENT: fputs("Player path: absent.\n", out); break;
    case CHARACTER_ASSOCIATED: fputs("Player file: consistent ownership; transaction provenance unverified.\n", out); break;
    case CHARACTER_UNASSOCIATED: fputs("Player file: structurally recognized but unassociated.\n", out); break;
    case CHARACTER_MEMBERSHIP_ABSENT: fputs("Player file: account membership missing.\n", out); break;
    case CHARACTER_LINK_MISMATCH: fputs("Player file: ownership link mismatch.\n", out); break;
    case CHARACTER_IO: return ACCOUNT_IO_ERROR;
    default:
      fputs("Player file: inspection did not establish identity and ownership.\n", out);
      return ACCOUNT_INVALID;
  }
  fputs("Inspection only. No recovery performed; leave the intent for owner review.\n", out);
  return ACCOUNT_OK;
}

AccountResult begin_login_character_creation(LOGIN_ACCOUNT_SESSION *session, const char *character, LoginOwnership &ownership)
{
  char file[32];
  if(!session || !session->account || ownership.state != LOGIN_UNASSOCIATED || ownership.name_seen || ownership.link_seen
     || !creation_marker(character, file) || !login_character_creation_clear(character))
    return ACCOUNT_INVALID;
  LoginOwnership staged{};
  AccountResult result = prepare_new_character_ownership(session, character, staged);
  if(result != ACCOUNT_OK)
    return result;
  char payload[80];
  if(!creation_payload(staged, payload))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  result = write_private(root.fd, file, true, [&](FILE *fp) { fprintf(fp, "%s\n", payload); });
  if(result == ACCOUNT_OK)
    ownership = staged;
  return result;
}

AccountResult finish_login_character_creation(LOGIN_ACCOUNT_SESSION *session, const char *character, const LoginOwnership &ownership)
{
  char file[32], canonical[13], payload[80];
  if(!creation_marker(character, file) || !canonical_login_character(character, canonical)
     || !creation_payload(ownership, payload))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  uint32_t instance;
  AccountResult result = read_instance(root.fd, instance);
  if(result == ACCOUNT_OK)
    result = check_creation_marker(root.fd, file, payload);
  if(result == ACCOUNT_OK)
    result = refresh_login_account_session(session);
  if(result != ACCOUNT_OK)
    return result;
  LOGIN_ACCOUNT_DATA &account = *session->account;
  uint32_t link;
  if(account.name != ownership.name || !calculate_account_link(instance, account.key, canonical, link) || link != ownership.link)
    return ACCOUNT_INVALID;
  if(!account.characters.insert(canonical).second)
    return ACCOUNT_EXISTS;
  Fd dir(account_subdir(root.fd, account.name.c_str()));
  result = dir.fd >= 0 ? write_account(dir.fd, account, account.password_hash.c_str(), false) : ACCOUNT_IO_ERROR;
  if(result != ACCOUNT_OK)
  {
    account.characters.erase(canonical);
    return result; // Leave the intent for explicit review; never roll back a player file here.
  }
  return remove_creation_marker(root.fd, file);
}

AccountResult cancel_login_character_creation(const char *character, const LoginOwnership &ownership)
{
  char file[32], payload[80];
  if(!creation_marker(character, file) || !creation_payload(ownership, payload))
    return ACCOUNT_INVALID;
  Fd root(open_directory(AT_FDCWD, LOGIN_ACCOUNT_DIR));
  if(root.fd < 0)
    return ACCOUNT_IO_ERROR;
  const AccountResult result = check_creation_marker(root.fd, file, payload);
  return result == ACCOUNT_OK ? remove_creation_marker(root.fd, file) : result;
}

void free_login_account_session(LOGIN_ACCOUNT_SESSION *session)
{
  delete session;
}

void read_login_ownership_record(FILE *fp, LoginOwnership &ownership, unsigned char is_name, unsigned char whole_key)
{
  char line[128];
  LineResult status = read_line(fp, line, sizeof(line));
  unsigned char &seen = is_name ? ownership.name_seen : ownership.link_seen;
  char *value = status == LINE_OK ? line + strspn(line, " \t") : line;
  if(seen || !whole_key || status != LINE_OK || (is_name
       ? !tilde_record(value) || !canonical_name(value, ownership.name, LOGIN_ACCOUNT_NAME_MAX, false)
       : !decimal(value, ACCOUNT_KEY_MASK, ownership.link)))
    ownership.state = LOGIN_OWNERSHIP_INVALID;
  seen = true;
}

void finish_login_ownership(LoginOwnership &ownership, unsigned char complete_player_record)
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
