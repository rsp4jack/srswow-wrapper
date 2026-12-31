#ifndef SRS_PLUGIN_H
#define SRS_PLUGIN_H

#include <windows.h>

#include <string>
#include <vector>

#include <clap/clap.h>

#include "engine.h"
#include "engine_tables.h"
#include "srs_metadata.h"

namespace srs {

struct Gui;
class Plugin;

/* Implemented in gui_win32.cpp. All of these run on the main thread. */
Gui *gui_create_win32(Plugin *plugin, bool is_floating, double preferred_scale);
bool gui_get_size_win32(Gui *gui, uint32_t *width, uint32_t *height);
bool gui_set_scale_win32(Gui *gui, double scale);
bool gui_preferred_size_for_window_win32(void *parent_hwnd, uint32_t *width, uint32_t *height);
void gui_destroy_win32(Gui *gui);
void gui_refresh_win32(Gui *gui);
bool gui_show_win32(Gui *gui, bool show);
bool gui_set_parent_win32(Gui *gui, void *parent_hwnd);
bool gui_set_transient_win32(Gui *gui, void *parent_hwnd);
void gui_suggest_title_win32(Gui *gui, const char *title);
bool gui_is_api_supported_win32(const char *api, bool is_floating);

constexpr int kTotalParams = 1 + 15 + 13 + 29 + 11 + 15; /* Engine + all engine params = 84 */
constexpr uint32_t kGuiWidth = 720;
constexpr uint32_t kGuiHeight = 800;
void gui_shutdown_win32();

class Plugin {
public:
   Plugin();
   ~Plugin();

   Plugin(const Plugin &) = delete;
   Plugin &operator=(const Plugin &) = delete;

   void set_host(const clap_host_t *host) { host_ = host; }
   bool init(const clap_host_t *host);
   void destroy();

   const clap_plugin_t *clap_plugin() const { return &plugin_; }
   const clap_host_t *host() const { return host_; }

   /* ---- state/config API used by the Win32 GUI (main thread) ---- */
   int gui_current_engine();
   int gui_config_mode(int engine_index);
   std::wstring gui_config_path(int engine_index);
   void gui_select_engine(int engine_index);
   void gui_set_value(clap_id id, double value);
   void gui_apply_config(int engine_index, int mode, const std::wstring &path);
   std::string gui_status_text();

   static const char *engine_name(int index);
   static const char *engine_description(int index);
   static const char *engine_short_name(int index);

private:
   /* CLAP callbacks */
   static bool CLAP_ABI cb_init(const clap_plugin_t *plugin);
   static void CLAP_ABI cb_destroy(const clap_plugin_t *plugin);
   static bool CLAP_ABI cb_activate(const clap_plugin_t *plugin, double sample_rate,
                                    uint32_t min_frames_count, uint32_t max_frames_count);
   static void CLAP_ABI cb_deactivate(const clap_plugin_t *plugin);
   static bool CLAP_ABI cb_start_processing(const clap_plugin_t *plugin);
   static void CLAP_ABI cb_stop_processing(const clap_plugin_t *plugin);
   static void CLAP_ABI cb_reset(const clap_plugin_t *plugin);
   static clap_process_status CLAP_ABI cb_process(const clap_plugin_t *plugin,
                                                  const clap_process_t *process);
   static const void *CLAP_ABI cb_get_extension(const clap_plugin_t *plugin, const char *id);
   static void CLAP_ABI cb_on_main_thread(const clap_plugin_t *plugin);

   /* params extension */
   static uint32_t CLAP_ABI params_count(const clap_plugin_t *plugin);
   static bool CLAP_ABI params_get_info(const clap_plugin_t *plugin, uint32_t param_index,
                                        clap_param_info_t *param_info);
   static bool CLAP_ABI params_get_value(const clap_plugin_t *plugin, clap_id param_id,
                                         double *out_value);
   static bool CLAP_ABI params_value_to_text(const clap_plugin_t *plugin, clap_id param_id,
                                             double value, char *out_buffer,
                                             uint32_t out_buffer_capacity);
   static bool CLAP_ABI params_text_to_value(const clap_plugin_t *plugin, clap_id param_id,
                                             const char *param_value_text, double *out_value);
   static void CLAP_ABI params_flush(const clap_plugin_t *plugin, const clap_input_events_t *in,
                                     const clap_output_events_t *out);

   /* audio ports extension */
   static uint32_t CLAP_ABI audio_ports_count(const clap_plugin_t *plugin, bool is_input);
   static bool CLAP_ABI audio_ports_get(const clap_plugin_t *plugin, uint32_t index, bool is_input,
                                        clap_audio_port_info_t *info);

   /* state extension */
   static bool CLAP_ABI state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream);
   static bool CLAP_ABI state_load(const clap_plugin_t *plugin, const clap_istream_t *stream);

   /* gui extension */
   static bool CLAP_ABI gui_is_api_supported(const clap_plugin_t *plugin, const char *api,
                                             bool is_floating);
   static bool CLAP_ABI gui_get_preferred_api(const clap_plugin_t *plugin, const char **api,
                                              bool *is_floating);
   static bool CLAP_ABI gui_create(const clap_plugin_t *plugin, const char *api,
                                   bool is_floating);
   static void CLAP_ABI gui_destroy(const clap_plugin_t *plugin);
   static bool CLAP_ABI gui_set_scale(const clap_plugin_t *plugin, double scale);
   static bool CLAP_ABI gui_get_size(const clap_plugin_t *plugin, uint32_t *width,
                                     uint32_t *height);
   static bool CLAP_ABI gui_can_resize(const clap_plugin_t *plugin);
   static bool CLAP_ABI gui_get_resize_hints(const clap_plugin_t *plugin,
                                             clap_gui_resize_hints_t *hints);
   static bool CLAP_ABI gui_adjust_size(const clap_plugin_t *plugin, uint32_t *width,
                                        uint32_t *height);
   static bool CLAP_ABI gui_set_size(const clap_plugin_t *plugin, uint32_t width,
                                     uint32_t height);
   static bool CLAP_ABI gui_set_parent(const clap_plugin_t *plugin,
                                       const clap_window_t *window);
   static bool CLAP_ABI gui_set_transient(const clap_plugin_t *plugin,
                                          const clap_window_t *window);
   static void CLAP_ABI gui_suggest_title(const clap_plugin_t *plugin, const char *title);
   static bool CLAP_ABI gui_show(const clap_plugin_t *plugin);
   static bool CLAP_ABI gui_hide(const clap_plugin_t *plugin);

   /* metadata extension */
   static const srs_engine_meta_t *CLAP_ABI meta_get_engine(const clap_plugin_t *plugin,
                                                            uint32_t index);
   static const srs_param_meta_t *CLAP_ABI meta_get_param(const clap_plugin_t *plugin,
                                                          uint32_t engine, uint32_t index);
   static const char *CLAP_ABI meta_get_loading_status(const clap_plugin_t *plugin);

   /* internal helpers; *_locked assume cs_ is held */
   bool find_param_slot(clap_id id, int *engine_index, int *param_index) const;
   double clamp_param(clap_id id, double value) const;
   void load_ini_locked();
   bool read_ini_file_locked(const std::wstring &path);
   void apply_ini_line_locked(const std::string &line);
   bool reload_engine_locked();
   void set_engine_locked(int engine_index);
   void set_param_locked(clap_id id, double value, bool notify);
   void handle_event_locked(const clap_event_header_t *ev, bool defer_engine,
                            bool *need_callback);
   void emit_pending_locked(const clap_output_events_t *out, uint32_t time);
   void log_locked(int severity, const std::string &msg) const;
   void log(int severity, const std::string &msg) const;
   void request_flush();
   void refresh_gui();
   void ensure_scratch_locked(uint32_t frames);

   clap_plugin_t plugin_;
   const clap_host_t *host_;
   const clap_host_log_t *host_log_;
   const clap_host_params_t *host_params_;
   const clap_host_gui_t *host_gui_;

   CRITICAL_SECTION cs_;
   bool cs_initialized_;
   bool initialized_;
   bool active_;
   double sample_rate_;
   uint32_t min_frames_;
   uint32_t max_frames_;

   int engine_;                /* desired engine 0..4 */
   double engine_value_;       /* CLAP value of the Engine parameter */
   double values_[ENGINE_COUNT][kMaxEngineParams];
   int config_mode_[ENGINE_COUNT];
   std::wstring config_path_[ENGINE_COUNT];
   std::wstring approved_path_[ENGINE_COUNT];
   std::wstring plugin_dir_;

   Engine engine_obj_;
   bool pending_reload_;
   bool pending_engine_switch_;
   bool pending_notify_engine_;
   bool pending_values_[ENGINE_COUNT][kMaxEngineParams]{};
   std::string status_;
   std::string last_error_;

   Gui *gui_;
   double gui_scale_;
   bool gui_floating_;

   std::vector<float> scratch_in_;
   std::vector<float> scratch_out_;
   uint32_t scratch_frames_;

   clap_plugin_params_t params_ext_;
   clap_plugin_audio_ports_t audio_ports_ext_;
   clap_plugin_state_t state_ext_;
   clap_plugin_gui_t gui_ext_;
   srs_metadata_t metadata_ext_;
};

} // namespace srs

#endif
