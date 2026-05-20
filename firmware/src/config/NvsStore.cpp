#include "config/NvsStore.h"

#include <Preferences.h>

#include "config.h"

namespace config {

namespace {
Preferences g_prefs;
}  // namespace

void NvsStore::begin() {
    g_prefs.begin(kNvsNamespace, false);
    g_prefs.end();
}

UserConfig NvsStore::load() {
    UserConfig out;
    g_prefs.begin(kNvsNamespace, true);
    out.wifiSsid  = g_prefs.getString(kNvsKeyWifiSsid, "");
    out.wifiPass  = g_prefs.getString(kNvsKeyWifiPass, "");
    out.serverUrl = g_prefs.getString(kNvsKeyServerUrl, "");
    out.authToken = g_prefs.getString(kNvsKeyAuthToken, "");
    out.bleName   = g_prefs.getString(kNvsKeyBleName,   kDefaultBleName);
    out.pttKey    = g_prefs.getString(kNvsKeyPttKey,    kDefaultPttKey);
    out.language  = g_prefs.getString(kNvsKeyLanguage,  kDefaultLanguage);
    out.layout    = g_prefs.getString(kNvsKeyLayout,    kDefaultLayout);
    out.switchKey = g_prefs.getString(kNvsKeySwitchKey,  kDefaultSwitchKey);
    g_prefs.end();
    return out;
}

void NvsStore::save(const UserConfig& cfg) {
    g_prefs.begin(kNvsNamespace, false);
    g_prefs.putString(kNvsKeyWifiSsid,  cfg.wifiSsid);
    g_prefs.putString(kNvsKeyWifiPass,  cfg.wifiPass);
    g_prefs.putString(kNvsKeyServerUrl, cfg.serverUrl);
    g_prefs.putString(kNvsKeyAuthToken, cfg.authToken);
    g_prefs.putString(kNvsKeyBleName,   cfg.bleName);
    g_prefs.putString(kNvsKeyPttKey,    cfg.pttKey);
    g_prefs.putString(kNvsKeyLanguage,  cfg.language);
    g_prefs.putString(kNvsKeyLayout,    cfg.layout);
    g_prefs.putString(kNvsKeySwitchKey, cfg.switchKey);
    g_prefs.end();
}

void NvsStore::clear() {
    g_prefs.begin(kNvsNamespace, false);
    g_prefs.clear();
    g_prefs.end();
}

}  // namespace config
