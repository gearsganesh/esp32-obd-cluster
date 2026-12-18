#include "obd_parse.h"
#include <string.h>
#include <ctype.h>

static bool contains(const char* hay, const char* needle) { return strstr(hay, needle) != nullptr; }

ElmErr elm_classify_error(const char* r) {
  if (contains(r, "NO DATA")) return ElmErr::NO_DATA;
  if (contains(r, "UNABLE TO CONNECT") || contains(r, "NO ECU")) return ElmErr::NO_ECU;
  if (contains(r, "CAN ERROR") || contains(r, "BUS ERROR") || contains(r, "BUS BUSY") ||
      contains(r, "FB ERROR") || contains(r, "DATA ERROR") || contains(r, "<RX ERROR") ||
      (contains(r, "BUS INIT") && contains(r, "ERROR")))
    return ElmErr::BUS_ERROR;
  if (contains(r, "BUFFER FULL")) return ElmErr::BUFFER_FULL;
  if (contains(r, "STOPPED")) return ElmErr::STOPPED;
  if (r[0] == '?' || contains(r, "\n?")) return ElmErr::UNKNOWN_CMD;
  return ElmErr::OK;
}

static int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  c = (char)toupper((unsigned char)c);
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Strips spaces into `dst`. Returns length.
static int compact(const char* src, int n, char* dst, int max) {
  int k = 0;
  for (int i = 0; i < n && k < max - 1; ++i)
    if (src[i] != ' ' && src[i] != '\t') dst[k++] = src[i];
  dst[k] = 0;
  return k;
}

static bool all_hex(const char* s, int n) {
  if (n == 0) return false;
  for (int i = 0; i < n; ++i) if (hexval(s[i]) < 0) return false;
  return true;
}

static void append_hex(ObdMessage& m, const char* s, int n) {
  for (int i = 0; i + 1 < n && m.len < sizeof(m.data); i += 2)
    m.data[m.len++] = (uint8_t)(hexval(s[i]) << 4 | hexval(s[i + 1]));
}

int elm_split_messages(const char* resp, ObdMessage* out, int maxOut) {
  int count = 0;
  bool inMulti = false;
  const char* p = resp;
  char line[160];

  while (*p) {
    const char* e = p;
    while (*e && *e != '\r' && *e != '\n') ++e;
    int n = compact(p, (int)(e - p), line, sizeof(line));
    p = *e ? e + 1 : e;
    if (n == 0) continue;

    // ISO-TP multi-frame line "N:xxxx" (N = 0..F)
    if (n >= 2 && line[1] == ':' && hexval(line[0]) >= 0) {
      const char* hex = line + 2;
      int hn = n - 2;
      if (!all_hex(hex, hn)) continue;
      if (line[0] == '0' || !inMulti) {
        if (count >= maxOut) break;
        out[count].len = 0;
        ++count;
        inMulti = true;
      }
      append_hex(out[count - 1], hex, hn);
      continue;
    }
    if (!all_hex(line, n)) { inMulti = false; continue; }   // SEARCHING..., text
    if (n <= 3 && (n & 1)) { inMulti = false; continue; }    // ISO-TP length header "014"
    if (n & 1) { inMulti = false; continue; }
    inMulti = false;
    if (count >= maxOut) break;
    out[count].len = 0;
    append_hex(out[count], line, n);
    ++count;
  }
  return count;
}

int obd_extract_pid(const char* resp, uint8_t mode, uint8_t pid, uint8_t* out, int maxOut) {
  ElmErr e = elm_classify_error(resp);
  if (e != ElmErr::OK) return (int)e;
  ObdMessage msgs[6];
  int n = elm_split_messages(resp, msgs, 6);
  for (int i = 0; i < n; ++i) {
    const ObdMessage& m = msgs[i];
    for (int j = 0; j + 1 < m.len; ++j) {
      if (m.data[j] == (uint8_t)(0x40 + mode) && m.data[j + 1] == pid) {
        int k = 0;
        for (int b = j + 2; b < m.len && k < maxOut; ++b) out[k++] = m.data[b];
        return k;
      }
    }
  }
  return (int)ElmErr::PARSE;
}

void obd_format_dtc(uint8_t a, uint8_t b, char* o) {
  static const char sys[4] = {'P', 'C', 'B', 'U'};
  static const char hx[] = "0123456789ABCDEF";
  o[0] = sys[a >> 6];
  o[1] = hx[(a >> 4) & 0x3];
  o[2] = hx[a & 0xF];
  o[3] = hx[b >> 4];
  o[4] = hx[b & 0xF];
  o[5] = 0;
}

int obd_parse_dtcs(const char* resp, uint8_t responseMode, bool isCan, char (*codes)[6], int maxCodes) {
  if (elm_classify_error(resp) != ElmErr::OK) return 0;
  ObdMessage msgs[8];
  int n = elm_split_messages(resp, msgs, 8);
  int count = 0;
  for (int i = 0; i < n; ++i) {
    const ObdMessage& m = msgs[i];
    if (m.len < 1 || m.data[0] != responseMode) continue;
    int start = isCan ? 2 : 1;  // CAN responses carry a DTC count byte
    for (int j = start; j + 1 < m.len; j += 2) {
      uint8_t a = m.data[j], b = m.data[j + 1];
      if (!a && !b) continue;
      char code[6];
      obd_format_dtc(a, b, code);
      bool dup = false;
      for (int k = 0; k < count; ++k) if (!strcmp(codes[k], code)) dup = true;
      if (!dup && count < maxCodes) strcpy(codes[count++], code);
    }
  }
  return count;
}

bool obd_parse_vin(const char* resp, bool isCan, char* vin) {
  if (elm_classify_error(resp) != ElmErr::OK) return false;
  ObdMessage msgs[8];
  int n = elm_split_messages(resp, msgs, 8);
  char buf[40];
  int k = 0;
  for (int i = 0; i < n; ++i) {
    const ObdMessage& m = msgs[i];
    if (m.len < 3 || m.data[0] != 0x49 || m.data[1] != 0x02) continue;
    // CAN: 49 02 01 <17 bytes>; legacy: 49 02 <seq> <4 bytes> per line
    for (int j = 3; j < m.len && k < (int)sizeof(buf) - 1; ++j) buf[k++] = (char)m.data[j];
    if (isCan) break;
  }
  // Drop padding / leading zeros and keep the last 17 printable chars.
  char clean[40];
  int c = 0;
  for (int i = 0; i < k; ++i)
    if (buf[i] >= '0' && buf[i] <= 'Z') clean[c++] = buf[i];
  if (c < 17) return false;
  memcpy(vin, clean + (c - 17), 17);
  vin[17] = 0;
  return true;
}

void obd_apply_pid_bitmap(const uint8_t* b, uint8_t base, uint8_t* bits) {
  for (int i = 0; i < 32; ++i) {
    if (b[i >> 3] & (0x80 >> (i & 7))) {
      int pid = base + 1 + i;
      if (pid < 256) bits[pid >> 3] |= (uint8_t)(0x80 >> (pid & 7));
    }
  }
}
