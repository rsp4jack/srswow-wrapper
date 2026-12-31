#ifndef SRS_ENGINE_TABLES_H
#define SRS_ENGINE_TABLES_H

#include <stdint.h>
#include <stddef.h>
#include <clap/clap.h>
#include "srs_metadata.h"

namespace srs {

enum EngineId {
   ENGINE_WOWHD = 0,
   ENGINE_HP360 = 1,
   ENGINE_TSHD = 2,
   ENGINE_TSXT = 3,
   ENGINE_WOWXT = 4,
   ENGINE_COUNT = 5
};

enum LoadMode {
   LOAD_AUTO = 0,
   LOAD_PATH = 1,
   LOAD_COM = 2
};

enum ParamKind {
   PARAM_BOOL = 0,
   PARAM_CHOICE = 1,
   PARAM_FLOAT = 2,
   PARAM_FLOAT_DB = 3
};

struct ParamDef {
   const char *clap_name;
   const char *display_name;
   const char *unit;
   const char *description;
   ParamKind kind;
   int prop;
   double min_value;
   double max_value;
   double default_value;
   int decimals;
   int choice_count;
   const int32_t *choice_values;
   const char *const *choice_texts;
};

struct EngineDef {
   int index;
   const char *id;
   const char *name;
   const char *short_name;
   const char *module;
   const char *description;
   const char *win32_dll;
   const char *win64_dll;
   const char *clsid;
   const char *iid;
   bool requires_32bit;
   bool available;
   int param_count;
   const ParamDef *params;
};

constexpr clap_id kEngineParamId = 1;
constexpr clap_id kParamIdBase = 1000;
constexpr int kParamIdStride = 100;
constexpr int kMaxEngineParams = 32;

void engine_tables_init();

int engine_count();
const EngineDef *engine_def(int engine);
/* Disabled engines stay in the table to keep indices, parameter IDs and state stable. */
bool engine_available(int engine);
int last_available_engine();
clap_id param_id(int engine, int index);
const ParamDef *param_def(int engine, int index);
/* Returns true and fills engine/index for an engine property parameter. */
bool find_param_def(clap_id id, int *engine, int *index);
int default_engine_for_param(clap_id id);
/* Parameter value helpers. */
double clamp_param_value(const ParamDef &def, double value);
double default_param_value(const ParamDef &def);
/* Human-readable value, including unit / choice text. */
void format_param_value(const ParamDef &def, double value, char *out, size_t out_size);
/* Engine property value (int for bool/choice, float for float). */
int choice_prop_value(const ParamDef &def, double clap_value);
float float_prop_value(const ParamDef &def, double clap_value);

const srs_engine_meta_t *meta_engine(uint32_t index);
const srs_param_meta_t *meta_param(uint32_t engine, uint32_t index);

} // namespace srs

#endif
