#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fx_cloud_config fx_cloud_config;
typedef struct fx_cloud_store fx_cloud_store;

/* A null config is ignored. Nothing here crashes on a null pointer. */
fx_cloud_config *fx_cloud_config_create(void);
void fx_cloud_config_destroy(fx_cloud_config *config);

/* preview_only selects "keep only the preview". Every string may be null. */
void fx_cloud_config_set(fx_cloud_config *config, int enabled, const char *endpoint, const char *region,
			 const char *bucket, const char *access_key_id, const char *secret, const char *prefix,
			 int path_style, int preview_only);

/* 0 when config is null, disabled, or missing endpoint, bucket, or credentials. */
int fx_cloud_config_usable(const fx_cloud_config *config);

/* Null when config is null or not usable. Does not connect. */
fx_cloud_store *fx_cloud_open(const fx_cloud_config *config);

/* In-memory store for tests. Never opens a connection. */
fx_cloud_store *fx_cloud_open_memory(void);

void fx_cloud_close(fx_cloud_store *store);

/* 1 on success, 0 on failure or a null store. */
int fx_cloud_put_file(fx_cloud_store *store, const char *key, const char *local_path);
int fx_cloud_get_file(fx_cloud_store *store, const char *key, const char *local_path);
int fx_cloud_head(fx_cloud_store *store, const char *key, uint64_t *size_out);
int fx_cloud_delete(fx_cloud_store *store, const char *key);

#ifdef __cplusplus
}
#endif
