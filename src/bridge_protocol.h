/*
 * Wire protocol between the 64-bit CLAP plugin and srswow-bridge32.exe.
 * Both sides are little-endian x86/x64 processes on the same machine.
 */
#ifndef SRS_BRIDGE_PROTOCOL_H
#define SRS_BRIDGE_PROTOCOL_H

#include <stdint.h>

namespace srsbridge {

static const uint32_t kMagic = 0x53525342u; /* 'SRSB' */
static const uint32_t kMaxPayload = 16u * 1024u * 1024u;

enum Command : uint32_t {
   CMD_INIT = 1,
   CMD_SHUTDOWN = 2,
   CMD_SET_PARAM = 3,
   CMD_PROCESS = 4
};

struct RequestHeader {
   uint32_t magic;
   uint32_t cmd;
   uint32_t payload_size;
};

struct ReplyHeader {
   uint32_t magic;
   uint32_t status; /* 0 = OK, non-zero = error text in payload */
   uint32_t payload_size;
};

struct InitPayload {
   uint32_t sample_rate;
   uint32_t load_mode;   /* 0 auto, 1 direct path, 2 COM */
   uint32_t path_bytes;  /* UTF-8 bytes following this struct */
   uint32_t reserved;
};

struct SetParamPayload {
   uint32_t prop;        /* actual engine property index */
   float value;          /* actual property value (0/1 or enum integer or float) */
};

static const uint32_t kStatusOk = 0;
static const uint32_t kStatusError = 1;

} // namespace srsbridge

#endif
