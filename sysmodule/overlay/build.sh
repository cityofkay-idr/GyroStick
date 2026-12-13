#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DIR="$ROOT/sysmodule/overlay"
SDK_LIBTESLA="f766e9b607a05e9756843cbd62b3bfb98be1646c"
mkdir -p "$DIR/vendor" "$DIR/include" "$DIR/source"
if [[ ! -d "$DIR/vendor/libtesla/.git" ]]; then
  git clone https://github.com/WerWolv/libtesla.git "$DIR/vendor/libtesla"
fi
git -C "$DIR/vendor/libtesla" fetch --depth=1 origin "$SDK_LIBTESLA"
git -C "$DIR/vendor/libtesla" checkout --force --detach "$SDK_LIBTESLA"
test "$(git -C "$DIR/vendor/libtesla" rev-parse HEAD)" = "$SDK_LIBTESLA"
# Rebuild the current page only between input and drawing. Never push a
# duplicate root Gui to refresh settings. Keep the patched GPL source in artifact.
python3 - "$DIR/vendor/libtesla/include/tesla.hpp" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def one(old,new):
    global s
    assert s.count(old)==1, "libtesla anchor changed: "+old[:80]
    s=s.replace(old,new,1)
anchor="        virtual void update() {}"
one(anchor,anchor+"""
        // Refresh only from update(), never destroy a widget in its callback.
        void rebuildUI() {
            this->removeFocus();
            delete this->m_topElement;
            this->m_topElement = nullptr;
            this->m_initialFocusSet = false;
            this->m_topElement = this->createUI();
        }
""")
one("        virtual void onHide() {}", """        virtual void onHide() {}
        virtual bool backgroundEnabled() const { return false; }
        virtual void drawBackground(gfx::Renderer *) {}
        void gsDrawBackgroundFrame() {
            auto &r=gfx::Renderer::get();
            gfx::Renderer::setOpacity(1.0f);
            r.startFrame();r.clearScreen();
            this->drawBackground(&r);
            r.endFrame();
        }
        void gsRestoreMenuLayer() {gfx::Renderer::get().gsSetLayerPosition(0,0);}
""")
one("            inline void startFrame() {", """            // The existing small overlay layer can be moved without allocating
            // a full-screen framebuffer or a second overlay process.
            public:
            void gsSetLayerPosition(u16 x,u16 y) {
                if(cfg::LayerPosX==x && cfg::LayerPosY==y)return;
                if(R_SUCCEEDED(viSetLayerPosition(&this->m_layer,x,y))) {
                    cfg::LayerPosX=x;cfg::LayerPosY=y;
                }
            }
            private:
            inline void startFrame() {""")
one("            bool overlayOpen = false;", "            bool overlayOpen = false;\n            bool gsBackgroundAllowed = true;")
one("                        else\n                            eventFire(&shData->comboEvent);",
    "                        else {\n                            shData->gsBackgroundAllowed = true;\n                            eventFire(&shData->comboEvent);\n                        }")
one("                if (R_SUCCEEDED(rc)) {\n                    if (shData->overlayOpen)",
    "                if (R_SUCCEEDED(rc)) {\n                    { std::scoped_lock lock(shData->dataMutex); shData->gsBackgroundAllowed=false; }\n                    if (shData->overlayOpen)")
one("""        threadStart(&backgroundThread);

        eventCreate(&shData.comboEvent, false);""",
    """        eventCreate(&shData.comboEvent, false);
        threadStart(&backgroundThread);""")
one("""        while (shData.running) {

            eventWait(&shData.comboEvent, UINT64_MAX);
            eventClear(&shData.comboEvent);
            shData.overlayOpen = true;""", """        bool gsBackgroundDrawn=false;
        while (shData.running) {
            const Result wait=eventWait(&shData.comboEvent,250000000ULL);
            if(wait==KERNELRESULT(TimedOut)) {
                bool allowed;
                { std::scoped_lock lock(shData.dataMutex); allowed=shData.gsBackgroundAllowed; }
                // This path NEVER requests foreground or dispatches menu input.
                if(allowed && overlay->backgroundEnabled()) {
                    overlay->gsDrawBackgroundFrame();
                    gsBackgroundDrawn=true;
                } else if(gsBackgroundDrawn) {
                    overlay->clearScreen();gsBackgroundDrawn=false;
                }
                continue;
            }
            if(R_FAILED(wait))break;
            eventClear(&shData.comboEvent);
            overlay->gsRestoreMenuLayer();
            gsBackgroundDrawn=false;
            { std::scoped_lock lock(shData.dataMutex);
              shData.overlayOpen=true;
              shData.keysDownPending=0; }""")
p.write_text(s)
PY
cp "$ROOT/sysmodule/core/gyro_config.h" "$DIR/include/gyro_config.h"
cp "$ROOT/sysmodule/core/gyro_config.c" "$DIR/source/gyro_config.c"
make -C "$DIR" -j2
test -s "$DIR/GyroStick.ovl"
mkdir -p "$ROOT/sysmodule/hid_mitm/out/package/switch/.overlays"
cp "$DIR/GyroStick.ovl" "$ROOT/sysmodule/hid_mitm/out/package/switch/.overlays/GyroStick.ovl"
mkdir -p "$ROOT/sysmodule/hid_mitm/out/package/source/overlay"
cp -a "$DIR/source" "$DIR/include" "$DIR/Makefile"   "$ROOT/sysmodule/hid_mitm/out/package/source/overlay/"
mkdir -p "$ROOT/sysmodule/hid_mitm/out/package/source/libtesla"
cp -a "$DIR/vendor/libtesla/include" "$DIR/vendor/libtesla/LICENSE"   "$ROOT/sysmodule/hid_mitm/out/package/source/libtesla/"
echo "Built GyroStick.ovl; Tesla Menu + nx-ovlloader required on Switch."
