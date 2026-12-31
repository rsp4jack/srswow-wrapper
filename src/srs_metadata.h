/*
 * SRSWOW Wrapper - custom metadata extension
 *
 * CLAP's clap_param_info_t has no description field and the plugin descriptor
 * only has one description for the whole plugin.  This small extension exposes
 * the per-engine descriptions and the full per-parameter documentation to
 * hosts, tools and tests.  It is optional: hosts that do not know about it
 * still get names, units in value_to_text(), and module paths.
 */
#ifndef SRS_METADATA_H
#define SRS_METADATA_H

#include <stdint.h>
#include <clap/clap.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SRS_CLAP_EXT_METADATA "com.srswow.clap.metadata/1"
#define SRS_CLAP_EXT_METADATA_VERSION 1u

enum {
   SRS_PARAM_KIND_BOOL = 0,
   SRS_PARAM_KIND_CHOICE = 1,
   SRS_PARAM_KIND_FLOAT = 2,
   SRS_PARAM_KIND_FLOAT_DB = 3
};

typedef struct srs_engine_meta {
   uint32_t index;
   const char *id;            /* stable short id, e.g. "wowhd" */
   const char *name;          /* display name */
   const char *short_name;    /* short module name */
   const char *description;   /* one paragraph describing the engine */
   const char *win32_dll;     /* bundled 32-bit DLL filename */
   const char *win64_dll;     /* bundled 64-bit DLL filename ("" for WOWXT) */
   const char *clsid;         /* "{...}" */
   const char *iid;           /* "{...}" */
   uint32_t requires_32bit;   /* non-zero for COM_WOWXT (currently disabled) */
   uint32_t param_count;
} srs_engine_meta_t;

typedef struct srs_param_meta {
   uint32_t engine;           /* engine index 0..4 */
   uint32_t engine_index;     /* index inside the engine */
   clap_id id;                /* CLAP parameter id */
   const char *clap_name;     /* short identifier-like name, e.g. "InputGain" */
   const char *display_name;  /* display name including unit, used in clap_param_info.name */
   const char *unit;          /* "on/off", "choice", "linear gain", ... */
   const char *description;   /* complete semantics, range and behavior */
   uint32_t kind;             /* SRS_PARAM_KIND_* */
   int32_t prop_index;        /* engine property index (used by adapters) */
   double min_value;          /* CLAP plain value range */
   double max_value;
   double default_value;
   uint32_t choice_count;     /* CHOICE: number of choices, else 0 */
   const int32_t *choice_values; /* CHOICE: CLAP value i -> engine property value */
   const char *const *choice_texts; /* CHOICE: CLAP value i -> human text */
} srs_param_meta_t;

typedef struct srs_metadata {
   uint32_t struct_size;      /* sizeof(srs_metadata_t) */
   uint32_t version;          /* SRS_CLAP_EXT_METADATA_VERSION */
   uint32_t engine_count;
   const srs_engine_meta_t *(CLAP_ABI *get_engine)(const clap_plugin_t *plugin, uint32_t index);
   const srs_param_meta_t *(CLAP_ABI *get_param)(const clap_plugin_t *plugin, uint32_t engine, uint32_t index);
   const char *(CLAP_ABI *get_loading_status)(const clap_plugin_t *plugin);
} srs_metadata_t;

#ifdef __cplusplus
}
#endif

#endif /* SRS_METADATA_H */
