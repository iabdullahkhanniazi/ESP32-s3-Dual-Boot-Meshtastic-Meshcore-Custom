# Changes this board needs in the Meshtastic source. Run inside the Meshtastic folder, after its libraries are installed.
# Safe to run more than once.
import sys
def patch(path, pairs):
    t = open(path, encoding='utf-8').read()
    for old, new in pairs:
        if new in t: continue
        if old not in t: sys.exit("patch failed in %s: %s" % (path, old[:60]))
        t = t.replace(old, new, 1)
    open(path, 'w', encoding='utf-8').write(t)
UI = '.pio/libdeps/touch-dua/meshtastic-device-ui/'
# start in the touch interface (Bluetooth off by default), like other touchscreen boards
patch('src/mesh/NodeDB.cpp', [('#if (defined(T_DECK) || defined(T_WATCH_S3) || defined(UNPHONE)', '#if (defined(TOUCH_DUA) || defined(T_DECK) || defined(T_WATCH_S3) || defined(UNPHONE)')])
# choose touch LCD or OLED once the settings are loaded
patch('src/main.cpp', [('    nodeDB = new NodeDB;\n', '    nodeDB = new NodeDB;\n#ifdef TOUCH_DUA\n    touchDuaPickScreen();\n#endif\n')])
# edge taps read slightly below zero; keep them at the edge instead of wrapping to the far side
patch(UI + 'include/graphics/driver/LGFXDriver.h', [
    ('data->point.x = touchX;', 'data->point.x = (int16_t)touchX < 0 ? 0 : touchX;'),
    ('data->point.y = touchY;', 'data->point.y = (int16_t)touchY < 0 ? 0 : touchY;')])
# ignore bad touch calibrations: this panel reads x rising and y falling
patch(UI + 'source/graphics/TFT/TFTView_320x240.cpp', [
    ('calibration_data.size == 16 && (parameters[0] || parameters[7])) {', 'calibration_data.size == 16 && parameters[0] < parameters[4] && parameters[1] > parameters[3]) {')])
