typedef unsigned char UINT8;
typedef unsigned short UINT16;
typedef unsigned int UINT32;
typedef unsigned long long UINT64;
typedef UINT64 UINTN;
typedef UINT64 EFI_STATUS;
typedef void *EFI_HANDLE;
typedef UINT16 CHAR16;

#define EFI_ERROR(s) ((long long)(s) < 0)
#define TOKEN_MEM_BUS_FREQ_LIMIT 0x34970a3cU
#define PRIORITY_MEDIUM 3
#define LIMIT_DDR6400 3200U
#define LIMIT_DDR7500 3750U
#define LIMIT_DDR8000 4000U

typedef struct {
  UINT32 a;
  UINT16 b, c;
  UINT8 d[8];
} EFI_GUID;

typedef struct {
  UINT16 ScanCode;
  CHAR16 UnicodeChar;
} EFI_INPUT_KEY;

typedef struct SIMPLE_IN {
  void *Reset;
  EFI_STATUS (*ReadKeyStroke)(struct SIMPLE_IN *, EFI_INPUT_KEY *);
  void *WaitForKey;
} SIMPLE_IN;

typedef struct SIMPLE_OUT {
  void *Reset;
  EFI_STATUS (*OutputString)(struct SIMPLE_OUT *, const CHAR16 *);
  void *TestString, *QueryMode, *SetMode, *SetAttribute;
  EFI_STATUS (*ClearScreen)(struct SIMPLE_OUT *);
} SIMPLE_OUT;

typedef struct APCB APCB;
struct APCB {
  UINT64 Version;
  EFI_STATUS (*Flush)(APCB *);
  void *Unused10[13];
  EFI_STATUS (*AcquireMutex)(APCB *);
  EFI_STATUS (*ReleaseMutex)(APCB *);
  void *Unused88[6];
  EFI_STATUS (*GetToken32)(APCB *, UINT8 *, UINT32, UINT32 *);
  EFI_STATUS (*SetToken32)(APCB *, UINT8, UINT32, UINT32);
};

static EFI_GUID ApcbGuid = {0x7189e04e, 0x6284, 0x4953, {0xa5, 0x43, 0xa3, 0x1f, 0x89, 0xa1, 0xa7, 0xbf}};

static SIMPLE_IN *In;
static SIMPLE_OUT *Out;
static void **BS;
static void **RT;

void *memset(void *d, int c, UINTN n) {
  UINT8 *p = d;
  while (n--) *p++ = (UINT8)c;
  return d;
}

void *memcpy(void *d, const void *s, UINTN n) {
  UINT8 *p = d;
  const UINT8 *q = s;
  while (n--) *p++ = *q++;
  return d;
}

static void put(const char *s) {
  CHAR16 b[300];
  int i = 0;
  while (*s && i < 296) {
    if (*s == '\n') b[i++] = '\r';
    b[i++] = (CHAR16)(UINT8)*s++;
  }
  b[i] = 0;
  Out->OutputString(Out, b);
}

static void putu(UINT64 v) {
  char b[24];
  int i = 23;
  b[i] = 0;
  do {
    b[--i] = (char)('0' + v % 10);
    v /= 10;
  } while (v);
  put(b + i);
}

static void puth(UINT64 v) {
  char b[24];
  int i = 23;
  b[i] = 0;
  do {
    b[--i] = "0123456789abcdef"[v & 15];
    v >>= 4;
  } while (v);
  b[--i] = 'x';
  b[--i] = '0';
  put(b + i);
}

static CHAR16 getkey(void) {
#ifdef MOCK_KEYS
  static const char *script = MOCK_KEYS;
  if (*script) {
    put("[key ");
    char b[2] = {*script, 0};
    put(b);
    put("]");
    return (CHAR16)*script++;
  }
#endif
  EFI_INPUT_KEY k;
  UINTN idx;
  EFI_STATUS (*WaitForEvent)(UINTN, void **, UINTN *) = BS[12];
  for (;;) {
    WaitForEvent(1, &In->WaitForKey, &idx);
    if (!EFI_ERROR(In->ReadKeyStroke(In, &k)) && k.UnicodeChar) {
      CHAR16 c = k.UnicodeChar;
      return (c >= 'a' && c <= 'z') ? (CHAR16)(c - 32) : c;
    }
  }
}

static void status(const char *what, EFI_STATUS s) {
  put("  ");
  put(what);
  put(": ");
  if (s == 0) put("OK\n");
  else {
    put("FAILED (");
    puth(s);
    put(")\n");
  }
}

static const UINT8 SigFlush[24] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0xbb, 0x00, 0x00, 0x00, 0x80, 0x48,
                                    0x8d, 0x15, 0x56, 0xe5, 0x00, 0x00, 0x8b, 0xcb, 0xe8, 0xe7, 0x2b, 0x00};
static const UINT8 SigAcquire[24] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0xe8, 0x81, 0x29, 0x00, 0x00, 0xb9,
                                      0x59, 0x03, 0x00, 0x00, 0xff, 0x50, 0x30, 0x84, 0xc0, 0x0f, 0x84, 0xc0};
static const UINT8 SigRelease[24] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0xe8, 0x85, 0x28, 0x00, 0x00, 0xb9,
                                      0x59, 0x03, 0x00, 0x00, 0xff, 0x50, 0x30, 0x84, 0xc0, 0x0f, 0x84, 0xc0};
static const UINT8 SigGet32[24] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89,
                                   0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x30, 0x49, 0x8b, 0xf1, 0x41};
static const UINT8 SigSet32[24] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89,
                                   0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x30, 0x41, 0x8b, 0xf9, 0x41};

static int check_one(const char *name, void *fn, UINT64 base, UINT64 rva, const UINT8 *sig) {
  const UINT8 *p = fn;
  int ok = (UINT64)fn - base == rva;
  for (int i = 0; ok && i < 24; i++) ok = p[i] == sig[i];
  if (!ok) {
    put("  ");
    put(name);
    put(" does not match AmdApcbDxeV3 from BIOS 1.03\n");
  }
  return ok;
}

static int check_build(APCB *a) {
  UINT64 base = (UINT64)a->Flush - 0xb28;
  int ok = check_one("Flush", (void *)a->Flush, base, 0xb28, SigFlush);
  ok &= check_one("AcquireMutex", (void *)a->AcquireMutex, base, 0xef4, SigAcquire);
  ok &= check_one("ReleaseMutex", (void *)a->ReleaseMutex, base, 0xff0, SigRelease);
  ok &= check_one("GetToken32", (void *)a->GetToken32, base, 0x18d4, SigGet32);
  ok &= check_one("SetToken32", (void *)a->SetToken32, base, 0x1a30, SigSet32);
  return ok;
}

static UINT8 show(APCB *a, UINT32 *value) {
  UINT8 prio = 0;
  UINT32 v = 0;
  EFI_STATUS s = a->GetToken32(a, &prio, TOKEN_MEM_BUS_FREQ_LIMIT, &v);
  put("MemBusFrequencyLimit: ");
  if (EFI_ERROR(s)) {
    put("not found (");
    puth(s);
    put(")\n");
    return 0;
  }
  putu(v);
  put(" MHz = DDR");
  putu((UINT64)v * 2);
  put(", priority level ");
  putu(prio);
  if (prio == 6) put(" (Minisforum base config)");
  else if (prio == PRIORITY_MEDIUM) put(" (override at CBS level)");
  else put(" (unexpected level)");
  put("\n");
  if (value) *value = v;
  return prio;
}

static EFI_STATUS write_limit(APCB *a, UINT32 v) {
  EFI_STATUS s = a->AcquireMutex(a);
  status("AcquireMutex", s);
  if (EFI_ERROR(s)) return s;
  s = a->SetToken32(a, PRIORITY_MEDIUM, TOKEN_MEM_BUS_FREQ_LIMIT, v);
  status("SetToken32", s);
  if (!EFI_ERROR(s)) {
    s = a->Flush(a);
    status("Write back to flash", s);
  }
  status("ReleaseMutex", a->ReleaseMutex(a));
  return s;
}

#ifdef MOCK
static UINT32 mock_value = 3200;
static UINT8 mock_prio = 6;
static EFI_STATUS m_flush(APCB *a) { (void)a; put("  [mock] Flush\n"); return 0; }
static EFI_STATUS m_acq(APCB *a) { (void)a; put("  [mock] AcquireMutex\n"); return 0; }
static EFI_STATUS m_rel(APCB *a) { (void)a; put("  [mock] ReleaseMutex\n"); return 0; }
static EFI_STATUS m_get(APCB *a, UINT8 *p, UINT32 t, UINT32 *v) {
  (void)a;
  put("  [mock] GetToken32 token=");
  puth(t);
  put("\n");
  if (!mock_prio) return 0x800000000000000eULL;
  *p = mock_prio;
  *v = mock_value;
  return 0;
}
static EFI_STATUS m_set(APCB *a, UINT8 p, UINT32 t, UINT32 v) {
  (void)a;
  put("  [mock] SetToken32 prio=");
  putu(p);
  put(" token=");
  puth(t);
  put(" value=");
  putu(v);
  put("\n");
  mock_prio = p;
  mock_value = v;
  return 0;
}
static APCB mock = {3, m_flush, {0}, m_acq, m_rel, {0}, m_get, m_set};
#endif

#ifndef MOCK
#define BUILD_CHECK(a) check_build(a)
#else
#define BUILD_CHECK(a) ((void)check_build, put("  [mock] build check skipped\n"), 1)
#endif

EFI_STATUS efi_main(EFI_HANDLE image, void *systab) {
  (void)image;
  UINT8 *st = systab;
  In = *(SIMPLE_IN **)(st + 48);
  Out = *(SIMPLE_OUT **)(st + 64);
  RT = *(void ***)(st + 88);
  BS = *(void ***)(st + 96);
  EFI_STATUS (*SetWatchdogTimer)(UINTN, UINT64, UINTN, CHAR16 *) = BS[32];
  EFI_STATUS (*LocateProtocol)(EFI_GUID *, void *, void **) = BS[40];
  void (*ResetSystem)(UINT32, EFI_STATUS, UINTN, void *) = RT[13];
  SetWatchdogTimer(0, 0, 0, 0);
  Out->ClearScreen(Out);
  put("APCB memory limit tool (Minisforum FPBAA 1.03, Strix Halo)\n\n");
#ifdef MOCK
  {
    EFI_STATUS (*InstallProtocolInterface)(EFI_HANDLE *, EFI_GUID *, UINTN, void *) = BS[16];
    EFI_HANDLE h = 0;
    status("[mock] install fake APCB service", InstallProtocolInterface(&h, &ApcbGuid, 0, &mock));
  }
#endif
  APCB *a = 0;
  EFI_STATUS s = LocateProtocol(&ApcbGuid, 0, (void **)&a);
  if (EFI_ERROR(s) || !a) {
    put("AMD APCB service not found (");
    puth(s);
    put("). Nothing was changed.\n\nPress any key to exit.\n");
    getkey();
    return 0;
  }
  if (a->Version != 3 || !BUILD_CHECK(a)) {
    put("\nThis is not the firmware the tool was written for (APCB service version ");
    puth(a->Version);
    put(").\nNothing was changed.\n\nPress any key to exit.\n");
    getkey();
    return 0;
  }
  for (;;) {
    put("\n");
    UINT8 prio = show(a, 0);
    if (prio && prio < PRIORITY_MEDIUM) {
      put("\nA higher-priority entry exists, so an override at level 3 would have no effect.\n"
          "Writing is disabled. Press any key to exit.\n");
      getkey();
      return 0;
    }
    put("\n  1 = set limit to DDR7500 (3750 MHz)\n");
    put("  2 = restore limit to DDR6400 (3200 MHz)\n");
    put("  3 = set limit to DDR8000 (4000 MHz), only after DDR7500 has proven stable\n");
    put("  R = reboot\n");
    put("  Q = exit without changes\n> ");
    CHAR16 c = getkey();
    put("\n");
    UINT32 v = 0;
    if (c == '1') v = LIMIT_DDR7500;
    else if (c == '2') v = LIMIT_DDR6400;
    else if (c == '3') v = LIMIT_DDR8000;
    else if (c == 'R') {
      ResetSystem(0, 0, 0, 0);
      continue;
    } else if (c == 'Q') return 0;
    if (v != LIMIT_DDR7500 && v != LIMIT_DDR6400 && v != LIMIT_DDR8000) continue;
    put("\nWrite MemBusFrequencyLimit = ");
    putu(v);
    put(" (DDR");
    putu((UINT64)v * 2);
    put(") to the flash chip? Press Y to confirm, any other key to cancel.\n> ");
    if (getkey() != 'Y') {
      put("\nCancelled, nothing written.\n");
      continue;
    }
    put("\n");
    s = write_limit(a, v);
    put(EFI_ERROR(s) ? "\nWrite failed. A reboot discards anything not committed to flash.\n"
                     : "\nDone. Read back:\n");
    if (!EFI_ERROR(s)) {
      UINT32 rb = 0;
      UINT8 rp = show(a, &rb);
      if (rp != PRIORITY_MEDIUM || rb != v) put("WARNING: read-back does not match what was written.\n");
    }
    put("\nThe first boot after a change retrains the RAM and can show a black screen\n"
        "for several minutes. Press R to reboot now, or any key for the menu.\n> ");
    if (getkey() == 'R') ResetSystem(0, 0, 0, 0);
  }
}
