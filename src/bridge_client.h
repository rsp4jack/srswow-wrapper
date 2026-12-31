#ifndef SRS_BRIDGE_CLIENT_H
#define SRS_BRIDGE_CLIENT_H

#include <windows.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace srs {

/* 64-bit side of the COM_WOWXT bridge.  Not used by the 32-bit build. */
class BridgeClient {
public:
   BridgeClient();
   ~BridgeClient();

   BridgeClient(const BridgeClient &) = delete;
   BridgeClient &operator=(const BridgeClient &) = delete;

   bool start(const std::wstring &helper_exe, std::string &err);
   void stop();
   bool is_running() const;

   bool init(uint32_t sample_rate, uint32_t load_mode, const std::wstring &explicit_path,
             std::string &err);
   bool set_param(uint32_t prop, float actual_value, std::string &err);
   bool process(const float *in, float *out, uint32_t frames, std::string &err);

private:
   bool control_cmd(uint32_t cmd, const void *payload, uint32_t payload_size, std::string &err);

   HANDLE process_;
   HANDLE in_write_;
   HANDLE out_read_;
   std::vector<uint8_t> tx_buf_;
   std::vector<uint8_t> rx_buf_;
   std::vector<uint8_t> payload_buf_;
   bool running_;
};

} // namespace srs

#endif
