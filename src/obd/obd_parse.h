// Pure parsing helpers for ELM327 text responses (no I/O, unit-testable).
#pragma once
#include <stdint.h>
#include <stddef.h>

enum class ElmErr : int8_t {
  OK = 0, NO_DATA = -1, UNKNOWN_CMD = -2, NO_ECU = -3, BUS_ERROR = -4,
  STOPPED = -5, TIMEOUT = -6, PARSE = -7, BUFFER_FULL = -8
};

// Classifies an ELM327 response that contains an error keyword.
ElmErr elm_classify_error(const char* resp);

struct ObdMessage {
  uint8_t len = 0;
  uint8_t data[96];
};

// Splits a raw ELM327 response into messages. Handles spaces on/off,
// "SEARCHING...", ISO-TP multi-frame output ("014" / "0:" / "1:" ...) and
// one-line-per-ECU output. Returns the number of messages written.
int elm_split_messages(const char* resp, ObdMessage* out, int maxOut);

// Finds the data bytes for a mode 01 (or 09/22-style) request: looks for
// [0x40+mode, pid] and copies what follows. Returns the byte count or an ElmErr (<0).
int obd_extract_pid(const char* resp, uint8_t mode, uint8_t pid, uint8_t* out, int maxOut);

// Decodes a Mode 03/07/0A response into DTC strings ("P0301"). Returns count.
int obd_parse_dtcs(const char* resp, uint8_t responseMode, bool isCan, char (*codes)[6], int maxCodes);

// Decodes a Mode 09 PID 02 VIN response. Returns true on success (17 chars + NUL).
bool obd_parse_vin(const char* resp, bool isCan, char* vin18);

// Decodes a supported-PID bitmap (4 bytes) into a 256-bit set starting at base+1.
void obd_apply_pid_bitmap(const uint8_t* bytes4, uint8_t base, uint8_t* supportedBits /*32 bytes*/);
inline bool obd_pid_supported(const uint8_t* bits, uint8_t pid) { return bits[pid >> 3] & (0x80 >> (pid & 7)); }

void obd_format_dtc(uint8_t a, uint8_t b, char* out6);
