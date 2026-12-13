#include <cstring>
#include "h/social_limits.h"
#include "h/mud.h"

SOCIALTYPE *xsocial_index[27];

SOCIALTYPE *find_xsocial(const char *name)
{
  if(!VLD_STR(name)) return nullptr;
  for(auto *head : xsocial_index)
    for(auto *entry = head; entry; entry = entry->next)
      if(!str_cmp(name, entry->name)) return entry;
  return nullptr;
}

bool valid_xsocial_name(const char *name)
{
  if(!VLD_STR(name) || !social_text::safe_bytes(name) || strpbrk(name, " \t\r\n$~")
     || !str_cmp(name, "list") || !str_cmp(name, "save") || !str_cmp(name, "/cancel")) return false;
  for(auto *head : social_index)
    for(auto *s = head; s; s = s->next)
      if(!str_cmp(name, s->name)) return false;
  for(auto *head : command_hash)
    for(auto *cmd = head; cmd; cmd = cmd->next)
      if(!str_cmp(name, cmd->name)) return false;
  return true;
}

static bool direct_player(CHAR_DATA *ch)
{
  return ch && !IS_NPC(ch) && ch->pcdata && ch->desc && ch->desc->character == ch
      && ch->desc->connected == CON_PLAYING && !ch->desc->original && !ch->desc->staff_switch
      && !ch->switched && !ch->redirect && !IS_PUPPET(ch) && !IS_AFFECTED(ch, AFF_CHARM);
}

static bool eligible(CHAR_DATA *ch)
{
  if(!direct_player(ch) || !ch->in_room || ch->desc->snoop_by || ch->morph || !IS_AWAKE(ch)
     || ch->position == POS_MEDITATING || xIS_SET(ch->act, PLR_NO_EMOTE) || xIS_SET(ch->act, PLR_NO_TELL)
     || xIS_SET(ch->act, PLR_SILENCE) || IS_SET(ch->in_room->room_flags, ROOM_SILENCE)
     || IS_SET(ch->pcdata->flags, PCFLAG_UNAUTHED)) return false;
  // calculate_age has a fallback of 100 for invalid ages. Reject unknown birth data first.
  const int64_t years = static_cast<int64_t>(time_info.year) - ch->pcdata->year;
  return ch->pcdata->year > 0 && years >= 2 && years <= SHRT_MAX - 111 && ch->pcdata->month >= 0
      && ch->pcdata->month < sysdata.monthsperyear && ch->pcdata->day >= 0
      && ch->pcdata->day < sysdata.dayspermonth && calculate_age(ch) >= 18;
}

static CHAR_DATA *partner(CHAR_DATA *ch, const char *name)
{
  for(auto *other = ch->in_room->first_person; other; other = other->next_in_room)
  {
    if(other == ch || !eligible(other) || !other->desc->xsocial_session) continue;
    if(name ? str_cmp(other->name, name) : other->desc->xsocial_session != ch->desc->xsocial_partner) continue;
    if(can_see(ch, other) && can_see(other, ch) && !is_ignoring(other, ch) && !is_ignoring(ch, other)) return other;
  }
  return nullptr;
}

void xsocial_command(CHAR_DATA *ch, char *argument, bool editor)
{
  if(!direct_player(ch) || invocation_is_forwarded()) return;
  auto *d = ch->desc;
  if(!editor && (!str_cmp(argument, "off") || !str_cmp(argument, "revoke")))
  {
    d->xsocial_session = d->xsocial_partner = 0;
    send_to_char("Private participation disabled.\r\n", ch);
    return;
  }
  if(!eligible(ch)) { send_to_char("Private socials unavailable.\r\n", ch); return; }
  d->private_output = true;
  if(editor)
  {
    if(get_trust(ch) >= LEVEL_IMMORTAL) edit_social(ch, argument, true);
    return;
  }
  if(!str_cmp(argument, "on"))
  {
    static uint64_t sequence;
    if(!d->xsocial_session && sequence != UINT64_MAX) d->xsocial_session = ++sequence;
    send_to_char("Session enabled. Each participant must allow the other by exact name.\r\n", ch);
    return;
  }
  if(!d->xsocial_session) { send_to_char("Use xsocials on to opt in.\r\n", ch); return; }
  char op[MIL], key[MIL], who[MIL];
  argument = one_argument(argument, op);
  argument = one_argument(argument, key);
  argument = one_argument(argument, who);
  if(!str_cmp(op, "list"))
  {
    send_to_char("Private socials:\r\n", ch);
    for(auto *head : xsocial_index)
      for(auto *s = head; s; s = s->next) ch_printf(ch, "%s\r\n", s->name);
    return;
  }
  if(!str_cmp(op, "allow") && *key && !*who)
  {
    auto *other = partner(ch, key);
    if(!other) { send_to_char("Partner unavailable.\r\n", ch); return; }
    d->xsocial_partner = other->desc->xsocial_session;
    send_to_char("Authorization set for this session only.\r\n", ch);
    return;
  }
  if(str_cmp(op, "use") || !*key || *argument)
  {
    send_to_char("xsocials list | allow <player> | use <name> [player] | revoke | off\r\n", ch);
    return;
  }
  auto *s = find_xsocial(key);
  auto *other = partner(ch, nullptr);
  if(!s || !other || !social_text::mutually_allowed(d->xsocial_session, d->xsocial_partner,
        other->desc->xsocial_session, other->desc->xsocial_partner))
  {
    send_to_char("Social or mutual authorization unavailable.\r\n", ch);
    return;
  }
  const bool self = *who && !str_cmp(who, ch->name);
  if(*who && !self && str_cmp(who, other->name)) { send_to_char("Partner unavailable.\r\n", ch); return; }
  const auto messages = social_text::private_messages(*s, *who != '\0', self);
  if(!VLD_STR(messages.actor)) { send_to_char("That context is unavailable.\r\n", ch); return; }
  auto *target = !*who ? nullptr : self ? ch : other;
  private_social(messages.actor, ch, ch, target);
  if(VLD_STR(messages.partner)) private_social(messages.partner, other, ch, target);
}
