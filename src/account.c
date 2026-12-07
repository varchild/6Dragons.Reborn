#include "h/account.h"

#include <cerrno>
#include <crypt.h>
#include <cstring>
#include <new>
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
  if(current.key != account.key || current.characters != account.characters || current.password_hash != account.password_hash)
    return ACCOUNT_INVALID;
  return write_account(dir.fd, current, encoded_hash, false);
}

void clear_login_secret(void *storage, size_t size)
{
  volatile unsigned char *bytes = static_cast<volatile unsigned char *>(storage);
  while(size--)
    *bytes++ = 0;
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
  return ownership.state == LOGIN_OWNERSHIP_COMPLETE && ownership.name_seen && ownership.link_seen
      && account.name == ownership.name && canonical_login_character(character, canonical)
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
  return root.fd >= 0 && fstatat(root.fd, file, &st, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT;
}

AccountResult begin_login_character_creation(LOGIN_ACCOUNT_SESSION *session, const char *character, LoginOwnership &ownership)
{
  char file[32];
  if(!creation_marker(character, file))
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
