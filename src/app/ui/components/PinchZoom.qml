import QtQuick

// The handler also accepts Qt native zoom gestures on touchpads. Keep the
// scale relative to the first event so small steps survive integer rounding.
Item {
    id: root
    anchors.fill: parent
    required property real currentValue
    signal scaled(real value)
    signal finished()

    PinchHandler {
        id: pinch
        target: null
        rotationAxis.enabled: false
        xAxis.enabled: false
        yAxis.enabled: false
        property real startValue: 0
        property bool changed: false
        onActiveChanged: {
            if (active) {
                startValue = root.currentValue
                changed = false
            } else if (changed) {
                root.finished()
                rest.restart()
                changed = false
            }
        }
        onScaleChanged: {
            if (active && activeScale > 0) {
                changed = true
                root.scaled(startValue * activeScale)
            }
        }
    }

    // Trackpads can deliver a short scroll tail at the end of a pinch.
    Timer { id: rest; interval: 200 }
    WheelHandler {
        enabled: pinch.changed || rest.running
        target: null
        acceptedModifiers: Qt.NoModifier
        acceptedDevices: PointerDevice.TouchPad | PointerDevice.Mouse
        onWheel: event => event.accepted = true
    }
}
