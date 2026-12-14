#ifndef REBORN_SAVE_PUBLICATION_H
#define REBORN_SAVE_PUBLICATION_H

enum PlayerSaveResult
{
  PLAYER_SAVE_OK, PLAYER_SAVE_SKIPPED, PLAYER_SAVE_FAILED, PLAYER_SAVE_EXISTS,
  PLAYER_SAVE_UNCERTAIN // File was published, but cleanup or directory sync failed.
};

namespace player_publication
{
// Never replace the primary until the complete temporary stream has closed successfully.
template<class Publish>
PlayerSaveResult commit(bool written, bool flushed, bool synced, bool closed, Publish publish)
{
  if(!written || !flushed || !synced || !closed) return PLAYER_SAVE_FAILED;
  return publish();
}
inline PlayerSaveResult finish(PlayerSaveResult result, bool directory_ok)
{
  return result == PLAYER_SAVE_OK && !directory_ok ? PLAYER_SAVE_UNCERTAIN : result;
}
inline const char *description(PlayerSaveResult result)
{
  switch(result)
  {
    case PLAYER_SAVE_OK: return "saved";
    case PLAYER_SAVE_SKIPPED: return "save skipped";
    case PLAYER_SAVE_EXISTS: return "destination already exists";
    case PLAYER_SAVE_UNCERTAIN: return "published; durability uncertain";
    default: return "publication failed";
  }
}
}
#endif
