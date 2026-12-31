#ifndef SRS_VST2_ABI_H
#define SRS_VST2_ABI_H

/*
 * Minimal VST 2.4 ABI definitions used by the VST2 entry wrapper and probe.
 * Written from the publicly documented binary interface; no SDK headers are
 * included or required.
 */

#include <stdint.h>

#ifdef _WIN32
#define SRS_VST2_CALL __cdecl
#else
#define SRS_VST2_CALL
#endif

struct AEffect;
typedef struct AEffect AEffect;

typedef intptr_t(SRS_VST2_CALL *AEffectDispatcherProc)(AEffect *, int32_t, int32_t, intptr_t,
                                                       void *, float);
typedef void(SRS_VST2_CALL *AEffectProcessProc)(AEffect *, float **, float **, int32_t);
typedef void(SRS_VST2_CALL *AEffectProcessDoubleProc)(AEffect *, double **, double **, int32_t);
typedef void(SRS_VST2_CALL *AEffectSetParameterProc)(AEffect *, int32_t, float);
typedef float(SRS_VST2_CALL *AEffectGetParameterProc)(AEffect *, int32_t);
typedef intptr_t(SRS_VST2_CALL *audioMasterCallback)(AEffect *, int32_t, int32_t, intptr_t, void *,
                                                      float);

enum {
   kEffectMagic = 0x56737450 /* 'VstP' */
};

enum {
   effFlagsHasEditor = 1 << 0,
   effFlagsCanReplacing = 1 << 4,
   effFlagsProgramChunks = 1 << 5,
   effFlagsIsSynth = 1 << 8,
   effFlagsNoSoundInStop = 1 << 9,
   effFlagsCanDoubleReplacing = 1 << 12
};

enum {
   effOpen = 0,
   effClose = 1,
   effSetProgram = 2,
   effGetProgram = 3,
   effSetProgramName = 4,
   effGetProgramName = 5,
   effGetParamLabel = 6,
   effGetParamDisplay = 7,
   effGetParamName = 8,
   effSetSampleRate = 10,
   effSetBlockSize = 11,
   effMainsChanged = 12,
   effEditGetRect = 13,
   effEditOpen = 14,
   effEditClose = 15,
   effEditIdle = 19,
   effIdentify = 22,
   effGetChunk = 23,
   effSetChunk = 24,
   effProcessEvents = 25,
   effCanBeAutomated = 26,
   effString2Parameter = 27,
   effGetProgramNameIndexed = 29,
   effGetPlugCategory = 35,
   effSetBypass = 44,
   effGetEffectName = 45,
   effGetErrorText = 46,
   effGetVendorString = 47,
   effGetProductString = 48,
   effGetVendorVersion = 49,
   effVendorSpecific = 50,
   effCanDo = 51,
   effGetTailSize = 52,
   effIdle = 53,
   effGetParameterProperties = 56,
   effKeysRequired = 57,
   effGetVstVersion = 58,
   effEditKeyDown = 59,
   effEditKeyUp = 60,
   effSetEditKnobMode = 61,
   effBeginSetProgram = 67,
   effEndSetProgram = 68,
   effShellGetNextPlugin = 70,
   effStartProcess = 71,
   effStopProcess = 72,
   effSetTotalSampleToProcess = 73,
   effSetProcessPrecision = 77
};

enum {
   audioMasterAutomate = 0,
   audioMasterVersion = 1,
   audioMasterCurrentId = 2,
   audioMasterIdle = 3,
   audioMasterPinConnected = 4,
   audioMasterWantMidi = 6,
   audioMasterGetTime = 7,
   audioMasterProcessEvents = 8,
   audioMasterIOChanged = 13,
   audioMasterNeedIdle = 14,
   audioMasterSizeWindow = 15,
   audioMasterGetSampleRate = 16,
   audioMasterGetBlockSize = 17,
   audioMasterGetInputLatency = 18,
   audioMasterGetOutputLatency = 19,
   audioMasterGetCurrentProcessLevel = 23,
   audioMasterGetAutomationState = 24,
   audioMasterGetVendorString = 32,
   audioMasterGetProductString = 33,
   audioMasterGetVendorVersion = 34,
   audioMasterCanDo = 37,
   audioMasterGetLanguage = 38,
   audioMasterGetDirectory = 41,
   audioMasterUpdateDisplay = 42,
   audioMasterBeginEdit = 43,
   audioMasterEndEdit = 44
};

enum {
   kPlugCategUnknown = 0,
   kPlugCategEffect = 1,
   kPlugCategSynth = 2
};

enum { kVstVersion = 2400 };

enum {
   kVstParameterIsSwitch = 1 << 0,
   kVstParameterUsesIntegerMinMax = 1 << 1,
   kVstParameterUsesFloatStep = 1 << 2,
   kVstParameterUsesIntStep = 1 << 3,
   kVstParameterSupportsDisplayIndex = 1 << 4,
   kVstParameterSupportsDisplayCategory = 1 << 5,
   kVstParameterCanRamp = 1 << 6
};

typedef struct ERect {
   int16_t top;
   int16_t left;
   int16_t bottom;
   int16_t right;
} ERect;

typedef struct VstParameterProperties {
   float stepFloat;
   float smallStepFloat;
   float largeStepFloat;
   char label[64];
   int32_t flags;
   int32_t minInteger;
   int32_t maxInteger;
   int32_t stepInteger;
   int32_t largeStepInteger;
   char shortLabel[8];
   int16_t displayIndex;
   int16_t category;
   int16_t numParametersInCategory;
   int16_t reserved;
   char categoryLabel[24];
   char future[16];
} VstParameterProperties;

struct AEffect {
   int32_t magic;
   AEffectDispatcherProc dispatcher;
   AEffectProcessProc process;
   AEffectSetParameterProc setParameter;
   AEffectGetParameterProc getParameter;
   int32_t numPrograms;
   int32_t numParams;
   int32_t numInputs;
   int32_t numOutputs;
   int32_t flags;

   intptr_t ptr1;
   intptr_t ptr2;

   int32_t initialDelay;
   int32_t realQualities;
   int32_t offQualities;
   float ioRatio;

   void *object;
   void *user;

   int32_t uniqueID;
   int32_t version;
   AEffectProcessProc processReplacing;
   AEffectProcessDoubleProc processDoubleReplacing;

   char future[56];
};

#endif
