#ifndef BROW_C_ABI_H
#define BROW_C_ABI_H
#include <stddef.h>
#include <stdint.h>
#if defined(_WIN32)
# if defined(BROW_ABI_BUILD)
#  define BROW_API __declspec(dllexport)
# else
#  define BROW_API __declspec(dllimport)
# endif
#elif defined(__GNUC__)
# define BROW_API __attribute__((visibility("default")))
#else
# define BROW_API
#endif
#ifdef __cplusplus
extern "C" {
#endif

#define BROW_ABI_VERSION 0x00010000u
#define BROW_FEATURE_GUI 1u
typedef struct brow_app brow_app;
typedef struct brow_action_result brow_action_result;
/* Callbacks run on the creator thread, on candidate state (possibly previewed
 * or rolled back). Return 0 for success, nonzero to reject. Result and strings
 * are borrowed for this invocation only. Never reenter the app or unwind. */
typedef int (*brow_action_fn)(void* user,const char* action,const char* state_json,
                             const char* params_json,brow_action_result* result);
BROW_API uint32_t brow_abi_version(void);
BROW_API uint32_t brow_features(void);
/* All returned strings from output arguments are owned by Brow; free with
 * brow_string_free. last_error is borrowed until the next API call on this
 * thread. Status 0 = API success; semantic action failure is JSON ok:false. */
BROW_API const char* brow_last_error(void);
BROW_API void brow_string_free(char* value);
BROW_API int brow_app_create(const char* project_json,brow_action_fn handler,void* user,brow_app** out);
BROW_API int brow_app_destroy(brow_app* app);
BROW_API int brow_app_snapshot(brow_app* app,char** out);
BROW_API int brow_app_state(brow_app* app,char** out);
BROW_API int brow_app_request(brow_app* app,const char* request_json,char** out);
BROW_API int brow_app_activate(brow_app* app,const char* id,char** out);
BROW_API int brow_app_input(brow_app* app,const char* id,const char* value_json,uint64_t expected_revision,char** out);
/* Run native window on the creator/main OS thread. args excludes program name.
 * Returns -1 on ABI error, otherwise the frontend exit code. */
BROW_API int brow_app_run(brow_app* app,int argc,const char* const* args);
/* Set a JSON object containing changes to existing state keys. Brow copies
 * the string immediately; output is staged and committed only on success. */
BROW_API int brow_action_set_patch(brow_action_result* result,const char* patch_json);
BROW_API int brow_action_reject(brow_action_result* result,const char* message);
#ifdef __cplusplus
}
#endif
#endif
