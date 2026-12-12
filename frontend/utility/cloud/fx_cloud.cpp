#include "fx_cloud.h"

#include "CloudStore.hpp"

#include <memory>
#include <string>

struct fx_cloud_config {
	OBS::Cloud::Config config;
};

struct fx_cloud_store {
	std::unique_ptr<OBS::Cloud::CloudStore> store;
};

static std::string FromC(const char *value)
{
	return value ? std::string(value) : std::string();
}

fx_cloud_config *fx_cloud_config_create(void)
{
	return new fx_cloud_config();
}

void fx_cloud_config_destroy(fx_cloud_config *config)
{
	delete config;
}

void fx_cloud_config_set(fx_cloud_config *config, int enabled, const char *endpoint, const char *region,
			 const char *bucket, const char *access_key_id, const char *secret, const char *prefix,
			 int path_style, int preview_only)
{
	if (!config) {
		return;
	}
	config->config.enabled = enabled != 0;
	config->config.endpoint = FromC(endpoint);
	config->config.region = FromC(region);
	config->config.bucket = FromC(bucket);
	config->config.accessKeyId = FromC(access_key_id);
	config->config.secret = FromC(secret);
	config->config.objectPrefix = FromC(prefix);
	config->config.pathStyle = path_style != 0;
	config->config.retention = preview_only ? OBS::Cloud::Retention::PreviewOnly : OBS::Cloud::Retention::KeepLocal;
}

int fx_cloud_config_usable(const fx_cloud_config *config)
{
	if (!config) {
		return 0;
	}
	return config->config.Usable() ? 1 : 0;
}

fx_cloud_store *fx_cloud_open(const fx_cloud_config *config)
{
	if (!config || !config->config.Usable()) {
		return nullptr;
	}
	auto *store = new fx_cloud_store();
	store->store = std::make_unique<OBS::Cloud::S3Store>(config->config);
	return store;
}

fx_cloud_store *fx_cloud_open_memory(void)
{
	auto *store = new fx_cloud_store();
	store->store = std::make_unique<OBS::Cloud::MemoryStore>();
	return store;
}

void fx_cloud_close(fx_cloud_store *store)
{
	delete store;
}

int fx_cloud_put_file(fx_cloud_store *store, const char *key, const char *local_path)
{
	if (!store || !store->store || !key || !local_path) {
		return 0;
	}
	return store->store->PutFile(key, local_path).ok ? 1 : 0;
}

int fx_cloud_get_file(fx_cloud_store *store, const char *key, const char *local_path)
{
	if (!store || !store->store || !key || !local_path) {
		return 0;
	}
	return store->store->GetFile(key, local_path) ? 1 : 0;
}

int fx_cloud_head(fx_cloud_store *store, const char *key, uint64_t *size_out)
{
	if (!store || !store->store || !key) {
		return 0;
	}
	const OBS::Cloud::HeadResult result = store->store->Head(key);
	if (!result.ok || !result.exists) {
		return 0;
	}
	if (size_out) {
		*size_out = result.size;
	}
	return 1;
}

int fx_cloud_delete(fx_cloud_store *store, const char *key)
{
	if (!store || !store->store || !key) {
		return 0;
	}
	return store->store->Delete(key) ? 1 : 0;
}
