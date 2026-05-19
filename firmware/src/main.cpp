// Arduino entry point. Owns the single app::App instance.
//
// All program state lives inside App; `setup` and `loop` are thin shells.

#include <M5Cardputer.h>

#include "app/App.h"

static app::App g_app;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("[boot] M5Cardputer.begin");
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    Serial.println("[boot] App::begin");
    g_app.begin();
    Serial.println("[boot] setup done");
}

void loop() {
    g_app.tick();
}
