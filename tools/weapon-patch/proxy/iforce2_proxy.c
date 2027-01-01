// A stand-in for IFORCE2.dll that adds rows to the mech lab's weapon table in memory, reads a turret's
// LIMITS / PITCH in aiTurrets.zrd, hides an ECM mech from its enemies' sensors beyond ECM_HIDE metres, reads a
// decimal FLYOUT_HEALTH as a decimal, keeps a shooter's shots off its own shootable ones, and gives the AI, Instant
// Action and the lobby more than 8 skins, and has a skin take critical slots in the mech lab (all five in
// weapon-patch-settings.txt), and fixes the crash on a critical hit after an arm with hand weapons is lost, the one
// when a vehicle fires a laser, the one when a designator beam's sound can't play and a new campaign without a mech,
// reads a loadout weapon's own tech in a mech's file, and plays a sound that names a targeted vehicle, turret or object,
// leaving Mech3.exe untouched on disk. Its exports forward to the renamed original (iforce2_proxy.def). See ../README.md.
//
// It runs before the game's entry point. Whatever goes wrong, it changes nothing, writes why to
// weapon-patch.log beside it (a line each for the weapons, the turrets, ECM, FLYOUT_HEALTH, FLYOUT_IGNORE_OWN,
// MORE_SKINS, SKIN_SLOTS, critical hits, vehicles' lasers, designator beams, new campaigns, loadout weapons and target
// voices), and lets the game run as it is: it never fails the load.
#include <windows.h>

#define IMAGE 0x400000u
#define TABLE 0x5e64f0u
#define ROW 0x18u
#define OLD_ROWS 37u
#define MAX_ROWS 127u  // the count compares are signed imm8
#define MAX_FAMILY 14u
#define MAX_NAME 31u
#define MAX_ROW_FILE 0x10000u
#define MAX_MSG_FILE 0x1000000u

// Each is the instruction's address; `cmp r32, imm8`, its ModRM, then the count.
static const struct { DWORD at; BYTE modrm; } COUNTS[] = {
    {0x44b37b, 0xfd}, {0x45de3b, 0xff}, {0x45deef, 0xff}, {0x470ffe, 0xfe}, {0x484904, 0xf9},
    {0x484924, 0xf9}, {0x484944, 0xf9}, {0x484964, 0xf9}, {0x4b4bfe, 0xfe},
};
#define COUNT_SITES (sizeof COUNTS / sizeof COUNTS[0])

// The address of each disp32 or imm32 that points into the table, with its offset into a row.
static const struct { DWORD at; DWORD offset; } REFS[] = {
    {0x4848b8, 0x00}, {0x48490f, 0x00}, {0x48492f, 0x04}, {0x4853c6, 0x08},
    {0x4848e3, 0x0c}, {0x48494f, 0x10}, {0x48496f, 0x14},
};
#define REF_SITES (sizeof REFS / sizeof REFS[0])
#define END_REF 0x4848cfu  // the name lookup's end: the table's end, not a field
#define SITES (COUNT_SITES + REF_SITES + 1)

// Found by the installer before it removes this file: it removes only what carries this.
static const char MARKER[] = "weapon-patch IFORCE2 proxy";

typedef struct {
  char name[MAX_NAME + 1];
  DWORD family, tech, ammo, label;
} Row;

static char g_dir[MAX_PATH];
static DWORD g_dir_len;

static DWORD str_len(const char* s) {
  DWORD n = 0;
  while (s[n]) n++;
  return n;
}

static BYTE lower(BYTE c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int same_name(const char* a, const char* b) {
  for (; lower(*a) == lower(*b); a++, b++)
    if (!*a) return 1;
  return 0;
}

// The path of a file beside this DLL; 0 when it does not fit.
static int beside(const char* file, char* out, DWORD size) {
  DWORD n = str_len(file), i;
  if (g_dir_len + n + 1 > size) return 0;
  for (i = 0; i < g_dir_len; i++) out[i] = g_dir[i];
  for (i = 0; i <= n; i++) out[g_dir_len + i] = file[i];
  return 1;
}

static char* put_str(char* p, const char* s) {
  while (*s) *p++ = *s++;
  return p;
}

static char* put_num(char* p, DWORD v) {
  char digits[10];
  int n = 0;
  do {
    digits[n++] = '0' + v % 10;
    v /= 10;
  } while (v);
  while (n) *p++ = digits[--n];
  return p;
}

static char g_log[4096];
static DWORD g_log_len;

// A line of this run's log, written by flush_log. Each part's text is short, so every line fits.
static void log_line(const char* what, DWORD number, const char* detail) {
  char* p = g_log + g_log_len;
  if (g_log_len > sizeof g_log - 256) return;
  p = put_str(p, MARKER);
  p = put_str(p, ": ");
  p = put_str(p, what);
  if (number) {
    *p++ = ' ';
    p = put_num(p, number);
  }
  if (detail) {
    p = put_str(p, ": ");
    p = put_str(p, detail);
  }
  *p++ = '\r';
  *p++ = '\n';
  g_log_len = (DWORD)(p - g_log);
}

// The log, in one write. A log that can't be written is not an error.
static void flush_log(void) {
  char path[MAX_PATH];
  HANDLE f;
  DWORD done;
  if (!g_log_len || !beside("weapon-patch.log", path, sizeof path)) return;
  f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE) return;
  WriteFile(f, g_log, g_log_len, &done, NULL);
  CloseHandle(f);
}

// A whole file in pages of its own, with a NUL after it; the caller frees it. NULL when missing or too big.
static BYTE* read_file(const char* path, DWORD limit, DWORD* size) {
  HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  BYTE* data = NULL;
  DWORD high = 0, n, got = 0;
  if (f == INVALID_HANDLE_VALUE) return NULL;
  n = GetFileSize(f, &high);
  if (n != INVALID_FILE_SIZE && !high && n <= limit) {
    data = VirtualAlloc(NULL, n + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (data && (!ReadFile(f, data, n, &got, NULL) || got != n)) {
      VirtualFree(data, 0, MEM_RELEASE);
      data = NULL;
    }
  }
  CloseHandle(f);
  *size = n;
  return data;
}

// ---- the exe ----

static BYTE at8(DWORD va) { return *(const BYTE*)(ULONG_PTR)va; }
static DWORD at32(DWORD va) { return *(const DWORD UNALIGNED*)(ULONG_PTR)va; }

static int bytes_are(DWORD at, const BYTE* bytes, DWORD n) {
  DWORD i;
  for (i = 0; i < n; i++)
    if (at8(at + i) != bytes[i]) return 0;
  return 1;
}

// Mech3.exe 1.2's code at every site, or nothing is touched. Reads stay inside the exe's image.
static int known_exe(void) {
  const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)GetModuleHandleA(NULL);
  const IMAGE_NT_HEADERS32* nt;
  DWORD i;
  if ((ULONG_PTR)dos != IMAGE || dos->e_magic != IMAGE_DOS_SIGNATURE || (DWORD)dos->e_lfanew > 0x1000) return 0;
  nt = (const IMAGE_NT_HEADERS32*)((const BYTE*)dos + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage < TABLE + OLD_ROWS * ROW - IMAGE) return 0;
  for (i = 0; i < COUNT_SITES; i++)
    if (at8(COUNTS[i].at) != 0x83 || at8(COUNTS[i].at + 1) != COUNTS[i].modrm || at8(COUNTS[i].at + 2) != OLD_ROWS)
      return 0;
  for (i = 0; i < REF_SITES; i++)
    if (at32(REFS[i].at) != TABLE + REFS[i].offset) return 0;
  return at32(END_REF) == TABLE + OLD_ROWS * ROW;
}

// A row's name against the game's, which the site check has made safe to read.
static int game_has_name(const char* name) {
  DWORD i;
  for (i = 0; i < OLD_ROWS; i++)
    if (same_name(name, (const char*)(ULONG_PTR)at32(TABLE + i * ROW))) return 1;
  return 0;
}

// ---- the row file, the same grammar as patch_weapons.py ----

// Words on a NUL-ended line, split in place; returns how many, up to max.
static DWORD split(char* p, char** words, DWORD max) {
  DWORD n = 0;
  for (;;) {
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (!*p) return n;
    if (n == max) return max + 1;
    words[n++] = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r') p++;
    if (*p) *p++ = 0;
  }
}

static int same(const char* a, const char* b) {
  for (; *a == *b; a++, b++)
    if (!*a) return 1;
  return 0;
}

// A whole number: decimal, or hex after 0x when hex is allowed. Short, so it can't overflow.
static int number(const char* s, int hex, DWORD* out) {
  DWORD v = 0, n = 0, base = 10;
  if (hex && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) base = 16, s += 2;
  else if (hex && s[0] == '0' && s[1]) return 0;
  for (; *s; s++, n++) {
    DWORD d;
    if (*s >= '0' && *s <= '9') d = *s - '0';
    else if (base == 16 && lower(*s) >= 'a' && lower(*s) <= 'f') d = lower(*s) - 'a' + 10;
    else return 0;
    if (n == 8) return 0;
    v = v * base + d;
  }
  if (!n) return 0;
  *out = v;
  return 1;
}

static const char* parse_row(char** w, Row* row) {
  DWORD i;
  for (i = 0; w[0][i]; i++) {
    BYTE c = (BYTE)w[0][i];
    if (i == MAX_NAME || !((c >= '0' && c <= '9') || (lower(c) >= 'a' && lower(c) <= 'z') || c == '_'))
      return "bad name";
    row->name[i] = c;
  }
  row->name[i] = 0;
  if (!number(w[1], 0, &row->family) || row->family > MAX_FAMILY) return "family is not 0..14";
  if (same(w[2], "none")) row->tech = 0;
  else if (same(w[2], "clan")) row->tech = 1;
  else if (same(w[2], "sphere")) row->tech = 2;
  else if (same(w[2], "both")) row->tech = 3;
  else return "tech is not none, clan, sphere or both";
  if (same(w[3], "yes")) row->ammo = 1;
  else if (same(w[3], "no")) row->ammo = 0;
  else return "ammo is not yes or no";
  if (!number(w[4], 1, &row->label) || !row->label || row->label >= 0x10000) return "label is not a message id";
  return NULL;
}

// The rows of the file's text, which it splits in place. Any bad line refuses the whole file: NULL is good.
static const char* parse_rows(char* text, DWORD size, Row* rows, DWORD* count, DWORD* line) {
  char* p = text;
  char* end = text + size;
  DWORD i;
  for (i = 0; i < size; i++) {
    BYTE c = (BYTE)text[i];
    if (c >= 0x7f || (c < 0x20 && c != '\t' && c != '\r' && c != '\n')) return "a character that is not plain text";
  }
  *count = 0;
  *line = 0;
  while (p < end) {
    char* words[5];
    char* stop = p;
    DWORD n;
    const char* bad;
    (*line)++;
    while (stop < end && *stop != '\n') stop++;
    *stop = 0;  // the buffer has a byte past the file for this
    for (i = 0; p + i < stop; i++)
      if (p[i] == '#') {
        p[i] = 0;
        break;
      }
    n = split(p, words, 5);
    p = stop + 1;
    if (!n) continue;
    if (n != 5) return "wants name family tech ammo label";
    if (*count == MAX_ROWS - OLD_ROWS) return "too many rows, 127 weapons in all";
    bad = parse_row(words, &rows[*count]);
    if (bad) return bad;
    if (game_has_name(rows[*count].name)) return "the table already has that name";
    for (i = 0; i < *count; i++)
      if (same_name(rows[i].name, rows[*count].name)) return "that name is listed twice";
    (*count)++;
  }
  return NULL;
}

// ---- Mech3Msg.dll's message table, read from the file with every offset checked ----

static const BYTE* g_msg;
static DWORD g_msg_size;

static DWORD msg16(DWORD at, int* ok) {
  if (at > g_msg_size || g_msg_size - at < 2) return *ok = 0, 0;
  return *(const WORD UNALIGNED*)(g_msg + at);
}

static DWORD msg32(DWORD at, int* ok) {
  if (at > g_msg_size || g_msg_size - at < 4) return *ok = 0, 0;
  return *(const DWORD UNALIGNED*)(g_msg + at);
}

// The offset of a resource directory's entry for an id, or of its first entry when id is ~0; 0 when none.
static DWORD res_entry(DWORD dir, DWORD id, int* ok) {
  DWORD n = msg16(dir + 12, ok) + msg16(dir + 14, ok), i;
  for (i = 0; i < n && *ok; i++) {
    DWORD e = dir + 16 + i * 8;
    if (id == ~0u || msg32(e, ok) == id) return e;
  }
  return 0;
}

typedef DWORD (*IdOf)(const void* what, DWORD i);

static DWORD row_id(const void* rows, DWORD i) { return ((const Row*)rows)[i].label; }

// Whether the DLL has the message of each of count ids, id(what, i): 1 yes, 0 one is missing (its index in *missing),
// -1 can't read it.
static int check_messages(IdOf id, const void* what, DWORD count, DWORD* missing) {
  int ok = 1;
  DWORD pe = msg32(0x3c, &ok), sections = msg16(pe + 6, &ok), table = pe + 24 + msg16(pe + 20, &ok);
  DWORD i, rva = 0, raw = 0, e, leaf, data, blocks, r;
  for (i = 0; i < sections && ok; i++) {
    DWORD s = table + i * 40;
    if (msg32(s, &ok) == 0x7273722e && msg16(s + 4, &ok) == 0x0063) {  // ".rsrc"
      rva = msg32(s + 12, &ok);
      raw = msg32(s + 20, &ok);
      break;
    }
  }
  if (!raw || !ok) return -1;
  e = res_entry(raw, 11, &ok);  // RT_MESSAGETABLE
  if (!e || !ok) return -1;
  e = res_entry(raw + (msg32(e + 4, &ok) & 0x7fffffff), ~0u, &ok);
  if (!e || !ok) return -1;
  e = res_entry(raw + (msg32(e + 4, &ok) & 0x7fffffff), ~0u, &ok);
  if (!e || !ok) return -1;
  leaf = raw + msg32(e + 4, &ok);
  data = msg32(leaf, &ok) - rva + raw;
  blocks = msg32(data, &ok);
  if (!ok || blocks > 0x10000) return -1;
  for (r = 0; r < count; r++) {
    int found = 0;
    for (i = 0; i < blocks && !found; i++) {
      DWORD lo = msg32(data + 4 + i * 12, &ok), hi = msg32(data + 8 + i * 12, &ok);
      found = id(what, r) >= lo && id(what, r) <= hi;
    }
    if (!ok) return -1;
    if (!found) {
      *missing = r;
      return 0;
    }
  }
  return 1;
}

// ---- the patch ----

// Every write, or none: what it can't protect it puts back. Each site's page protection goes back as it was.
static int write_sites(const DWORD* at, const DWORD* value, const BYTE* size, DWORD n) {
  DWORD i, old_value[SITES];
  for (i = 0; i < n; i++) {
    DWORD prot, unused;
    if (!VirtualProtect((void*)(ULONG_PTR)at[i], size[i], PAGE_EXECUTE_READWRITE, &prot)) break;
    if (size[i] == 1) {
      old_value[i] = at8(at[i]);
      *(BYTE*)(ULONG_PTR)at[i] = (BYTE)value[i];
    } else {
      old_value[i] = at32(at[i]);
      *(DWORD UNALIGNED*)(ULONG_PTR)at[i] = value[i];
    }
    if (!VirtualProtect((void*)(ULONG_PTR)at[i], size[i], prot, &unused)) {
      i++;
      break;
    }
  }
  if (i == n) return 1;
  while (i--) {  // a protection call failed: undo, as far as it lets us
    DWORD prot, unused;
    if (!VirtualProtect((void*)(ULONG_PTR)at[i], size[i], PAGE_EXECUTE_READWRITE, &prot)) continue;
    if (size[i] == 1) *(BYTE*)(ULONG_PTR)at[i] = (BYTE)old_value[i];
    else *(DWORD UNALIGNED*)(ULONG_PTR)at[i] = old_value[i];
    VirtualProtect((void*)(ULONG_PTR)at[i], size[i], prot, &unused);
  }
  return 0;
}

// The game's rows, then the new ones, then their names, in pages made read-only once full.
static BYTE* build_table(const Row* rows, DWORD count) {
  DWORD total = OLD_ROWS + count, size = total * ROW + count * (MAX_NAME + 1), i, prot;
  BYTE* table = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!table) return NULL;
  for (i = 0; i < OLD_ROWS * ROW; i++) table[i] = at8(TABLE + i);
  for (i = 0; i < count; i++) {
    DWORD UNALIGNED* row = (DWORD UNALIGNED*)(table + (OLD_ROWS + i) * ROW);
    char* name = (char*)(table + total * ROW + i * (MAX_NAME + 1));
    DWORD c;
    for (c = 0; (name[c] = rows[i].name[c]); c++) {}
    row[0] = (DWORD)(ULONG_PTR)name;
    row[1] = rows[i].label;
    row[2] = rows[i].family;
    row[3] = OLD_ROWS + i;
    row[4] = rows[i].tech;
    row[5] = rows[i].ammo;
  }
  if (!VirtualProtect(table, size, PAGE_READONLY, &prot)) {
    VirtualFree(table, 0, MEM_RELEASE);
    return NULL;
  }
  return table;
}

static void apply_weapons(void) {
  char path[MAX_PATH];
  BYTE* text = NULL;
  Row* rows = NULL;
  BYTE* msg = NULL;
  BYTE* table;
  DWORD text_size = 0, msg_size = 0, count = 0, line = 0, missing = 0, i, n = 0, total;
  DWORD at[SITES], value[SITES];
  BYTE size[SITES];
  const char* bad;
  int found;

  if (!beside("weapon-rows.txt", path, sizeof path) || !(text = read_file(path, MAX_ROW_FILE, &text_size))) {
    log_line("no changes: no weapon-rows.txt it can read", 0, NULL);
    return;
  }
  rows = VirtualAlloc(NULL, (MAX_ROWS - OLD_ROWS) * sizeof(Row), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!rows) {
    log_line("no changes: out of memory", 0, NULL);
    goto done;
  }
  bad = parse_rows((char*)text, text_size, rows, &count, &line);
  if (bad) {
    log_line("no changes: weapon-rows.txt line", line, bad);
    goto done;
  }
  if (!count) {
    log_line("no changes: weapon-rows.txt has no rows", 0, NULL);
    goto done;
  }
  if (!beside("Mech3Msg.dll", path, sizeof path) || !(msg = read_file(path, MAX_MSG_FILE, &msg_size))) {
    log_line("no changes: can't read Mech3Msg.dll to check the message ids", 0, NULL);
    goto done;
  }
  g_msg = msg;
  g_msg_size = msg_size;
  found = check_messages(row_id, rows, count, &missing);
  if (found < 0) {
    log_line("no changes: can't read Mech3Msg.dll's message table", 0, NULL);
    goto done;
  }
  if (!found) {
    log_line("no changes: Mech3Msg.dll has no message for row", missing + 1, rows[missing].name);
    goto done;
  }
  table = build_table(rows, count);
  if (!table) {
    log_line("no changes: can't make the table", 0, NULL);
    goto done;
  }
  total = OLD_ROWS + count;
  for (i = 0; i < COUNT_SITES; i++) at[n] = COUNTS[i].at + 2, value[n] = total, size[n++] = 1;
  for (i = 0; i < REF_SITES; i++)
    at[n] = REFS[i].at, value[n] = (DWORD)(ULONG_PTR)table + REFS[i].offset, size[n++] = 4;
  at[n] = END_REF, value[n] = (DWORD)(ULONG_PTR)table + total * ROW, size[n++] = 4;
  if (!write_sites(at, value, size, n)) {
    VirtualFree(table, 0, MEM_RELEASE);
    log_line("no changes: can't change the exe's page protection", 0, NULL);
    goto done;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("weapons in the lab:", total, NULL);
done:
  if (text) VirtualFree(text, 0, MEM_RELEASE);
  if (rows) VirtualFree(rows, 0, MEM_RELEASE);
  if (msg) VirtualFree(msg, 0, MEM_RELEASE);
}

// ---- the turrets: LIMITS / PITCH in aiTurrets.zrd (docs/vehicles.md, The turrets) ----

#define TURRET_CALL 0x4a5fa1u   // the constructor 0x4a5c60's `call 0x4a6270`
#define TURRET_SETUP 0x4a6270u  // thiscall (destroy animation, definition), ret 8
#define READER_FIND 0x5569e0u   // fastcall (node, key): the item after key, lists searched depth first
#define READER_VEC2 0x5570d0u   // fastcall (node, key, float[2]), ret 4: false without two items
#define LIMITS_MAKE 0x4a4b30u   // thiscall on turret +0x20c (pitch lo, pitch hi, yaw lo, yaw hi), ret 0x10
#define DEG_TO_RAD 0x5c8860u    // the double YAW's degrees are taken by (0x4a678f)

// Each a byte or a dword the hook relies on, as Mech3.exe 1.2 has it.
static const struct { DWORD at, size, value; } TURRET_SITES[] = {
    {TURRET_CALL, 1, 0xe8}, {TURRET_CALL + 1, 4, TURRET_SETUP - (TURRET_CALL + 5)},
    {0x4a6278, 1, 0x68}, {0x4a6279, 4, 0x5b692b},  // the setup's own exception handler
    {0x4a6bd4, 1, 0xc2}, {0x4a6bd5, 1, 0x08},
    // YAW's path: "LIMITS", "YAW", lea ecx [esi+0x20c], fstp [esi+0x204], fstp [esi+0x208], call 0x4a4b30
    {0x4a674b, 4, 0x5e8474}, {0x4a6767, 4, 0x5e8470}, {0x4a67a9, 4, 0x20c}, {0x4a67c0, 4, 0x204},
    {0x4a67cc, 4, 0x208}, {0x4a67d5, 1, 0xe8}, {0x4a67d6, 4, LIMITS_MAKE - 0x4a67da},
    {READER_FIND, 1, 0x6a}, {READER_FIND + 1, 1, 1}, {READER_FIND + 2, 1, 0xe8}, {READER_FIND + 3, 4, 0x556930 - 0x5569e7},
    {READER_VEC2, 1, 0xe8}, {READER_VEC2 + 1, 4, READER_FIND - 0x5570d5}, {0x5570db, 1, 0xe8},
    {0x5570dc, 4, 0x556c00 - 0x5570e0}, {0x5570e0, 1, 0xc2}, {0x5570e1, 1, 4},
    {LIMITS_MAKE, 1, 0x56}, {LIMITS_MAKE + 1, 1, 0x8b}, {LIMITS_MAKE + 2, 1, 0xf1}, {0x4a4b83, 1, 0xc2},
    {0x4a4b84, 1, 0x10},
    {DEG_TO_RAD, 4, 0xa2529983}, {DEG_TO_RAD + 4, 4, 0x3f91df46},
};
#define TURRET_SITE_COUNT (sizeof TURRET_SITES / sizeof TURRET_SITES[0])

typedef void(__thiscall* SetupFn)(void* turret, void* anim, void* def);
typedef void*(__fastcall* FindFn)(void* node, const char* key);
typedef int(__fastcall* Vec2Fn)(void* node, const char* key, float* out);
typedef void(__thiscall* MakeFn)(void* limits, float lo, float hi, float yaw_lo, float yaw_hi);

static int turret_sites(void) {
  DWORD i;
  for (i = 0; i < TURRET_SITE_COUNT; i++)
    if ((TURRET_SITES[i].size == 1 ? at8(TURRET_SITES[i].at) : at32(TURRET_SITES[i].at)) != TURRET_SITES[i].value)
      return 0;
  return 1;
}

// The setup, then PITCH as 0x4a674a..0x4a67d5 take YAW: degrees (default -90, 90) into the turn limits, with
// the yaw the setup left at +0x204 / +0x208. No PITCH: nothing more.
static void __thiscall turret_setup(BYTE* turret, void* anim, void* def) {
  float pitch[2] = {-90.0f, 90.0f};
  void* limits;
  double rad;
  ((SetupFn)TURRET_SETUP)(turret, anim, def);
  limits = ((FindFn)READER_FIND)(def, "LIMITS");
  if (!limits || !((Vec2Fn)READER_VEC2)(limits, "PITCH", pitch)) return;
  rad = *(const double*)DEG_TO_RAD;
  ((MakeFn)LIMITS_MAKE)(turret + 0x20c, (float)(pitch[0] * rad), (float)(pitch[1] * rad),
                        *(const float*)(turret + 0x204), *(const float*)(turret + 0x208));
}

static void apply_turrets(void) {
  DWORD at = TURRET_CALL + 1, value = (DWORD)(ULONG_PTR)turret_setup - (TURRET_CALL + 5);
  BYTE size = 4;
  if (!turret_sites()) {
    log_line("turrets: no changes: the turret setup differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  if (!write_sites(&at, &value, &size, 1)) {
    log_line("turrets: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("turrets: LIMITS / PITCH in aiTurrets.zrd is read", 0, NULL);
}

// ---- ECM: ECM_HIDE in weapon-patch-settings.txt (docs/ai.md, the sensors) ----

#define CONTACT_MAKE 0x4a9530u  // thiscall on a sensor record (entity, offset, squared distance, in sight), ret 0x10
#define MAX_SETTINGS_FILE 0x10000u
#define MAX_ECM_HIDE 50000u  // the sensors' range in Instant Action

// The five calls that make every sensor contact: 0x4a92c0 both ways, 0x4a9680, 0x4a9980, 0x4a9cf0.
static const DWORD CONTACT_CALLS[] = {0x4a9444u, 0x4a9512u, 0x4a976du, 0x4a9a45u, 0x4a9e55u};
#define CONTACT_CALL_COUNT (sizeof CONTACT_CALLS / sizeof CONTACT_CALLS[0])

// Code the hook relies on, as Mech3.exe 1.2 has it.
static const struct { DWORD at, n; BYTE bytes[20]; } ECM_SITES[] = {
    {CONTACT_MAKE, 3, {0x6a, 0xff, 0x68}},
    {0x4a967d, 3, {0xc2, 0x10, 0x00}},  // its ret 0x10
    {0x4a95d9, 7, {0x8b, 0x03, 0x8b, 0xcb, 0xff, 0x50, 0x2c}},  // the seen one's vehicle: vt+0x2c
    // the observer [record+4], its vt+0x28's team +0xc0, the seen vehicle's enemies +0xc8
    {0x4a960e, 20, {0x8b, 0x4f, 0x04, 0x8b, 0x11, 0xff, 0x52, 0x28, 0x8b, 0x80, 0xc0, 0x00, 0x00, 0x00, 0x8b, 0x8d,
                    0xc8, 0x00, 0x00, 0x00}},
    {0x4a80cf, 3, {0xff, 0x50, 0x50}},                     // a vehicle's mech: vt+0x50 (0x4a7fd0)
    {0x4a8134, 6, {0x8b, 0x98, 0xcc, 0x03, 0x00, 0x00}},  // the mech's ECM count +0x3cc
};
#define ECM_SITE_COUNT (sizeof ECM_SITES / sizeof ECM_SITES[0])

typedef BYTE*(__thiscall* GetFn)(BYTE* self);
typedef void*(__thiscall* ContactFn)(BYTE* record, BYTE* seen, void* offset, DWORD d2, DWORD in_sight);

static float g_ecm_hide2;  // ECM_HIDE squared; the hook is only put in with it set

static BYTE* vcall(BYTE* self, DWORD slot) { return ((GetFn)(*(DWORD**)self)[slot / 4])(self); }

static int ecm_sites(void) {
  DWORD i, j;
  for (i = 0; i < CONTACT_CALL_COUNT; i++)
    if (at8(CONTACT_CALLS[i]) != 0xe8 || at32(CONTACT_CALLS[i] + 1) != CONTACT_MAKE - (CONTACT_CALLS[i] + 5)) return 0;
  for (i = 0; i < ECM_SITE_COUNT; i++)
    for (j = 0; j < ECM_SITES[i].n; j++)
      if (at8(ECM_SITES[i].at + j) != ECM_SITES[i].bytes[j]) return 0;
  return 1;
}

// Whether the seen one is a mech carrying ECM, an enemy of the observer, beyond ECM_HIDE. The same reads as
// 0x4a9530's own (its vehicle, the team test) and 0x4a7fd0's (the mech, its ECM).
static int ecm_hides(BYTE* observer, BYTE* seen, float d2) {
  BYTE *vehicle, *mech, *team;
  if (!(d2 > g_ecm_hide2) || !seen || !observer) return 0;
  vehicle = vcall(seen, 0x2c);
  if (!vehicle) return 0;
  mech = vcall(vehicle, 0x50);
  if (!mech || *(const int*)(mech + 0x3cc) <= 0) return 0;
  team = vcall(observer, 0x28);
  return team && (*(const DWORD*)(vehicle + 0xc8) & *(const DWORD*)(team + 0xc0)) != 0;
}

// No contact, as for one beyond the observer's sensor range; else the game's, the distance's bits passed on.
static void* __thiscall contact_make(BYTE* record, BYTE* seen, void* offset, DWORD d2, DWORD in_sight) {
  union {
    DWORD bits;
    float f;
  } d;
  d.bits = d2;
  if (ecm_hides(*(BYTE**)(record + 4), seen, d.f)) return NULL;
  return ((ContactFn)CONTACT_MAKE)(record, seen, offset, d2, in_sight);
}

#define MIN_SKINS 9u
#define MAX_SKINS 26u      // a new team's letter stops at Z (0x49c4a4), and team bits stay below 32
#define SKIN9_DEFAULT 4087u

// weapon-patch-settings.txt, read once for all: readable 0 when there is none it can read. bad, at line, turns every
// setting off (the file is not plain text); why[k], at why_line[k], turns off only setting k.
enum { SET_ECM, SET_DECIMALS, SET_OWN, SET_SKINS, SET_SLOTS, SET_COUNT };
#define MAX_SKIN_SLOTS 17u  // what any mech has with nothing in it: 78 - 21 fixed - 12 XL - 14 endo steel - 14 ferro
#define MAX_SKIN_KEY 63u
#define MAX_SKIPPED_LOGGED 8u
typedef struct {
  int readable;
  const char* bad;
  const char* why[SET_COUNT];
  DWORD line, why_line[SET_COUNT], skipped, metres, decimals, own, skins, skin9, slots;
  char skin_key[MAX_SKIN_KEY + 1];
} Settings;

// A line whose first word is no setting: skipped, and logged (the first few).
static void skip_line(Settings* st, DWORD line, const char* word) {
  char detail[96];
  char* p = put_str(detail, "not a setting this version knows, skipped: ");
  DWORD i;
  for (i = 0; word[i] && i < 32; i++) *p++ = word[i];
  if (word[i]) p = put_str(p, "...");
  *p = 0;
  if (++st->skipped <= MAX_SKIPPED_LOGGED) log_line("weapon-patch-settings.txt line", line, detail);
}

// One known setting's line: NULL when it is good. A setting already refused stays refused.
static const char* setting_line(Settings* st, DWORD k, char** words, DWORD n) {
  DWORD v = 0, id = SKIN9_DEFAULT;
  if (k == SET_SKINS) {
    if (n < 2 || n > 3) return "wants MORE_SKINS, a number of skins and maybe a message id";
    if (st->skins) return "MORE_SKINS is there twice";
    if (!number(words[1], 0, &v) || v < MIN_SKINS || v > MAX_SKINS) return "MORE_SKINS is not 9 to 26 skins";
    if (n == 3 && (!number(words[2], 0, &id) || !id || id + (v - MIN_SKINS) > 0xffffu))
      return "MORE_SKINS's message id of skin 9's name is not 1 to 65535";
    st->skins = v, st->skin9 = id;
  } else if (k == SET_SLOTS) {
    if (n != 3) return "wants SKIN_SLOTS, a skin's name as the mechs' files have it and a number of slots";
    if (st->slots) return "SKIN_SLOTS is there twice";
    if (str_len(words[1]) > MAX_SKIN_KEY) return "SKIN_SLOTS's skin name is longer than 63 letters";
    if (!number(words[2], 0, &v) || !v || v > MAX_SKIN_SLOTS) return "SKIN_SLOTS is not 1 to 17 slots";
    put_str(st->skin_key, words[1])[0] = 0;
    st->slots = v;
  } else if (k == SET_DECIMALS) {
    if (n != 1) return "wants FLYOUT_HEALTH_DECIMALS alone";
    if (st->decimals) return "FLYOUT_HEALTH_DECIMALS is there twice";
    st->decimals = 1;
  } else if (k == SET_OWN) {
    if (n != 1) return "wants FLYOUT_IGNORE_OWN alone";
    if (st->own) return "FLYOUT_IGNORE_OWN is there twice";
    st->own = 1;
  } else {
    if (n != 2) return "wants ECM_HIDE and a number of metres";
    if (st->metres) return "ECM_HIDE is there twice";
    if (!number(words[1], 0, &v) || !v || v > MAX_ECM_HIDE) return "ECM_HIDE is not 1 to 50000 metres";
    st->metres = v;
  }
  return NULL;
}

// The settings: ECM_HIDE <metres>, FLYOUT_HEALTH_DECIMALS, FLYOUT_IGNORE_OWN, MORE_SKINS <count> [<id>] and
// SKIN_SLOTS <name> <slots> from the text, split in place; a setting is 0 when its line is absent. Returns NULL, or why
// the whole file is refused.
static const char* parse_settings(char* text, DWORD size, Settings* st) {
  static const char* const names[SET_COUNT] = {"ECM_HIDE", "FLYOUT_HEALTH_DECIMALS", "FLYOUT_IGNORE_OWN", "MORE_SKINS",
                                               "SKIN_SLOTS"};
  char* p = text;
  char* end = text + size;
  DWORD i, k;
  for (i = 0; i < size; i++) {
    BYTE c = (BYTE)text[i];
    if (c >= 0x7f || (c < 0x20 && c != '\t' && c != '\r' && c != '\n')) return "a character that is not plain text";
  }
  while (p < end) {
    char* words[3];
    char* stop = p;
    const char* why;
    DWORD n;
    st->line++;
    while (stop < end && *stop != '\n') stop++;
    *stop = 0;  // the buffer has a byte past the file for this
    for (i = 0; p + i < stop; i++)
      if (p[i] == '#') {
        p[i] = 0;
        break;
      }
    n = split(p, words, 3);
    p = stop + 1;
    if (!n) continue;
    for (k = 0; k < SET_COUNT && !same(words[0], names[k]); k++) {
    }
    if (k == SET_COUNT) {
      skip_line(st, st->line, words[0]);
      continue;
    }
    if (st->why[k]) continue;
    if ((why = setting_line(st, k, words, n))) st->why[k] = why, st->why_line[k] = st->line;
  }
  if (st->skipped > MAX_SKIPPED_LOGGED)
    log_line("weapon-patch-settings.txt: more lines that are no setting skipped:", st->skipped - MAX_SKIPPED_LOGGED, NULL);
  return NULL;
}

static void read_settings(Settings* st) {
  char path[MAX_PATH];
  BYTE* text;
  DWORD size = 0, k;
  st->readable = 0, st->bad = NULL, st->line = st->skipped = 0;
  st->metres = st->decimals = st->own = st->skins = st->slots = 0, st->skin9 = SKIN9_DEFAULT;
  for (k = 0; k < SET_COUNT; k++) st->why[k] = NULL, st->why_line[k] = 0;
  if (!beside("weapon-patch-settings.txt", path, sizeof path) || !(text = read_file(path, MAX_SETTINGS_FILE, &size)))
    return;
  st->readable = 1;
  st->bad = parse_settings((char*)text, size, st);
  VirtualFree(text, 0, MEM_RELEASE);
}

// Why setting k is off for a fault in the file (and the line), or NULL.
static const char* refused(const Settings* st, DWORD k, DWORD* line) {
  *line = st->bad ? st->line : st->why_line[k];
  return st->bad ? st->bad : st->why[k];
}

static void apply_ecm(const Settings* st) {
  const char* why;
  DWORD line;
  DWORD metres = st->metres, i, at[CONTACT_CALL_COUNT], value[CONTACT_CALL_COUNT];
  BYTE sizes[CONTACT_CALL_COUNT];
  if (!st->readable) {
    log_line("ECM: as in the original: no weapon-patch-settings.txt it can read", 0, NULL);
    return;
  }
  if ((why = refused(st, SET_ECM, &line))) {
    log_line("ECM: no changes: weapon-patch-settings.txt line", line, why);
    return;
  }
  if (!metres) {
    log_line("ECM: as in the original: no ECM_HIDE line", 0, NULL);
    return;
  }
  if (!ecm_sites()) {
    log_line("ECM: no changes: the sensors differ from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  g_ecm_hide2 = (float)metres * (float)metres;
  for (i = 0; i < CONTACT_CALL_COUNT; i++)
    at[i] = CONTACT_CALLS[i] + 1, value[i] = (DWORD)(ULONG_PTR)contact_make - (CONTACT_CALLS[i] + 5), sizes[i] = 4;
  if (!write_sites(at, value, sizes, CONTACT_CALL_COUNT)) {
    log_line("ECM: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("ECM: a mech carrying ECM is hidden from its enemies beyond ECM_HIDE metres:", metres, NULL);
}


// ---- FLYOUT_HEALTH: FLYOUT_HEALTH_DECIMALS in weapon-patch-settings.txt ----

// The weapon reader (0x583880) loads FLYOUT_HEALTH's value with fild whatever its type, so a decimal's bits are
// taken as a whole number (1.0 is 1,065,353,216). The game's own number reader (0x556a60) checks the type first.
// 0x5842c9's mov eax, [ebx+0x100] and fild [edx+0xc] become a call to flyout_health_load and four nops.
#define FLYOUT_SITE 0x5842c9u

// Code the hook relies on, as Mech3.exe 1.2 has it: the key, the flag, EDX the value's list, the two
// instructions replaced, and the test and store after them.
static const struct { DWORD at, n; BYTE bytes[24]; } FLYOUT_SITES[] = {
    {0x5842ad, 5, {0xba, 0x20, 0x1f, 0x5f, 0x00}},  // mov edx, "FLYOUT_HEALTH"
    {0x5f1f20, 14, {'F', 'L', 'Y', 'O', 'U', 'T', '_', 'H', 'E', 'A', 'L', 'T', 'H', 0}},
    {0x5842bd, 24, {0x8b, 0x4b, 0x6c, 0x83, 0xc9, 0x08, 0x89, 0x4b, 0x6c, 0x8b, 0x50, 0x04, 0x8b, 0x83, 0x00, 0x01,
                    0x00, 0x00, 0xdb, 0x42, 0x0c, 0x85, 0xc0, 0xd9}},
    {0x5842d5, 5, {0x9b, 0x80, 0x00, 0x00, 0x00}},  // fstp [ebx+0x80]
};
#define FLYOUT_SITE_COUNT (sizeof FLYOUT_SITES / sizeof FLYOUT_SITES[0])

// EDX the value's list (its first item at +8: type, +0xc: value), EBX the definition. A float (type 2) is loaded
// as it is, anything else with fild as before; then the mov the call replaced.
__attribute__((naked)) static void flyout_health_load(void) {
  __asm__(
      "cmpl $2, 8(%edx)\n\t"
      "jne 1f\n\t"
      "flds 12(%edx)\n\t"
      "jmp 2f\n"
      "1:\n\t"
      "fildl 12(%edx)\n"
      "2:\n\t"
      "movl 0x100(%ebx), %eax\n\t"
      "ret");
}

static int flyout_sites(void) {
  DWORD i, j;
  for (i = 0; i < FLYOUT_SITE_COUNT; i++)
    for (j = 0; j < FLYOUT_SITES[i].n; j++)
      if (at8(FLYOUT_SITES[i].at + j) != FLYOUT_SITES[i].bytes[j]) return 0;
  return 1;
}

static void apply_flyout(const Settings* st) {
  const char* why;
  DWORD line;
  DWORD at[3], value[3];
  BYTE sizes[3] = {1, 4, 4};
  if (!st->readable) {
    log_line("FLYOUT_HEALTH: as in the original: no weapon-patch-settings.txt it can read", 0, NULL);
    return;
  }
  if ((why = refused(st, SET_DECIMALS, &line))) {
    log_line("FLYOUT_HEALTH: no changes: weapon-patch-settings.txt line", line, why);
    return;
  }
  if (!st->decimals) {
    log_line("FLYOUT_HEALTH: as in the original: no FLYOUT_HEALTH_DECIMALS line", 0, NULL);
    return;
  }
  if (!flyout_sites()) {
    log_line("FLYOUT_HEALTH: no changes: the weapon reader differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  at[0] = FLYOUT_SITE, value[0] = 0xe8;
  at[1] = FLYOUT_SITE + 1, value[1] = (DWORD)(ULONG_PTR)flyout_health_load - (FLYOUT_SITE + 5);
  at[2] = FLYOUT_SITE + 5, value[2] = 0x90909090u;
  if (!write_sites(at, value, sizes, 3)) {
    log_line("FLYOUT_HEALTH: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("FLYOUT_HEALTH: a decimal is read as a decimal (FLYOUT_HEALTH_DECIMALS)", 0, NULL);
}

// ---- FLYOUT_IGNORE_OWN in weapon-patch-settings.txt ----

// A shot with FLYOUT_HEALTH can be hit (0x585681), and before each shot's hit test in the shot frame (0x585710)
// 0x586160 takes out only its shooter and the shot itself. A salvo fires one shot a frame from one muzzle and a
// missile starts at its shooter's speed, so each runs into the one before it. With the line, the frame's two calls
// (0x586160 before the test, 0x5861c0 after) go to own_hide and own_show, which also take out, then put back, every
// other shootable shot of the same shooter. The hit test between them can end shots (an explosion, a shooter killed
// by its own splash), so own_show puts back only shots still in their lists, found by walking them again.
#define SHOT_HIDE 0x586160u  // ECX the definition, EDX the shot
#define SHOT_SHOW 0x5861c0u
#define HIDE_CALL 0x58584eu
#define SHOW_CALL 0x585887u
#define DEFS 0x9a0eacu       // the definitions, DEF_SIZE each, [DEF_COUNT] of them
#define DEF_COUNT 0x9a0ea8u
#define DEF_SIZE 0x1f4u
#define MAX_HIDDEN 1024u
#define MAX_WALK 0x10000u    // shots looked at in one test, at most

// Code the hook relies on, as Mech3.exe 1.2 has it.
static const struct { DWORD at, n; BYTE bytes[24]; } OWN_SITES[] = {
    {0x58584a, 4, {0x8b, 0xd6, 0x8b, 0xcf}},  // mov edx, esi; mov ecx, edi before each call
    {0x585883, 4, {0x8b, 0xd6, 0x8b, 0xcf}},
    {0x585853, 8, {0x8d, 0x5e, 0x54, 0x8b, 0xd6, 0x53, 0x8b, 0xcf}},  // after the hide: EAX, ECX, EDX set anew
    {0x58588c, 5, {0x33, 0xdb, 0x8b, 0x47, 0x6c}},                    // after the show
    {0x585719, 7, {0x8b, 0xf9, 0x33, 0xdb, 0x8b, 0x77, 0x7c}},        // a definition's shots: +0x7c
    {0x585899, 2, {0x8b, 0x36}},                                      // the next: +0
    {0x586198, 3, {0x8b, 0x4e, 0x04}},                                // the shooter: +4
    {0x5861a2, 9, {0xf6, 0x47, 0x6c, 0x08, 0x74, 0x0a, 0x8b, 0x4e, 0x0c}},  // shootable: flag 8 at +0x6c; the node +0xc
    {0x4eb6f6, 9, {0x8b, 0x41, 0x24, 0x85, 0xd2, 0x74, 0x08, 0x0c, 0x10}},  // the node takes hits: bit 0x10 at +0x24
    {0x5823c0, 11, {0xa1, 0xa8, 0x0e, 0x9a, 0x00, 0x8b, 0x0d, 0xac, 0x0e, 0x9a, 0x00}},  // the count, the definitions
    {0x58244e, 3, {0x83, 0x3e, 0x00}},                                // an empty one has no key at +0
    {0x582468, 6, {0x81, 0xc6, 0xf4, 0x01, 0x00, 0x00}},              // DEF_SIZE
};
#define OWN_SITE_COUNT (sizeof OWN_SITES / sizeof OWN_SITES[0])

typedef void(__fastcall* ShotFn)(BYTE* def, BYTE* shot);

static BYTE* g_hidden[MAX_HIDDEN];  // the shots whose nodes were taken out, in the lists' order
static DWORD g_hidden_n;
static void* g_owner;

static int own_sites(void) {
  DWORD i, j;
  if (at8(HIDE_CALL) != 0xe8 || at32(HIDE_CALL + 1) != SHOT_HIDE - (HIDE_CALL + 5) || at8(SHOW_CALL) != 0xe8 ||
      at32(SHOW_CALL + 1) != SHOT_SHOW - (SHOW_CALL + 5))
    return 0;
  for (i = 0; i < OWN_SITE_COUNT; i++)
    for (j = 0; j < OWN_SITES[i].n; j++)
      if (at8(OWN_SITES[i].at + j) != OWN_SITES[i].bytes[j]) return 0;
  return 1;
}

typedef int (*OwnVisit)(BYTE* q, DWORD* flags);

// Every other shot of g_owner's in a list of a weapon with FLYOUT_HEALTH that has a node, MAX_WALK shots looked at
// at most; visit's 0 stops the walk.
static void own_walk(BYTE* shot, OwnVisit visit) {
  BYTE* defs = *(BYTE**)(ULONG_PTR)DEFS;
  DWORD i, count = *(const DWORD*)(ULONG_PTR)DEF_COUNT, walked = 0;
  if (!g_owner || !defs) return;
  for (i = 0; i < count; i++) {
    BYTE* d = defs + i * DEF_SIZE;
    BYTE* q;
    if (!*(const DWORD*)d || !(*(const DWORD*)(d + 0x6c) & 8)) continue;
    for (q = *(BYTE**)(d + 0x7c); q; q = *(BYTE**)q) {
      if (++walked > MAX_WALK) return;
      if (q == shot || *(void**)(q + 4) != g_owner || !*(BYTE**)(q + 0xc)) continue;
      if (!visit(q, (DWORD*)(*(BYTE**)(q + 0xc) + 0x24))) return;
    }
  }
}

static int own_take_out(BYTE* q, DWORD* flags) {
  if (!(*flags & 0x10)) return 1;
  if (g_hidden_n == MAX_HIDDEN) return 0;
  *flags &= ~0x10u;
  g_hidden[g_hidden_n++] = q;
  return 1;
}

// A shot still listed that was taken out gets its node back. The lists keep their order, so the search starts after
// the last one found, and goes round once for one that moved.
static DWORD g_next;
static int own_put_back(BYTE* q, DWORD* flags) {
  DWORD j, k;
  for (k = 0; k < g_hidden_n; k++) {
    j = g_next + k;
    if (j >= g_hidden_n) j -= g_hidden_n;
    if (g_hidden[j] != q) continue;
    *flags |= 0x10u;
    g_hidden[j] = NULL;
    g_next = j + 1;
    break;
  }
  return 1;
}

// The game's, then every other shootable shot of this one's shooter whose node takes hits is taken out.
static void __fastcall own_hide(BYTE* def, BYTE* shot) {
  ((ShotFn)SHOT_HIDE)(def, shot);
  g_hidden_n = 0;
  g_owner = *(void**)(shot + 4);
  own_walk(shot, own_take_out);
}

// Those still listed put back, then the game's.
static void __fastcall own_show(BYTE* def, BYTE* shot) {
  g_next = 0;
  if (g_hidden_n) own_walk(shot, own_put_back);
  g_hidden_n = 0;
  ((ShotFn)SHOT_SHOW)(def, shot);
}

static void apply_own(const Settings* st) {
  const char* why;
  DWORD line;
  DWORD at[2], value[2];
  BYTE sizes[2] = {4, 4};
  if (!st->readable) {
    log_line("FLYOUT_IGNORE_OWN: as in the original: no weapon-patch-settings.txt it can read", 0, NULL);
    return;
  }
  if ((why = refused(st, SET_OWN, &line))) {
    log_line("FLYOUT_IGNORE_OWN: no changes: weapon-patch-settings.txt line", line, why);
    return;
  }
  if (!st->own) {
    log_line("FLYOUT_IGNORE_OWN: as in the original: no FLYOUT_IGNORE_OWN line", 0, NULL);
    return;
  }
  if (!own_sites()) {
    log_line("FLYOUT_IGNORE_OWN: no changes: the shot frame differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  at[0] = HIDE_CALL + 1, value[0] = (DWORD)(ULONG_PTR)own_hide - (HIDE_CALL + 5);
  at[1] = SHOW_CALL + 1, value[1] = (DWORD)(ULONG_PTR)own_show - (SHOW_CALL + 5);
  if (!write_sites(at, value, sizes, 2)) {
    log_line("FLYOUT_IGNORE_OWN: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("FLYOUT_IGNORE_OWN: a shooter's shots don't hit its own shootable shots", 0, NULL);
}

// ---- MORE_SKINS in weapon-patch-settings.txt: more than 8 skins for the AI, Instant Action and the lobby ----

// The exe stops at 8 where the mech lab takes every skin of the mech's file: an aiv skin (0x49fb1c), Instant Action's
// paint (0x49df0b), and the lobby's colours (0x49c3f1), each named by message 0xdd6 + N (README, more skins).
#define SKIN_NAME 0x576040u   // ECX a message id: its text, or NULL when the DLL has none
#define SKIN_FIRST_ID 0xdd7u  // skin 1's name; 2..8 follow

// Code the hook relies on, as Mech3.exe 1.2 has it.
static const struct { DWORD at, n; BYTE bytes[11]; } SKIN_SITES[] = {
    {0x49fb1c, 5, {0x83, 0xf8, 0x08, 0x73, 0x6e}},                                     // cmp eax, 8; jae
    {0x49df0b, 3, {0x83, 0xf8, 0x07}},                                                 // cmp eax, 7
    {0x49df13, 7, {0xc7, 0x45, 0xd0, 0x07, 0x00, 0x00, 0x00}},                         // mov [ebp-0x30], 7
    {0x49df3e, 11, {0x83, 0xc0, 0x07, 0x8b, 0x4f, 0x7c, 0x99, 0x33, 0xc2, 0x2b, 0xc2}},  // the enemies' (p + 7) & 7
    {0x49df49, 10, {0x83, 0xe0, 0x07, 0x33, 0xc2, 0x2b, 0xc2, 0x89, 0x45, 0x9c}},        // ...; mov [ebp-0x64], eax
    {0x49c3f1, 5, {0x83, 0xff, 0x08, 0x7c, 0xc6}},                                     // cmp edi, 8; jl
    {0x498851, 11, {0x81, 0xc1, 0xd6, 0x0d, 0x00, 0x00, 0xe8, 0xe4, 0xd7, 0x0d, 0x00}},  // add ecx, 0xdd6; call
    {0x498e18, 6, {0x8d, 0x8e, 0xd6, 0x0d, 0x00, 0x00}},                               // lea ecx, [esi+0xdd6]
    {0x498e26, 5, {0xe8, 0x15, 0xd2, 0x0d, 0x00}},                                     // call
    {0x49c3d2, 11, {0x8d, 0x8e, 0xd6, 0x0d, 0x00, 0x00, 0xe8, 0x63, 0x9c, 0x0d, 0x00}},  // lea ecx, [esi+0xdd6]; call
};
#define SKIN_SITE_COUNT (sizeof SKIN_SITES / sizeof SKIN_SITES[0])
static const DWORD SKIN_CALLS[] = {0x498857u, 0x498e26u, 0x49c3d8u};  // each call SKIN_NAME with skin N's id
#define SKIN_CALL_COUNT (sizeof SKIN_CALLS / sizeof SKIN_CALLS[0])
#define ENEMY_SITE 0x49df3eu  // Instant Action's enemies: (p + count - 1) mod count for the clamped p, as (p + 7) & 7 at 8
#define ENEMY_LEN 18u
#define SKIN_WRITES (4 + SKIN_CALL_COUNT + 6)

static DWORD g_skin_shift __attribute__((used));  // added to the id of skin 9 and on

// ECX 0xdd6 + N: N 9 and on moved to the line's ids, then the game's.
__attribute__((naked)) static void skin_name(void) {
  __asm__(
      "cmpl $0xddf, %ecx\n\t"
      "jb 1f\n\t"
      "addl _g_skin_shift, %ecx\n"
      "1:\n\t"
      "pushl $0x576040\n\t"
      "ret");
}

static int skin_sites(void) {
  DWORD i, j;
  for (i = 0; i < SKIN_SITE_COUNT; i++)
    for (j = 0; j < SKIN_SITES[i].n; j++)
      if (at8(SKIN_SITES[i].at + j) != SKIN_SITES[i].bytes[j]) return 0;
  return 1;
}

// Skin i + 1's name: the game's eight, then the line's.
static DWORD skin_id(const void* skin9, DWORD i) { return i < 8 ? SKIN_FIRST_ID + i : *(const DWORD*)skin9 + i - 8; }

static void apply_skins(const Settings* st) {
  const char* why;
  DWORD line;
  char path[MAX_PATH];
  BYTE* msg;
  DWORD msg_size = 0, missing = 0, i, n, at[SKIN_WRITES], value[SKIN_WRITES];
  BYTE sizes[SKIN_WRITES] = {1, 1, 4, 1};
  // add eax, count - 1; mov ecx, [edi+0x7c]; cmp eax, count; jl +3; sub eax, count; cdq; nop x3
  BYTE enemy[ENEMY_LEN] = {0x83, 0xc0, 0, 0x8b, 0x4f, 0x7c, 0x83, 0xf8, 0, 0x7c, 0x03, 0x83, 0xe8, 0, 0x99, 0x90, 0x90, 0x90};
  int found;
  if (!st->readable) {
    log_line("MORE_SKINS: as in the original: no weapon-patch-settings.txt it can read", 0, NULL);
    return;
  }
  if ((why = refused(st, SET_SKINS, &line))) {
    log_line("MORE_SKINS: no changes: weapon-patch-settings.txt line", line, why);
    return;
  }
  if (!st->skins) {
    log_line("MORE_SKINS: as in the original: no MORE_SKINS line", 0, NULL);
    return;
  }
  if (!skin_sites()) {
    log_line("MORE_SKINS: no changes: the skin code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  if (!beside("Mech3Msg.dll", path, sizeof path) || !(msg = read_file(path, MAX_MSG_FILE, &msg_size))) {
    log_line("MORE_SKINS: no changes: can't read Mech3Msg.dll to check the skins' names", 0, NULL);
    return;
  }
  g_msg = msg;
  g_msg_size = msg_size;
  found = check_messages(skin_id, &st->skin9, st->skins, &missing);
  VirtualFree(msg, 0, MEM_RELEASE);
  g_msg = NULL;
  if (found < 0) {
    log_line("MORE_SKINS: no changes: can't read Mech3Msg.dll's message table", 0, NULL);
    return;
  }
  if (found == 0) {
    log_line("MORE_SKINS: no changes: Mech3Msg.dll has no name for skin", missing + 1, NULL);
    return;
  }
  g_skin_shift = st->skin9 - (SKIN_FIRST_ID + 8);
  at[0] = 0x49fb1e, value[0] = st->skins;
  at[1] = 0x49df0d, value[1] = st->skins - 1;
  at[2] = 0x49df16, value[2] = st->skins - 1;
  at[3] = 0x49c3f3, value[3] = st->skins;
  for (i = 0; i < SKIN_CALL_COUNT; i++)
    at[4 + i] = SKIN_CALLS[i] + 1, value[4 + i] = (DWORD)(ULONG_PTR)skin_name - (SKIN_CALLS[i] + 5), sizes[4 + i] = 4;
  enemy[2] = (BYTE)(st->skins - 1);
  enemy[8] = enemy[13] = (BYTE)st->skins;
  n = 4 + SKIN_CALL_COUNT;
  for (i = 0; i + 4 <= ENEMY_LEN; i += 4, n++)
    at[n] = ENEMY_SITE + i, value[n] = *(const DWORD UNALIGNED*)(enemy + i), sizes[n] = 4;
  for (; i < ENEMY_LEN; i++, n++) at[n] = ENEMY_SITE + i, value[n] = enemy[i], sizes[n] = 1;
  if (!write_sites(at, value, sizes, n)) {
    log_line("MORE_SKINS: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("MORE_SKINS: skins for the AI, Instant Action and the lobby:", st->skins, NULL);
}

// ---- SKIN_SLOTS in weapon-patch-settings.txt: a skin that takes critical slots in the mech lab ----

// The lab counts a loadout's free slots in 0x425d80, asked by the seven calls below, always for the mech shown. The
// whole lance wears one skin number, lance slot 0's +0x10, each mech from its own file's list (docs/mechlab.md). So: the
// seven calls get the slots less the line's for a mech whose skin of that number has the line's name; the skin list's
// step refuses a skin a mech of the lance has no room for, as 0x457160 does endo steel; and ACCEPT, whose one check is
// 0x44d3a1's call for each mech of the lance, stays off while a mech is over (a full loadout picked after the skin).
#define SLOTS_LEFT 0x425d80u    // thiscall on a loadout: the slots left
#define RECOUNT 0x425bd0u       // thiscall on a loadout: its counts at +0x8c..+0xb0
#define CONFIG_OK 0x4254d0u     // thiscall on a loadout (checksum too), ret 4: al
#define ACCEPT_CALL 0x44d3a1u   // its call in the page refresh
#define SKIN_STEP 0x48b790u     // thiscall on a cycle button (1 or -1), ret 4
#define SKIN_STEP_SLOT 0x5c14ecu  // the skin list's own vtable, +0xa4
#define LAB_REFRESH 0x44cf50u   // thiscall on the lab's screen: the page refresh
#define MECH_DEF 0x4846a0u      // fastcall (mech): its definition, or null
#define MECH_NAME 0x484670u     // fastcall (mech): its name's text
#define TEXT_OF 0x575fb0u       // fastcall (name): its text in Mech3Msg.dll, or the name itself
#define LAB_SLOTS 0x605a2cu     // how many lance slots
#define LAB_SCREEN 0x605a58u
#define LAB_PILOT 0x605a7cu
#define LAB_LOCKED 0x605a84u    // a multiplayer host's lock: no loadout can be changed
#define MESSAGE_AREA 0x1afb0u   // in the screen
#define ELEMENTAL 7             // never checked by CONFIG_OK

static const DWORD SLOT_CALLS[] = {0x44d94eu, 0x453a98u, 0x453c6bu, 0x453f6du, 0x455577u, 0x455c5fu, 0x4571adu};
#define SLOT_CALL_COUNT (sizeof SLOT_CALLS / sizeof SLOT_CALLS[0])

// Code the hooks rely on, as Mech3.exe 1.2 has it.
static const struct { DWORD at, n; BYTE bytes[48]; } SLOT_SITES[] = {
    // the slots left
    {0x425d80, 45, {0x56, 0x57, 0x8b, 0xf9, 0x6a, 0xff, 0xe8, 0x95, 0x00, 0x00, 0x00, 0x8b, 0xcf, 0x8b, 0xf0, 0xe8,
      0xac, 0x00, 0x00, 0x00, 0x8b, 0xcf, 0x2b, 0xf0, 0xe8, 0xe3, 0x00, 0x00, 0x00, 0x8b, 0xcf, 0x2b, 0xf0, 0xe8, 0xba,
      0x00, 0x00, 0x00, 0x2b, 0xf0, 0x5f, 0x8b, 0xc6, 0x5e, 0xc3}},
    // the recount, and its store of the total
    {0x425bd0, 10, {0x53, 0x56, 0x8b, 0xf1, 0x57, 0xb9, 0x02, 0x00, 0x00, 0x00}},
    {0x425d2f, 6, {0x89, 0x8e, 0x8c, 0x00, 0x00, 0x00}},
    // the loadout's check, and the Elemental's pass
    {0x4254d0, 18, {0x57, 0x8b, 0xf9, 0xb1, 0x01, 0x83, 0x7f, 0x14, 0x07, 0x75, 0x06, 0x8a, 0xc1, 0x5f, 0xc2, 0x04,
      0x00, 0x8a}},
    // the refresh's round of the lance, and ACCEPT's check
    {0x44d382, 31, {0x3b, 0x3d, 0x2c, 0x5a, 0x60, 0x00, 0x7d, 0x23, 0xa1, 0x7c, 0x5a, 0x60, 0x00, 0x57, 0x8b, 0x48,
      0x6c, 0x8b, 0x11, 0xff, 0x52, 0x34, 0x8b, 0x48, 0x08, 0x85, 0xc9, 0x74, 0x09, 0x6a, 0x00}},
    {0x44d3a1, 12, {0xe8, 0x2a, 0x81, 0xfd, 0xff, 0x8a, 0xd8, 0x47, 0x84, 0xdb, 0x75, 0xd5}},
    // the skin: lance slot 0's +0x10
    {0x44d022, 3, {0x8b, 0x40, 0x10}},
    // the definition's skins, their list, a skin's text
    {0x44cfe2, 3, {0x8b, 0x7b, 0x1c}},
    {0x44d077, 6, {0x8b, 0x43, 0x04, 0x8b, 0x04, 0xb8}},
    {0x44d085, 2, {0x8b, 0x08}},
    // the skin chosen, set on slot 0
    {0x44b1db, 38, {0x8b, 0x0d, 0x58, 0x5a, 0x60, 0x00, 0x6a, 0x00, 0xe8, 0xb8, 0x34, 0x00, 0x00, 0x85, 0xc0, 0x74,
      0x15, 0x8b, 0x0d, 0x58, 0x5a, 0x60, 0x00, 0x56, 0x6a, 0x00, 0xe8, 0xa6, 0x34, 0x00, 0x00, 0x8b, 0xc8, 0xe8, 0x8f,
      0x79, 0x15, 0x00}},
    {0x5a2b90, 10, {0x8b, 0x44, 0x24, 0x04, 0x89, 0x41, 0x10, 0xc2, 0x04, 0x00}},
    // the skin list's vtable, its step
    {0x44bb23, 6, {0xc7, 0x07, 0x48, 0x14, 0x5c, 0x00}},
    {0x5c14ec, 4, {0x90, 0xb7, 0x48, 0x00}},
    // the step: the number, the count, round the ends or not
    {0x48b790, 48, {0x8b, 0x44, 0x24, 0x04, 0x8b, 0x91, 0x6c, 0x01, 0x00, 0x00, 0x03, 0xd0, 0x56, 0x89, 0x91, 0x6c,
      0x01, 0x00, 0x00, 0x8b, 0xf2, 0x79, 0x2d, 0x8a, 0x81, 0x70, 0x01, 0x00, 0x00, 0x84, 0xc0, 0x74, 0x1f, 0x8b, 0x91,
      0x5c, 0x01, 0x00, 0x00, 0x85, 0xd2, 0x75, 0x06, 0x33, 0xc0, 0x8b, 0xc6, 0xeb}},
    {0x48b7ed, 46, {0x3b, 0xf0, 0x7c, 0x47, 0x8a, 0x81, 0x70, 0x01, 0x00, 0x00, 0x8b, 0x91, 0x5c, 0x01, 0x00, 0x00,
      0x84, 0xc0, 0x74, 0x1d, 0x85, 0xd2, 0x75, 0x08, 0x33, 0xc0, 0x2b, 0xf0, 0x8b, 0xc6, 0xeb, 0x25, 0x8b, 0x81, 0x60,
      0x01, 0x00, 0x00, 0x2b, 0xc2, 0xc1, 0xf8, 0x02, 0x2b, 0xf0, 0x8b}},
    {0x48b832, 23, {0x89, 0x81, 0x6c, 0x01, 0x00, 0x00, 0x8b, 0x81, 0x6c, 0x01, 0x00, 0x00, 0x8b, 0x11, 0x50, 0xff,
      0x92, 0xa0, 0x00, 0x00, 0x00, 0x5e, 0xc2}},
    // the page refresh
    {0x44cf50, 21, {0x56, 0x8b, 0xf1, 0xe8, 0x28, 0x17, 0x00, 0x00, 0x8b, 0x40, 0x08, 0x8b, 0xce, 0x50, 0xe8, 0x0d,
      0x00, 0x00, 0x00, 0x5e, 0xc3}},
    // the shown lance slot
    {0x44e680, 21, {0x8b, 0x0d, 0x7c, 0x5a, 0x60, 0x00, 0xa1, 0x28, 0x5a, 0x60, 0x00, 0x50, 0x8b, 0x49, 0x6c, 0x8b,
      0x11, 0xff, 0x52, 0x34, 0xc3}},
    // lance slot i
    {0x44e6a0, 21, {0xa1, 0x7c, 0x5a, 0x60, 0x00, 0x8b, 0x48, 0x6c, 0x8b, 0x44, 0x24, 0x04, 0x50, 0x8b, 0x11, 0xff,
      0x52, 0x34, 0xc2, 0x04, 0x00}},
    // a mech's definition and its name
    {0x4846a0, 20, {0x33, 0xc0, 0x85, 0xc9, 0x7c, 0x2b, 0x83, 0xf9, 0x13, 0x7d, 0x26, 0x8d, 0x04, 0x49, 0x56, 0x8d,
      0x34, 0x80, 0x8b, 0x04}},
    {0x484670, 31, {0x85, 0xc9, 0x7c, 0x17, 0x83, 0xf9, 0x13, 0x7d, 0x12, 0x8d, 0x04, 0x49, 0x8d, 0x04, 0x80, 0x8b,
      0x0c, 0x85, 0x98, 0x60, 0x5e, 0x00, 0xe9, 0xb5, 0x19, 0x0f, 0x00, 0xb8, 0xc4, 0x6e, 0x5e}},
    // a name's text
    {0x575fb0, 25, {0x56, 0x8b, 0xf1, 0xe8, 0xd8, 0xff, 0xff, 0xff, 0x85, 0xc0, 0x74, 0x09, 0x8b, 0xc8, 0xe8, 0x7d,
      0x00, 0x00, 0x00, 0x5e, 0xc3, 0x8b, 0xc6, 0x5e, 0xc3}},
    // the message line, and how endo steel's refusal says it
    {0x4571cf, 31, {0x8b, 0x0d, 0x58, 0x5a, 0x60, 0x00, 0x57, 0x81, 0xc1, 0xb0, 0xaf, 0x01, 0x00, 0x50, 0x68, 0xd1,
      0x0d, 0x00, 0x00, 0x51, 0x8b, 0x11, 0xff, 0x92, 0x98, 0x00, 0x00, 0x00, 0x83, 0xc4, 0x10}},
    {0x5c17bc, 4, {0x40, 0xe7, 0x44, 0x00}},
    {0x44e740, 48, {0x8b, 0x4c, 0x24, 0x08, 0x8d, 0x44, 0x24, 0x0c, 0x56, 0x8b, 0x74, 0x24, 0x08, 0x50, 0x51, 0x56,
      0xe8, 0xfb, 0x2a, 0x15, 0x00, 0x8b, 0x8e, 0xb0, 0x04, 0x00, 0x00, 0x83, 0xc4, 0x0c, 0x85, 0xc9, 0x74, 0x0c, 0x8b,
      0x96, 0xb4, 0x04, 0x00, 0x00, 0x52, 0xe8, 0x62, 0xfc, 0x11, 0x00, 0x5e, 0xc3}},
    // the lock
    {0x44dc8c, 7, {0xa0, 0x84, 0x5a, 0x60, 0x00, 0x84, 0xc0}},
};
#define SLOT_SITE_COUNT (sizeof SLOT_SITES / sizeof SLOT_SITES[0])

typedef int(__thiscall* IntFn)(BYTE* self);
typedef BYTE*(__thiscall* LanceFn)(BYTE* game, int slot);
typedef DWORD(__thiscall* ConfigOkFn)(BYTE* config, DWORD checksum);
typedef void(__thiscall* StepFn)(BYTE* list, int by);
typedef BYTE*(__fastcall* MechFn)(int mech);
typedef const char*(__fastcall* TextFn)(const char* name);
typedef void(__cdecl* SayFn)(BYTE* area, const char* format, const char* text);

static char g_skin_key[MAX_SKIN_KEY + 1];
static char g_skin_text[256];  // the key's text, asked once: the game's buffers for it go round
static int g_skin_slots;

static BYTE* ptr_at(const BYTE* p, DWORD offset) { return *(BYTE* const*)(p + offset); }
static int int_at(const BYTE* p, DWORD offset) { return *(const int*)(p + offset); }

static char* put_some(char* p, const char* s, DWORD most) {
  while (*s && most--) *p++ = *s++;
  *p = 0;
  return p;
}

// Lance slot i, as 0x44e6a0 gets it.
static BYTE* lance(int i) {
  BYTE* pilot = (BYTE*)(ULONG_PTR)at32(LAB_PILOT);
  BYTE* game = pilot ? ptr_at(pilot, 0x6c) : NULL;
  return game ? ((LanceFn)(*(DWORD**)game)[0x34 / 4])(game, i) : NULL;
}

// Whether a mech's skin of this number is the line's. The reader keeps a skin's text, not its name in the file.
static int wears(int mech, int skin) {
  BYTE *def, *set, *first, *s;
  if (mech == ELEMENTAL || !(def = ((MechFn)MECH_DEF)(mech)) || !(set = ptr_at(def, 0x1c)) || !(first = ptr_at(set, 4)))
    return 0;
  if (skin < 0 || skin >= (ptr_at(set, 8) - first) / 4 || !(s = ptr_at(first, 4 * skin)) || !ptr_at(s, 0)) return 0;
  if (!g_skin_text[0]) put_some(g_skin_text, ((TextFn)TEXT_OF)(g_skin_key), sizeof g_skin_text - 1);
  return same((const char*)ptr_at(s, 0), g_skin_text);
}

static int lance_skin(void) {
  BYTE* first = lance(0);
  return first ? int_at(first, 0x10) : -1;
}

// In the seven calls' place.
static int __fastcall lab_slots_left(BYTE* config) {
  int left = ((IntFn)SLOTS_LEFT)(config);
  return wears(int_at(config, 0x14), lance_skin()) ? left - g_skin_slots : left;
}

// Whether a loadout has no room for the skin, said in the lab's message line as the game says it of endo steel. Its
// counts are made first: only the shown mech's are sure to be.
static int no_room(BYTE* config) {
  char text[256];
  char* p;
  const char* name;
  BYTE* screen = (BYTE*)(ULONG_PTR)at32(LAB_SCREEN);
  int left;
  ((IntFn)RECOUNT)(config);
  left = ((IntFn)SLOTS_LEFT)(config);
  if (left >= g_skin_slots) return 0;
  if (!screen) return 1;
  name = (const char*)((MechFn)MECH_NAME)(int_at(config, 0x14));
  p = put_some(text, name ? name : "", 64);
  p = put_str(p, ": not enough criticals free for ");
  p = put_some(p, g_skin_text, 64);
  p = put_num(put_str(p, " (need "), (DWORD)g_skin_slots);
  p = put_num(put_str(p, ", have "), left > 0 ? (DWORD)left : 0);
  *put_str(p, ")") = 0;
  screen += MESSAGE_AREA;
  ((SayFn)(*(DWORD**)screen)[0x7c / 4])(screen, "%s", text);
  return 1;
}

// In ACCEPT's check: the game's, then the skin's. Not in a locked lab, where nothing could be taken off.
static DWORD __thiscall lab_accept(BYTE* config, DWORD checksum) {
  if (!(BYTE)((ConfigOkFn)CONFIG_OK)(config, checksum)) return 0;
  return at8(LAB_LOCKED) || !wears(int_at(config, 0x14), lance_skin()) || !no_room(config);
}

// The skin list's step. A list with none chosen is being filled by the page refresh: the game's alone. Where the step
// ends is worked out as 0x48b790 does it, round the ends when +0x170 says so. A change of cost redraws the page, as
// endo steel's does, for ACCEPT and the slots.
static void __thiscall skin_step(BYTE* list, int by) {
  int old = int_at(list, 0x16c), skin = old + by, i, config_mech, changed = 0;
  int count = ptr_at(list, 0x15c) ? (int)(ptr_at(list, 0x160) - ptr_at(list, 0x15c)) / 4 : 0;
  BYTE* screen = (BYTE*)(ULONG_PTR)at32(LAB_SCREEN);
  if (old >= 0 && count > 0 && screen) {
    if (skin < 0) skin = list[0x170] ? skin + count : 0;
    else if (skin >= count) skin = list[0x170] ? skin - count : count - 1;
    for (i = 0; i < (int)at32(LAB_SLOTS); i++) {
      BYTE* slot = lance(i);
      BYTE* config = slot ? ptr_at(slot, 8) : NULL;
      if (!config) continue;
      config_mech = int_at(config, 0x14);
      if (wears(config_mech, old) == wears(config_mech, skin)) continue;
      if (!at8(LAB_LOCKED) && wears(config_mech, skin) && no_room(config)) return;
      changed = 1;
    }
  }
  ((StepFn)SKIN_STEP)(list, by);
  if (changed) ((IntFn)LAB_REFRESH)(screen);
}

static int slot_sites(void) {
  DWORD i;
  for (i = 0; i < SLOT_CALL_COUNT; i++)
    if (at8(SLOT_CALLS[i]) != 0xe8 || SLOT_CALLS[i] + 5 + at32(SLOT_CALLS[i] + 1) != SLOTS_LEFT) return 0;
  for (i = 0; i < SLOT_SITE_COUNT; i++)
    if (!bytes_are(SLOT_SITES[i].at, SLOT_SITES[i].bytes, SLOT_SITES[i].n)) return 0;
  return 1;
}

static void apply_slots(const Settings* st) {
  const char* why;
  DWORD line, i, at[SLOT_CALL_COUNT + 2], value[SLOT_CALL_COUNT + 2];
  BYTE sizes[SLOT_CALL_COUNT + 2];
  if (!st->readable) {
    log_line("SKIN_SLOTS: as in the original: no weapon-patch-settings.txt it can read", 0, NULL);
    return;
  }
  if ((why = refused(st, SET_SLOTS, &line))) {
    log_line("SKIN_SLOTS: no changes: weapon-patch-settings.txt line", line, why);
    return;
  }
  if (!st->slots) {
    log_line("SKIN_SLOTS: as in the original: no SKIN_SLOTS line", 0, NULL);
    return;
  }
  if (!slot_sites()) {
    log_line("SKIN_SLOTS: no changes: the mech lab's code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  put_some(g_skin_key, st->skin_key, MAX_SKIN_KEY);
  g_skin_slots = (int)st->slots;
  for (i = 0; i < SLOT_CALL_COUNT; i++)
    at[i] = SLOT_CALLS[i] + 1, value[i] = (DWORD)(ULONG_PTR)lab_slots_left - (SLOT_CALLS[i] + 5), sizes[i] = 4;
  at[i] = ACCEPT_CALL + 1, value[i] = (DWORD)(ULONG_PTR)lab_accept - (ACCEPT_CALL + 5), sizes[i++] = 4;
  at[i] = SKIN_STEP_SLOT, value[i] = (DWORD)(ULONG_PTR)skin_step, sizes[i++] = 4;
  if (!write_sites(at, value, sizes, i)) {
    log_line("SKIN_SLOTS: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("SKIN_SLOTS: free slots a mech in this skin loses in the mech lab:", st->slots, st->skin_key);
}

// ---- the critical-hit crash: Weapons::CriticalPick (0x4b0de0), always on ----

// Arm::destroy (0x466c50) frees the hand while the hand's weapons keep it at +0x24, and the part loop reads that
// part's node before 0x4b0f7d's destroyed test. The new bytes make the same test first (README, the crash fix).
#define CRIT_SITE 0x4b0f5eu
#define CRIT_LEN 31u
#define CRIT_END 0x5c8ff8u  // past the last byte it checks

static const BYTE CRIT_OLD[CRIT_LEN] = {0x83, 0xfb, 0xff, 0x74, 0x18, 0x8b, 0x0e, 0x8b, 0x41, 0x24, 0x8b,
                                        0x40, 0x08, 0x85, 0xc0, 0x74, 0x05, 0x8b, 0x40, 0x28, 0xeb, 0x03,
                                        0x83, 0xc8, 0xff, 0x3b, 0xc3, 0x75, 0x65, 0x8b, 0x0e};
// mov ecx,[esi]; cmp ebx,-1; je 0x4b0f7d; cmp [ecx+0x70],1.0; je 0x4b0fe0; mov eax,[ecx+0x24]; mov eax,[eax+8];
// test eax,eax; je 0x4b0fe0; cmp [eax+0x28],ebx; jne 0x4b0fe0
static const BYTE CRIT_NEW[CRIT_LEN] = {0x8b, 0x0e, 0x83, 0xfb, 0xff, 0x74, 0x18, 0x81, 0x79, 0x70, 0x00,
                                        0x00, 0x80, 0x3f, 0x74, 0x72, 0x8b, 0x41, 0x24, 0x8b, 0x40, 0x08,
                                        0x85, 0xc0, 0x74, 0x68, 0x39, 0x58, 0x28, 0x75, 0x63};

// The code the new bytes jump to or stand in for, as Mech3.exe 1.2 has it.
static const struct { DWORD at, n; BYTE bytes[12]; } CRIT_SITES[] = {
    {0x4b0f7d, 11, {0xe8, 0x8e, 0x20, 0x00, 0x00, 0xd8, 0x1d, 0xf4, 0x8f, 0x5c, 0x00}},  // call 0x4b3010; fcomp [0x5c8ff4]
    {0x4b0fe0, 4, {0x8b, 0x4c, 0x24, 0x18}},                                            // the next weapon
    {0x4b3010, 4, {0xd9, 0x41, 0x70, 0xc3}},                                            // fld [ecx+0x70]; ret
    {0x5c8ff4, 4, {0x00, 0x00, 0x80, 0x3f}},                                            // 1.0
};
#define CRIT_SITE_COUNT (sizeof CRIT_SITES / sizeof CRIT_SITES[0])

// Whether an exe is at 0x400000 with everything below end in its image.
static int image_covers(DWORD end) {
  const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)GetModuleHandleA(NULL);
  const IMAGE_NT_HEADERS32* nt;
  if ((ULONG_PTR)dos != IMAGE || dos->e_magic != IMAGE_DOS_SIGNATURE || (DWORD)dos->e_lfanew > 0x1000) return 0;
  nt = (const IMAGE_NT_HEADERS32*)((const BYTE*)dos + dos->e_lfanew);
  return nt->Signature == IMAGE_NT_SIGNATURE && nt->OptionalHeader.SizeOfImage >= end - IMAGE;
}

static int crit_sites(void) {
  DWORD i, j;
  if (!image_covers(CRIT_END)) return 0;
  for (i = 0; i < CRIT_LEN; i++)
    if (at8(CRIT_SITE + i) != CRIT_OLD[i]) return 0;
  for (i = 0; i < CRIT_SITE_COUNT; i++)
    for (j = 0; j < CRIT_SITES[i].n; j++)
      if (at8(CRIT_SITES[i].at + j) != CRIT_SITES[i].bytes[j]) return 0;
  return 1;
}

static void apply_crit(void) {
  DWORD at[CRIT_LEN], value[CRIT_LEN], i, n = 0;
  BYTE sizes[CRIT_LEN];
  if (!crit_sites()) {
    log_line("critical hits: no changes: the code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  for (i = 0; i + 4 <= CRIT_LEN; i += 4, n++)
    at[n] = CRIT_SITE + i, value[n] = *(const DWORD UNALIGNED*)(CRIT_NEW + i), sizes[n] = 4;
  for (; i < CRIT_LEN; i++, n++) at[n] = CRIT_SITE + i, value[n] = CRIT_NEW[i], sizes[n] = 1;
  if (!write_sites(at, value, sizes, n)) {
    log_line("critical hits: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("critical hits: a destroyed weapon is passed over before its part is read (the crash fix)", 0, NULL);
}

// ---- the crash when a vehicle fires a beam weapon: BeamWeapon's trigger 0x4b3fc0 and update 0x4b4230, always on ----

// Both take the shooter for a mech: the trigger reads its part's +0x49 (in water), the recharge calls its mech's
// vt+0x9c (the heat), each through null for a vehicle (weapon +0x24, manager +0x80). The new bytes test for null first:
// no part, not in water; no mech, on at 0x4b4412, where the exe recharges a mech at or below half heat.
#define BEAM_END 0x5c902cu  // past the last byte it checks

#define SHOT_SITE 0x4b405fu
#define SHOT_LEN 25u
static const BYTE SHOT_OLD[SHOT_LEN] = {0x8b, 0x56, 0x24, 0xc6, 0x44, 0x24, 0x0f, 0x01, 0x8a, 0x42, 0x49, 0x84, 0xc0,
                                        0x74, 0x0a, 0xc7, 0x05, 0xd4, 0x17, 0x9a, 0x00, 0x00, 0x00, 0x00, 0x3f};
// mov ecx,[esi+0x24]; mov [esp+0xf],bl (1 here); jecxz 0x4b4078; cmp byte [ecx+0x49],0; je 0x4b4078;
// mov dword [0x9a17d4],0.5
static const BYTE SHOT_NEW[SHOT_LEN] = {0x8b, 0x4e, 0x24, 0x88, 0x5c, 0x24, 0x0f, 0xe3, 0x10, 0x80, 0x79, 0x49, 0x00,
                                        0x74, 0x0a, 0xc7, 0x05, 0xd4, 0x17, 0x9a, 0x00, 0x00, 0x00, 0x00, 0x3f};

#define HEAT_SITE 0x4b43b1u
#define HEAT_LEN 28u
static const BYTE HEAT_OLD[HEAT_LEN] = {0x8b, 0x86, 0x94, 0x00, 0x00, 0x00, 0x8b, 0x88, 0x80, 0x00,
                                        0x00, 0x00, 0x8b, 0x11, 0xff, 0x92, 0x9c, 0x00, 0x00, 0x00,
                                        0xd9, 0xc0, 0xd8, 0x1d, 0x28, 0x90, 0x5c, 0x00};
// mov eax,[esi+0x94]; mov ecx,[eax+0x80]; jecxz 0x4b4412; mov edx,[ecx]; call [edx+0x9c]; fcom [0x5c9028]
// (for fld st(0); fcomp [0x5c9028])
static const BYTE HEAT_NEW[HEAT_LEN] = {0x8b, 0x86, 0x94, 0x00, 0x00, 0x00, 0x8b, 0x88, 0x80, 0x00,
                                        0x00, 0x00, 0xe3, 0x53, 0x8b, 0x11, 0xff, 0x92, 0x9c, 0x00,
                                        0x00, 0x00, 0xd8, 0x15, 0x28, 0x90, 0x5c, 0x00};

// The code around them the new bytes rely on, as Mech3.exe 1.2 has it.
static const struct { DWORD at, n; BYTE bytes[20]; } BEAM_SITES[] = {
    {0x4b3fcd, 2, {0xb3, 0x01}},                          // the trigger: mov bl,1
    {0x4b4009, 2, {0x32, 0xdb}},                          // xor bl,bl when not charged
    {0x4b402e, 8, {0x84, 0xdb, 0x0f, 0x84, 0xfd, 0x00, 0x00, 0x00}},  // test bl,bl; je the end
    {0x4b4078, 8, {0x8b, 0x4e, 0x58, 0xba, 0x01, 0x00, 0x00, 0x00}},  // mov ecx,[esi+0x58]; mov edx,1
    {0x4b4084, 3, {0x8b, 0x41, 0x04}},                    // mov eax,[ecx+4]
    {0x4b43cd, 7, {0xdf, 0xe0, 0xf6, 0xc4, 0x41, 0x75, 0x3c}},        // fnstsw ax; test ah,0x41; jne 0x4b4410
    // fstp st(0); fld [esp+0x14] (the frame's time); fld [ebx+0x98]; fmul st,st(1)
    {0x4b4410, 14, {0xdd, 0xd8, 0xd9, 0x44, 0x24, 0x14, 0xd9, 0x83, 0x98, 0x00, 0x00, 0x00, 0xd8, 0xc9}},
    {0x4b4423, 8, {0x8b, 0x4e, 0x58, 0xdd, 0xd8, 0x8b, 0x51, 0x04}},  // mov ecx,[esi+0x58]; fstp st(0); mov edx,[ecx+4]
    {0x5c9028, 4, {0x00, 0x00, 0x00, 0x3f}},              // 0.5
};
#define BEAM_SITE_COUNT (sizeof BEAM_SITES / sizeof BEAM_SITES[0])

static int beam_sites(void) {
  DWORD i;
  if (!image_covers(BEAM_END)) return 0;
  if (!bytes_are(SHOT_SITE, SHOT_OLD, SHOT_LEN) || !bytes_are(HEAT_SITE, HEAT_OLD, HEAT_LEN)) return 0;
  for (i = 0; i < BEAM_SITE_COUNT; i++)
    if (!bytes_are(BEAM_SITES[i].at, BEAM_SITES[i].bytes, BEAM_SITES[i].n)) return 0;
  return 1;
}

// SHOT_NEW's six dwords and a byte, HEAT_NEW's seven dwords: fewer than write_sites's SITES.
#define BEAM_WRITES 14u
_Static_assert(BEAM_WRITES <= SITES, "write_sites keeps SITES old values");

static void apply_beam(void) {
  DWORD at[BEAM_WRITES], value[BEAM_WRITES], i, n = 0;
  BYTE sizes[BEAM_WRITES];
  if (!beam_sites()) {
    log_line("vehicles' lasers: no changes: the code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  for (i = 0; i + 4 <= SHOT_LEN; i += 4, n++)
    at[n] = SHOT_SITE + i, value[n] = *(const DWORD UNALIGNED*)(SHOT_NEW + i), sizes[n] = 4;
  at[n] = SHOT_SITE + i, value[n] = SHOT_NEW[i], sizes[n++] = 1;
  for (i = 0; i < HEAT_LEN; i += 4, n++)
    at[n] = HEAT_SITE + i, value[n] = *(const DWORD UNALIGNED*)(HEAT_NEW + i), sizes[n] = 4;
  if (!write_sites(at, value, sizes, n)) {
    log_line("vehicles' lasers: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("vehicles' lasers: a vehicle's laser fires and recharges without a mech's part and heat (the crash fix)", 0, NULL);
}

// ---- the crash when a designator beam's sound can't play: the pitch of a playing sound (0x56f280), always on ----

// A DESIGNATE beam (TAG) sets its FLYOUT sound's pitch at its start and in its frame (0x581272, 0x581ce1, 0x581d9c)
// with whatever 0x56e7e0 gave, null when nothing plays. The new bytes give null the function's own -1 (README).
#define PITCH_SITE 0x56f280u
#define PITCH_LEN 17u
#define PITCH_END 0x56f2a1u  // past the last byte it checks

static const BYTE PITCH_OLD[PITCH_LEN] = {0x8b, 0x41, 0x04, 0x56, 0x85, 0xc0, 0x57, 0x74, 0x08,
                                          0x83, 0xc8, 0xff, 0x5f, 0x5e, 0xc2, 0x04, 0x00};
// push esi; push edi; jecxz 0x56f299; mov eax,[ecx+4]; test eax,eax; jne 0x56f299; nop x6
static const BYTE PITCH_NEW[PITCH_LEN] = {0x56, 0x57, 0xe3, 0x15, 0x8b, 0x41, 0x04, 0x85, 0xc0,
                                          0x75, 0x0e, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
// mov edx,[ecx+0x2c]; cmp [edx],0; je 0x56f2a1; 0x56f299: or eax,-1; pop edi; pop esi; ret 4
static const BYTE PITCH_NEXT[16] = {0x8b, 0x51, 0x2c, 0x83, 0x3a, 0x00, 0x74, 0x08,
                                    0x83, 0xc8, 0xff, 0x5f, 0x5e, 0xc2, 0x04, 0x00};

static void apply_pitch(void) {
  DWORD at[PITCH_LEN], value[PITCH_LEN], i, n = 0;
  BYTE sizes[PITCH_LEN];
  if (!image_covers(PITCH_END) || !bytes_are(PITCH_SITE, PITCH_OLD, PITCH_LEN) ||
      !bytes_are(PITCH_SITE + PITCH_LEN, PITCH_NEXT, sizeof PITCH_NEXT)) {
    log_line("designator beams: no changes: the code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  for (i = 0; i + 4 <= PITCH_LEN; i += 4, n++)
    at[n] = PITCH_SITE + i, value[n] = *(const DWORD UNALIGNED*)(PITCH_NEW + i), sizes[n] = 4;
  at[n] = PITCH_SITE + i, value[n] = PITCH_NEW[i], sizes[n++] = 1;
  if (!write_sites(at, value, sizes, n)) {
    log_line("designator beams: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("designator beams: a TAG-type beam whose sound can't play fires without it (the crash fix)", 0, NULL);
}

// ---- a new campaign without a mech: CampaignGame's constructor (0x4345a0), always on ----

// Operation 1, mission 1's store gets two Bushwackers by their loadout's name, message 0xf20, less one. 0x576040 keeps
// the last 16 texts, and the first use of a mech reads its file, which asks for each skin's and loadout's text: with 16
// or more, the name is written over before it is looked up, the first mech isn't added and none is left ("Failed to
// create player[ notmech ]"). The first call for the name now has the file read before it (docs/pilot.md).
#define CAMPAIGN_CODE 0x4346abu  // mov ecx,0xf20; the call; 0x4733b0(3, name); the same again; 0x472a30(3)
#define CAMPAIGN_LEN 49u
#define CAMPAIGN_CALL 0x4346b0u
#define CAMPAIGN_END 0x576054u   // past the last byte it checks

static const BYTE CAMPAIGN_OLD[CAMPAIGN_LEN] = {
    0xb9, 0x20, 0x0f, 0x00, 0x00, 0xe8, 0x8b, 0x19, 0x14, 0x00, 0x50, 0x6a, 0x03, 0x8b, 0xcf, 0xe8, 0xf1,
    0xec, 0x03, 0x00, 0xb9, 0x20, 0x0f, 0x00, 0x00, 0xe8, 0x77, 0x19, 0x14, 0x00, 0x50, 0x6a, 0x03, 0x8b,
    0xcf, 0xe8, 0xdd, 0xec, 0x03, 0x00, 0x6a, 0x03, 0x8b, 0xcf, 0xe8, 0x54, 0xe3, 0x03, 0x00};

// The functions ours calls, as Mech3.exe 1.2 has them.
static const struct { DWORD at, n; BYTE bytes[36]; } CAMPAIGN_SITES[] = {
    {MECH_DEF, 36, {0x33, 0xc0, 0x85, 0xc9, 0x7c, 0x2b, 0x83, 0xf9, 0x13, 0x7d, 0x26, 0x8d, 0x04, 0x49, 0x56, 0x8d,
            0x34, 0x80, 0x8b, 0x04, 0xb5, 0xb0, 0x60, 0x5e, 0x00, 0x85, 0xc0, 0x75, 0x0c, 0xe8, 0xde, 0x70,
            0xfe, 0xff, 0x89, 0x04}},  // a mech's definition, its file read the first time
    {SKIN_NAME, 20, {0xa1, 0x84, 0xe6, 0x72, 0x00, 0x56, 0x57, 0x33, 0xff, 0x40, 0x51, 0x99, 0x33, 0xc2, 0x68, 0x00,
            0x02, 0x00, 0x00, 0x2b}},  // a message's text
};
#define CAMPAIGN_SITE_COUNT (sizeof CAMPAIGN_SITES / sizeof CAMPAIGN_SITES[0])

// In the call's place, ECX the message's id: the Bushwacker's (mech 3) definition asked for, then the game's.
__attribute__((naked)) static void campaign_name(void) {
  __asm__(
      "pushl %ecx\n\t"
      "movl $3, %ecx\n\t"
      "movl $0x4846a0, %eax\n\t"
      "call *%eax\n\t"
      "popl %ecx\n\t"
      "movl $0x576040, %eax\n\t"
      "jmp *%eax");
}

static int campaign_sites(void) {
  DWORD i;
  if (!image_covers(CAMPAIGN_END) || !bytes_are(CAMPAIGN_CODE, CAMPAIGN_OLD, CAMPAIGN_LEN)) return 0;
  for (i = 0; i < CAMPAIGN_SITE_COUNT; i++)
    if (!bytes_are(CAMPAIGN_SITES[i].at, CAMPAIGN_SITES[i].bytes, CAMPAIGN_SITES[i].n)) return 0;
  return 1;
}

static void apply_campaign(void) {
  const DWORD at = CAMPAIGN_CALL + 1, value = (DWORD)(ULONG_PTR)campaign_name - (CAMPAIGN_CALL + 5);
  const BYTE size = 4;
  if (!campaign_sites()) {
    log_line("new campaigns: no changes: the code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  if (!write_sites(&at, &value, &size, 1)) {
    log_line("new campaigns: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("new campaigns: the first mech's file is read before its loadout's name is asked for (the crash fix)", 0, NULL);
}

// ---- a loadout weapon's own tech: the mech reader's weapons (0x46c6bc), always on ----

// Each weapon of a loadout is made an item whose tech (+0x18) is the mech's. A line with "tech" ( "clan" ) or ( "sphere" )
// beside its group gets that one, if the weapon is made in it; any other keeps the mech's (docs/mechdef-configs.md).
#define LOADOUT_CODE 0x46c90cu   // the line's group, then the item made
#define LOADOUT_LEN 115u
#define LOADOUT_SITE 0x46c970u   // mov dword [eax],0x5c0fc0: EAX the item, [esp+0x1c] the line
#define WEAPON_HAS_TECH 0x484940u  // fastcall (weapon, tech): al; its count and table are the rows' to change
#define LOADOUT_END 0x48495fu    // past the last byte it checks
#define READ_STRING 3u
#define READ_LIST 4u             // [+4]: 8-byte items from 1 on, the first's +4 their count and one

static const BYTE LOADOUT_OLD[LOADOUT_LEN] = {
    0x51, 0x8b, 0x4c, 0x24, 0x20, 0xba, 0xa4, 0x4c, 0x5e, 0x00, 0x89, 0x7c, 0x24, 0x38, 0xe8, 0xc1,
    0xa1, 0x0e, 0x00, 0x8b, 0x44, 0x24, 0x34, 0x48, 0x83, 0xf8, 0x04, 0x89, 0x44, 0x24, 0x34, 0x7e,
    0x0a, 0xc7, 0x44, 0x24, 0x34, 0x04, 0x00, 0x00, 0x00, 0xeb, 0x08, 0x3b, 0xc7, 0x7d, 0x04, 0x89,
    0x7c, 0x24, 0x34, 0x6a, 0x1c, 0xe8, 0xe0, 0xf3, 0x13, 0x00, 0x83, 0xc4, 0x04, 0x3b, 0xc7, 0x74,
    0x2b, 0x8b, 0x54, 0x24, 0x24, 0x8b, 0x4c, 0x24, 0x54, 0x89, 0x78, 0x08, 0xc7, 0x40, 0x04, 0x01,
    0x00, 0x00, 0x00, 0xc7, 0x40, 0x0c, 0xff, 0xff, 0xff, 0xff, 0xc6, 0x40, 0x10, 0x00, 0x89, 0x50,
    0x14, 0x89, 0x48, 0x18, 0xc7, 0x00, 0xc0, 0x0f, 0x5c, 0x00, 0x8b, 0xf8, 0x8b, 0x54, 0x24, 0x34,
    0x89, 0x5f, 0x0c};

static const struct { DWORD at, n; BYTE bytes[12]; } LOADOUT_SITES[] = {
    {WEAPON_HAS_TECH, 6, {0x85, 0xc9, 0x7c, 0x18, 0x83, 0xf9}},
    {WEAPON_HAS_TECH + 7, 8, {0x7d, 0x13, 0x8d, 0x04, 0x49, 0x8b, 0x04, 0xc5}},
    {WEAPON_HAS_TECH + 19, 12, {0x23, 0xc2, 0xf7, 0xd8, 0x1b, 0xc0, 0xf7, 0xd8, 0xc3, 0x32, 0xc0, 0xc3}},
};
#define LOADOUT_SITE_COUNT (sizeof LOADOUT_SITES / sizeof LOADOUT_SITES[0])

typedef BYTE(__fastcall* HasTechFn)(DWORD weapon, DWORD tech);

__attribute__((used)) static void __fastcall line_tech(const DWORD* line, DWORD* item) __asm__("line_tech");
__attribute__((used)) static void __fastcall line_tech(const DWORD* line, DWORD* item) {
  const DWORD *list = (const DWORD*)(ULONG_PTR)line[1], *v;
  DWORD i, tech;
  if (line[0] != READ_LIST || !list) return;
  for (i = 3; i + 1 < list[1]; i++) {  // after the weapon's name and its firepoint
    if (list[2 * i] != READ_STRING || !list[2 * i + 1] || !same((const char*)(ULONG_PTR)list[2 * i + 1], "tech")) continue;
    v = list + 2 * (i + 1);
    if (v[0] == READ_LIST) {
      v = (const DWORD*)(ULONG_PTR)v[1];
      if (!v || v[1] < 2) return;
      v += 2;
    }
    if (v[0] != READ_STRING || !v[1]) return;
    tech = same((const char*)(ULONG_PTR)v[1], "clan") ? 1 : same((const char*)(ULONG_PTR)v[1], "sphere") ? 2 : 0;
    if (tech && ((HasTechFn)WEAPON_HAS_TECH)(item[5], tech)) item[6] = tech;
    return;
  }
}

// In the vtable's place: writes it, then the line's tech. The code after it sets ECX and EDX itself.
__attribute__((naked)) static void loadout_item(void) {
  __asm__(
      "movl $0x5c0fc0, (%eax)\n\t"
      "pushl %eax\n\t"
      "movl %eax, %edx\n\t"
      "movl 0x24(%esp), %ecx\n\t"
      "call line_tech\n\t"
      "popl %eax\n\t"
      "ret");
}

static int loadout_sites(void) {
  DWORD i;
  if (!image_covers(LOADOUT_END) || !bytes_are(LOADOUT_CODE, LOADOUT_OLD, LOADOUT_LEN)) return 0;
  for (i = 0; i < LOADOUT_SITE_COUNT; i++)
    if (!bytes_are(LOADOUT_SITES[i].at, LOADOUT_SITES[i].bytes, LOADOUT_SITES[i].n)) return 0;
  return 1;
}

static void apply_loadout(void) {
  const DWORD rel = (DWORD)(ULONG_PTR)loadout_item - (LOADOUT_SITE + 5);
  const DWORD at[3] = {LOADOUT_SITE, LOADOUT_SITE + 1, LOADOUT_SITE + 5}, value[3] = {0xe8, rel, 0x90};
  const BYTE size[3] = {1, 4, 1};
  if (!loadout_sites()) {
    log_line("loadout weapons: no changes: the code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  if (!write_sites(at, value, size, 3)) {
    log_line("loadout weapons: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("loadout weapons: a line's own tech (\"tech\" \"clan\" or \"sphere\") is read", 0, NULL);
}

// ---- a voice that names a vehicle, a turret or an object as the player targets it (0x41d890), always on ----

// The player's new target plays its mech's sound mech_<name>, and nothing for anything else. The call before that turns
// the HUD's target on: ours runs it, then for a contact that is no mech looks for vehicle_<type>, turret_<name> or
// object_<name> among the loaded sounds and plays it as the mech's (README, The target's voice).
#define TARGET_FN 0x41d890u     // thiscall on the player's mech (contact, flag), ret 8
#define TARGET_FN_LEN 170u
#define TARGET_CALL 0x41d906u   // its call; EDI the player's mech, ESI the contact's mech or null
#define CONTACT_ENTITY 0x4e6fe0u  // thiscall on a contact: its entity or null
#define SOUND_FIND 0x56f6f0u    // fastcall (name): the loaded sound or group, or null
#define SOUND_PLAY 0x4e6d80u    // fastcall (sound, place, volume, 0, -1.0f), ret 0xc
#define TARGET_END 0x56f704u    // past the last byte it checks
#define NODE_NAME 36u           // a node's name, at its start

static const BYTE TARGET_OLD[TARGET_FN_LEN] = {
    0x53, 0x8b, 0x5c, 0x24, 0x0c, 0x56, 0x8b, 0x74, 0x24, 0x0c, 0x57, 0x53, 0x8b, 0xf9, 0x56, 0xe8,
    0x9c, 0x85, 0x0b, 0x00, 0x84, 0xdb, 0x88, 0x44, 0x24, 0x14, 0x0f, 0x85, 0x80, 0x00, 0x00, 0x00,
    0xa1, 0x8c, 0x4c, 0x5f, 0x00, 0x3b, 0x78, 0x64, 0x75, 0x76, 0x8b, 0x8f, 0x84, 0x06, 0x00, 0x00,
    0xe8, 0xdb, 0x31, 0x01, 0x00, 0x85, 0xc0, 0x74, 0x67, 0x85, 0xf6, 0x74, 0x16, 0x8b, 0xce, 0xe8,
    0x0c, 0x97, 0x0c, 0x00, 0x85, 0xc0, 0x74, 0x0b, 0x8b, 0x10, 0x8b, 0xc8, 0xff, 0x52, 0x50, 0x8b,
    0xf0, 0xeb, 0x02, 0x33, 0xf6, 0xa1, 0x8c, 0x4c, 0x5f, 0x00, 0x3b, 0x78, 0x64, 0x75, 0x0d, 0x8b,
    0x8f, 0x84, 0x06, 0x00, 0x00, 0xe8, 0xa6, 0x31, 0x01, 0x00, 0xeb, 0x02, 0x33, 0xc0, 0x6a, 0x01,
    0x8d, 0x88, 0x0c, 0x41, 0x00, 0x00, 0xe8, 0x75, 0x3e, 0x02, 0x00, 0x85, 0xf6, 0x74, 0x21, 0x8b,
    0x8e, 0x84, 0x06, 0x00, 0x00, 0x68, 0x00, 0x00, 0x80, 0xbf, 0x6a, 0x00, 0x6a, 0x00, 0x68, 0x00,
    0x00, 0x80, 0x3f, 0x6a, 0x18, 0xe8, 0x66, 0x50, 0x01, 0x00, 0x89, 0x86, 0x18, 0x06, 0x00, 0x00,
    0x8a, 0x44, 0x24, 0x14, 0x5f, 0x5e, 0x5b, 0xc2, 0x08, 0x00};

// The functions ours calls, and the game's own use of the casts it asks (0x40eaa0), as Mech3.exe 1.2 has them.
static const struct { DWORD at, n; BYTE bytes[20]; } TARGET_SITES[] = {
    {0x441780, 9, {0x8a, 0x44, 0x24, 0x04, 0x56, 0x3c, 0x01, 0x8b, 0xf1}},  // the call's own function, its one argument popped: mov al,[esp+4]; push esi; cmp al,1; mov esi,ecx
    {0x4e6fe0, 16, {0x8b, 0x49, 0x04, 0x85, 0xc9, 0x74, 0x06, 0x8b, 0x01, 0xff, 0x50, 0x2c, 0xc3, 0x33,
            0xc0, 0xc3}},  // a contact's entity
    {0x56f6f0, 20, {0xa1, 0xc4, 0xc2, 0x72, 0x00, 0x56, 0x57, 0x8b, 0xf9, 0x85, 0xc0, 0x74, 0x35, 0x85,
            0xff, 0x74, 0x31, 0x8b, 0x35, 0xac}},  // a sound by its name
    {0x4e6d80, 14, {0x56, 0x8b, 0xf1, 0x33, 0xc0, 0x57, 0x85, 0xf6, 0x8b, 0xfa, 0x74, 0x26, 0xe8, 0x9f}},  // plays one
    {0x4e6db2, 5, {0x5f, 0x5e, 0xc2, 0x0c, 0x00}},  // its end: ret 0xc
    {0x40eaa8, 12, {0x8b, 0x06, 0x8b, 0xce, 0xff, 0x50, 0x48, 0x85, 0xc0, 0x74, 0x0d, 0x50}},  // an entity's casts: a turret
    {0x40eac0, 9, {0x8b, 0x16, 0x8b, 0xce, 0xff, 0x52, 0x40, 0x85, 0xc0}},  // a vehicle or a mech
    {0x40eb50, 12, {0x8b, 0x16, 0x8b, 0xce, 0xff, 0x92, 0xec, 0x00, 0x00, 0x00, 0x85, 0xc0}},  // a vehicle
    {0x40ead8, 9, {0x8b, 0x06, 0x8b, 0xce, 0xff, 0x50, 0x60, 0x85, 0xc0}},  // a target or a trap
    {0x40eba3, 12, {0x8b, 0x16, 0x8b, 0xce, 0xff, 0x92, 0xdc, 0x00, 0x00, 0x00, 0x85, 0xc0}},  // a target
};
#define TARGET_SITE_COUNT (sizeof TARGET_SITES / sizeof TARGET_SITES[0])

typedef BYTE*(__fastcall* SoundFindFn)(const char* name);
typedef void*(__fastcall* SoundPlayFn)(BYTE* sound, void* place, float volume, DWORD zero, float minus_one);

// The entity as the class its vtable's slot casts to, or null.
static BYTE* entity_as(BYTE* entity, DWORD slot) {
  return ((GetFn)at32(at32((DWORD)(ULONG_PTR)entity) + slot))(entity);
}

// The sound of `kind` and a name of n letters; `shorter`: else of the longest start of the name that has one, as
// aiTurrets.zrd's names are the starts of the nodes'.
static BYTE* target_sound(const char* kind, const BYTE* name, DWORD n, int shorter) {
  char text[16 + NODE_NAME];
  DWORD at = 0, i;
  BYTE* sound = NULL;
  while (kind[at]) text[at] = kind[at], at++;
  for (i = 0; i < n; i++) text[at + i] = (char)name[i];
  for (; n && !sound; n = shorter ? n - 1 : 0) {
    text[at + n] = 0;
    sound = ((SoundFindFn)SOUND_FIND)(text);
  }
  return sound;
}

__attribute__((used)) static void target_voice(BYTE* contact) {
  BYTE *entity, *thing, *sound;
  const BYTE* name;
  DWORD n = 0, type = 0;
  if (!contact || !(entity = ((GetFn)CONTACT_ENTITY)(contact))) return;
  name = (const BYTE*)(ULONG_PTR)at32((DWORD)(ULONG_PTR)entity + 4);  // its node
  if (!name) return;
  while (n < NODE_NAME - 1 && name[n]) n++;
  while (type < n && name[type] != '_') type++;  // a vehicle is named <type>_<number>
  if (entity_as(entity, 0x48)) {
    sound = target_sound("turret_", name, n, 1);
  } else if ((thing = entity_as(entity, 0x40)) != NULL) {
    sound = entity_as(thing, 0xec) ? target_sound("vehicle_", name, type, 0) : NULL;
  } else if ((thing = entity_as(entity, 0x60)) != NULL) {
    sound = entity_as(thing, 0xdc) ? target_sound("object_", name, n, 1) : NULL;
  } else {
    return;
  }
  if (sound) ((SoundPlayFn)SOUND_PLAY)(sound, NULL, 1.0f, 0, -1.0f);
}

// In the call's place: the game's function, then the voice unless ESI is a mech. [esp+4] the call's argument; the
// contact is 0x41d890's first, [esp+0x18] here.
__attribute__((naked)) static void target_on(void) {
  __asm__(
      "pushl 4(%esp)\n\t"
      "movl $0x441780, %eax\n\t"
      "call *%eax\n\t"
      "testl %esi, %esi\n\t"
      "jne 1f\n\t"
      "pushl 0x18(%esp)\n\t"
      "call _target_voice\n\t"
      "popl %ecx\n"
      "1:\n\t"
      "ret $4");
}

static int target_sites(void) {
  DWORD i;
  if (!image_covers(TARGET_END) || !bytes_are(TARGET_FN, TARGET_OLD, TARGET_FN_LEN)) return 0;
  for (i = 0; i < TARGET_SITE_COUNT; i++)
    if (!bytes_are(TARGET_SITES[i].at, TARGET_SITES[i].bytes, TARGET_SITES[i].n)) return 0;
  return 1;
}

static void apply_voice(void) {
  const DWORD at = TARGET_CALL + 1, value = (DWORD)(ULONG_PTR)target_on - (TARGET_CALL + 5);
  const BYTE size = 4;
  if (!target_sites()) {
    log_line("target voices: no changes: the code differs from Mech3.exe 1.2's", 0, NULL);
    return;
  }
  if (!write_sites(&at, &value, &size, 1)) {
    log_line("target voices: no changes: can't change the exe's page protection", 0, NULL);
    return;
  }
  FlushInstructionCache(GetCurrentProcess(), NULL, 0);
  log_line("target voices: vehicle_, turret_ and object_ sounds in sounds.zrd are played", 0, NULL);
}

static void apply(void) {
  Settings st;
  if (known_exe()) {
    apply_weapons();
    apply_turrets();
    read_settings(&st);
    apply_ecm(&st);
    apply_flyout(&st);
    apply_own(&st);
    apply_skins(&st);
    apply_slots(&st);
  } else {
    log_line("no changes: not an exe it knows (each patch site differs from Mech3.exe 1.2's)", 0, NULL);
  }
  apply_crit();
  apply_beam();
  apply_pitch();
  apply_campaign();
  apply_loadout();
  apply_voice();
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
  (void)reserved;
  if (reason == DLL_PROCESS_ATTACH) {
    DWORD n = GetModuleFileNameA(self, g_dir, sizeof g_dir);
    if (n && n < sizeof g_dir) {  // else no log path and no row file: nothing happens
      while (n && g_dir[n - 1] != '\\' && g_dir[n - 1] != '/') n--;
      g_dir_len = n;
      g_dir[n] = 0;
      apply();
      flush_log();
    }
  }
  return TRUE;
}
