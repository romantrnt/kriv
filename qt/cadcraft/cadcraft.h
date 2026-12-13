#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Input must reference len readable bytes. Result is owned UTF-8 JSON; free exactly once. */
char *kriv_cadcraft_evaluate(const char *json, size_t len);
void kriv_cadcraft_free(char *json);
#ifdef __cplusplus
}
#endif
